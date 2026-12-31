// Unit + negative-control parity tests for retail FH1 CUIMapRenderer CUSTOM_MAP rendering.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_custom_map.h"
#include "screens/map/driving_minimap.h"
#include "screens/map/map_profile.h"
#include "traffic/nav.h"
#include "traffic/roads.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_text_file(const char* rel_path) {
  const std::string full = std::string(SHIFT_SOURCE_DIR) + "/" + rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// Synthetic 512x512 8x8 atlas with unique spatial RGB patterns per cell so any solid-circle
// fallback or swapped atlas cell fails immediately.
shift::forzatech_render::CustomMapIconAtlas make_synthetic_atlas() {
  shift::forzatech_render::CustomMapIconAtlas atlas;
  atlas.width = 512u;
  atlas.height = 512u;
  atlas.rgba.assign(size_t(512u) * 512u * 4u, 0u);
  auto paint_cell = [&](int col, int row, auto&& fn) {
    for (int ly = 0; ly < 64; ++ly) {
      for (int lx = 0; lx < 64; ++lx) {
        uint8_t rgba[4] = {0, 0, 0, 0};
        fn(lx, ly, rgba);
        const size_t idx = (size_t(row * 64 + ly) * 512u + size_t(col * 64 + lx)) * 4u;
        atlas.rgba[idx + 0u] = rgba[0];
        atlas.rgba[idx + 1u] = rgba[1];
        atlas.rgba[idx + 2u] = rgba[2];
        atlas.rgba[idx + 3u] = rgba[3];
      }
    }
  };
  // (1,0): FH1 career race icon (white center bar + blue ring); note in retail FH2 (1,0) is ORANGE.
  paint_cell(1, 0, [](int lx, int ly, uint8_t out[4]) {
    if (lx >= 18 && lx <= 45 && ly >= 26 && ly <= 37) {
      out[0] = 240u, out[1] = 240u, out[2] = 240u, out[3] = 255u;
    } else if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 22.0f) {
      out[0] = 20u, out[1] = 140u, out[2] = 245u, out[3] = 255u;
    }
  });
  // (3,0): FH2 career race (blue checkered flag) & (4,0): FH2 street race (blue two-cars).
  paint_cell(3, 0, [](int lx, int ly, uint8_t out[4]) {
    if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 22.0f) {
      out[0] = 29u, out[1] = 165u, out[2] = 246u, out[3] = 255u;
    }
  });
  paint_cell(4, 0, [](int lx, int ly, uint8_t out[4]) {
    if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 22.0f) {
      out[0] = 33u, out[1] = 166u, out[2] = 247u, out[3] = 255u;
    }
  });
  // (1,1): FH2 bucket_list_slot - distinct green card.
  paint_cell(1, 1, [](int lx, int ly, uint8_t out[4]) {
    if (lx >= 16 && lx <= 47 && ly >= 16 && ly <= 47) {
      out[0] = 104u, out[1] = 166u, out[2] = 36u, out[3] = 255u;
    }
  });
  // (0,0): Wristband ring - hollow white ring at radius 18..25 (tinted by color_rgba).
  paint_cell(0, 0, [](int lx, int ly, uint8_t out[4]) {
    const float d = std::hypot(float(lx) - 31.5f, float(ly) - 31.5f);
    if (d >= 18.0f && d <= 25.0f) {
      out[0] = 255u, out[1] = 255u, out[2] = 255u, out[3] = 255u;
    }
  });
  // (3,4): NEW badge - distinct bright cyan rectangle across top-center.
  paint_cell(3, 4, [](int lx, int ly, uint8_t out[4]) {
    if (lx >= 16 && lx <= 48 && ly >= 24 && ly <= 40) {
      out[0] = 20u, out[1] = 240u, out[2] = 250u, out[3] = 255u;
    }
  });
  // (5,1): Completion wreath - gold bottom arc.
  paint_cell(5, 1, [](int lx, int ly, uint8_t out[4]) {
    if (ly >= 44 && ly <= 54 && lx >= 16 && lx <= 48) {
      out[0] = 250u, out[1] = 210u, out[2] = 30u, out[3] = 255u;
    }
  });
  // (5,3): Traffic vehicle dot - small magenta dot at center.
  paint_cell(5, 3, [](int lx, int ly, uint8_t out[4]) {
    if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 7.0f) {
      out[0] = 220u, out[1] = 80u, out[2] = 210u, out[3] = 255u;
    }
  });
  // (2,3) & (3,3): Player local arrow base + top - white upward triangle inside cell.
  paint_cell(2, 3, [](int lx, int ly, uint8_t out[4]) {
    if (ly >= 12 && ly <= 52 && std::abs(lx - 32) <= (ly - 12) / 2) {
      out[0] = 220u, out[1] = 220u, out[2] = 220u, out[3] = 255u;
    }
  });
  paint_cell(3, 3, [](int lx, int ly, uint8_t out[4]) {
    if (ly >= 16 && ly <= 48 && std::abs(lx - 32) <= (ly - 16) / 3) {
      out[0] = 255u, out[1] = 255u, out[2] = 255u, out[3] = 255u;
    }
  });
  return atlas;
}

void test_retail_perspective_formulas() {
  using namespace shift::forzatech_render;
  // Exact values measured from live FH1FRM01 custom_map draws #3433..#3461 at dim=256.
  check(std::fabs(custom_map_billboard_size_px(256u, 350.06, 45.0f) - 75.08f) < 0.05f,
        "Q18 race billboard size matches retail 75.08px");
  check(std::fabs(custom_map_billboard_size_px(256u, 440.98, 45.0f) - 65.30f) < 0.05f,
        "Q00 traffic billboard size matches retail 65.30px");
  check(std::fabs(custom_map_billboard_size_px(256u, 733.48, 45.0f) - 50.29f) < 0.05f,
        "Q15 outpost billboard size matches retail 50.29px");
  check(std::fabs(custom_map_billboard_size_px(256u, 936.22, 45.0f) - 45.39f) < 0.05f,
        "Q19 showcase billboard size matches retail 45.39px");
  check(std::fabs(custom_map_billboard_size_px(256u, 534.01, 20.0f) - 26.11f) < 0.05f,
        "Q07 flyer billboard size matches retail 26.11px");
  check(std::fabs(custom_map_new_badge_offset_y_px(75.08f, 45.0f, 37.0f) - (-30.87f)) < 0.05f,
        "Q16 NEW badge offset matches retail -30.87px");
  check(std::fabs(custom_map_new_badge_offset_y_px(45.39f, 45.0f, 37.0f) - (-18.66f)) < 0.05f,
        "Q17 NEW badge offset matches retail -18.66px");
}

