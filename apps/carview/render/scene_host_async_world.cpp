// Non-blocking background open-world streaming for SceneHost (title-agnostic).
// Phase 2: immutable per-chunk/per-cell WorldRenderChunkCache + resident-aware
// delta staging (skips re-packing and re-staging already-resident GPU draws).
#include "render/scene_host.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "render/world_chunk_cache.h"
#include "render/world_lights.h"
#include "render/world_material_residency.h"
#include "render/world_stream_trace.h"
#include "render/world_upload_scheduler.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/material_profile.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"
#include "world/world_backend.h"
#include "world/world_demand.h"

namespace carview {
namespace {

constexpr size_t kMaxDeferredTexQueueBeforeSwap = 32u;
constexpr size_t kMaxRequiredTexWaitFrames = 24u;

std::vector<uint32_t> collect_material_texture_records(const WorldTriangles& wt) {
  std::unordered_set<uint32_t> unique;
  unique.reserve(wt.materials.size() * 2u + wt.textures.size());
  auto add = [&](uint32_t rec) {
    if (rec != kNoWorldTexture) unique.insert(rec);
  };
  for (const auto& m : wt.materials) {
    add(m.texture), add(m.layer_b), add(m.splat), add(m.light_map);
    add(m.normal_map), add(m.ao_map), add(m.layer_c), add(m.spec_map);
  }
  for (const auto& t : wt.textures)
    if (t) add(t->record);
  return std::vector<uint32_t>(unique.begin(), unique.end());
}

std::vector<uint32_t> collect_required_base_textures(const WorldTriangles& wt) {
  std::unordered_set<uint32_t> unique;
  unique.reserve(wt.materials.size());
  for (const auto& m : wt.materials) {
    if (m.texture != kNoWorldTexture && (m.is_road != 0u || m.layers == 4u || m.blend == 0u || m.blend == 1u)) {
      unique.insert(m.texture);
      if (m.layers == 1u || m.layers == 2u) {
        if (m.layer_b != kNoWorldTexture) unique.insert(m.layer_b);
        if (m.splat != kNoWorldTexture) unique.insert(m.splat);
        if (m.layer_c != kNoWorldTexture) unique.insert(m.layer_c);
      }
    }
  }
  return std::vector<uint32_t>(unique.begin(), unique.end());
}

struct AsyncStreamResult {
  uint64_t request_gen = 0;
  std::unique_ptr<WorldStreamSample> sample;
  world::IWorldBackend* backend = nullptr;
  world::OpenWorldStreamSnapshot snapshot;
  std::shared_ptr<Showroom::StagedWorld> staged;
  std::shared_ptr<WorldLightFixtureBatch> light_fixtures;
  std::vector<uint32_t> required_base_textures;
  std::shared_ptr<const std::unordered_set<uint64_t>> next_live_draw_keys;
  size_t chunk_count = 0;
  size_t world_tris = 0;
  size_t new_textures = 0;
  std::string error;
  bool ok = false;
};

bool build_staged_from_render_cache(WorldRenderChunkCache& render_cache, const world::IWorldBackend& backend,
                                    const world::MaterialProfile& mat, Showroom* primary,
                                    const std::atomic<bool>& cancel_flag, shift::vfs::RangeReadAccumulator* io_accum,
                                    const std::unordered_set<uint64_t>& live_keys, bool arena_active,
                                    AsyncStreamResult& res, WorldStreamSample* trace) {
  std::vector<std::shared_ptr<const CachedRenderUnit>> units;
  if (!world_chunk_cache::build_units_for_snapshot(render_cache, backend, res.snapshot.cached_batch_groups,
                                                   res.snapshot.visual_batches, mat, primary, &cancel_flag, io_accum,
                                                   units, res.new_textures, res.error)) {
    return false;
  }
  if (cancel_flag.load(std::memory_order_acquire)) return false;
  if (trace) trace->meshed = WorldStreamSample::Clock::now();

  WorldGeometry geom{};
  std::vector<Showroom::StagedWorld::TreeRaw> trees;
  std::vector<std::pair<uint64_t, std::vector<gpuworld::PropSpan>>> prop_spans;
  std::vector<uint32_t> pins;
  size_t chunk_count = 0;
  world_chunk_cache::assemble_delta_geometry(units, live_keys, arena_active, res.snapshot.origin_x,
                                             res.snapshot.origin_z, geom, trees, prop_spans, pins,
                                             res.required_base_textures, chunk_count,
                                             /*merge_static_draws=*/!arena_active);
  res.world_tris = geom.triangles;
  res.chunk_count = std::max<size_t>(chunk_count, geom.draws.empty() ? 0u : 1u);
  world_upload_scheduler::set_priority_textures(primary, res.required_base_textures);

  std::shared_ptr<const void> pin_guard;
  if (!pins.empty()) {
    primary->pin_prepare_records(pins);
    pin_guard = std::shared_ptr<const void>(
        reinterpret_cast<const void*>(1),
        [primary, pinned = std::move(pins)](const void*) { primary->release_prepare_pins(pinned); });
    // Close the eviction race: if any texture was evicted between build_units_for_snapshot() and
    // pin_prepare_records(), rebuild affected units now while pin_guard protects all records.
    bool any_evicted = false;
    for (const auto& u : units) {
      if (!u) continue;
      for (uint32_t rec : u->all_textures) {
        if (!primary->has_or_queued_world_texture(rec)) {
          any_evicted = true;
          break;
        }
      }
      if (any_evicted) break;
    }
    if (any_evicted) {
      units.clear();
      size_t retry_tex = 0;
      if (!world_chunk_cache::build_units_for_snapshot(render_cache, backend, res.snapshot.cached_batch_groups,
                                                       res.snapshot.visual_batches, mat, primary, &cancel_flag,
                                                       io_accum, units, retry_tex, res.error)) {
        return false;
      }
      res.new_textures += retry_tex;
      std::vector<uint32_t> retry_pins;
      world_chunk_cache::assemble_delta_geometry(units, live_keys, arena_active, res.snapshot.origin_x,
                                                 res.snapshot.origin_z, geom, trees, prop_spans, retry_pins,
                                                 res.required_base_textures, chunk_count,
                                                 /*merge_static_draws=*/!arena_active);
      res.world_tris = geom.triangles;
      res.chunk_count = std::max<size_t>(chunk_count, geom.draws.empty() ? 0u : 1u);
    }
  }
  if (cancel_flag.load(std::memory_order_acquire)) return false;
  if (trace) trace->built = WorldStreamSample::Clock::now();

  auto staged = std::make_shared<Showroom::StagedWorld>();
  if (!primary->stage_world(std::move(geom), *staged, res.error, res.snapshot.origin_x, res.snapshot.origin_z)) {
    return false;
  }
  staged->trees = std::move(trees);
  staged->prop_spans = std::move(prop_spans);
  staged->origin_x = res.snapshot.origin_x;
  staged->origin_z = res.snapshot.origin_z;
  staged->pin_guard = std::move(pin_guard);
  auto next_keys = std::make_shared<std::unordered_set<uint64_t>>();
  next_keys->reserve(staged->draws.size() * 2u + 16u);
  for (const auto& d : staged->draws)
    if (d.index_count > 0u && d.key != 0u) next_keys->insert(d.key);
  res.next_live_draw_keys = std::move(next_keys);
  res.staged = std::move(staged);
  return true;
}

bool build_staged_legacy_full(const world::IWorldBackend& backend, const world::MaterialProfile& mat, Showroom* primary,
                              const std::atomic<bool>& cancel_flag, AsyncStreamResult& res, WorldStreamSample* trace) {
  WorldTriangles wt{};
  if (!build_world_triangles_from_batches(backend, res.snapshot.visual_batches, mat, /*lights_host_key=*/nullptr,
                                          res.snapshot.origin_x, res.snapshot.origin_z, wt, res.world_tris,
                                          res.new_textures, res.error, primary)) {
    return false;
  }
  if (cancel_flag.load(std::memory_order_acquire)) return false;
  if (trace) trace->meshed = WorldStreamSample::Clock::now();
  res.chunk_count = std::max<size_t>(wt.materials.size(), wt.positions.empty() ? 0u : 1u);
  std::vector<uint32_t> pins = collect_material_texture_records(wt);
  res.required_base_textures = collect_required_base_textures(wt);
  world_upload_scheduler::set_priority_textures(primary, res.required_base_textures);
  std::shared_ptr<const void> pin_guard;
  if (!pins.empty()) {
    primary->pin_prepare_records(pins);
    pin_guard = std::shared_ptr<const void>(
        reinterpret_cast<const void*>(1),
        [primary, pinned = std::move(pins)](const void*) { primary->release_prepare_pins(pinned); });
  }
  WorldGeometry geom = primary->build_world(wt);
  for (auto& tex : geom.textures) {
    if (tex) primary->queue_deferred_world_texture(std::move(tex));
  }
  geom.textures.clear();
  if (cancel_flag.load(std::memory_order_acquire)) return false;
  if (trace) trace->built = WorldStreamSample::Clock::now();
  auto staged = std::make_shared<Showroom::StagedWorld>();
  if (!primary->stage_world(std::move(geom), *staged, res.error, res.snapshot.origin_x, res.snapshot.origin_z)) {
    return false;
  }
  staged->origin_x = res.snapshot.origin_x;
  staged->origin_z = res.snapshot.origin_z;
  staged->pin_guard = std::move(pin_guard);
  auto next_keys = std::make_shared<std::unordered_set<uint64_t>>();
  next_keys->reserve(staged->draws.size() * 2u + 16u);
  for (const auto& d : staged->draws)
    if (d.index_count > 0u && d.key != 0u) next_keys->insert(d.key);
  res.next_live_draw_keys = std::move(next_keys);
  res.staged = std::move(staged);
  return true;
}

AsyncStreamResult run_async_world_gather(uint64_t request_gen, world::IWorldBackend* backend, Showroom* primary,
                                         std::shared_ptr<WorldRenderChunkCache> render_cache,
                                         std::shared_ptr<const std::unordered_set<uint64_t>> live_keys,
                                         bool arena_active, std::shared_ptr<std::atomic<bool>> cancel_flag,
                                         double lead_x, double lead_z, double radius_m,
                                         std::unique_ptr<WorldStreamSample> sample) {
  AsyncStreamResult res{};
  res.request_gen = request_gen;
  res.sample = std::move(sample);
  auto* trace = res.sample.get();
  if (trace) trace->worker = WorldStreamSample::Clock::now();
  shift::vfs::RangeReadAccumulator io_accum;
  shift::vfs::RangeReadProbe probe(trace ? &io_accum : nullptr);
  res.backend = backend;
  if (!backend || !primary || cancel_flag->load(std::memory_order_acquire)) return res;

  if (!backend->gather_stream_snapshot_async(lead_x, lead_z, radius_m, res.snapshot)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }
  if (trace) trace->gathered = WorldStreamSample::Clock::now();
  if (cancel_flag->load(std::memory_order_acquire)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }

  static const std::unordered_set<uint64_t> kEmptyKeys;
  const auto& live_ref = live_keys ? *live_keys : kEmptyKeys;
  const world::MaterialProfile mat = world::material_profile_for_game(backend->manifest().game_id);
  const bool ok = (render_cache && !res.snapshot.cached_batch_groups.empty())
                      ? build_staged_from_render_cache(*render_cache, *backend, mat, primary, *cancel_flag,
                                                       trace ? &io_accum : nullptr, live_ref, arena_active, res, trace)
                      : build_staged_legacy_full(*backend, mat, primary, *cancel_flag, res, trace);
  if (trace) trace->io = io_accum.snapshot();
  if (!ok) return res;

  if (trace) {
    trace->staged = WorldStreamSample::Clock::now();
    trace->textures = res.new_textures;
    trace->tris = res.world_tris;
  }
  if (!res.snapshot.cached_batch_groups.empty() || !res.snapshot.visual_batches.empty()) {
    res.light_fixtures =
        build_world_light_fixtures_async(res.snapshot.cached_batch_groups, res.snapshot.visual_batches);
  }
  res.ok = true;
  return res;
}

struct AsyncCollisionResult {
  uint64_t request_gen = 0;
  world::IWorldBackend* backend = nullptr;
  world::OpenWorldCollisionSnapshot snapshot;
  bool ok = false;
};

AsyncCollisionResult run_async_collision_gather(uint64_t request_gen, world::IWorldBackend* backend,
                                                std::shared_ptr<std::atomic<bool>> cancel_flag, double focus_x,
                                                double focus_z, double radius_m) {
  AsyncCollisionResult res{};
  res.request_gen = request_gen;
  res.backend = backend;
  if (!backend || cancel_flag->load(std::memory_order_acquire)) return res;
  if (!backend->gather_collision_snapshot_async(focus_x, focus_z, radius_m, res.snapshot)) return res;
  if (cancel_flag->load(std::memory_order_acquire)) return res;
  res.ok = res.snapshot.valid;
  return res;
}

}  // namespace

struct SceneHost::AsyncWorldState {
  WorldStreamTrace trace;
  world::WorldDemandPlanner demand_planner;
  std::shared_ptr<WorldRenderChunkCache> render_cache = std::make_shared<WorldRenderChunkCache>();
  std::shared_ptr<const std::unordered_set<uint64_t>> live_draw_keys;
  std::shared_ptr<const std::unordered_set<uint64_t>> pending_draw_keys;
  uint64_t active_request_gen = 0;
  std::shared_ptr<std::atomic<bool>> cancel_flag = std::make_shared<std::atomic<bool>>(false);
  std::future<AsyncStreamResult> future;
  bool in_flight = false;
  std::optional<AsyncStreamResult> ready;
  uint64_t active_collision_gen = 0;
  std::shared_ptr<std::atomic<bool>> collision_cancel = std::make_shared<std::atomic<bool>>(false);
  std::future<AsyncCollisionResult> collision_future;
  bool collision_in_flight = false;
  size_t pending_chunk_count = 0;
  bool pending_glows = false;
  std::mutex dispose_mtx;
  std::condition_variable dispose_cv;
  std::deque<std::function<void()>> dispose_q;
  bool dispose_stop = false;
  std::thread dispose_thread;

