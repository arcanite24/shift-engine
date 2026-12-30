// Off-lock background world-spawn staging for shift_render_prime_spawn so
// ctx_mutex_ is never held across multi-second VFS reads, mesh builds, or
// GPU staging uploads.
#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <memory>
#include <unordered_set>
#include <vector>

#include "forzatech_context_internal.h"
#include "render/world_chunk_cache.h"
#include "render/world_lights.h"
#include "render/world_material_residency.h"
#include "world/open_world_async_streamer.h"
#include "world/world_backend.h"
#include "world/world_decoded_batch_cache.h"

namespace shift::forzatech_render {

struct AsyncPrimeResult {
  world::OpenWorldStreamSnapshot snapshot;
  std::shared_ptr<carview::Showroom::StagedWorld> staged;
  std::shared_ptr<carview::WorldLightFixtureBatch> light_fixtures;
  std::vector<uint32_t> required_base_textures;
  std::vector<std::shared_ptr<const carview::WorldTextureData>> required_tex_data;
  double focus_x = 0.0;
  double focus_z = 0.0;
  size_t chunk_count = 0u;
  double gather_ms = 0.0;
  double build_ms = 0.0;
  double stage_ms = 0.0;
  std::string error;
  bool ok = false;
};

struct PrimeSpawnState {
  std::shared_ptr<std::atomic<bool>> cancel_flag = std::make_shared<std::atomic<bool>>(false);
  std::future<AsyncPrimeResult> future;
  std::vector<uint32_t> required_base_textures;
  std::vector<std::shared_ptr<const carview::WorldTextureData>> required_tex_data;
  bool in_flight = false;
  bool pending_tex_upload = false;
  bool awaiting_swap = false;
  bool world_ready = false;
  bool has_target = false;
  size_t pending_tex_cursor = 0u;
  std::unordered_set<uint32_t> pending_tex_seen;
  double target_x = 0.0;
  double target_z = 0.0;
  double gather_ms = 0.0;
  double build_ms = 0.0;
  double stage_ms = 0.0;
  double begin_ms = 0.0;
  size_t synced_tex = 0u;
  std::chrono::steady_clock::time_point swap_t0{};
  size_t committed_chunks = 0u;
  char last_timing[224]{};
  std::string target_world;

  ~PrimeSpawnState() { cancel_and_join(); }

  void cancel_and_join() {
    cancel_flag->store(true, std::memory_order_release);
    if (future.valid()) (void)future.get();
    required_base_textures.clear();
    required_tex_data.clear();
    in_flight = false;
    pending_tex_upload = false;
    awaiting_swap = false;
    world_ready = false;
    has_target = false;
    pending_tex_cursor = 0u;
    pending_tex_seen.clear();
    synced_tex = 0u;
    committed_chunks = 0u;
    target_world.clear();
  }