void test_barn_find_ellipse_retail_alpha() {
  carview::MapProfileStyle style = carview::default_minimap_profile();
  style.barn_find_ellipse.valid = true;
  style.barn_find_ellipse.fill = {255u, 255u, 255u, 255u};
  style.barn_find_ellipse.alpha_mask = {0u, 0u, 0u, 51u};  // Retail MapProfileMinimap.xml ellipse_alpha a=51.

  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  const std::array<carview::MinimapEllipse, 1> ellipses{{{0.0, 100.0, 120.0f, 120.0f}}};
  std::vector<uint8_t> rgba;
  carview::raster_driving_minimap(rgba, 256u, proj, nullptr, {}, {}, style, ellipses);
  const auto p = proj.to_radar(proj.project(0.0, 100.0), 128.0f, 128.0f, 128.0f);
  const int cx = std::clamp(int(std::lround(p[0])), 0, 255);
  const int cy = std::clamp(int(std::lround(p[1])), 0, 255);
  const auto* px = &rgba[(size_t(cy) * 256u + size_t(cx)) * 4u];
  check(px[0] == 255u && px[1] == 255u && px[2] == 255u, "Barn Find ellipse RGB is white (255,255,255)");
  check(px[3] >= 40u && px[3] <= 62u, "Barn Find ellipse alpha matches retail ellipse_alpha ~51 (not 230)");

  // Negative control: empty ellipses must leave center transparent.
  std::vector<uint8_t> empty_rgba;
  carview::raster_driving_minimap(empty_rgba, 256u, proj, nullptr, {}, {}, style, {});
  const auto* epx = &empty_rgba[(size_t(cy) * 256u + size_t(cx)) * 4u];
  check(epx[3] == 0u, "NC2: omitting Barn Find ellipses leaves center transparent");
}

void test_sprites_and_negative_controls() {
  using namespace shift::forzatech_render;
  const CustomMapIconAtlas atlas = make_synthetic_atlas();
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  const uint32_t dim = 256u;
  const std::array<CustomMapBlip, 2> blips{{
      // Career race event ahead-right with green wristband ring + NEW badge.
      {40.0, 80.0, 0xFC28DE66u, 3u, 7u, 1u, 0u},
      // Traffic car ahead-left.
      {-50.0, 60.0, 0u, 0u, 0u, 0u, 0u},
  }};
  std::vector<uint8_t> rgba(size_t(dim) * dim * 4u, 0u);
  const auto stats = render_custom_map_sprites_rgba(rgba, dim, proj, atlas, blips, true);
  check(stats.unresolved_atlas_sprites == 0u, "Zero unresolved atlas sprites with valid atlas");
  check(stats.blitted_sprites == 4u, "Blitted 4 sprites: traffic + NEW + race + ring");
  check(stats.player_arrow_blitted, "Player local ground-plane arrow blitted");

  // Verify race center (white bar), green ring around it (radius ~21/64 * sz), and cyan NEW badge above.
  const auto rmp = proj.project(40.0, 80.0);
  const auto rp = proj.to_radar(rmp, 128.0f, 128.0f, 128.0f);
  const double w0 = carview::kMinimapBaseRangeM * carview::kMinimapCotHalfFov;
  const float rsz = custom_map_billboard_size_px(dim, w0 / double(rmp.scale), 45.0f);
  const int rcx = int(std::lround(rp[0]));
  const int rcy = int(std::lround(rp[1]));
  const auto* center_px = &rgba[(size_t(rcy) * dim + size_t(rcx)) * 4u];
  check(center_px[0] > 200u && center_px[1] > 200u && center_px[2] > 200u, "Race center shows white (1,0) icon bar");

  // Sample ring at right side (~21/64 * rsz from center): must be tinted green (102, 222, 40).
  const int ring_x = std::clamp(int(std::lround(rp[0] + rsz * (21.5f / 64.0f))), 0, 255);
  const auto* ring_px = &rgba[(size_t(rcy) * dim + size_t(ring_x)) * 4u];
  check(ring_px[1] > 180u && ring_px[0] < 130u && ring_px[2] < 70u,
        "Race ring (0,0) tinted by wristband green color_rgba");

  // Sample NEW badge above race center: must show cyan (20, 240, 250).
  const int new_y = std::clamp(int(std::lround(rp[1] + custom_map_new_badge_offset_y_px(rsz, 45.0f, 37.0f))), 0, 255);
  const auto* new_px = &rgba[(size_t(new_y) * dim + size_t(rcx)) * 4u];
  check(new_px[1] > 180u && new_px[2] > 180u && new_px[0] < 60u,
        "NEW badge (3,4) blitted above race icon at retail offset_z=37");

  // Verify player arrow at (128, 168) is perspective-foreshortened (wider than tall or ground-plane projected).
  int pa_min_x = 256, pa_max_x = -1, pa_min_y = 256, pa_max_y = -1;
  for (int y = 140; y < 200; ++y) {
    for (int x = 75; x < 185; ++x) {
      if (rgba[(size_t(y) * dim + size_t(x)) * 4u + 3u] > 100u) {
        pa_min_x = std::min(pa_min_x, x);
        pa_max_x = std::max(pa_max_x, x);
        pa_min_y = std::min(pa_min_y, y);
        pa_max_y = std::max(pa_max_y, y);
      }
    }
  }
  const int pa_w = pa_max_x - pa_min_x + 1;
  const int pa_h = pa_max_y - pa_min_y + 1;
  check(pa_w > pa_h && pa_w >= 20 && pa_h >= 10,
        "Player ground-plane arrow is perspective-foreshortened (wider than tall)");

  // NC3: clearing is_new removes the cyan NEW badge above the race icon.
  auto blips_no_new = blips;
  blips_no_new[0].is_new = 0u;
  std::vector<uint8_t> rgba_no_new(size_t(dim) * dim * 4u, 0u);
  (void)render_custom_map_sprites_rgba(rgba_no_new, dim, proj, atlas, blips_no_new, false);
  const auto* no_new_px = &rgba_no_new[(size_t(new_y) * dim + size_t(rcx)) * 4u];
  check(no_new_px[2] < 60u, "NC3: clearing is_new removes NEW badge pixels");

  // NC4: missing atlas fails loudly via unresolved_atlas_sprites instead of drawing circles.
  const CustomMapIconAtlas empty_atlas{};
  std::vector<uint8_t> empty_out(size_t(dim) * dim * 4u, 0u);
  const auto miss = render_custom_map_sprites_rgba(empty_out, dim, proj, empty_atlas, blips, true);
  check(miss.unresolved_atlas_sprites == 3u && miss.blitted_sprites == 0u && !miss.player_arrow_blitted,
        "NC4: missing atlas reports unresolved_atlas_sprites loudly with zero silent fallback");
}

