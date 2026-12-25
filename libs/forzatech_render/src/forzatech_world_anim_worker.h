// Asynchronous double-buffered worker for animated crowds, pgeo props, and
// airwalkers/flags so GPU Submission never stalls on 20/30 Hz world-anim builds.
#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "drive/vehicle.h"
#include "shift/forzatech_render_api.h"
#include "world/smashables.h"
#include "world/world_anim.h"
#include "world/world_crowd_builder.h"

namespace carview {
class SceneHost;
struct WorldTextureData;
}  // namespace carview

namespace shift::forzatech_render {

struct WorldAnimJob {
  double eye_x = 0.0;
  double eye_y = 0.0;
  double eye_z = 0.0;
  float real_time_sec = 0.0f;
  bool rebuild_specs = false;
  bool auth_crowds = false;
  bool rebuild_pgeos = false;
  bool rebuild_mesh = false;
  double origin_x = 0.0;
  double origin_z = 0.0;
  world::SpectatorFrustum frustum{};
  std::shared_ptr<const drive::Ground> ground;
  std::shared_ptr<const std::vector<world::GuestCrowdSpectator>> guest_crowds;
};

struct WorldAnimResult {
  bool has_specs = false;
  bool has_pgeos = false;
  bool has_mesh = false;
  std::vector<world::SpectatorVertex> spec_verts;
  std::vector<std::array<float, 4>> spec_shadows;
  std::vector<uint8_t> packed_spec_bytes;
  uint32_t packed_spec_count = 0u;
  uint32_t packed_spec_solid = 0u;
  uint32_t visible_spectators = 0u;
  double packed_origin_x = 0.0;
  double packed_origin_z = 0.0;
  std::vector<world::AnimatedPgeoInstance> pgeo_insts;
  std::vector<world::DebrisVertex> anim_debris;
};

class ForzaTechWorldAnimWorker {
 public:
  ForzaTechWorldAnimWorker() = default;
  ~ForzaTechWorldAnimWorker();
  ForzaTechWorldAnimWorker(const ForzaTechWorldAnimWorker&) = delete;
  ForzaTechWorldAnimWorker& operator=(const ForzaTechWorldAnimWorker&) = delete;

  void start(world::AnimatedWorldSystem* anim_world, const world::SmashableWorld* smash_world = nullptr);
  void stop();
  void request_invalidate_ground_cache();
  void request_smash_texture(uint32_t raw_rec);
  void take_ready_smash_textures(std::vector<std::shared_ptr<carview::WorldTextureData>>& out_ok,
                                 std::vector<uint32_t>& out_failed);
  bool is_busy() const;
  bool try_submit(WorldAnimJob job);
  bool try_take_result(WorldAnimResult& out);

 private:
  void worker_loop();

  world::AnimatedWorldSystem* anim_world_ = nullptr;
  const world::SmashableWorld* smash_world_ = nullptr;
  mutable std::mutex mtx_;
  std::condition_variable cv_;
  std::thread thread_;
  bool stop_ = false;
  bool job_pending_ = false;
  bool job_running_ = false;
  bool result_ready_ = false;
  bool pending_invalidate_ground_ = false;
  WorldAnimJob pending_job_{};
  WorldAnimResult ready_result_{};
  std::vector<uint32_t> pending_smash_tex_;
  std::vector<std::shared_ptr<carview::WorldTextureData>> ready_smash_tex_;
  std::vector<uint32_t> failed_smash_tex_;
};

void append_runtime_pgeos_to(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame,
                             const drive::Ground* ground, std::vector<world::AnimatedPgeoInstance>& out);
void prewarm_pgeo_textures(const world::SpectatorCatalog& cat, carview::SceneHost& scene);

}  // namespace shift::forzatech_render