  bool is_busy() const { return in_flight || pending_tex_upload || awaiting_swap; }
};

inline size_t upload_missing_prime_textures(carview::Showroom& sr, PrimeSpawnState& st, size_t max_count = 0u) {
  constexpr size_t kSafeBindlessCount = 8064u;
  if (max_count == 0u) {
    st.pending_tex_cursor = 0u;
    st.pending_tex_seen.clear();
  }
  st.pending_tex_seen.reserve(st.required_tex_data.size() * 2u + 8u);
  std::vector<std::shared_ptr<const carview::WorldTextureData>> to_upload;
  const size_t resident_now = sr.world_texture_count();
  size_t non_cube_added = 0u, cube_added = 0u;
  while (st.pending_tex_cursor < st.required_tex_data.size()) {
    if (max_count > 0u && to_upload.size() >= max_count) break;
    const auto& t = st.required_tex_data[st.pending_tex_cursor++];
    if (!t || !st.pending_tex_seen.insert(t->record).second) continue;
    if (t->is_cubemap) {
      to_upload.push_back(t), ++cube_added;
      continue;
    }
    if (sr.has_world_texture(t->record)) continue;
    if (carview::world_material_residency::get_state(&sr, t->record) ==
        carview::TextureResidencyState::kDescriptorExhausted) {
      continue;
    }
    if (resident_now + non_cube_added >= kSafeBindlessCount) continue;
    to_upload.push_back(t), ++non_cube_added;
  }
  if (to_upload.empty()) return 0u;
  std::string up_err;
  if (!sr.upload_world_textures(to_upload, up_err)) return 0u;
  size_t uploaded = cube_added;
  for (const auto& t : to_upload) {
    if (!t->is_cubemap && sr.has_world_texture(t->record)) ++uploaded;
  }
  return uploaded;
}

inline AsyncPrimeResult run_async_prime_gather(const world::IWorldBackend* backend,
                                               const world::MaterialProfile mat_profile, carview::Showroom* primary,
                                               std::shared_ptr<carview::WorldRenderChunkCache> render_cache,
                                               std::shared_ptr<std::atomic<bool>> cancel_flag, double focus_x,
                                               double focus_z, double radius_m) {
  AsyncPrimeResult res{};
  res.focus_x = focus_x;
  res.focus_z = focus_z;
  if (!backend || !primary || cancel_flag->load(std::memory_order_acquire)) return res;

  const auto t0 = std::chrono::steady_clock::now();
  if (!backend->gather_stream_snapshot_async(focus_x, focus_z, radius_m, res.snapshot)) {
    res.error = "prime gather snapshot failed";
    return res;
  }
  const auto t1 = std::chrono::steady_clock::now();
  res.gather_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  if (cancel_flag->load(std::memory_order_acquire)) return res;

  // Reuse SceneHost's persistent WorldRenderChunkCache so prime_spawn shares canonical 64 m units
  // with scene_host_async_world and avoids re-decoding/re-meshing [0..180m] on the 900 m expansion.
  std::shared_ptr<carview::WorldRenderChunkCache> local_cache;
  if (!render_cache) local_cache = std::make_shared<carview::WorldRenderChunkCache>();
  carview::WorldRenderChunkCache& active_cache = render_cache ? *render_cache : *local_cache;
  std::vector<std::shared_ptr<const carview::CachedRenderUnit>> units;
  size_t unit_tex = 0u;
  if (!carview::world_chunk_cache::build_units_for_snapshot(
          active_cache, *backend, res.snapshot.cached_batch_groups, res.snapshot.visual_batches, mat_profile, primary,
          cancel_flag.get(), nullptr, units, unit_tex, res.error, &res.required_tex_data)) {
    return res;
  }
  if (cancel_flag->load(std::memory_order_acquire)) return res;

  static const std::unordered_set<uint64_t> kNoLiveKeys;
  carview::WorldGeometry geom{};
  std::vector<carview::Showroom::StagedWorld::TreeRaw> trees;
  std::vector<std::pair<uint64_t, std::vector<carview::gpuworld::PropSpan>>> prop_spans;
  std::vector<uint32_t> pins;
  carview::world_chunk_cache::assemble_delta_geometry(
      units, kNoLiveKeys, /*omit_live_verts=*/false, res.snapshot.origin_x, res.snapshot.origin_z, geom, trees,
      prop_spans, pins, res.required_base_textures, res.chunk_count, /*merge_static_draws=*/false);
  res.chunk_count = std::max<size_t>(res.chunk_count, geom.draws.empty() ? 0u : 1u);
  if (cancel_flag->load(std::memory_order_acquire)) return res;
  // Pre-stage deduplicated non-resident 2D textures on the worker thread into one fenced st.texels
  // upload so begin_world() submits geometry + textures in a single non-blocking GPU command buffer.
  {
    constexpr size_t kSafeBindlessCount = 8064u;
    std::unordered_set<uint32_t> seen_tex;
    seen_tex.reserve(res.required_tex_data.size() * 2u + 8u);
    const size_t resident_now = primary->world_texture_count();
    size_t added = 0u;
    geom.textures.reserve(res.required_tex_data.size());
    for (const auto& t : res.required_tex_data) {
      if (!t || t->is_cubemap || !seen_tex.insert(t->record).second) continue;
      if (primary->has_world_texture(t->record)) continue;
      if (carview::world_material_residency::get_state(primary, t->record) ==
          carview::TextureResidencyState::kDescriptorExhausted)
        continue;
      if (resident_now + added >= kSafeBindlessCount) continue;
      geom.textures.push_back(t);
      ++added;
    }
  }
  std::shared_ptr<const void> pin_guard;
  if (!pins.empty()) {
    primary->pin_prepare_records(pins);
    pin_guard = std::shared_ptr<const void>(
        reinterpret_cast<const void*>(1),
        [primary, pinned = std::move(pins)](const void*) { primary->release_prepare_pins(pinned); });
  }
  const auto t2 = std::chrono::steady_clock::now();
  res.build_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
  auto staged = std::make_shared<carview::Showroom::StagedWorld>();
  if (!primary->stage_world(std::move(geom), *staged, res.error, res.snapshot.origin_x, res.snapshot.origin_z)) {
    return res;
  }
  staged->trees = std::move(trees);
  staged->prop_spans = std::move(prop_spans);
  staged->origin_x = res.snapshot.origin_x;
  staged->origin_z = res.snapshot.origin_z;
  staged->pin_guard = std::move(pin_guard);
  res.stage_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count();
  res.light_fixtures =
      carview::build_world_light_fixtures_async(res.snapshot.cached_batch_groups, res.snapshot.visual_batches);
  res.staged = std::move(staged);
  res.ok = true;
  return res;
}

inline void finalize_swapped_prime(ShiftRenderContext& ctx, PrimeSpawnState& st) {
  const auto swap_t1 = std::chrono::steady_clock::now();
  const double swap_ms = std::chrono::duration<double, std::milli>(swap_t1 - st.swap_t0).count();
  auto* sr = ctx.scene ? ctx.scene->showroom() : nullptr;
  if (sr) {
    sr->set_world_swap_fade(0.35);
    if (ctx.scene) ctx.scene->commit_primed_world(sr->world_origin_x(), sr->world_origin_z(), st.committed_chunks);
  }
  st.awaiting_swap = false;
  ctx.world_static_only = false;
  ctx.has_sync_stream_focus = true;
  ctx.last_sync_stream_x = st.target_x;
  ctx.last_sync_stream_z = st.target_z;
  if (ctx.scene) ctx.world_life.on_world_stream_swapped(*ctx.scene);
  if (ctx.backend) (void)ctx.backend->start_background_extent_warming();
  size_t req_ok = 0u;
  size_t defq = 0u;
  unsigned long long exhausted = 0ull;
  if (sr) {
    for (uint32_t rec : st.required_base_textures) {
      if (sr->has_world_texture(rec)) ++req_ok;
    }
    defq = sr->deferred_upload_queue_size();
    exhausted = static_cast<unsigned long long>(carview::world_material_residency::counters(sr).descriptor_exhausted);
  }
  const size_t req_total = st.required_base_textures.size();
  const double fin_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - swap_t1).count();
  std::snprintf(st.last_timing, sizeof(st.last_timing),
                "gather=%.1fms build=%.1fms stage=%.1fms begin=%.1fms swap=%.1fms fin=%.1fms req=%zu/%zu defq=%zu "
                "sync=%zu exh=%llu",
                st.gather_ms, st.build_ms, st.stage_ms, st.begin_ms, swap_ms, fin_ms, req_ok, req_total, defq,
                st.synced_tex, exhausted);
  st.required_tex_data.clear();
  st.required_base_textures.clear();
  st.world_ready = (st.committed_chunks > 0u);
}

