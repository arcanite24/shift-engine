// Asynchronous double-buffered worker for animated crowds, pgeo props, and airwalkers.
#include "forzatech_world_anim_worker.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <string>
#include <unordered_set>
#include <utility>

#include "forzatech_pgeo_reconcile.h"
#include "render/scene_host.h"
#include "render/spectator_prepack.h"
#include "shift/core/string_utils.h"
#include "showroom.h"

namespace shift::forzatech_render {

ForzaTechWorldAnimWorker::~ForzaTechWorldAnimWorker() {
  stop();
}

void ForzaTechWorldAnimWorker::start(world::AnimatedWorldSystem* anim_world, const world::SmashableWorld* smash_world) {
  stop();
  anim_world_ = anim_world;
  smash_world_ = smash_world;
  if (!anim_world_ && !smash_world_) return;
  stop_ = false;
  job_pending_ = false;
  job_running_ = false;
  result_ready_ = false;
  pending_invalidate_ground_ = false;
  thread_ = std::thread(&ForzaTechWorldAnimWorker::worker_loop, this);
}

void ForzaTechWorldAnimWorker::stop() {
  if (thread_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(mtx_);
      stop_ = true;
      job_pending_ = false;
      pending_job_.ground.reset();
      pending_job_.guest_crowds.reset();
      pending_smash_tex_.clear();
    }
    cv_.notify_one();
    thread_.join();
  }
  anim_world_ = nullptr;
  smash_world_ = nullptr;
  job_pending_ = false;
  job_running_ = false;
  result_ready_ = false;
  pending_invalidate_ground_ = false;
  ready_result_ = {};
  pending_smash_tex_.clear();
  ready_smash_tex_.clear();
  failed_smash_tex_.clear();
}

void ForzaTechWorldAnimWorker::request_invalidate_ground_cache() {
  std::lock_guard<std::mutex> lock(mtx_);
  pending_invalidate_ground_ = true;
}

void ForzaTechWorldAnimWorker::request_smash_texture(uint32_t raw_rec) {
  if (!thread_.joinable() || !smash_world_) return;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (stop_) return;
    pending_smash_tex_.push_back(raw_rec);
  }
  cv_.notify_one();
}

void ForzaTechWorldAnimWorker::take_ready_smash_textures(
    std::vector<std::shared_ptr<carview::WorldTextureData>>& out_ok, std::vector<uint32_t>& out_failed) {
  std::lock_guard<std::mutex> lock(mtx_);
  if (!ready_smash_tex_.empty()) {
    out_ok.insert(out_ok.end(), std::make_move_iterator(ready_smash_tex_.begin()),
                  std::make_move_iterator(ready_smash_tex_.end()));
    ready_smash_tex_.clear();
  }
  if (!failed_smash_tex_.empty()) {
    out_failed.insert(out_failed.end(), failed_smash_tex_.begin(), failed_smash_tex_.end());
    failed_smash_tex_.clear();
  }
}

bool ForzaTechWorldAnimWorker::is_busy() const {
  std::lock_guard<std::mutex> lock(mtx_);
  return job_pending_ || job_running_;
}

bool ForzaTechWorldAnimWorker::try_submit(WorldAnimJob job) {
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!thread_.joinable() || stop_ || job_pending_ || job_running_) return false;
    pending_job_ = std::move(job);
    job_pending_ = true;
  }
  cv_.notify_one();
  return true;
}

bool ForzaTechWorldAnimWorker::try_take_result(WorldAnimResult& out) {
  std::lock_guard<std::mutex> lock(mtx_);
  if (!result_ready_) return false;
  out.has_specs = ready_result_.has_specs;
  out.has_pgeos = ready_result_.has_pgeos;
  out.has_mesh = ready_result_.has_mesh;
  if (out.has_specs) {
    out.spec_verts.swap(ready_result_.spec_verts);
    out.spec_shadows.swap(ready_result_.spec_shadows);
    out.packed_spec_bytes.swap(ready_result_.packed_spec_bytes);
    out.packed_spec_count = ready_result_.packed_spec_count;
    out.packed_spec_solid = ready_result_.packed_spec_solid;
    out.visible_spectators = ready_result_.visible_spectators;
    out.packed_origin_x = ready_result_.packed_origin_x;
    out.packed_origin_z = ready_result_.packed_origin_z;
  }
  if (out.has_pgeos) out.pgeo_insts.swap(ready_result_.pgeo_insts);
  if (out.has_mesh) out.anim_debris.swap(ready_result_.anim_debris);
  ready_result_.has_specs = false;
  ready_result_.has_pgeos = false;
  ready_result_.has_mesh = false;
  result_ready_ = false;
  return true;
}