void test_bridge_and_hud_wiring_contract() {
  const std::string hud_src = read_text_file("libs/forzatech_render/src/forzatech_hud.cpp");
  const std::string bridge_src = read_text_file("libs/forzatech_render/src/forzatech_ui4_custom_bridge.cpp");
  check(!hud_src.empty() && !bridge_src.empty(), "Loaded forzatech_hud.cpp and forzatech_ui4_custom_bridge.cpp");
  check(hud_src.find("empty_ellipses") == std::string::npos,
        "forzatech_hud.cpp must not pass empty_ellipses in render_custom_map_rgba");
  check(hud_src.find("draw_disc_rgba") == std::string::npos,
        "NC1: forzatech_hud.cpp must not use solid-circle draw_disc_rgba fallback");
  check(hud_src.find("render_custom_map_sprites_rgba") != std::string::npos,
        "forzatech_hud.cpp routes CUSTOM_MAP icons through render_custom_map_sprites_rgba");
  check(bridge_src.find("barn_find_zones") != std::string::npos,
        "forzatech_ui4_custom_bridge.cpp forwards hud_state_->barn_find_zones");
  check(bridge_src.find("b.is_new") != std::string::npos && bridge_src.find("b.is_completed") != std::string::npos,
        "forzatech_ui4_custom_bridge.cpp forwards blip is_new and is_completed flags");
}

