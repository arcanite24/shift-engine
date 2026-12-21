#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "crowd_anim_decoder.h"
#include "fh1data/archive.h"
#include "world/world_anim.h"

namespace {

int g_fails = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::cerr << "FAIL: " << msg << "\n";
    ++g_fails;
  }
}

void test_sprites_uv_grid() {
  // Model 0 Standing Front (cell 1 -> col 1, row 0).
  const auto m0_front = world::select_spectator_sprite_uv(0u, false, 0.0f);
  check(m0_front.u0 > 1.0f / 32.0f && m0_front.u1 < 2.0f / 32.0f, "m0 stand front col 1");
  check(m0_front.v0 > 0.0f && m0_front.v1 < 1.0f / 6.0f, "m0 stand front row 0");

  // Model 0 Standing Back (cell 0 -> col 0, row 0).
  const auto m0_back = world::select_spectator_sprite_uv(0u, false, 3.14159f);
  check(m0_back.u0 > 0.0f && m0_back.u1 < 1.0f / 32.0f, "m0 stand back col 0");

  // Model 0 Standing Side opposite hemisphere flips U.
  const auto m0_left = world::select_spectator_sprite_uv(0u, false, +1.57f);
  const auto m0_right = world::select_spectator_sprite_uv(0u, false, -1.57f);
  check(m0_left.u0 < m0_left.u1 && m0_right.u0 > m0_right.u1, "m0 stand side U mirror");

  // Model 19 Sitting Side (cell 19*9+8 = 179 -> col 19, row 5).
  const auto m19_sit = world::select_spectator_sprite_uv(19u, true, +1.57f);
  check(m19_sit.u0 > 19.0f / 32.0f && m19_sit.u1 < 20.0f / 32.0f, "m19 sit side col 19");
  check(m19_sit.v0 > 5.0f / 6.0f && m19_sit.v1 < 1.0f, "m19 sit side row 5");
}

void test_live_spectators_zip() {
  const char* run_env = std::getenv("SHIFT_RUN_COLORADO_CENSUS");
  if (!run_env || std::string(run_env) != "1") return;
  const std::filesystem::path zip_path = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media\Spectators.zip)";
  if (!std::filesystem::exists(zip_path)) return;

  std::string err;
  auto ar = fh1::Archive::open(zip_path, &err);
  check(ar != nullptr, "open Spectators.zip");
  if (!ar) return;

  int decoded_clips = 0;
  bool decoded_shadow = false;
  for (const auto& m : ar->members()) {
    std::string lo = m.name;
    for (char& c : lo) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (lo.ends_with(".anim.bin")) {
      const auto rd = ar->read(m);
      check(rd.ok(), "read anim.bin");
      world::CrowdAnimTrackData tr{};
      check(world::decode_spectator_anim_tracks(rd.data, tr), "decode QUAT_BITSTREAM");
      check(tr.valid() && (tr.num_bones == 19u || tr.num_bones == 15u), "valid bone count");
      world::SpectatorSkinBone bones[24]{};
      check(world::evaluate_spectator_clip_fk(tr, tr.duration_sec * 0.5f, 0.0f, bones, 24u), "eval FK mid-clip");
      for (uint16_t b = 0; b < tr.num_bones; ++b) {
        check(std::isfinite(bones[b].t[0]) && std::isfinite(bones[b].t[1]) && std::isfinite(bones[b].t[2]),
              "finite bone translation");
      }
      ++decoded_clips;
    } else if (lo == "shadow.dds") {
      const auto rd = ar->read(m);
      uint32_t sw = 0, sh = 0;
      std::vector<uint8_t> rgba;
      check(rd.ok() && world::decode_dds_dxt5_rgba(rd.data, sw, sh, rgba), "decode shadow.dds");
      check(sw == 64u && sh == 64u && rgba.size() == 64u * 64u * 4u, "shadow.dds 64x64");
      const uint8_t center_a = rgba[(32u * 64u + 32u) * 4u + 3u];
      const uint8_t corner_a = rgba[3u];
      check(center_a > 100u && corner_a < 10u, "shadow.dds radial alpha");
      decoded_shadow = true;
    }
  }
  std::cout << "Decoded " << decoded_clips << " .anim.bin clips, shadow=" << decoded_shadow << "\n";
  check(decoded_clips == 56, "all 56 .anim.bin clips decoded");
  check(decoded_shadow, "shadow.dds decoded");
}

}  // namespace

int main() {
  test_sprites_uv_grid();
  test_live_spectators_zip();
  if (g_fails != 0) {
    std::cerr << g_fails << " failures\n";
    return 1;
  }
  std::cout << "crowd_anim_tests PASS\n";
  return 0;
}
