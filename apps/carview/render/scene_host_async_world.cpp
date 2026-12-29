// Non-blocking background open-world streaming for SceneHost (title-agnostic).
// Phase 2: immutable per-chunk/per-cell WorldRenderChunkCache + resident-aware
// delta staging (skips re-packing and re-staging already-resident GPU draws).
#include "render/scene_host.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <vector>

#include "render/world_arena_swap_policy.h"
#include "render/world_atomic_stage.h"
#include "render/world_chunk_cache.h"
#include "render/world_lights.h"
#include "render/world_material_residency.h"
#include "render/world_stream_trace.h"
#include "render/world_texture_batch.h"
#include "render/world_upload_scheduler.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/material_profile.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"
#include "world/world_backend.h"
#include "world/world_demand.h"

namespace carview {
namespace {

#ifdef __ANDROID__
constexpr size_t kMaxDeferredTexQueueBeforeSwap = 64u;
constexpr double kMaxRequiredTexWaitMs = 750.0;
constexpr double kMaxFarJumpTexWaitMs = 1500.0;
#else
constexpr size_t kMaxDeferredTexQueueBeforeSwap = 32u;
constexpr double kMaxRequiredTexWaitMs = 4000.0;
constexpr double kMaxFarJumpTexWaitMs = 5000.0;
#endif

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
  std::vector<world::WorldGlow> prebuilt_glows;
  std::vector<uint32_t> required_base_textures;
  std::vector<std::shared_ptr<const WorldTextureData>> atomic_cubemaps;
  std::shared_ptr<const std::unordered_set<uint64_t>> next_live_draw_keys;
  size_t chunk_count = 0;
  size_t world_tris = 0;
  size_t new_textures = 0;
  std::string error;
  bool ok = false;
  std::chrono::steady_clock::time_point ready_time{};
};

bool should_wait_for_stream_textures(Showroom* primary, const AsyncStreamResult& res, double cur_ox, double cur_oz) {
  const size_t queued = primary->deferred_upload_queue_size();
  const auto now = std::chrono::steady_clock::now();
  const double waited_ms = (res.ready_time != std::chrono::steady_clock::time_point{})
                               ? std::chrono::duration<double, std::milli>(now - res.ready_time).count()
                               : 0.0;
  const bool far_jump = std::hypot(res.snapshot.origin_x - cur_ox, res.snapshot.origin_z - cur_oz) > 450.0;
  const double timeout_ms = far_jump ? kMaxFarJumpTexWaitMs : kMaxRequiredTexWaitMs;
  if (waited_ms >= timeout_ms) return false;
  // Avoid scanning hundreds of required records under world_textures_mutex_ while queue is saturated.
  if (queued >= kMaxDeferredTexQueueBeforeSwap) return true;
  const size_t pending_req = world_material_residency::count_missing_or_pending_required(
      primary, res.required_base_textures, [primary](uint32_t rec) { return primary->has_world_texture(rec); });
  return world_material_residency::should_defer_world_swap(queued, kMaxDeferredTexQueueBeforeSwap, pending_req,
                                                           waited_ms, timeout_ms);
}

bool build_staged_from_render_cache(WorldRenderChunkCache& render_cache, const world::IWorldBackend& backend,
                                    const world::MaterialProfile& mat, Showroom* primary,
                                    const std::atomic<bool>& cancel_flag, shift::vfs::RangeReadAccumulator* io_accum,
                                    const std::unordered_set<uint64_t>& live_keys, bool arena_active, bool atomic_stage,
                                    AsyncStreamResult& res, WorldStreamSample* trace) {
  std::vector<std::shared_ptr<const CachedRenderUnit>> units;
  std::vector<std::shared_ptr<const WorldTextureData>> decoded_tex;
  auto* tex_sink = atomic_stage ? &decoded_tex : nullptr;
  if (!world_chunk_cache::build_units_for_snapshot(render_cache, backend, res.snapshot.cached_batch_groups,
                                                   res.snapshot.visual_batches, mat, primary, &cancel_flag, io_accum,
                                                   units, res.new_textures, res.error, tex_sink))
    return false;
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
                                                       io_accum, units, retry_tex, res.error, tex_sink))
        return false;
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

  if (atomic_stage) world_atomic_stage::pack_atomic_textures(primary, decoded_tex, geom, res.atomic_cubemaps);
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
                              const std::atomic<bool>& cancel_flag, bool atomic_stage, AsyncStreamResult& res,
                              WorldStreamSample* trace) {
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
  world_atomic_stage::split_legacy_textures(primary, geom, atomic_stage, res.atomic_cubemaps);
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
                                         bool arena_active, bool is_teleport, double cur_ox, double cur_oz,
                                         std::shared_ptr<std::atomic<bool>> cancel_flag, double lead_x, double lead_z,
                                         double radius_m, std::unique_ptr<WorldStreamSample> sample) {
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
  const bool is_initial_expansion =
      live_ref.empty() || (!res.snapshot.cached_batch_groups.empty() && live_ref.size() < 4096u &&
                           std::hypot(res.snapshot.origin_x - cur_ox, res.snapshot.origin_z - cur_oz) < 64.0);
  const bool atomic_stage = world_texture_batch::should_atomic_stage_textures(
      is_teleport, res.snapshot.origin_x - cur_ox, res.snapshot.origin_z - cur_oz, is_initial_expansion);
  const bool ok = (render_cache && !res.snapshot.cached_batch_groups.empty())
                      ? build_staged_from_render_cache(*render_cache, *backend, mat, primary, *cancel_flag,
                                                       trace ? &io_accum : nullptr, live_ref, arena_active,
                                                       atomic_stage, res, trace)
                      : build_staged_legacy_full(*backend, mat, primary, *cancel_flag, atomic_stage, res, trace);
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
  res.prebuilt_glows =
      build_world_light_glows_async(primary, res.light_fixtures.get(), res.snapshot.origin_x, res.snapshot.origin_z);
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

struct PollTiming {
  using Clock = std::chrono::steady_clock;
  Clock::time_point enter = Clock::now();
  double poll = 0.0, begin = 0.0, fix = 0.0, commit = 0.0, glows = 0.0, disp = 0.0;
  bool swapped = false;
  size_t draws = 0u;
  static double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  template <typename Fn>
  decltype(auto) time(double& slot, Fn&& fn) {
    const auto t0 = Clock::now();
    if constexpr (std::is_void_v<std::invoke_result_t<Fn>>) {
      fn();
      slot += ms(t0, Clock::now());
    } else {
      decltype(auto) r = fn();
      slot += ms(t0, Clock::now());
      return r;
    }
  }
  void maybe_log() const {
    const double total = ms(enter, Clock::now());
    if (total < 3.0) return;
    std::fprintf(stderr,
                 "carview: slow poll_async_world_stream %.2fms [poll=%.2f begin=%.2f fix=%.2f commit=%.2f glows=%.2f "
                 "disp=%.2f swapped=%d draws=%zu]\n",
                 total, poll, begin, fix, commit, glows, disp, swapped ? 1 : 0, draws);
  }
};

}  // namespace