void test_fh2_atlas_separation_and_fh1_focus_contracts() {
  using namespace shift::forzatech_render;
  CustomMapIconAtlas small_atlas = make_synthetic_atlas();
  // Mirror retail FH2 MapIconSheetSmall.xds where (1,0) & (2,1) are ORANGE [251,95,40] while (3,0) & (4,0) are BLUE!
  // Any regression mapping FH2 race/street icons back to (1,0)/(2,1) immediately fails B > R below.
  for (int cell_row : {0, 1}) {
    const int cell_col = (cell_row == 0) ? 1 : 2;
    for (int ly = 0; ly < 64; ++ly) {
      for (int lx = 0; lx < 64; ++lx) {
        const size_t idx = (size_t(cell_row * 64 + ly) * 512u + size_t(cell_col * 64 + lx)) * 4u;
        if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 22.0f) {
          small_atlas.rgba[idx + 0u] = 251u;
          small_atlas.rgba[idx + 1u] = 95u;
          small_atlas.rgba[idx + 2u] = 40u;
          small_atlas.rgba[idx + 3u] = 255u;
        }
      }
    }
  }
  CustomMapIconAtlas large_atlas{};
  large_atlas.width = 512u;
  large_atlas.height = 512u;
  large_atlas.rgba.assign(size_t(512u) * 512u * 4u, 0u);
  // Paint FH2 destinationarea 1x2 tall pink (H) pin at (5,0) w=1 h=2 in large_atlas.
  for (int y = 0; y < 128; ++y) {
    for (int x = 5 * 64; x < 6 * 64; ++x) {
      const size_t idx = (size_t(y) * 512u + size_t(x)) * 4u;
      large_atlas.rgba[idx + 0u] = 245u;
      large_atlas.rgba[idx + 1u] = 30u;
      large_atlas.rgba[idx + 2u] = 140u;
      large_atlas.rgba[idx + 3u] = 255u;
    }
  }

  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  const uint32_t dim = 256u;
  const std::array<CustomMapBlip, 4> fh2_blips{{
      {0.0, 40.0, 0xFF28E0FFu, 3u, 7u, 0u, 0u},     // FH2 career race -> BLUE (3,0), NOT orange (1,0)!
      {-55.0, 55.0, 0xFF40D8FFu, 3u, 7u, 0u, 0u},   // FH2 bucket list -> GREEN (1,1)
      {95.0, 55.0, 0xFFFF2A9Du, 3u, 0u, 0u, 0u},    // FH2 Horizon Hub pink (H) 1x2 pin in large_atlas
      {-10.0, 125.0, 0xFF28E0FFu, 3u, 8u, 0u, 0u},  // FH2 street race -> BLUE (4,0), NOT orange (2,1)!
  }};
  std::vector<uint8_t> rgba(size_t(dim) * dim * 4u, 0u);
  const auto st = render_custom_map_sprites_rgba(rgba, dim, proj, small_atlas, fh2_blips, false, CustomMapTitle::kFh2,
                                                 &large_atlas);
  check(st.unresolved_atlas_sprites == 0u && st.blitted_sprites == 4u,
        "FH2 CUSTOM_MAP blits 4 sprites (NO FH1 wristband ring sprite on incomplete race!)");

  // Verify FH2 career race (7) & street race (8) output retail BLUE (B > 200, R < 60), NOT orange (1,0)/(2,1)!
  const double w0 = carview::kMinimapBaseRangeM * carview::kMinimapCotHalfFov;
  const auto rmp = proj.project(0.0, 40.0);
  const auto rp = proj.to_radar(rmp, 128.0f, 128.0f, 128.0f);
  const int rcx = std::clamp(int(std::lround(rp[0])), 0, 255);
  const int rcy = std::clamp(int(std::lround(rp[1])), 0, 255);
  const auto* fh2_race_px = &rgba[(size_t(rcy) * dim + size_t(rcx)) * 4u];
  check(fh2_race_px[2] > 200u && fh2_race_px[0] < 60u && fh2_race_px[2] > fh2_race_px[0] + 150u,
        "FH2 career race (7) renders retail BLUE (3,0), NOT orange (1,0)");
  const auto smp = proj.project(-10.0, 125.0);
  const auto sp = proj.to_radar(smp, 128.0f, 128.0f, 128.0f);
  const auto* fh2_street_px = &rgba[(size_t(std::clamp(int(std::lround(sp[1])), 0, 255)) * dim +
                                     size_t(std::clamp(int(std::lround(sp[0])), 0, 255))) *
                                    4u];
  check(fh2_street_px[2] > 200u && fh2_street_px[0] < 60u && fh2_street_px[2] > fh2_street_px[0] + 150u,
        "FH2 street race (8) renders retail BLUE (4,0), NOT orange (2,1)");

  // Negative control: same (1,0)-orange atlas under CustomMapTitle::kFh1 still selects (1,0) (FH1 unaffected!).
  std::vector<uint8_t> fh1_nc(size_t(dim) * dim * 4u, 0u);
  const std::array<CustomMapBlip, 1> fh1_race{{{0.0, 40.0, 0xFC28DE66u, 3u, 7u, 0u, 0u}}};
  (void)render_custom_map_sprites_rgba(fh1_nc, dim, proj, small_atlas, fh1_race, false, CustomMapTitle::kFh1);
  const auto* fh1_nc_px = &fh1_nc[(size_t(rcy) * dim + size_t(rcx)) * 4u];
  check(fh1_nc_px[0] > 200u && fh1_nc_px[2] < 80u,
        "FH2 NC: CustomMapTitle::kFh1 still selects (1,0) cleanly (FH1 icon mapping unaffected)");

  // Contract: XDS kGamma textures (MapIconSheet*.xds) undergo Xenos 4-segment PWL sRGB->linear so
  // ui4_ff.frag sqrt() reproduces retail deep magenta-pink (H) & rich blue instead of washed-out pastel.
  const std::string cmap_src = read_text_file("libs/forzatech_render/src/forzatech_custom_map.cpp");
  check(cmap_src.find("if (decoded.header.gamma)") != std::string::npos &&
            cmap_src.find("xenos_pwl_srgb_u8_to_linear_u8") != std::string::npos,
        "forzatech_custom_map.cpp linearizes XDS TextureSign::kGamma atlases via Xenos PWL");

  // Verify FH2 pink (H) 1x2 pin blitted above hub anchor (offset_z=62).
  const auto hmp = proj.project(95.0, 55.0);
  const auto hp = proj.to_radar(hmp, 128.0f, 128.0f, 128.0f);
  const float hsz = custom_map_billboard_size_px(dim, w0 / double(hmp.scale), 45.0f);
  const int hcx = std::clamp(int(std::lround(hp[0])), 0, 255);
  const int hcy = std::clamp(int(std::lround(hp[1] + custom_map_new_badge_offset_y_px(hsz, 45.0f, 62.0f))), 0, 255);
  const auto* hub_px = &rgba[(size_t(hcy) * dim + size_t(hcx)) * 4u];
  check(hub_px[0] > 200u && hub_px[2] > 100u && hub_px[1] < 80u,
        "FH2 Horizon Hub (0) blits 1x2 pink (H) pin from large MapIconSheet at offset_z=62");

  // Negative control: FH2 hub with missing large_atlas fails loudly via unresolved_atlas_sprites.
  std::vector<uint8_t> miss_rgba(size_t(dim) * dim * 4u, 0u);
  const auto miss_st = render_custom_map_sprites_rgba(miss_rgba, dim, proj, small_atlas, fh2_blips, false,
                                                      CustomMapTitle::kFh2, nullptr);
  check(miss_st.unresolved_atlas_sprites == 1u && miss_st.blitted_sprites == 3u,
        "FH2 NC: missing large_atlas counts unresolved_atlas_sprites=1 for pink (H) pin");

  // FH1 driving minimap focus contract: raw_w=256 uses player world_pos (NOT CMapCamera+16 look-ahead focus_xyz!),
  // keeping an event at player_pos (e.g. The Gauntlet) centered under the player arrow instead of pushed off-bottom.
  const std::array<float, 3> player_pos{1999.3f, 145.3f, 962.7f};
  const float cam_lookahead[3]{2035.0f, 145.3f, 995.0f};
  const auto mini_focus = resolve_ui4_map_focus_xz(256.0f, player_pos, cam_lookahead);
  check(std::fabs(mini_focus[0] - 1999.3) < 0.05 && std::fabs(mini_focus[1] - 962.7) < 0.05,
        "FH1 driving minimap (256px) anchors at player world_pos instead of CMapCamera+16 look-ahead");
  const auto world_focus = resolve_ui4_map_focus_xz(1280.0f, player_pos, cam_lookahead);
  check(std::fabs(world_focus[0] - 2035.0) < 0.05 && std::fabs(world_focus[1] - 995.0) < 0.05,
        "FH1 NC: fullscreen World Map (1280px) honors ext->focus_xyz");
}

