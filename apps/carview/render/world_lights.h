// Data-driven world streetlamp & festival emissive fixture extractor and night lighting helpers.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

#include "render/scene_types.h"
#include "world/world.h"
#include "world/world_backend.h"

namespace world {
struct CachedBatchGroup;
struct TodState;
}  // namespace world

namespace carview {

struct WorldGlowSpritePod {
  float pos_radius[4];
  float dir_inner[4];
  float color_outer[4];
  float extra[4];
};
static_assert(sizeof(WorldGlowSpritePod) == 64);

struct WorldLightFixtureBatch;

void extract_world_light_fixtures(const void* host_key, std::span<const world::WorldVisualBatch> batches);
void extract_world_light_fixtures_from_groups(const void* host_key,
                                              std::span<const std::shared_ptr<const world::CachedBatchGroup>> groups,
                                              std::span<const world::WorldVisualBatch> extra_batches);
std::shared_ptr<WorldLightFixtureBatch> build_world_light_fixtures_async(
    std::span<const std::shared_ptr<const world::CachedBatchGroup>> groups,
    std::span<const world::WorldVisualBatch> extra_batches);
void install_world_light_fixtures(const void* host_key, std::shared_ptr<WorldLightFixtureBatch> batch);
void ingest_world_coll_obj_lights(const void* host_key, const std::filesystem::path& world_dir);
void ingest_world_coll_obj_lights_text(const void* host_key, std::string_view coll_xml, std::string_view game_objs_xml);
void set_world_game_root(const void* host_key, const std::filesystem::path& game_root);
void clear_world_light_fixtures(const void* host_key);

// Builds Showroom-compatible world::WorldGlow records (in world-origin-relative scenery space).
std::vector<world::WorldGlow> collect_world_light_glows(const void* host_key, double origin_x = 0.0,
                                                        double origin_z = 0.0);
// Thread-safe worker-side builder using an uninstalled fixture batch so swap frames avoid hashing.
std::vector<world::WorldGlow> build_world_light_glows_async(const void* host_key,
                                                            const WorldLightFixtureBatch* incoming_batch,
                                                            double origin_x, double origin_z);

// Returns tethered sky marker balloons extracted from Ribbon_00/GameObjs.xml for nearby events.
std::vector<EventBalloonGpuPose> collect_world_event_balloons(const void* host_key);

// Transforms nearest Showroom world glows into car-model render space to populate dynamic point lights.
void fill_showroom_world_point_lights(std::span<const world::WorldGlow> world_glows, const float world_xform[16],
                                      const float eye_render[3], float night_factor, float tunnel_blend,
                                      float dyn_pos[6][4], float dyn_col[6][4], int& dyn_count);

void compute_night_reflect_tint(float night_amt, float out_rgba[4], bool live_cube = false);
std::array<float, 3> transform_render_direction(const float transform[16], const std::array<float, 3>& direction);
std::array<float, 3> shadow_direction_in_model_space(const world::TodState& tod, const float transform[16],
                                                     const std::array<float, 3>& sun_model);
float compute_car_lamp_night_scale(uint8_t lamp_channel, float night_amt, bool hdr_post);
void adjust_rear_lamp_glow(float local_z, uint8_t channel_mask, float night_factor, float& inner_cos, float& outer_cos,
                           float& gscale, float& radius_m, float& view_bias_m);

void fill_world_dyn_lights(const void* host_key, const float focus_xyz[3], float night_amt, float dyn_pos[6][4],
                           float dyn_col[6][4], int& dyn_count);
void append_world_glow_sprites(const void* host_key, const std::array<float, 3>& eye_xyz, float night_factor,
                               float hdr_scale, WorldGlowSpritePod* out_sprites, uint32_t& count, uint32_t max_sprites);

}  // namespace carview