// Non-blocking poll for open-world spawn priming. Returns false only on hard failure.
// Sets out_world_ready=true once GPU copy fence has completed and world is opaque/textured.
inline bool step_async_prime_spawn(ShiftRenderContext& ctx, const std::string& want_world, double focus_x,
                                   double focus_z, bool& out_world_ready, std::string& err) {
  out_world_ready = false;
  if (!ctx.scene || !ctx.backend) return false;
  auto* sr = ctx.scene->showroom();
  if (!sr) return false;
  if (!ctx.prime_state) ctx.prime_state = std::make_unique<PrimeSpawnState>();
  auto& st = *ctx.prime_state;

  const bool live_near = (st.in_flight || st.pending_tex_upload || st.awaiting_swap) ||
                         (!ctx.world_static_only && ctx.scene->world_chunk_count() > 0u &&
                          std::hypot(focus_x - sr->world_origin_x(), focus_z - sr->world_origin_z()) <= 250.0);
  const bool same_target = st.has_target && st.target_world == want_world && live_near &&
                           std::hypot(focus_x - st.target_x, focus_z - st.target_z) <= 250.0;
  if (!same_target) {
    if (st.in_flight || st.pending_tex_upload || st.awaiting_swap) {
      st.cancel_and_join();
      sr->set_world_swap_fade(0.35);
    }
#ifdef __ANDROID__
    // Release cold CPU render-unit cache and unreferenced textures before a teleport re-prime
    // to prevent double-peaking unified RAM on 8 GB Android handhelds.
    if (ctx.world_loaded.load(std::memory_order_acquire) && !ctx.world_static_only) {
      if (auto cache = ctx.scene->shared_render_cache()) cache->clear();
      sr->set_world_texture_budget(sr->world_texture_budget());
    }
#endif
    st.cancel_flag = std::make_shared<std::atomic<bool>>(false);
    st.has_target = true;
    st.world_ready = false;
    st.committed_chunks = 0u;
    st.target_world = want_world;
    st.target_x = focus_x;
    st.target_z = focus_z;
    const double init_rad = std::min(ctx.stream_radius_m, 450.0);
    st.future = std::async(std::launch::async, run_async_prime_gather, ctx.backend.get(), ctx.mat_profile, sr,
                           ctx.scene->shared_render_cache(), st.cancel_flag, focus_x, focus_z, init_rad);
    st.in_flight = true;
    return true;
  }

  if (st.in_flight) {
    if (!st.future.valid()) {
      st.in_flight = false;
      err = "prime future invalid";
      return false;
    }
    if (st.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      return true;
    }
    AsyncPrimeResult res = st.future.get();
    st.in_flight = false;
    if (!res.ok || !res.staged) {
      err = res.error.empty() ? "async prime gather failed" : res.error;
      st.has_target = false;
      return false;
    }
    const double ox = res.snapshot.origin_x;
    const double oz = res.snapshot.origin_z;
    st.gather_ms = res.gather_ms;
    st.build_ms = res.build_ms;
    st.stage_ms = res.stage_ms;
    st.begin_ms = 0.0;
    st.synced_tex = 0u;
    std::vector<uint64_t> prime_live_keys;
    prime_live_keys.reserve(res.staged->draws.size());
    for (const auto& d : res.staged->draws) {
      if (d.index_count > 0u && d.key != 0u) prime_live_keys.push_back(d.key);
    }
    const auto begin_t0 = std::chrono::steady_clock::now();
    sr->set_world_swap_fade(0.0);
    if (!sr->begin_world(std::move(*res.staged), err)) {
      sr->set_world_swap_fade(0.35);
      st.has_target = false;
      return false;
    }
    st.required_base_textures = std::move(res.required_base_textures);
    st.required_tex_data = std::move(res.required_tex_data);
    st.pending_tex_cursor = 0u;
    st.pending_tex_seen.clear();
    ctx.scene->seed_async_world_live_keys(std::move(prime_live_keys));
    if (res.light_fixtures) carview::install_world_light_fixtures(ctx.scene.get(), std::move(res.light_fixtures));
    sr->set_world_glows(carview::collect_world_light_glows(ctx.scene.get(), ox, oz));
    (void)ctx.backend->commit_stream_snapshot(std::move(res.snapshot));
    st.committed_chunks = res.chunk_count;
    st.swap_t0 = std::chrono::steady_clock::now();
    st.begin_ms = std::chrono::duration<double, std::milli>(st.swap_t0 - begin_t0).count();
    // On live-gameplay re-primes, yield ctx_mutex_ between small batches of texture uploads so
    // SUBMISSION_WORKER does not stall ~40 ms on teleport swaps; cold boot uploads in one shot.
    if (ctx.world_loaded.load(std::memory_order_acquire) && !ctx.world_static_only) {
      st.pending_tex_upload = true;
      return true;
    }
    st.synced_tex = upload_missing_prime_textures(*sr, st);
    st.awaiting_swap = true;
  }

  if (st.pending_tex_upload) {
    constexpr size_t kMaxLivePrimeTexPerPoll = 4u;
    st.synced_tex += upload_missing_prime_textures(*sr, st, kMaxLivePrimeTexPerPoll);
    if (st.pending_tex_cursor < st.required_tex_data.size()) return true;
    st.pending_tex_upload = false;
    st.awaiting_swap = true;
  }

  if (st.awaiting_swap) {
    bool swapped = false;
    (void)sr->poll_world(false, &swapped);
    if (swapped) ctx.scene->commit_primed_world(sr->world_origin_x(), sr->world_origin_z(), st.committed_chunks);
    if (sr->has_pending_world()) {
      return true;
    }
    finalize_swapped_prime(ctx, st);
  }

  out_world_ready = st.world_ready;
  return true;
}

}  // namespace shift::forzatech_render