traffic::Roads make_synthetic_roads(
    const std::vector<std::pair<std::string, std::vector<std::array<double, 2>>>>& defs) {
  traffic::NavMap nav{};
  nav.keys.push_back("road_type");
  for (const auto& [rtype, pts] : defs) {
    if (pts.size() < 2u) continue;
    const uint32_t val_idx = uint32_t(nav.values.size());
    nav.values.push_back(rtype);
    const uint32_t tag_first = uint32_t(nav.tags.size());
    nav.tags.push_back({0u, val_idx});
    const uint32_t node_first = uint32_t(nav.way_nodes.size());
    for (const auto& p : pts) {
      const uint32_t nid = uint32_t(nav.nodes.size());
      traffic::NavNode nd{};
      nd.id = nid;
      nd.x = float(p[0]);
      nd.y = 0.0f;
      nd.z = float(p[1]);
      nav.nodes.push_back(nd);
      nav.way_nodes.push_back(nid);
    }
    traffic::NavWay way{};
    way.node_count = uint32_t(pts.size());
    way.node_first = node_first;
    way.tag_count = 1u;
    way.tag_first = tag_first;
    nav.ways.push_back(way);
  }
  traffic::Roads roads;
  roads.build(nav);
  return roads;
}

void test_fh1_2pass_roads_and_capsule_profile() {
  // Parallel divided-highway carriageways (road_type="b" and "a", 24 m apart) intersecting a vertical road.
  // With Size=14 (fill half-width 14 m, casing half-width 28 m), their casings overlap each other's fill:
  // strict 2-pass rendering (ALL Pass 1 casings BEFORE ALL Pass 2 fills) must leave ZERO dark seam!
  const traffic::Roads roads = make_synthetic_roads({
      {"b", {{-140.0, 90.0}, {140.0, 90.0}}},
      {"a", {{-140.0, 114.0}, {140.0, 114.0}}},
      {"b", {{0.0, -40.0}, {0.0, 140.0}}},
  });
  // Deliberately interleave a_fade AFTER b_fill to prove raster_driving_minimap enforces strict 2-pass ordering!
  carview::MapProfileStyle interleaved{};
  interleaved.roads = {
      {"b", 90, 14.0f, true, {0, 0, 0, 128}},
      {"b", 110, 14.0f, false, {255, 255, 255, 255}},
      {"a", 120, 14.0f, true, {0, 0, 0, 128}},
      {"a", 130, 14.0f, false, {255, 255, 255, 255}},
  };
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  std::vector<uint8_t> rgba;
  carview::raster_driving_minimap(rgba, 256u, proj, &roads, {}, {}, interleaved, {}, /*apply_radial_feather=*/false);

  // Check solid white across the entire divided-highway band (z=90..114 -> touching/overlapping ±14m fills!).
  const auto p_mid = proj.to_radar(proj.project(40.0, 102.0), 128.0f, 128.0f, 128.0f);
  const auto p_b = proj.to_radar(proj.project(40.0, 90.0), 128.0f, 128.0f, 128.0f);
  const auto p_a = proj.to_radar(proj.project(40.0, 114.0), 128.0f, 128.0f, 128.0f);
  auto px_at = [&](float fx, float fy) {
    const int x = std::clamp(int(std::lround(fx)), 0, 255);
    const int y = std::clamp(int(std::lround(fy)), 0, 255);
    return &rgba[(size_t(y) * 256u + size_t(x)) * 4u];
  };
  const auto* pb = px_at(p_b[0], p_b[1]);
  const auto* pm = px_at(p_mid[0], p_mid[1]);
  const auto* pa = px_at(p_a[0], p_a[1]);
  check(pb[0] >= 245u && pb[3] >= 245u, "2-pass: carriageway B center is solid white (no later casing overwrite)");
  check(pm[0] >= 245u && pm[3] >= 245u, "2-pass: divided highway midline has ZERO dark casing gap");
  check(pa[0] >= 245u && pa[3] >= 245u, "2-pass: carriageway A center is solid white");

  // Verify exact Pass 1 outer shadow profile (PS=7006f51743: soft 0x80000000 casing over |v|=0.5..1.0 = 14..28 m)
  // and exact Pass 2 crisp clip (PS=2c79ce39a3: |v|<=0.5 = ±14 m -> ~20 px wide at player forward=0).
  const auto p_core = proj.to_radar(proj.project(0.0, 0.0), 128.0f, 128.0f, 128.0f);
  const int cy = std::clamp(int(std::lround(p_core[1])), 0, 255);
  int white_cols = 0;
  for (int x = 80; x <= 176; ++x) {
    if (rgba[(size_t(cy) * 256u + size_t(x)) * 4u] > 200u) ++white_cols;
  }
  check(white_cols >= 18 && white_cols <= 22,
        "Pass 2 clip |v|<=0.5 gives retail ~20px width for Size=14m road at player");

  // Sample outer casing at lateral +19 m (|v|=19/28=0.679 -> outer=0.75*(2-1.357)=0.482 -> a~62) and +24 m (|v|=0.857 -> a~27).
  const auto p_sh1 = proj.to_radar(proj.project(19.0, 0.0), 128.0f, 128.0f, 128.0f);
  const auto p_sh2 = proj.to_radar(proj.project(24.0, 0.0), 128.0f, 128.0f, 128.0f);
  const auto p_out = proj.to_radar(proj.project(32.0, 0.0), 128.0f, 128.0f, 128.0f);
  const auto* sh1 = px_at(p_sh1[0], p_sh1[1]);
  const auto* sh2 = px_at(p_sh2[0], p_sh2[1]);
  const auto* out = px_at(p_out[0], p_out[1]);
  check(sh1[0] < 30u && sh1[3] >= 35u && sh1[3] <= 95u,
        "Pass 1 soft casing at |v|=0.68 has dark RGB and retail shadow alpha");
  check(sh2[0] < 30u && sh2[3] > 5u && sh2[3] < sh1[3],
        "Pass 1 soft casing fades monotonically from |v|=0.68 to |v|=0.86");
  check(out[3] == 0u, "Pass 1 casing terminates cleanly outside |v|>1.0 (>28m)");

  // Negative control: removing fade symbolizers removes outer shadow while keeping crisp 20px white core.
  carview::MapProfileStyle no_fade{};
  no_fade.roads = {{"b", 110, 14.0f, false, {255, 255, 255, 255}}};
  std::vector<uint8_t> nf_rgba;
  carview::raster_driving_minimap(nf_rgba, 256u, proj, &roads, {}, {}, no_fade, {}, /*apply_radial_feather=*/false);
  const int sx1 = std::clamp(int(std::lround(p_sh1[0])), 0, 255);
  const int sy1 = std::clamp(int(std::lround(p_sh1[1])), 0, 255);
  check(nf_rgba[(size_t(sy1) * 256u + size_t(sx1)) * 4u + 3u] == 0u,
        "NC5: omitting fade symbolizer removes Pass 1 outer casing at |v|=0.68");
}

