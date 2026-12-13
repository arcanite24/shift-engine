// Non-blocking background open-world streaming for SceneHost (title-agnostic).
// Mirrors the proven zero-stutter pipeline: off-thread gather + resident-texture
// skip + deferred VkImage queue + off-thread build_world/stage_world, and
// zero-stall main-thread begin_world + poll_world(false).
#include "render/scene_host.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "render/world_lights.h"
#include "render/world_material_residency.h"
#include "render/world_stream_trace.h"
#include "render/world_upload_scheduler.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/material_profile.h"
#include "world/open_world_async_streamer.h"
#include "world/world_backend.h"

namespace carview {
namespace {

constexpr size_t kMaxDeferredTexQueueBeforeSwap = 32u;
constexpr size_t kMaxRequiredTexWaitFrames = 12u;

std::vector<uint32_t> collect_required_base_textures(const WorldTriangles& wt) {
  std::unordered_set<uint32_t> unique;
  unique.reserve(wt.materials.size());
  for (const auto& m : wt.materials) {
    if (m.texture != kNoWorldTexture && (m.is_road != 0u || (m.blend == 0u && m.layers != 4u))) {
      unique.insert(m.texture);
    }
  }
  return std::vector<uint32_t>(unique.begin(), unique.end());
}

std::vector<uint32_t> collect_material_texture_records(const WorldTriangles& wt) {
  std::unordered_set<uint32_t> unique;
  unique.reserve(wt.materials.size() * 2u + wt.textures.size());
  auto add = [&](uint32_t rec) {
    if (rec != kNoWorldTexture) unique.insert(rec);
  };
  for (const auto& m : wt.materials) {
    add(m.texture);
    add(m.layer_b);
    add(m.splat);
    add(m.light_map);
    add(m.normal_map);
    add(m.ao_map);
    add(m.layer_c);
    add(m.spec_map);
  }
  for (const auto& t : wt.textures) {
    if (t) add(t->record);
  }
  return std::vector<uint32_t>(unique.begin(), unique.end());
}

struct AsyncStreamResult {
  uint64_t request_gen = 0;
  std::unique_ptr<WorldStreamSample> sample;
  world::IWorldBackend* backend = nullptr;
  world::OpenWorldStreamSnapshot snapshot;
  std::shared_ptr<Showroom::StagedWorld> staged;
  std::vector<uint32_t> required_base_textures;
  size_t chunk_count = 0;
  size_t world_tris = 0;
  size_t new_textures = 0;
  std::string error;
  bool ok = false;
};

AsyncStreamResult run_async_world_gather(uint64_t request_gen, world::IWorldBackend* backend, Showroom* primary,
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

  const world::MaterialProfile mat = world::material_profile_for_game(backend->manifest().game_id);
  WorldTriangles wt{};
  if (!build_world_triangles_from_batches(*backend, res.snapshot.visual_batches, mat, /*lights_host_key=*/nullptr,
                                          res.snapshot.origin_x, res.snapshot.origin_z, wt, res.world_tris,
                                          res.new_textures, res.error, primary)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }
  if (cancel_flag->load(std::memory_order_acquire)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }

  if (trace) trace->meshed = WorldStreamSample::Clock::now();
  res.chunk_count = std::max<size_t>(wt.materials.size(), wt.positions.empty() ? 0u : 1u);

  std::vector<uint32_t> pins = collect_material_texture_records(wt);
  res.required_base_textures = collect_required_base_textures(wt);
  std::shared_ptr<const void> pin_guard;
  if (!pins.empty()) {
    primary->pin_prepare_records(pins);
    pin_guard = std::shared_ptr<const void>(
        reinterpret_cast<const void*>(1),
        [primary, pinned = std::move(pins)](const void*) { primary->release_prepare_pins(pinned); });
  }

  WorldGeometry geom = primary->build_world(wt);
  if (!geom.textures.empty()) {
    for (auto& tex : geom.textures) {
      if (tex) {
        world_material_residency::set_state(primary, tex->record, TextureResidencyState::kDecoded);
        primary->queue_deferred_world_texture(std::move(tex));
      }
    }
    geom.textures.clear();
  }
  if (cancel_flag->load(std::memory_order_acquire)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }

  if (trace) trace->built = WorldStreamSample::Clock::now();
  auto staged = std::make_shared<Showroom::StagedWorld>();
  if (!primary->stage_world(std::move(geom), *staged, res.error, res.snapshot.origin_x, res.snapshot.origin_z)) {
    if (trace) trace->io = io_accum.snapshot();
    return res;
  }
  staged->origin_x = res.snapshot.origin_x;
  staged->origin_z = res.snapshot.origin_z;
  staged->pin_guard = std::move(pin_guard);
  res.staged = std::move(staged);
  if (trace) {
    trace->io = io_accum.snapshot();
    trace->staged = WorldStreamSample::Clock::now();
    trace->textures = res.new_textures;
    trace->tris = res.world_tris;
  }
  res.ok = true;
  return res;
}

}  // namespace

struct SceneHost::AsyncWorldState {
  WorldStreamTrace trace;
  uint64_t active_request_gen = 0;
  std::shared_ptr<std::atomic<bool>> cancel_flag = std::make_shared<std::atomic<bool>>(false);
  std::future<AsyncStreamResult> future;
  bool in_flight = false;
  std::optional<AsyncStreamResult> ready;
  size_t pending_chunk_count = 0;
  bool pending_glows = false;