  void defer_dispose(std::function<void()> fn) {
    if (!dispose_thread.joinable()) {
      dispose_thread = std::thread([this]() {
        std::unique_lock<std::mutex> lk(dispose_mtx);
        for (;;) {
          dispose_cv.wait(lk, [this]() { return dispose_stop || !dispose_q.empty(); });
          if (dispose_q.empty()) return;
          auto job = std::move(dispose_q.front());
          dispose_q.pop_front();
          lk.unlock();
          job();
          lk.lock();
        }
      });
    }
    {
      std::lock_guard<std::mutex> lk(dispose_mtx);
      dispose_q.push_back(std::move(fn));
    }
    dispose_cv.notify_one();
  }

  void dispose_result(AsyncStreamResult&& r) {
    auto doomed = std::make_shared<AsyncStreamResult>(std::move(r));
    defer_dispose([doomed = std::move(doomed)]() mutable { doomed.reset(); });
  }

  void commit_swapped_draw_keys(const Showroom* primary) {
    if (live_draw_keys) defer_dispose([old = std::move(live_draw_keys)]() mutable { old.reset(); });
    if (auto resident = world_upload_scheduler::live_keys(primary)) {
      live_draw_keys = std::move(resident);
      if (pending_draw_keys) defer_dispose([old = std::move(pending_draw_keys)]() mutable { old.reset(); });
    } else {
      live_draw_keys = std::move(pending_draw_keys);
    }
  }