void test_fh1_3d_perspective_horizon_foreshortening() {
  // Horizontal Size=14m roads at forward=400m (exact 3D vertical height = 2.26 px) and forward=850m (0.89 px),
  // plus a near vertical road under the player (exact 3D horizontal width = 19.94 px).
  const traffic::Roads roads = make_synthetic_roads({
      {"b", {{-400.0, 400.0}, {400.0, 400.0}}},
      {"b", {{-700.0, 850.0}, {700.0, 850.0}}},
      {"b", {{0.0, -30.0}, {0.0, 80.0}}},
  });
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  std::vector<uint8_t> rgba;
  carview::raster_driving_minimap(rgba, 256u, proj, &roads, {}, {}, carview::default_minimap_profile(), {},
                                  /*apply_radial_feather=*/false);

  const auto p400 = proj.to_radar(proj.project(0.0, 400.0), 128.0f, 128.0f, 128.0f);
  const int y400 = std::clamp(int(std::lround(p400[1])), 0, 255);
  int rows400 = 0;
  for (int y = std::max(0, y400 - 12); y <= std::min(255, y400 + 12); ++y) {
    if (rgba[(size_t(y) * 256u + 128u) * 4u] > 160u) ++rows400;
  }
  check(rows400 >= 1 && rows400 <= 4,
        "3D perspective foreshortening: forward=400m horizontal road is ~2-3px tall (NOT ~10px isotropic)");

  const auto p850 = proj.to_radar(proj.project(0.0, 850.0), 128.0f, 128.0f, 128.0f);
  const int y850 = std::clamp(int(std::lround(p850[1])), 0, 255);
  int rows850 = 0;
  uint8_t max850_r = 0u;
  uint8_t max850_a = 0u;
  for (int y = std::max(0, y850 - 8); y <= std::min(255, y850 + 8); ++y) {
    const uint8_t r = rgba[(size_t(y) * 256u + 128u) * 4u];
    const uint8_t a = rgba[(size_t(y) * 256u + 128u) * 4u + 3u];
    max850_r = std::max(max850_r, r);
    max850_a = std::max(max850_a, a);
    if (r > 160u && a > 120u) ++rows850;
  }
  // At forward=850m (w_clip=1144m), retail PS=2c79ce39a3 strip height is 1.80px -> clamp_aa~0.45 -> r=a~109, 1-2px arc.
  check(max850_r >= 70u && max850_a >= 70u && rows850 <= 3,
        "3D perspective foreshortening: forward=850m far-horizon road renders as thin ~1-2px arc");

  // Negative control: near vertical road retains full ~20px width (proving we did not globally shrink widths).
  const auto p0 = proj.to_radar(proj.project(0.0, 0.0), 128.0f, 128.0f, 128.0f);
  const int y0 = std::clamp(int(std::lround(p0[1])), 0, 255);
  int near_cols = 0;
  for (int x = 96; x <= 160; ++x) {
    if (rgba[(size_t(y0) * 256u + size_t(x)) * 4u] > 200u) ++near_cols;
  }
  check(near_cols >= 18 && near_cols <= 22, "NC6: near vertical road retains full retail ~20px width at player anchor");
}