  ~AsyncWorldState() {
    cancel_flag->store(true, std::memory_order_release);
    if (future.valid()) (void)future.get();
    ready.reset();
    in_flight = false;
  }
};

bool SceneHost::request_async_world_stream(world::IWorldBackend* backend, double focus_x, double focus_z, double vel_x,
                                           double vel_z, double radius_m) {
  if (!primary_ || !backend || !backend->loaded()) return false;
  if (!async_world_) async_world_ = std::make_shared<AsyncWorldState>();
  async_world_->trace.x = focus_x;
  async_world_->trace.z = focus_z;
  if (async_world_->in_flight || async_world_->ready.has_value()) return false;
  if (!backend->needs_stream_recenter(focus_x, focus_z)) return false;

  double lead_x = focus_x;
  double lead_z = focus_z;
  const double speed = std::hypot(vel_x, vel_z);
  if (speed > 5.0 && std::isfinite(speed)) {
    const double lead_m = std::clamp(speed * 1.5, 0.0, 90.0);
    lead_x += (vel_x / speed) * lead_m;
    lead_z += (vel_z / speed) * lead_m;
  }

  async_world_->cancel_flag->store(false, std::memory_order_release);
  const uint64_t req_gen = ++async_world_->active_request_gen;
  Showroom* primary = primary_.get();
  auto cancel = async_world_->cancel_flag;
  auto sample = async_world_->trace.start(focus_x, focus_z, lead_x, lead_z, speed);
  async_world_->future = std::async(std::launch::async, run_async_world_gather, req_gen, backend, primary,
                                    std::move(cancel), lead_x, lead_z, radius_m, std::move(sample));
  async_world_->in_flight = true;
  return true;
}

bool SceneHost::poll_async_world_stream(const drive::Ground*& out_ground, bool* out_swapped) {
  if (out_swapped) *out_swapped = false;
  if (!primary_) return false;

  bool any_update = false;
  auto handle_swap = [&](bool swapped_now) {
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
    }
    world_origin_x_ = primary_->world_origin_x();
    world_origin_z_ = primary_->world_origin_z();
    if (async_world_ && async_world_->pending_chunk_count > 0u) {
      world_chunk_count_ = async_world_->pending_chunk_count;
      async_world_->pending_chunk_count = 0u;
    }
    if (async_world_ && async_world_->pending_glows) {
      primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
      async_world_->pending_glows = false;
    }
    if (out_swapped) *out_swapped = true;
    any_update = true;
  };