namespace {
void prepack_spectator_verts(const std::vector<world::SpectatorVertex>& spec_verts, double origin_x, double origin_z,
                             std::vector<uint8_t>& out_bytes, uint32_t& out_count, uint32_t& out_solid) {
  const uint32_t tri_n = (uint32_t(spec_verts.size()) / 3u) * 3u;
  out_count = tri_n;
  out_solid = tri_n;
  if (tri_n == 0u) {
    out_bytes.clear();
    return;
  }
  while (out_solid >= 3u && spec_verts[out_solid - 1u].rgba[3] == 254u) out_solid -= 3u;
  out_bytes.resize(size_t(tri_n) * carview::kPackedSpectatorVertBytes);
  world::pack_spectator_world_verts(spec_verts.data(), out_bytes.data(), tri_n, origin_x, origin_z);
  for (uint32_t i = out_solid; i < tri_n; ++i) {
    out_bytes[size_t(i) * carview::kPackedSpectatorVertBytes + carview::kPackedSpectatorAlphaByteOffset] = 255u;
  }
}
void decode_smash_textures(const world::SmashableWorld& smash_world, const std::vector<uint32_t>& smash_reqs,
                           std::vector<std::shared_ptr<carview::WorldTextureData>>& out_loaded,
                           std::vector<uint32_t>& out_failed) {
  constexpr uint32_t kSmashTexBase = 0xC0000000u;
  for (uint32_t raw_rec : smash_reqs) {
    fh1::WorldTexture wt;
    if (smash_world.read_texture(raw_rec, wt, nullptr) && !wt.blocks.levels.empty()) {
      auto d = std::make_shared<carview::WorldTextureData>();
      d->record = kSmashTexBase | raw_rec;
      d->srgb = wt.format.gamma;
      d->cutout_alpha = fh1::world_texture_has_cutout(wt) ? 1 : 0;
      d->texture.format = cars::bake::TextureFormat(uint32_t(wt.blocks.format));
      d->texture.swizzle = wt.blocks.swizzle;
      d->texture.levels.reserve(wt.blocks.levels.size());
      for (auto& lvl : wt.blocks.levels) {
        d->texture.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
      }
      out_loaded.push_back(std::move(d));
    } else {
      out_failed.push_back(raw_rec);
    }
  }
}
}  // namespace