struct SceneHost::AsyncWorldState {
  WorldStreamTrace trace;
  world::WorldDemandPlanner demand_planner;
  std::shared_ptr<WorldRenderChunkCache> render_cache = std::make_shared<WorldRenderChunkCache>();
  std::shared_ptr<const std::unordered_set<uint64_t>> live_draw_keys, pending_draw_keys;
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
  bool pending_glows = false, has_pending_prebuilt_glows = false;
  double pending_glow_ox = 0.0, pending_glow_oz = 0.0;
  std::vector<world::WorldGlow> pending_prebuilt_glows;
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

  void store_prebuilt_glows(AsyncStreamResult& res) {
    pending_glows = true;
    pending_chunk_count = res.chunk_count;
    pending_prebuilt_glows = std::move(res.prebuilt_glows);
    pending_glow_ox = res.snapshot.origin_x;
    pending_glow_oz = res.snapshot.origin_z;
    has_pending_prebuilt_glows = true;
  }

  bool take_prebuilt_glows(double ox, double oz, std::vector<world::WorldGlow>& out) {
    const bool match = has_pending_prebuilt_glows && std::fabs(pending_glow_ox - ox) <= 0.01 &&
                       std::fabs(pending_glow_oz - oz) <= 0.01;
    pending_glows = false;
    has_pending_prebuilt_glows = false;
    if (!match) return false;
    out = std::move(pending_prebuilt_glows);
    return true;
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
  const auto req_t0 = std::chrono::steady_clock::now();
  if (!async_world_) async_world_ = std::make_shared<AsyncWorldState>();
  async_world_->trace.x = focus_x;
  async_world_->trace.z = focus_z;

  const world::StreamDemandTarget demand = async_world_->demand_planner.evaluate(focus_x, focus_z, vel_x, vel_z);
  if (demand.is_teleport) {
    async_world_->cancel_flag->store(true, std::memory_order_release);
    async_world_->collision_cancel->store(true, std::memory_order_release);
    // Detach any cancelled in-flight gather onto dispose_thread with a fresh cancel_flag so the
    // new teleport/spawn target starts immediately instead of blocking for 2+ seconds behind a stale gather.
    if (async_world_->in_flight) {
      if (async_world_->future.valid()) {
        auto old_f = std::make_shared<std::future<AsyncStreamResult>>(std::move(async_world_->future));
        async_world_->defer_dispose([old_f = std::move(old_f)]() mutable {
          if (old_f && old_f->valid()) (void)old_f->get();
        });
      }
      async_world_->in_flight = false;
      async_world_->cancel_flag = std::make_shared<std::atomic<bool>>(false);
    }
    if (async_world_->collision_in_flight) {
      if (async_world_->collision_future.valid()) {
        auto old_cf = std::make_shared<std::future<AsyncCollisionResult>>(std::move(async_world_->collision_future));
        async_world_->defer_dispose([old_cf = std::move(old_cf)]() mutable {
          if (old_cf && old_cf->valid()) (void)old_cf->get();
        });
      }
      async_world_->collision_in_flight = false;
      async_world_->collision_cancel = std::make_shared<std::atomic<bool>>(false);
    }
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
      async_world_->dispose_result(std::move(discarded));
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
  if (!backend->needs_stream_recenter(focus_x, focus_z, radius_m)) return launched;

  async_world_->cancel_flag->store(false, std::memory_order_release);
  const uint64_t req_gen = ++async_world_->active_request_gen;
  Showroom* primary = primary_.get();
  const bool arena_active = world_upload_scheduler::is_arena_active(primary) && !demand.is_teleport;
  auto sample = async_world_->trace.start(focus_x, focus_z, demand.gather_x, demand.gather_z, demand.speed_mps);
  async_world_->future =
      std::async(std::launch::async, run_async_world_gather, req_gen, backend, primary, async_world_->render_cache,
                 async_world_->live_draw_keys, arena_active, demand.is_teleport, world_origin_x_, world_origin_z_,
                 async_world_->cancel_flag, demand.gather_x, demand.gather_z, radius_m, std::move(sample));
  async_world_->in_flight = true;
  const double req_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - req_t0).count();
  if (req_ms >= 3.0) std::fprintf(stderr, "carview: slow request_async_world_stream %.2fms\n", req_ms);
  return true;
}

bool SceneHost::poll_async_world_stream(const drive::Ground*& out_ground, bool* out_swapped) {
  if (out_swapped) *out_swapped = false;
  if (!primary_) return false;
  using Clock = PollTiming::Clock;
  PollTiming pt{};
  bool any_update = false;
  auto handle_swap = [this, out_swapped, &any_update, &pt](bool swapped_now) {
    if (!swapped_now) return;
    pt.swapped = true;
    if (async_world_) {
      if (async_world_->trace.awaiting_present)
        async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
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
      pt.time(pt.glows, [&]() {
        std::vector<world::WorldGlow> prebuilt;
        if (async_world_ && async_world_->take_prebuilt_glows(world_origin_x_, world_origin_z_, prebuilt)) {
          primary_->set_world_glows(std::move(prebuilt));
        } else {
          if (async_world_) async_world_->pending_glows = async_world_->has_pending_prebuilt_glows = false;
          primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
        }
      });
    }
    if (out_swapped) *out_swapped = true;
    any_update = true;
  };
  bool swapped = false;
  pt.time(pt.poll, [&]() { (void)primary_->poll_world(false, &swapped); });
  handle_swap(swapped);
  if (!async_world_) return pt.maybe_log(), any_update;

  // Priority-0 collision commit: publishes immediately at simulation boundary and disposes old BVH off-thread.
  if (async_world_->collision_in_flight && async_world_->collision_future.valid() &&
      async_world_->collision_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    AsyncCollisionResult cres = async_world_->collision_future.get();
    async_world_->collision_in_flight = false;
    if (cres.ok && cres.backend && cres.request_gen == async_world_->active_collision_gen &&
        cres.backend->commit_collision_snapshot(std::move(cres.snapshot)))
      out_ground = cres.backend->collision().ground(), any_update = true;
    if (cres.snapshot.ground) {
      auto doomed = std::make_shared<AsyncCollisionResult>(std::move(cres));
      async_world_->defer_dispose([doomed = std::move(doomed)]() mutable { doomed.reset(); });
    }
  }
  if (async_world_->in_flight && async_world_->future.valid() &&
      async_world_->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    AsyncStreamResult res = async_world_->future.get();
    async_world_->in_flight = false;
    if (res.ok && res.staged && res.backend) {
      if (res.sample)
        res.sample->ready = WorldStreamSample::Clock::now(),
        res.sample->queue_ready = primary_->deferred_upload_queue_size();
      res.ready_time = std::chrono::steady_clock::now();
      async_world_->ready = std::move(res);
    } else {
      async_world_->trace.finish(std::move(res.sample), "worker_failed");
    }
  }
  if (!async_world_->ready.has_value()) return pt.maybe_log(), any_update;
  const auto& rdy = *async_world_->ready;
  auto* trace = rdy.sample.get();
  const bool stale = rdy.request_gen != async_world_->active_request_gen || !rdy.backend ||
                     !rdy.backend->can_commit_stream_snapshot(rdy.snapshot);
  const bool partial_stub =
      !stale && world_arena_swap::should_reject_partial_world_stub(
                    async_world_->live_draw_keys ? async_world_->live_draw_keys->size() : 0u, world_chunk_count_,
                    rdy.staged ? rdy.staged->draws.size() : 0u, rdy.chunk_count);
  if (stale || partial_stub) {
    AsyncStreamResult discarded = std::move(*async_world_->ready);
    async_world_->ready.reset();
    async_world_->trace.finish(std::move(discarded.sample), partial_stub ? "partial_stub_rejected" : "stale_rejected");
    return async_world_->dispose_result(std::move(discarded)), any_update;
  }
  if (primary_->has_pending_world()) {
    return (trace ? ++trace->gpu_blocked_frames : 0u), any_update;
  }
  const size_t queued = primary_->deferred_upload_queue_size();
  if (should_wait_for_stream_textures(primary_.get(), *async_world_->ready, world_origin_x_, world_origin_z_)) {
    return (trace ? ++trace->texture_blocked_frames : 0u), any_update;
  }
  if (trace) trace->submit = WorldStreamSample::Clock::now(), trace->queue_submit = queued;
  AsyncStreamResult res = std::move(*async_world_->ready);
  async_world_->ready.reset();

  pt.draws = res.staged ? res.staged->draws.size() : 0u;
  std::string berr;
  const bool begun = pt.time(pt.begin, [&]() { return primary_->begin_world(std::move(*res.staged), berr); });
  if (begun) {
    world_atomic_stage::upload_atomic_cubemaps(primary_.get(), res.atomic_cubemaps);
    pt.time(pt.fix, [&]() { install_world_light_fixtures(this, std::move(res.light_fixtures)); });
    async_world_->store_prebuilt_glows(res);
    async_world_->pending_draw_keys = std::move(res.next_live_draw_keys);
    pt.time(pt.commit, [&]() {
      if (res.backend->commit_stream_snapshot(std::move(res.snapshot)))
        out_ground = res.backend->collision().ground(), any_update = true;
    });
    if (trace) trace->committed = WorldStreamSample::Clock::now();
    async_world_->trace.pending = std::move(res.sample);
    pt.time(pt.disp, [&]() { async_world_->dispose_result(std::move(res)); });
    if (!primary_->has_pending_world()) handle_swap(true);
  } else {
    invalidate_async_world_live_keys(), async_world_->trace.finish(std::move(res.sample), "submit_failed");
    pt.time(pt.disp, [&]() { async_world_->dispose_result(std::move(res)); });
  }
  return pt.maybe_log(), any_update;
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

void SceneHost::seed_async_world_live_keys(std::vector<uint64_t> keys) {
  if (keys.empty()) {
    invalidate_async_world_live_keys();
    return;
  }
  if (!async_world_) async_world_ = std::make_shared<AsyncWorldState>();
  ++async_world_->active_request_gen;
  auto seeded = std::make_shared<std::unordered_set<uint64_t>>();
  seeded->reserve(keys.size() * 2u + 16u);
  for (uint64_t k : keys) {
    if (k != 0u) seeded->insert(k);
  }
  if (async_world_->live_draw_keys) {
    async_world_->defer_dispose([old = std::move(async_world_->live_draw_keys)]() mutable { old.reset(); });
  }
  async_world_->live_draw_keys = std::move(seeded);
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
  async_world_->pending_glows = false;
  async_world_->has_pending_prebuilt_glows = false;
  async_world_->pending_prebuilt_glows.clear();
  async_world_->demand_planner = world::WorldDemandPlanner{};
  async_world_->live_draw_keys.reset();
  async_world_->pending_draw_keys.reset();
  if (primary_) {
    primary_->cancel_pending_world();
    world_upload_scheduler::clear_live_keys(primary_.get());
  }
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

std::shared_ptr<WorldRenderChunkCache> SceneHost::shared_render_cache() {
  if (!async_world_) async_world_ = std::make_shared<AsyncWorldState>();
  return async_world_->render_cache;
}

}  // namespace carview