  bool swapped = false;
  (void)primary_->poll_world(false, &swapped);
  handle_swap(swapped);

  if (!async_world_) return any_update;

  if (async_world_->in_flight && async_world_->future.valid()) {
    if (async_world_->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      AsyncStreamResult res = async_world_->future.get();
      async_world_->in_flight = false;
      if (res.ok && res.staged && res.backend) {
        if (res.sample) {
          res.sample->ready = WorldStreamSample::Clock::now();
          res.sample->queue_ready = primary_->deferred_upload_queue_size();
        }
        async_world_->ready = std::move(res);
      } else {
        async_world_->trace.finish(std::move(res.sample), "worker_failed");
      }
    }
  }

  if (async_world_->ready.has_value()) {
    auto* trace = async_world_->ready->sample.get();
    const bool stale = async_world_->ready->request_gen != async_world_->active_request_gen ||
                       !async_world_->ready->backend ||
                       !async_world_->ready->backend->can_commit_stream_snapshot(async_world_->ready->snapshot);
    if (stale) {
      AsyncStreamResult discarded = std::move(*async_world_->ready);
      async_world_->ready.reset();
      async_world_->trace.finish(std::move(discarded.sample), "stale_rejected");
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
    if (queued > kMaxDeferredTexQueueBeforeSwap || (pending_req > 0u && waited < kMaxRequiredTexWaitFrames)) {
      if (trace) ++trace->texture_blocked_frames;
      return any_update;
    }
    if (trace) {
      trace->submit = WorldStreamSample::Clock::now();
      trace->queue_submit = queued;
    }
    AsyncStreamResult res = std::move(*async_world_->ready);
    async_world_->ready.reset();

    std::string berr;
    if (primary_->begin_world(std::move(*res.staged), berr)) {
      extract_world_light_fixtures(this, res.snapshot.visual_batches);
      async_world_->pending_glows = true;
      async_world_->pending_chunk_count = res.chunk_count;
      if (res.backend->commit_stream_snapshot(std::move(res.snapshot))) {
        out_ground = res.backend->collision().ground();
        any_update = true;
      }
      if (trace) trace->committed = WorldStreamSample::Clock::now();
      async_world_->trace.pending = std::move(res.sample);
      bool swapped_now = false;
      (void)primary_->poll_world(false, &swapped_now);
      handle_swap(swapped_now);
    } else {
      async_world_->trace.finish(std::move(res.sample), "submit_failed");
    }
  }
  return any_update;
}

void SceneHost::note_frame_presented(uint32_t frame_index) {
  if (!async_world_ || !async_world_->trace.awaiting_present) return;
  async_world_->trace.awaiting_present->presented = WorldStreamSample::Clock::now();
  async_world_->trace.awaiting_present->present_frame = frame_index;
  async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
}

bool SceneHost::is_async_world_streaming() const {
  if (!async_world_) return false;
  return async_world_->in_flight || async_world_->ready.has_value() || (primary_ && primary_->has_pending_world());
}

void SceneHost::shutdown_async_world_stream() {
  if (primary_) {
    stream_metrics::erase(primary_.get());
    world_upload_scheduler::erase_host(primary_.get());
    world_material_residency::erase_host(primary_.get());
  }
  if (!async_world_) return;
  ++async_world_->active_request_gen;
  if (async_world_->trace.awaiting_present) {
    async_world_->trace.finish(std::move(async_world_->trace.awaiting_present), "swapped");
  }
  async_world_->cancel_flag->store(true, std::memory_order_release);
  if (async_world_->future.valid()) (void)async_world_->future.get();
  async_world_->in_flight = false;
  async_world_->ready.reset();
  async_world_.reset();
}

}  // namespace carview