void ForzaTechWorldAnimWorker::worker_loop() {
  std::vector<world::SpectatorVertex> spec_verts;
  std::vector<std::array<float, 4>> spec_shadows;
  std::vector<uint8_t> packed_spec_bytes;
  uint32_t packed_spec_count = 0u;
  uint32_t packed_spec_solid = 0u;
  uint32_t visible_spectators = 0u;
  std::vector<world::AnimatedPgeoInstance> pgeo_insts;
  std::vector<world::DebrisVertex> anim_debris;
  std::vector<world::DebrisVertex> flame_scratch;

  for (;;) {
    WorldAnimJob job;
    bool has_job = false;
    bool do_invalidate = false;
    std::vector<uint32_t> smash_reqs;
    {
      std::unique_lock<std::mutex> lock(mtx_);
      cv_.wait(lock, [this]() { return stop_ || job_pending_ || !pending_smash_tex_.empty(); });
      if (stop_) return;
      if (job_pending_) {
        job = std::move(pending_job_);
        job_pending_ = false;
        job_running_ = true;
        has_job = true;
        do_invalidate = pending_invalidate_ground_;
        pending_invalidate_ground_ = false;
      } else if (!pending_smash_tex_.empty()) {
        // Defer smashable texture decodes until no crowd/anim job is pending so crowd updates stay smooth.
        smash_reqs.swap(pending_smash_tex_);
      }
    }

    if (!smash_reqs.empty() && smash_world_) {
      std::vector<std::shared_ptr<carview::WorldTextureData>> loaded;
      std::vector<uint32_t> failed;
      decode_smash_textures(*smash_world_, smash_reqs, loaded, failed);
      std::lock_guard<std::mutex> lock(mtx_);
      if (!stop_) {
        for (auto& d : loaded) ready_smash_tex_.push_back(std::move(d));
        for (uint32_t f : failed) failed_smash_tex_.push_back(f);
      }
    }
    if (!has_job) continue;

    if (do_invalidate && anim_world_) {
      anim_world_->invalidate_spectator_ground_cache();
      anim_world_->invalidate_grass_ground_cache();
    }

    const drive::Ground* ground = job.ground.get();
    if (job.rebuild_specs && anim_world_) {
      spec_verts.clear();
      spec_shadows.clear();
      visible_spectators = 0u;
      const world::SpectatorFrustum* fptr = job.frustum.active ? &job.frustum : nullptr;
      if (job.auth_crowds) {
        if (job.guest_crowds && !job.guest_crowds->empty()) {
          world::GuestCrowdBuildStats stats{};
          world::build_guest_crowd_mesh(anim_world_->catalog(), anim_world_->post_config(), *job.guest_crowds,
                                        job.eye_x, job.eye_y, job.eye_z, job.real_time_sec, fptr, spec_verts,
                                        &spec_shadows, &stats);
          visible_spectators = stats.skinned_3d_count + stats.impostor_count;
        }
      } else {
        anim_world_->build_spectator_mesh(job.eye_x, job.eye_y, job.eye_z, job.real_time_sec, ground, spec_verts,
                                          &spec_shadows, fptr, nullptr);
        visible_spectators = static_cast<uint32_t>(spec_shadows.size());
      }
      prepack_spectator_verts(spec_verts, job.origin_x, job.origin_z, packed_spec_bytes, packed_spec_count,
                              packed_spec_solid);
    }
    if (job.rebuild_mesh) anim_debris.clear();
    if (job.rebuild_pgeos && anim_world_) {
      pgeo_insts.clear();
      flame_scratch.clear();
      anim_world_->build_pgeo_instances(job.eye_x, job.eye_y, job.eye_z, job.real_time_sec, ground, pgeo_insts,
                                        job.rebuild_mesh ? anim_debris : flame_scratch);
    }
    if (job.rebuild_mesh && anim_world_) {
      anim_world_->build_mesh(job.eye_x, job.eye_y, job.eye_z, job.real_time_sec, ground, anim_debris,
                              /*include_grass=*/false, /*skip_rigid_pgeo=*/true);
    }
    job.ground.reset();
    job.guest_crowds.reset();

    {
      std::lock_guard<std::mutex> lock(mtx_);
      job_running_ = false;
      if (!stop_) {
        if (job.rebuild_specs) {
          ready_result_.spec_verts.swap(spec_verts);
          ready_result_.spec_shadows.swap(spec_shadows);
          ready_result_.packed_spec_bytes.swap(packed_spec_bytes);
          ready_result_.packed_spec_count = packed_spec_count;
          ready_result_.packed_spec_solid = packed_spec_solid;
          ready_result_.visible_spectators = visible_spectators;
          ready_result_.packed_origin_x = job.origin_x;
          ready_result_.packed_origin_z = job.origin_z;
          ready_result_.has_specs = true;
        }
        if (job.rebuild_pgeos) {
          ready_result_.pgeo_insts.swap(pgeo_insts);
          ready_result_.has_pgeos = true;
        }
        if (job.rebuild_mesh) {
          ready_result_.anim_debris.swap(anim_debris);
          ready_result_.has_mesh = true;
        }
        result_ready_ = ready_result_.has_specs || ready_result_.has_pgeos || ready_result_.has_mesh;
      }
    }
  }
}

