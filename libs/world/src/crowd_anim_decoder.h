#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace world {

struct SpectatorSkinBone;

struct CrowdAnimBoneDef {
  std::array<float, 3> bind_local{};
  std::array<float, 3> bind_world{};
  int16_t parent = -1;
};

struct CrowdAnimPoseKey {
  std::array<float, 4> quat{0.0f, 0.0f, 0.0f, 1.0f};  // xyzw
  std::array<float, 3> trans{0.0f, 0.0f, 0.0f};       // additive local offset
};

struct CrowdAnimTrackData {
  float duration_sec = 0.0f;
  uint16_t num_bones = 0;
  uint16_t num_frames = 0;
  std::vector<CrowdAnimBoneDef> bones;
  // Flat [frame * num_bones + bone] decoded keyframe poses.
  std::vector<CrowdAnimPoseKey> keys;

  bool valid() const {
    return num_bones > 0 && num_frames > 0 && bones.size() == num_bones &&
           keys.size() == size_t(num_frames) * size_t(num_bones);
  }
};

// Decodes all bone tracks from a CAFF `.anim.bin` QUAT_BITSTREAM file.
bool decode_spectator_anim_tracks(std::span<const uint8_t> data, CrowdAnimTrackData& out);

// Evaluates looping hierarchical FK skin matrices (with feet normalized by `min_y`)
// at `time_sec` into `out_bones[0..num_bones-1]`.
bool evaluate_spectator_clip_fk(const CrowdAnimTrackData& track, float time_sec, float min_y,
                                SpectatorSkinBone* out_bones, size_t max_bones);

// Decodes a standard PC DDS DXT5 (BC3) image (e.g. Spectators.zip/shadow.dds) into RGBA8.
bool decode_dds_dxt5_rgba(std::span<const uint8_t> data, uint32_t& out_w, uint32_t& out_h,
                          std::vector<uint8_t>& out_rgba);

struct CrowdSpriteUv {
  float u0 = 0.0f;
  float u1 = 1.0f;
  float v0 = 0.0f;
  float v1 = 1.0f;
};

// Selects the exact UV rectangle in the 2048x768 (32 cols x 6 rows, 20 models x 9 sprites)
// `sprites.xds` impostor sheet for `model_index` [0..19], standing/sitting, and relative viewer azimuth.
CrowdSpriteUv select_spectator_sprite_uv(uint32_t model_index, bool is_sitting, float rel_azimuth_rad);

}  // namespace world