  ~AsyncWorldState() {
    cancel_flag->store(true, std::memory_order_release);
    collision_cancel->store(true, std::memory_order_release);
    if (future.valid()) (void)future.get();
    if (collision_future.valid()) (void)collision_future.get();
    ready.reset();
    in_flight = false;
    collision_in_flight = false;
    if (dispose_thread.joinable()) {
      {
        std::lock_guard<std::mutex> lk(dispose_mtx);
        dispose_stop = true;
      }
      dispose_cv.notify_one();
      dispose_thread.join();
    }
  }
};

bool SceneHost::request_async_world_stream(world::IWorldBackend* backend, double focus_x, double focus_z, double vel_x,
                                           double vel_z, double radius_m) {
  if (!primary_ || !backend || !backend->loaded()) return false;
  if (!async_world_) async_world_ = std::make_shared<AsyncWorldState>();
  async_world_->trace.x = focus_x;
  async_world_->trace.z = focus_z;

  const world::StreamDemandTarget demand = async_world_->demand_planner.evaluate(focus_x, focus_z, vel_x, vel_z);
  if (demand.is_teleport) {
    async_world_->cancel_flag->store(true, std::memory_order_release);
    async_world_->collision_cancel->store(true, std::memory_order_release);
    if (async_world_->live_draw_keys) {
      auto old = std::move(async_world_->live_draw_keys);
      async_world_->defer_dispose([old = std::move(old)]() mutable { old.reset(); });
    }
    if (async_world_->pending_draw_keys) {
      auto old = std::move(async_world_->pending_draw_keys);
      async_world_->defer_dispose([old = std::move(old)]() mutable { old.reset(); });
    }
    world_upload_scheduler::clear_live_keys(primary_.get());
    ++async_world_->active_request_gen;
    ++async_world_->active_collision_gen;
    if (async_world_->ready.has_value()) {
      AsyncStreamResult discarded = std::move(*async_world_->ready);
      async_world_->ready.reset();
      async_world_->trace.finish(std::move(discarded.sample), "teleport_cancelled");
    }
  }

  bool launched = false;
  // Priority-0: independent local collision window (never gated on visuals or textures).
  if (!async_world_->collision_in_flight && backend->needs_collision_recenter(focus_x, focus_z)) {
    async_world_->collision_cancel->store(false, std::memory_order_release);
    const uint64_t col_gen = ++async_world_->active_collision_gen;
    const double col_radius = world::detect_streaming_policy().collision_radius_m;
    async_world_->collision_future =
        std::async(std::launch::async, run_async_collision_gather, col_gen, backend, async_world_->collision_cancel,
                   demand.col_gather_x, demand.col_gather_z, col_radius);
    async_world_->collision_in_flight = true;
    launched = true;
  }

  if (async_world_->in_flight || async_world_->ready.has_value()) return launched;
  if (!backend->needs_stream_recenter(focus_x, focus_z)) return launched;

  async_world_->cancel_flag->store(false, std::memory_order_release);
  const uint64_t req_gen = ++async_world_->active_request_gen;
  Showroom* primary = primary_.get();
  const bool arena_active = world_upload_scheduler::is_arena_active(primary) && !demand.is_teleport;
  auto sample = async_world_->trace.start(focus_x, focus_z, demand.gather_x, demand.gather_z, demand.speed_mps);
  async_world_->future =
      std::async(std::launch::async, run_async_world_gather, req_gen, backend, primary, async_world_->render_cache,
                 async_world_->live_draw_keys, arena_active, async_world_->cancel_flag, demand.gather_x,
                 demand.gather_z, radius_m, std::move(sample));
  async_world_->in_flight = true;
  return true;
}

bool SceneHost::poll_async_world_stream(const drive::Ground*& out_ground, bool* out_swapped) {
  if (out_swapped) *out_swapped = false;
  if (!primary_) return false;

  bool any_update = false;
  auto handle_swap = [this, out_swapped, &any_update](bool swapped_now) {
    if (!swapped_now) return;
    if (async_world_) {
      if (async_world_->trace.awaiting_present) {
        async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
      }
      if (async_world_->trace.pending) {
        async_world_->trace.pending->swapped = WorldStreamSample::Clock::now();
        async_world_->trace.pending->gpu = stream_metrics::snapshot(primary_.get());
        async_world_->trace.awaiting_present = std::move(async_world_->trace.pending);
      }
      async_world_->commit_swapped_draw_keys(primary_.get());
    }
    const double nx = primary_->world_origin_x(), nz = primary_->world_origin_z();
    const bool origin_changed = (std::fabs(nx - world_origin_x_) > 0.01) || (std::fabs(nz - world_origin_z_) > 0.01);
    world_origin_x_ = nx, world_origin_z_ = nz;
    if (async_world_ && async_world_->pending_chunk_count > 0u)
      world_chunk_count_ = std::exchange(async_world_->pending_chunk_count, 0u);
    if (origin_changed || (async_world_ && async_world_->pending_glows)) {
      primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
      if (async_world_) async_world_->pending_glows = false;
    }
    if (out_swapped) *out_swapped = true;
    any_update = true;
  };

  bool swapped = false;
  (void)primary_->poll_world(false, &swapped);
  handle_swap(swapped);
  if (!async_world_) return any_update;

  // Priority-0 collision commit: publishes immediately at simulation boundary.
  if (async_world_->collision_in_flight && async_world_->collision_future.valid() &&
      async_world_->collision_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    AsyncCollisionResult cres = async_world_->collision_future.get();
    async_world_->collision_in_flight = false;
    if (cres.ok && cres.backend && cres.request_gen == async_world_->active_collision_gen &&
        cres.backend->commit_collision_snapshot(std::move(cres.snapshot)))
      out_ground = cres.backend->collision().ground(), any_update = true;
  }
  if (async_world_->in_flight && async_world_->future.valid() &&
      async_world_->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    AsyncStreamResult res = async_world_->future.get();
    async_world_->in_flight = false;
    if (res.ok && res.staged && res.backend) {
      if (res.sample)
        res.sample->ready = WorldStreamSample::Clock::now(),
        res.sample->queue_ready = primary_->deferred_upload_queue_size();
      async_world_->ready = std::move(res);
    } else {
      async_world_->trace.finish(std::move(res.sample), "worker_failed");
    }
  }
  if (!async_world_->ready.has_value()) return any_update;
  auto* trace = async_world_->ready->sample.get();
  const bool stale = async_world_->ready->request_gen != async_world_->active_request_gen ||
                     !async_world_->ready->backend ||
                     !async_world_->ready->backend->can_commit_stream_snapshot(async_world_->ready->snapshot);
  if (stale) {
    AsyncStreamResult discarded = std::move(*async_world_->ready);
    async_world_->ready.reset();
    async_world_->trace.finish(std::move(discarded.sample), "stale_rejected");
    async_world_->dispose_result(std::move(discarded));
    return any_update;
  }
  if (primary_->has_pending_world()) {
    if (trace) ++trace->gpu_blocked_frames;
    return any_update;
  }
  const size_t queued = primary_->deferred_upload_queue_size();
  const size_t pending_req =
      world_material_residency::count_pending_required(primary_.get(), async_world_->ready->required_base_textures);
  const size_t waited = trace ? trace->texture_blocked_frames : 0u;
  const bool far_jump = std::hypot(async_world_->ready->snapshot.origin_x - world_origin_x_,
                                   async_world_->ready->snapshot.origin_z - world_origin_z_) > 450.0;
  const size_t max_wait = far_jump ? 16u : kMaxRequiredTexWaitFrames;
  if ((queued > kMaxDeferredTexQueueBeforeSwap || pending_req > 0u) && waited < max_wait) {
    if (trace) ++trace->texture_blocked_frames;
    return any_update;
  }
  if (trace) trace->submit = WorldStreamSample::Clock::now(), trace->queue_submit = queued;
  AsyncStreamResult res = std::move(*async_world_->ready);
  async_world_->ready.reset();

  std::string berr;
  if (primary_->begin_world(std::move(*res.staged), berr)) {
    if (res.light_fixtures)
      install_world_light_fixtures(this, std::move(res.light_fixtures));
    else if (!res.snapshot.cached_batch_groups.empty())
      extract_world_light_fixtures_from_groups(this, res.snapshot.cached_batch_groups, res.snapshot.visual_batches);
    else
      extract_world_light_fixtures(this, res.snapshot.visual_batches);
    async_world_->pending_glows = true, async_world_->pending_chunk_count = res.chunk_count;
    async_world_->pending_draw_keys = std::move(res.next_live_draw_keys);
    if (res.backend->commit_stream_snapshot(std::move(res.snapshot)))
      out_ground = res.backend->collision().ground(), any_update = true;
    if (trace) trace->committed = WorldStreamSample::Clock::now();
    async_world_->trace.pending = std::move(res.sample);
    async_world_->dispose_result(std::move(res));
    // Never stack poll_world/build_gpu_table on the exact same frame as begin_world;
    // defer swap publication to the next frame (+6.9 ms) unless no GPU copy was pending.
    if (!primary_->has_pending_world()) handle_swap(true);
  } else {
    async_world_->trace.finish(std::move(res.sample), "submit_failed");
    async_world_->dispose_result(std::move(res));
  }
  return any_update;
}

void SceneHost::note_frame_presented(uint32_t frame_index) {
  if (!async_world_ || !async_world_->trace.awaiting_present) return;
  async_world_->trace.awaiting_present->presented = WorldStreamSample::Clock::now();
  async_world_->trace.awaiting_present->present_frame = frame_index;
  async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
}

void SceneHost::invalidate_async_world_live_keys() {
  if (primary_) world_upload_scheduler::clear_live_keys(primary_.get());
  if (!async_world_) return;
  ++async_world_->active_request_gen;
  async_world_->live_draw_keys.reset();
  async_world_->pending_draw_keys.reset();
}

bool SceneHost::is_async_world_streaming() const {
  if (!async_world_) return false;
  return async_world_->in_flight || async_world_->collision_in_flight || async_world_->ready.has_value() ||
         (primary_ && primary_->has_pending_world());
}

void SceneHost::cancel_async_world_stream() {
  if (!async_world_) return;
  ++async_world_->active_request_gen;
  ++async_world_->active_collision_gen;
  async_world_->cancel_flag->store(true, std::memory_order_release);
  async_world_->collision_cancel->store(true, std::memory_order_release);
  if (async_world_->future.valid()) (void)async_world_->future.get();
  if (async_world_->collision_future.valid()) (void)async_world_->collision_future.get();
  async_world_->in_flight = false;
  async_world_->collision_in_flight = false;
  async_world_->ready.reset();
  async_world_->demand_planner = world::WorldDemandPlanner{};
  async_world_->live_draw_keys.reset();
  async_world_->pending_draw_keys.reset();
  if (primary_) world_upload_scheduler::clear_live_keys(primary_.get());
}

void SceneHost::shutdown_async_world_stream() {
  if (primary_) {
    stream_metrics::erase(primary_.get());
    world_upload_scheduler::erase_host(primary_.get());
    world_material_residency::erase_host(primary_.get());
  }
  if (!async_world_) return;
  ++async_world_->active_request_gen;
  ++async_world_->active_collision_gen;
  if (async_world_->trace.awaiting_present) {
    async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
  }
  async_world_->cancel_flag->store(true, std::memory_order_release);
  async_world_->collision_cancel->store(true, std::memory_order_release);
  if (async_world_->future.valid()) (void)async_world_->future.get();
  if (async_world_->collision_future.valid()) (void)async_world_->collision_future.get();
  async_world_->in_flight = false;
  async_world_->collision_in_flight = false;
  async_world_->ready.reset();
  async_world_.reset();
}

}  // namespace carview