namespace {

void push_prewarm_inst(const world::AnimatedPgeoObject& obj, size_t si, uint64_t variant_key,
                       std::vector<world::AnimatedPgeoInstance>& batch, carview::SceneHost& scene) {
  world::AnimatedPgeoInstance inst{};
  inst.obj = &obj;
  inst.submesh_index = si;
  inst.model[0] = inst.model[5] = inst.model[10] = inst.model[15] = 1.0f;
  inst.category = obj.category;
  const auto& sm = obj.submeshes[si];
  inst.bounds_height = std::max(sm.box_max[1] - sm.box_min[1], 1.0f);
  inst.variant_key = variant_key;
  batch.push_back(inst);
  if (batch.size() >= 2u) {
    scene.set_pgeo_instances(batch);
    batch.clear();
  }
}

}  // namespace

void append_runtime_pgeos_to(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame,
                             const drive::Ground* ground, std::vector<world::AnimatedPgeoInstance>& out) {
  reconcile_runtime_pgeos(cat, frame, ground, out);
}

void prewarm_pgeo_textures(const world::SpectatorCatalog& cat, carview::SceneHost& scene) {
  std::vector<world::AnimatedPgeoInstance> batch;
  batch.reserve(2u);
  uint64_t vkey = 0xDE000000ull;
  for (const auto& obj : cat.pgeo_objects) {
    if (obj.submeshes.empty()) continue;
    bool warmed_indexed = false;
    std::vector<int16_t> seen_tex;
    size_t first_uv_si = obj.submeshes.size();
    for (size_t si = 0u; si < obj.submeshes.size(); ++si) {
      const auto& sm = obj.submeshes[si];
      if (!sm.has_uvs || sm.indices.empty()) continue;
      if (first_uv_si >= obj.submeshes.size()) first_uv_si = si;
      if (sm.tex_index < 0 || static_cast<size_t>(sm.tex_index) >= obj.textures.size()) continue;
      if (std::find(seen_tex.begin(), seen_tex.end(), sm.tex_index) != seen_tex.end()) continue;
      seen_tex.push_back(sm.tex_index);
      warmed_indexed = true;
      push_prewarm_inst(obj, si, vkey + uint64_t(si), batch, scene);
    }
    if (!warmed_indexed && first_uv_si < obj.submeshes.size()) {
      const size_t ntex = std::max<size_t>(obj.textures.size(), 1u);
      for (size_t ti = 0u; ti < ntex; ++ti) {
        push_prewarm_inst(obj, first_uv_si, vkey + uint64_t(ti), batch, scene);
      }
    }
    vkey += 64ull;
  }
  if (!batch.empty()) scene.set_pgeo_instances(batch);
  batch.clear();
  scene.set_pgeo_instances(batch);
}

void decode_smash_textures(const world::SmashableWorld& smash_world, const std::vector<uint32_t>& smash_reqs,
                           std::vector<std::shared_ptr<carview::WorldTextureData>>& out_loaded,
                           std::vector<uint32_t>& out_failed) {
  constexpr uint32_t kSmashTexBase = 0xC0000000u;
  for (uint32_t raw_rec : smash_reqs) {
    fh1::WorldTexture wt;
    if (smash_world.read_texture(raw_rec, wt, nullptr) && !wt.blocks.levels.empty()) {
      auto d = std::make_shared<carview::WorldTextureData>();
      d->record = kSmashTexBase | raw_rec;
      d->srgb = wt.format.gamma;
      d->cutout_alpha = fh1::world_texture_has_cutout(wt) ? 1 : 0;
      d->texture.format = cars::bake::TextureFormat(uint32_t(wt.blocks.format));
      d->texture.swizzle = wt.blocks.swizzle;
      d->texture.levels.reserve(wt.blocks.levels.size());
      for (auto& lvl : wt.blocks.levels) {
        d->texture.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
      }
      out_loaded.push_back(std::move(d));
    } else {
      out_failed.push_back(raw_rec);
    }
  }
}
}  // namespace shift::forzatech_render