void test_fh1_ellipse_pass1_xenos_blend() {
  // Verify Pass 1 casing over Barn Find ellipse (255,255,255,51) uses Xenos direct RGB lerp (light/mid grey ~150..220),
  // NOT Porter-Duff OVER which crushes it to near-black (~60).
  const traffic::Roads roads = make_synthetic_roads({
      {"b", {{0.0, -40.0}, {0.0, 140.0}}},
  });
  carview::MapProfileStyle style = carview::default_minimap_profile();
  style.barn_find_ellipse.valid = true;
  style.barn_find_ellipse.fill = {255u, 255u, 255u, 255u};
  style.barn_find_ellipse.alpha_mask = {0u, 0u, 0u, 51u};
  const std::array<carview::MinimapEllipse, 1> ellipses{{{0.0, 40.0, 120.0f, 120.0f}}};
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  std::vector<uint8_t> rgba;
  carview::raster_driving_minimap(rgba, 256u, proj, &roads, {}, {}, style, ellipses, /*apply_radial_feather=*/false);

  const auto p_sh = proj.to_radar(proj.project(18.0, 40.0), 128.0f, 128.0f, 128.0f);
  const int sx = std::clamp(int(std::lround(p_sh[0])), 0, 255);
  const int sy = std::clamp(int(std::lround(p_sh[1])), 0, 255);
  const auto* sh = &rgba[(size_t(sy) * 256u + size_t(sx)) * 4u];
  check(sh[0] >= 120u && sh[0] <= 235u && sh[3] >= 51u && sh[3] <= 120u,
        "Pass 1 casing over Barn Find ellipse uses Xenos RGB lerp (soft grey ~175, not Porter-Duff ~60)");

  // Verify linearize_for_ui4_gamma2 reproduces exact retail freeroam.fh1frame linear vertex colors
  // (dirt 0xFFFA8748 = (250,135,72), freeway 0xFF91771F = (145,119,31)) while false keeps sRGB.
  const traffic::Roads color_roads = make_synthetic_roads({
      {"dirt", {{-40.0, -20.0}, {-40.0, 80.0}}},
      {"freeway", {{40.0, -20.0}, {40.0, 80.0}}},
  });
  std::vector<uint8_t> lin_rgba, srgb_rgba;
  carview::raster_driving_minimap(lin_rgba, 256u, proj, &color_roads, {}, {}, style, {}, false, true);
  carview::raster_driving_minimap(srgb_rgba, 256u, proj, &color_roads, {}, {}, style, {}, false, false);
  const auto pd = proj.to_radar(proj.project(-40.0, 0.0), 128.0f, 128.0f, 128.0f);
  const auto pf = proj.to_radar(proj.project(40.0, 0.0), 128.0f, 128.0f, 128.0f);
  const size_t id_d = (size_t(std::lround(pd[1])) * 256u + size_t(std::lround(pd[0]))) * 4u;
  const size_t id_f = (size_t(std::lround(pf[1])) * 256u + size_t(std::lround(pf[0]))) * 4u;
  check(std::abs(int(lin_rgba[id_d + 0u]) - 250) <= 3 && std::abs(int(lin_rgba[id_d + 1u]) - 135) <= 3 &&
            std::abs(int(lin_rgba[id_d + 2u]) - 72) <= 3,
        "UI4 gamma2 linearize matches retail dirt road linear RGB (250,135,72)");
  check(std::abs(int(lin_rgba[id_f + 0u]) - 145) <= 3 && std::abs(int(lin_rgba[id_f + 1u]) - 119) <= 3 &&
            std::abs(int(lin_rgba[id_f + 2u]) - 31) <= 3,
        "UI4 gamma2 linearize matches retail freeway road linear RGB (145,119,31)");
  check(std::abs(int(srgb_rgba[id_f + 0u]) - 199) <= 2 && std::abs(int(srgb_rgba[id_f + 1u]) - 182) <= 2 &&
            std::abs(int(srgb_rgba[id_f + 2u]) - 99) <= 2,
        "NC7: linearize_for_ui4_gamma2=false preserves exact sRGB freeway color (199,182,99)");
}

void test_race_minimap_purple_rival_and_linear_upload_contract() {
  using namespace shift::forzatech_render;
  CustomMapIconAtlas atlas{};
  atlas.width = 512u;
  atlas.height = 512u;
  atlas.rgba.assign(size_t(512u) * 512u * 4u, 0u);
  // Paint solid white dot in cell (5,3) so vehicle tint color passes straight through.
  for (int ly = 0; ly < 64; ++ly) {
    for (int lx = 0; lx < 64; ++lx) {
      if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 18.0f) {
        const size_t idx = (size_t(3 * 64 + ly) * 512u + size_t(5 * 64 + lx)) * 4u;
        atlas.rgba[idx + 0u] = atlas.rgba[idx + 1u] = atlas.rgba[idx + 2u] = atlas.rgba[idx + 3u] = 255u;
      }
    }
  }
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  const std::array<CustomMapBlip, 1> rival{{{0.0, 40.0, 0xFF6400F9u, 1u, 0u, 0u, 0u}}};
  std::vector<uint8_t> rgba(size_t(256u) * 256u * 4u, 0u);
  (void)render_custom_map_sprites_rgba(rgba, 256u, proj, atlas, rival, false, CustomMapTitle::kFh1);
  const auto p = proj.to_radar(proj.project(0.0, 40.0), 128.0f, 128.0f, 128.0f);
  const auto* px = &rgba[(size_t(std::clamp(int(std::lround(p[1])), 0, 255)) * 256u +
                          size_t(std::clamp(int(std::lround(p[0])), 0, 255))) *
                         4u];
  // ABGR 0xFF6400F9u (R=249, G=0, B=100, Horizon Hot Pink #F90064) PWL-linearized -> high R (~235..245), G=0, low B.
  check(px[0] > 200u && px[2] > 15u && px[2] < 70u && px[1] < 10u && px[0] > px[2] * 3u,
        "Race rival blip 0xFF6400F9u renders PWL-linear Horizon Hot Pink (R >> B, not purple)");

  // Fallback (color_rgba==0, kind==1) must also be linear Horizon Hot Pink, not purple.
  const std::array<CustomMapBlip, 1> rival_fb{{{0.0, 40.0, 0u, 1u, 0u, 0u, 0u}}};
  std::vector<uint8_t> fb_rgba(size_t(256u) * 256u * 4u, 0u);
  (void)render_custom_map_sprites_rgba(fb_rgba, 256u, proj, atlas, rival_fb, false, CustomMapTitle::kFh1);
  const auto* fb = &fb_rgba[(size_t(std::clamp(int(std::lround(p[1])), 0, 255)) * 256u +
                             size_t(std::clamp(int(std::lround(p[0])), 0, 255))) *
                            4u];
  check(fb[0] > 200u && fb[2] < 70u && fb[1] < 10u,
        "Race rival blip fallback renders PWL-linear Horizon Hot Pink (not purple)");

  // Negative control: old swapped ARGB value 0xFFF90064u renders purple (B >> R), failing Hot Pink check loudly.
  const std::array<CustomMapBlip, 1> rival_nc{{{0.0, 40.0, 0xFFF90064u, 1u, 0u, 0u, 0u}}};
  std::vector<uint8_t> nc_rgba(size_t(256u) * 256u * 4u, 0u);
  (void)render_custom_map_sprites_rgba(nc_rgba, 256u, proj, atlas, rival_nc, false, CustomMapTitle::kFh1);
  const auto* nc = &nc_rgba[(size_t(std::clamp(int(std::lround(p[1])), 0, 255)) * 256u +
                             size_t(std::clamp(int(std::lround(p[0])), 0, 255))) *
                            4u];
  check(nc[2] > nc[0] * 3u, "NC8: swapped ARGB 0xFFF90064u produces purple (B >> R) instead of Hot Pink");

  // Contract: custom bridge uploads linear map with is_srgb=false, sRGB movie with is_srgb=true,
  // executor respects dynamic_textures_.is_srgb, and render_custom_map_rgba splits ahead race route.
  const std::string bridge_src = read_text_file("libs/forzatech_render/src/forzatech_ui4_custom_bridge.cpp");
  const std::string io_src = read_text_file("apps/carview/render/ui4_ff_executor_io.cpp");
  const std::string hud_src = read_text_file("libs/forzatech_render/src/forzatech_hud.cpp");
  check(bridge_src.find("/*is_srgb=*/false") != std::string::npos &&
            bridge_src.find("/*is_srgb=*/true") != std::string::npos &&
            bridge_src.find("place_ui4_map_into_canvas") == std::string::npos,
        "custom bridge tags map linear (is_srgb=false), movie sRGB (is_srgb=true), and drops dead canvas copy");
  check(io_src.find("const bool eff_srgb = has_dyn ? dyn_srgb : (ref.kind == 5u);") != std::string::npos ||
            io_src.find("const bool eff_srgb = has_dyn ? dyn_srgb : (ref.kind == 5u || ref.kind == 6u);") !=
                std::string::npos,
        "ui4_ff_executor_io honors dynamic_textures_.is_srgb (no double-linearization on bridge map)");
  check(hud_src.find("build_ahead_race_route(cached_race_route_, focus_x, focus_z, ahead_route)") != std::string::npos,
        "render_custom_map_rgba splits ahead race <Group name=\"route\"> segment");
}

int count_lit_pixels_near(const std::vector<uint8_t>& rgba, uint32_t dim, float cx, float cy, int radius) {
  int lit = 0;
  const int ix = int(std::lround(cx)), iy = int(std::lround(cy));
  for (int y = std::max(0, iy - radius); y <= std::min(int(dim) - 1, iy + radius); ++y) {
    for (int x = std::max(0, ix - radius); x <= std::min(int(dim) - 1, ix + radius); ++x) {
      if (rgba[(size_t(y) * dim + size_t(x)) * 4u + 3u] > 128u) ++lit;
    }
  }
  return lit;
}

void test_minimap_ai_and_traffic_dot_size_parity() {
  using namespace shift::forzatech_render;
  CustomMapIconAtlas atlas{};
  atlas.width = 512u;
  atlas.height = 512u;
  atlas.rgba.assign(size_t(512u) * 512u * 4u, 0u);
  // Paint solid dot in cell (5,3) matching retail MapIconSheetSmall.xds vehicle marker.
  for (int ly = 0; ly < 64; ++ly) {
    for (int lx = 0; lx < 64; ++lx) {
      if (std::hypot(float(lx) - 31.5f, float(ly) - 31.5f) <= 10.0f) {
        const size_t idx = (size_t(3 * 64 + ly) * 512u + size_t(5 * 64 + lx)) * 4u;
        atlas.rgba[idx + 0u] = atlas.rgba[idx + 1u] = atlas.rgba[idx + 2u] = atlas.rgba[idx + 3u] = 255u;
      }
    }
  }
  const carview::DrivingMinimapProjection proj(0.0, 0.0, 0.0, carview::kMinimapBaseRangeM);
  const auto p = proj.to_radar(proj.project(0.0, 60.0), 128.0f, 128.0f, 128.0f);
  auto measure_kind = [&](uint8_t kind, uint32_t col) {
    const std::array<CustomMapBlip, 1> single{{{0.0, 60.0, col, kind, 0u, 0u, 0u}}};
    std::vector<uint8_t> rgba(size_t(256u) * 256u * 4u, 0u);
    const auto st = render_custom_map_sprites_rgba(rgba, 256u, proj, atlas, single, false, CustomMapTitle::kFh1);
    check(st.blitted_sprites == 1u && st.unresolved_atlas_sprites == 0u,
          "Vehicle marker blits cleanly from cell (5,3)");
    return count_lit_pixels_near(rgba, 256u, p[0], p[1], 18);
  };
  const int n0 = measure_kind(0u, 0xFF646260u);  // festival traffic (kind=0)
  const int n1 = measure_kind(1u, 0xFF6400F9u);  // AI rival (kind=1)
  const int n2 = measure_kind(2u, 0xFF6400F9u);  // AI opponent (kind=2)
  check(n0 > 0 && n1 == n0 && n2 == n0,
        "AI rivals (kind=1,2) match traffic (kind=0) retail DynamicSize=45 pixel footprint");

  // Fallback legacy HUD source contract: kind=1,2 must NOT inflate 2x to 10.5f vs 5.5f.
  const std::string hud_src = read_text_file("libs/forzatech_render/src/forzatech_hud.cpp");
  const auto check_hud_sizing = [](const std::string& src) {
    return src.find("const float hs = 5.5f * s * sc;") != std::string::npos &&
           src.find("b.kind == 0u ? 5.5f : 10.5f") == std::string::npos;
  };
  check(check_hud_sizing(hud_src), "forzatech_hud.cpp uses uniform 5.5f dot size for traffic and AI rivals");
  check(!check_hud_sizing("const float hs = (b.kind == 0u ? 5.5f : 10.5f) * s * sc;"),
        "NC9: 2x oversized AI rival dot formula (10.5f) must fail contract");
}

}  // namespace

int main() {
  test_retail_perspective_formulas();
  test_barn_find_ellipse_retail_alpha();
  test_sprites_and_negative_controls();
  test_bridge_and_hud_wiring_contract();
  test_fh2_atlas_separation_and_fh1_focus_contracts();
  test_fh1_2pass_roads_and_capsule_profile();
  test_fh1_3d_perspective_horizon_foreshortening();
  test_fh1_ellipse_pass1_xenos_blend();
  test_race_minimap_purple_rival_and_linear_upload_contract();
  test_minimap_ai_and_traffic_dot_size_parity();
  if (g_failures == 0) {
    std::printf("custom_map_parity_tests: ALL PASS\n");
    return 0;
  }
  std::fprintf(stderr, "custom_map_parity_tests: %d FAILURES\n", g_failures);
  return 1;
}
