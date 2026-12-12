// Synthetic CI + optional live-ISO corpus tests for Pillar 5C:
//   - Upgraded Ui4GpuBridge (2-texture masked quads, rotated/tilted quads,
//     nested clip-rect stacks, text drop shadows + vertical alignment)
//   - MultiGameUi4Host (FH2-30/31, FM3-34/35 disc scene discovery via StreamingZipArchive,
//     screen parsing/cycling, live UiViewModel binding, GPU ui::List emission)
//   - MultiGameInputHost screen-selection bindings (Esc/Start, M/Back, F2)
//   - Optional --corpus mode (exits 77 when SHIFT_FH2_ISO & SHIFT_FM3_ISO are unset)
#include <SDL3/SDL.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "runtime/control_mapper.h"
#include "shift/ui/anark_runtime.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

#define CHECK(expr)                                                                            \
  do {                                                                                         \
    if (!(expr)) {                                                                             \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);                     \
      ++g_failures;                                                                            \
    }                                                                                          \
  } while (0)

// ---- Big-endian binary builder for synthetic FBF/BSG scenes ----

struct BeWriter {
  std::vector<uint8_t> buf;

  void u8(uint8_t v) { buf.push_back(v); }
  void u32(uint32_t v) {
    buf.push_back(uint8_t((v >> 24) & 0xFFu));
    buf.push_back(uint8_t((v >> 16) & 0xFFu));
    buf.push_back(uint8_t((v >> 8) & 0xFFu));
    buf.push_back(uint8_t(v & 0xFFu));
  }
  void f32(float f) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, 4);
    u32(bits);
  }
  void str(std::string_view s) {
    u32(uint32_t(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
  }
  void zeros(size_t n) { buf.insert(buf.end(), n, 0u); }
};

std::vector<uint8_t> make_synthetic_fbf(std::string_view label_text, std::string_view text_node_name) {
  BeWriter w;
  w.u32(1008u);  // FBF version
  w.u32(3u);     // 3 objects: kModel, kMaterial, kText

  // Object 0: kModel (kind=4, id=100)
  w.u32(4u);
  w.u32(100u);
  w.str("BgPanel");
  w.u32(0u);     // geometry index
  w.f32(0.0f);

  // Object 1: kMaterial (kind=5, id=101)
  w.u32(5u);
  w.u32(101u);
  w.str("BgMat");
  w.f32(0.12f);
  w.f32(0.18f);
  w.f32(0.28f);
  w.f32(0.92f);
  w.zeros(76u);
  w.u32(0u);  // alpha blend
  w.zeros(8u);

  // Object 2: kText (kind=1, id=200)
  w.u32(1u);
  w.u32(200u);
  w.str(text_node_name);
  w.u32(0u);            // text_flags
  w.str(label_text);    // text_default
  w.str("");            // text_style
  w.f32(0.30f);         // boxwidth fraction
  w.f32(0.12f);         // boxheight fraction
  w.str("horizon_d");   // font
  w.u32(28u);           // text_size
  w.u32(1u);            // horz_align = center
  w.u32(1u);            // vert_align = middle
  w.u32(2u);            // text_mode
  w.zeros(16u);         // spacing + scroll
  w.u8(0u);             // wrap_flag
  w.f32(-1.0f);         // text_width (v1008)
  w.u8(1u);             // text_has_effect
  w.u8(1u);             // text_has_shadow
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.8f);          // shadow RGBA
  w.f32(2.0f);
  w.f32(2.0f);          // shadow offset
  w.zeros(34u);         // effect tail
  return w.buf;
}

std::vector<uint8_t> make_synthetic_bsg() {
  BeWriter w;
  w.zeros(8u);
  const char tag[8] = {'F', 'G', 'B', 'k', 'r', 'a', 'n', 'A'};
  for (char c : tag) w.u8(uint8_t(c));
  w.zeros(20u);  // offsets 16..35
  w.u32(2u);     // nodes = 2
  w.u32(0u);     // pool = 0
  w.u32(2u * 96u);

  auto write_node = [&](uint32_t obj_id, float px, float py, float pz, float sx, float sy) {
    w.u32(0xFFFFFFFFu);  // parent = -1
    w.u32(obj_id);
    w.u32(0u);
    w.f32(px);
    w.f32(py);
    w.f32(pz);
    w.f32(0.0f);
    w.f32(0.0f);
    w.f32(0.0f);  // rotation
    w.f32(sx);
    w.f32(sy);
    w.f32(1.0f);  // scale
    w.f32(0.0f);
    w.f32(0.0f);
    w.f32(0.0f);  // pivot
    w.f32(-50.0f);
    w.f32(-50.0f);
    w.f32(0.0f);  // bounds_min
    w.f32(50.0f);
    w.f32(50.0f);
    w.f32(0.0f);  // bounds_max
    w.f32(1.0f);  // opacity
    w.u32(0u);
    w.u32(1u);    // drawable = true
  };

  write_node(100u, 0.0f, 0.0f, 0.0f, 4.0f, 2.0f);
  write_node(200u, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
  w.u32(0u);  // pool_bytes = 0
  return w.buf;
}

// ---- Minimal stored (method 0) ZIP builder for synthetic media/ui.zip ----

uint32_t compute_crc32(std::span<const uint8_t> data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (uint8_t b : data) {
    crc ^= uint32_t(b);
    for (int k = 0; k < 8; ++k) {
      crc = (crc & 1u) ? ((crc >> 1u) ^ 0xEDB88320u) : (crc >> 1u);
    }
  }
  return ~crc;
}

void push_u16_le(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
}

void push_u32_le(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t((v >> 16) & 0xFFu));
  out.push_back(uint8_t((v >> 24) & 0xFFu));
}

std::vector<uint8_t> make_stored_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
  std::vector<uint8_t> out;
  struct CdRec {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t offset = 0;
  };
  std::vector<CdRec> recs;
  recs.reserve(files.size());

  for (const auto& [name, data] : files) {
    CdRec r{};
    r.name = name;
    r.crc = compute_crc32(data);
    r.size = uint32_t(data.size());
    r.offset = uint32_t(out.size());
    recs.push_back(r);

    push_u32_le(out, 0x04034B50u);  // Local file header
    push_u16_le(out, 20u);          // version
    push_u16_le(out, 0u);           // flags
    push_u16_le(out, 0u);           // method 0 (store)
    push_u16_le(out, 0u);           // mtime
    push_u16_le(out, 0u);           // mdate
    push_u32_le(out, r.crc);
    push_u32_le(out, r.size);
    push_u32_le(out, r.size);
    push_u16_le(out, uint16_t(name.size()));
    push_u16_le(out, 0u);           // extra len
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), data.begin(), data.end());
  }

  const uint32_t cd_off = uint32_t(out.size());
  for (const auto& r : recs) {
    push_u32_le(out, 0x02014B50u);  // Central directory header
    push_u16_le(out, 20u);
    push_u16_le(out, 20u);
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u32_le(out, r.crc);
    push_u32_le(out, r.size);
    push_u32_le(out, r.size);
    push_u16_le(out, uint16_t(r.name.size()));
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u16_le(out, 0u);
    push_u32_le(out, 0u);
    push_u32_le(out, r.offset);
    out.insert(out.end(), r.name.begin(), r.name.end());
  }
  const uint32_t cd_size = uint32_t(out.size()) - cd_off;

  push_u32_le(out, 0x06054B50u);  // EOCD
  push_u16_le(out, 0u);
  push_u16_le(out, 0u);
  push_u16_le(out, uint16_t(recs.size()));
  push_u16_le(out, uint16_t(recs.size()));
  push_u32_le(out, cd_size);
  push_u32_le(out, cd_off);
  push_u16_le(out, 0u);
  return out;
}

// ---- Test 1: Ui4GpuBridge masked/rotated/clip/shadow fidelity ----

void test_ui4_gpu_bridge_fidelity() {
  using namespace carview;
  using namespace shift::ui;

  Ui4GpuBridge bridge;
  const std::vector<uint8_t> white_rgba(4u * 4u * 4u, 255u);
  const auto s0 = bridge.upload_rgba(nullptr, "tex_panel.xds", 4, 4, white_rgba);
  const auto s1 = bridge.upload_rgba(nullptr, "tex_mask.xds", 4, 4, white_rgba);
  CHECK(s0.valid && s1.valid);

  // 1a. Masked axis-aligned quad + masked rotated quad + unmasked rotated quad.
  std::vector<UiDrawCommand> cmds;
  {
    UiDrawCommand c{};
    c.kind = UiDrawKind::kQuad;
    c.bounds = {20.0f, 30.0f, 220.0f, 130.0f};
    c.tex0_path = "tex_panel.xds";
    c.mask_path = "tex_mask.xds";
    c.border_transparent = true;
    c.uv_scale = {1.5f, 1.0f};
    c.uv_offset = {0.25f, 0.0f};
    cmds.push_back(c);
  }
  {
    // Rotated by +0.5 rad around (400, 300), half-size 60 x 30.
    const float ang = 0.5f;
    const float ca = std::cos(ang), sa = std::sin(ang);
    auto rot = [&](float lx, float ly) -> std::array<float, 2> {
      return {400.0f + ca * lx - sa * ly, 300.0f + sa * lx + ca * ly};
    };
    UiDrawCommand c{};
    c.kind = UiDrawKind::kQuad;
    c.quad_corners = {rot(-60.0f, -30.0f), rot(60.0f, -30.0f), rot(60.0f, 30.0f), rot(-60.0f, 30.0f)};
    c.bounds = {300.0f, 220.0f, 500.0f, 380.0f};
    c.tex0_path = "tex_panel.xds";
    c.mask_path = "tex_mask.xds";
    cmds.push_back(c);

    UiDrawCommand c2 = c;
    c2.mask_path.clear();
    cmds.push_back(c2);
  }

  ui::List list;
  bridge.emit_to_ui_list(nullptr, nullptr, "", cmds, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f, list);
  CHECK(list.items().size() == 3u);
  if (list.items().size() == 3u) {
    const auto& it0 = list.items()[0];
    CHECK(it0.kind == ui::kImageMasked);
    CHECK((it0.flags & ui::kMaskBorderTransparent) != 0u);
    CHECK(std::fabs(it0.m[0] - 1.5f) < 1e-4f && std::fabs(it0.m[2] - 0.25f) < 1e-4f);

    const auto& it1 = list.items()[1];
    CHECK(it1.kind == ui::kImageMasked);
    CHECK(std::fabs(it1.p[3] - 0.5f) < 1e-3f);
    CHECK(std::fabs(it1.p[1] - 60.0f) < 1e-2f && std::fabs(it1.p[2] - 30.0f) < 1e-2f);

    const auto& it2 = list.items()[2];
    CHECK(it2.kind == ui::kImage);
    CHECK(std::fabs(it2.p[3] - 0.5f) < 1e-3f);
  }

  // 1b. Clip stack (kClipPush / kClipPop) clamps partial quads & culls outside quads.
  std::vector<UiDrawCommand> clip_cmds;
  {
    UiDrawCommand push{};
    push.kind = UiDrawKind::kClipPush;
    push.bounds = {100.0f, 100.0f, 300.0f, 200.0f};
    clip_cmds.push_back(push);

    UiDrawCommand outside{};
    outside.kind = UiDrawKind::kQuad;
    outside.bounds = {400.0f, 400.0f, 500.0f, 500.0f};
    clip_cmds.push_back(outside);

    UiDrawCommand partial{};
    partial.kind = UiDrawKind::kQuad;
    partial.bounds = {50.0f, 50.0f, 250.0f, 150.0f};
    clip_cmds.push_back(partial);

    UiDrawCommand pop{};
    pop.kind = UiDrawKind::kClipPop;
    clip_cmds.push_back(pop);

    UiDrawCommand after{};
    after.kind = UiDrawKind::kQuad;
    after.bounds = {400.0f, 400.0f, 500.0f, 500.0f};
    clip_cmds.push_back(after);
  }

  ui::List clip_list;
  bridge.emit_to_ui_list(nullptr, nullptr, "", clip_cmds, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f, clip_list);
  CHECK(clip_list.items().size() == 2u);
  if (clip_list.items().size() == 2u) {
    const auto& clamped = clip_list.items()[0];
    CHECK(std::fabs(clamped.rect[0] - 100.0f) < 1e-3f && std::fabs(clamped.rect[1] - 100.0f) < 1e-3f);
    CHECK(std::fabs(clamped.rect[2] - 250.0f) < 1e-3f && std::fabs(clamped.rect[3] - 150.0f) < 1e-3f);

    const auto& unclipped = clip_list.items()[1];
    CHECK(std::fabs(unclipped.rect[0] - 400.0f) < 1e-3f && std::fabs(unclipped.rect[2] - 500.0f) < 1e-3f);
  }

  // 1c. Text drop shadows + vertical alignment (Top vs Bottom).
  UiDrawCommand txt_no_shadow{};
  txt_no_shadow.kind = UiDrawKind::kText;
  txt_no_shadow.bounds = {100.0f, 100.0f, 400.0f, 220.0f};
  txt_no_shadow.text = "240";
  txt_no_shadow.font_size = 24.0f;
  txt_no_shadow.vert_align = 0;  // Top
  txt_no_shadow.has_shadow = false;

  UiDrawCommand txt_shadow = txt_no_shadow;
  txt_shadow.has_shadow = true;
  txt_shadow.shadow_color = {0.0f, 0.0f, 0.0f, 0.85f};
  txt_shadow.shadow_offset = {3.0f, 3.0f};

  UiDrawCommand txt_bottom = txt_no_shadow;
  txt_bottom.vert_align = 2;  // Bottom

  ui::List l_plain, l_shadow, l_bottom;
  bridge.emit_to_ui_list(nullptr, nullptr, "", {&txt_no_shadow, 1}, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f,
                         l_plain);
  bridge.emit_to_ui_list(nullptr, nullptr, "", {&txt_shadow, 1}, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f,
                         l_shadow);
  bridge.emit_to_ui_list(nullptr, nullptr, "", {&txt_bottom, 1}, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f,
                         l_bottom);

  CHECK(!l_plain.empty());
  CHECK(l_shadow.items().size() == l_plain.items().size() * 2u);
  CHECK(!l_bottom.empty() && l_bottom.items()[0].rect[1] > l_plain.items()[0].rect[1] + 20.0f);
}

// ---- Test 2: Screen parsing, naming & MultiGameInputHost UI shortcuts ----

void test_screen_enum_and_controls() {
  using namespace carview;

  CHECK(parse_multi_game_ui_screen("hud") == MultiGameUiScreen::kHud);
  CHECK(parse_multi_game_ui_screen("pause") == MultiGameUiScreen::kPause);
  CHECK(parse_multi_game_ui_screen("map") == MultiGameUiScreen::kMapOrSeason);
  CHECK(parse_multi_game_ui_screen("season") == MultiGameUiScreen::kMapOrSeason);
  CHECK(parse_multi_game_ui_screen("roadtrip") == MultiGameUiScreen::kMapOrSeason);
  CHECK(parse_multi_game_ui_screen("prerace") == MultiGameUiScreen::kPreRace);
  CHECK(parse_multi_game_ui_screen("lobby") == MultiGameUiScreen::kPreRace);
  CHECK(parse_multi_game_ui_screen("postrace") == MultiGameUiScreen::kPostRace);
  CHECK(parse_multi_game_ui_screen("results") == MultiGameUiScreen::kPostRace);
  CHECK(parse_multi_game_ui_screen("title") == MultiGameUiScreen::kTitle);
  CHECK(parse_multi_game_ui_screen("pressstart") == MultiGameUiScreen::kTitle);
  CHECK(parse_multi_game_ui_screen("boot") == MultiGameUiScreen::kTitle);
  CHECK(parse_multi_game_ui_screen("loading") == MultiGameUiScreen::kLoading);
  CHECK(parse_multi_game_ui_screen("load") == MultiGameUiScreen::kLoading);
  CHECK(parse_multi_game_ui_screen("controls") == MultiGameUiScreen::kControls);
  CHECK(parse_multi_game_ui_screen("controller") == MultiGameUiScreen::kControls);
  CHECK(parse_multi_game_ui_screen("gamma") == MultiGameUiScreen::kControls);
  CHECK(parse_multi_game_ui_screen("unknown") == MultiGameUiScreen::kHud);

  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kHud)) == "hud");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kPause)) == "pause");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kMapOrSeason)) == "map_or_season");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kPreRace)) == "prerace");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kPostRace)) == "postrace");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kTitle)) == "title");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kLoading)) == "loading");
  CHECK(std::string_view(multi_game_ui_screen_name(MultiGameUiScreen::kControls)) == "controls");

  CHECK(!is_fullscreen_overlay_screen(MultiGameUiScreen::kHud));
  CHECK(!is_fullscreen_overlay_screen(MultiGameUiScreen::kPause));
  CHECK(!is_fullscreen_overlay_screen(MultiGameUiScreen::kMapOrSeason));
  CHECK(!is_fullscreen_overlay_screen(MultiGameUiScreen::kPreRace));
  CHECK(!is_fullscreen_overlay_screen(MultiGameUiScreen::kPostRace));
  CHECK(is_fullscreen_overlay_screen(MultiGameUiScreen::kTitle));
  CHECK(is_fullscreen_overlay_screen(MultiGameUiScreen::kLoading));
  CHECK(is_fullscreen_overlay_screen(MultiGameUiScreen::kControls));

  MultiGameInputHost input;
  MultiGameControlActions act{};
  SDL_Event ev{};

  ev.type = SDL_EVENT_KEY_DOWN;
  ev.key.scancode = SDL_SCANCODE_ESCAPE;
  input.handle_event(ev, act);
  CHECK(act.toggle_pause && !act.quit);

  ev.key.scancode = SDL_SCANCODE_M;
  input.handle_event(ev, act);
  CHECK(act.toggle_map_season);

  ev.key.scancode = SDL_SCANCODE_F2;
  input.handle_event(ev, act);
  CHECK(act.cycle_ui_screen);

  act = MultiGameControlActions{};
  ev = SDL_Event{};
  ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  ev.gbutton.button = SDL_GAMEPAD_BUTTON_START;
  input.handle_event(ev, act);
  CHECK(act.toggle_pause);

  ev.gbutton.button = SDL_GAMEPAD_BUTTON_BACK;
  input.handle_event(ev, act);
  CHECK(act.toggle_map_season);
}

// ---- Test 3: Synthetic UI.zip discovery, ViewModel binding & GPU emission ----

void test_synthetic_multi_game_ui4_host() {
  using namespace carview;

  // 3a. Empty VFS fails gracefully and render_active returns false without crashing.
  {
    shift::vfs::VirtualFileSystem empty_vfs;
    MultiGameUi4Host host;
    Ui4GpuBridge bridge;
    shift::ui::UiViewModel vm{};
    ui::List out_ui;
    std::string err;
    CHECK(!host.init(empty_vfs, "fh2", &err));
    CHECK(host.loaded_scene_count() == 0u);
    CHECK(!host.render_active(nullptr, bridge, vm, 1.0f / 60.0f, 1280, 720, out_ui));
    CHECK(out_ui.empty());
  }

  auto verify_title_zip = [&](std::string_view game_id,
                              const std::array<std::string_view, 5>& stems) {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> members;
    const auto bsg = make_synthetic_bsg();
    for (size_t i = 0; i < 5; ++i) {
      const std::string base = "scenes/ui4/" + std::string(stems[i]);
      members.emplace_back(base + ".fbf", make_synthetic_fbf("INIT", "txt_speed"));
      members.emplace_back(base + ".bsg", bsg);
    }
    const auto zip_bytes = make_stored_zip(members);

    auto mem = std::make_shared<shift::vfs::MemoryMount>("synth_ui");
    mem->add_file("media/ui.zip", zip_bytes);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

    MultiGameUi4Host host;
    std::string err;
    CHECK(host.init(vfs, game_id, &err));
    CHECK(host.loaded_scene_count() == 5u);

    shift::ui::UiViewModel vm{};
    vm.set_string("speed_text", "218");
    vm.set_number("rpm", 6400.0f);
    vm.set_string("gear_text", "5");
    vm.set_string("track_name", game_id == "fh2" ? "Castelletto" : "Laguna Seca");
    vm.set_string("credits_text", "125000 CR");
    vm.set_flag("dirty_lap", false);

    Ui4GpuBridge bridge;
    host.set_screen(MultiGameUiScreen::kHud);
    for (size_t step = 0; step < MultiGameUi4Host::kScreenCount; ++step) {
      const auto scr = host.active_screen();
      if (!is_fullscreen_overlay_screen(scr)) {
        CHECK(host.has_disc_scene(scr));
        CHECK(!host.active_scene_name().empty());
      }
      ui::List out_ui;
      const bool rendered = host.render_active(nullptr, bridge, vm, 1.0f / 60.0f, 1280, 720, out_ui);
      CHECK(rendered);
      CHECK(host.last_cmd_count() >= 2u);
      CHECK(!out_ui.empty());
      host.cycle_screen();
    }
    CHECK(host.active_screen() == MultiGameUiScreen::kHud);
  };

  verify_title_zip("fh2", {"fh2_hud_driving", "fh2_pausemenu", "fh2_worldmap", "fh2_prerace", "fh2_postrace"});
  verify_title_zip("fm3", {"fm3_racehud", "fm3_pausemenu", "fm3_seasonplay", "fm3_prerace_lobby", "fm3_results"});
}

// ---- Test 4: Pillar 2A — Atlas downsampling, shelf wrap, disc VFont loader & backdrop filter ----

void test_atlas_downsample_wrap_and_filters() {
  using namespace carview;
  using namespace shift::ui;

  // 4a. Box-downsampling preserves aspect ratio and stays inside reserved atlas bounds.
  {
    Ui4GpuBridge bridge;
    const std::vector<uint8_t> img_512x256(512u * 256u * 4u, 200u);
    const auto ds = bridge.upload_rgba(nullptr, "wide_banner.xds", 512u, 256u, img_512x256, false, 128u);
    CHECK(ds.valid);
    CHECK(ds.w == 128u);
    CHECK(ds.h == 64u);
    CHECK(ds.x >= Ui4GpuBridge::kRegionX0);
    CHECK(ds.y >= Ui4GpuBridge::kRegionY0);
    CHECK(ds.x + ds.w <= Ui4GpuBridge::kRegionX0 + Ui4GpuBridge::kRegionSize);
    CHECK(ds.y + ds.h <= Ui4GpuBridge::kRegionY0 + Ui4GpuBridge::kRegionSize);

    // Oversized texture (> kRegionSize) with max_dim = 0 is safely clamped/downsampled instead of failing.
    const std::vector<uint8_t> img_huge(2400u * 1200u * 4u, 128u);
    const auto clamped = bridge.upload_rgba(nullptr, "huge_map.xds", 2400u, 1200u, img_huge, false, 0u);
    CHECK(clamped.valid);
    CHECK(clamped.w <= Ui4GpuBridge::kRegionSize);
    CHECK(clamped.h <= Ui4GpuBridge::kRegionSize);
    CHECK(clamped.w > clamped.h);
    CHECK(clamped.x + clamped.w <= Ui4GpuBridge::kRegionX0 + Ui4GpuBridge::kRegionSize);
    CHECK(clamped.y + clamped.h <= Ui4GpuBridge::kRegionY0 + Ui4GpuBridge::kRegionSize);
  }

  // 4b. Shelf wrap/reset safety: upload enough 512x512 tiles to overflow the 2048x2048 quadrant multiple times.
  {
    Ui4GpuBridge bridge;
    const std::vector<uint8_t> tile(512u * 512u * 4u, 180u);
    for (int i = 0; i < 32; ++i) {
      const std::string key = "wrap_tile_" + std::to_string(i);
      const auto slot = bridge.upload_rgba(nullptr, key, 512u, 512u, tile);
      CHECK(slot.valid);
      CHECK(slot.w == 512u && slot.h == 512u);
      CHECK(slot.x >= Ui4GpuBridge::kRegionX0);
      CHECK(slot.y >= Ui4GpuBridge::kRegionY0);
      CHECK(slot.x + slot.w <= Ui4GpuBridge::kRegionX0 + Ui4GpuBridge::kRegionSize);
      CHECK(slot.y + slot.h <= Ui4GpuBridge::kRegionY0 + Ui4GpuBridge::kRegionSize);
    }
  }

  // 4c. load_disc_vfonts_from_vfs handles empty VFS gracefully (returns 0 without crashing).
  {
    shift::vfs::VirtualFileSystem empty_vfs;
    CHECK(load_disc_vfonts_from_vfs(empty_vfs, "fh2") == 0u);
    CHECK(load_disc_vfonts_from_vfs(empty_vfs, "fm3") == 0u);

    // Artwork resolvers also gracefully miss and negative-cache on empty VFS.
    Ui4GpuBridge bridge;
    CHECK(!bridge.resolve_car_thumbnail(nullptr, empty_vfs, 123, "fer_458italia_10").valid);
    CHECK(!bridge.resolve_manufacturer_logo(nullptr, empty_vfs, "Alfa Romeo").valid);
    CHECK(!bridge.resolve_horizon_sprite(nullptr, empty_vfs, "Hud/Dials/MainBackRing.xds").valid);
  }

  // 4d. emit_to_ui_list filters untextured full-screen opaque grey/white/black placeholder rects
  //     while preserving real textured quads, smaller UI panels, and text commands.
  {
    Ui4GpuBridge bridge;
    const std::vector<uint8_t> tex_px(8u * 8u * 4u, 255u);
    const auto tslot = bridge.upload_rgba(nullptr, "real_bg.xds", 8u, 8u, tex_px);
    CHECK(tslot.valid);

    std::vector<UiDrawCommand> cmds;
    // Untextured full-screen opaque grey placeholder -> MUST be filtered out.
    {
      UiDrawCommand grey_bg{};
      grey_bg.kind = UiDrawKind::kQuad;
      grey_bg.bounds = {0.0f, 0.0f, 1280.0f, 720.0f};
      grey_bg.color = {0.5f, 0.5f, 0.5f, 1.0f};
      cmds.push_back(grey_bg);
    }
    // Untextured 90% full-screen opaque white debug box -> MUST be filtered out.
    {
      UiDrawCommand white_bg{};
      white_bg.kind = UiDrawKind::kQuad;
      white_bg.bounds = {40.0f, 20.0f, 1240.0f, 700.0f};
      white_bg.color = {0.95f, 0.95f, 0.95f, 0.95f};
      cmds.push_back(white_bg);
    }
    // Real full-screen TEXTURED quad -> MUST be preserved.
    {
      UiDrawCommand tex_bg{};
      tex_bg.kind = UiDrawKind::kQuad;
      tex_bg.bounds = {0.0f, 0.0f, 1280.0f, 720.0f};
      tex_bg.color = {1.0f, 1.0f, 1.0f, 1.0f};
      tex_bg.tex0_path = "real_bg.xds";
      cmds.push_back(tex_bg);
    }
    // Real small HUD pill -> MUST be preserved.
    {
      UiDrawCommand pill{};
      pill.kind = UiDrawKind::kQuad;
      pill.bounds = {40.0f, 40.0f, 240.0f, 96.0f};
      pill.color = {0.15f, 0.15f, 0.15f, 0.9f};
      cmds.push_back(pill);
    }
    // Real text command -> MUST be preserved.
    {
      UiDrawCommand label{};
      label.kind = UiDrawKind::kText;
      label.bounds = {50.0f, 50.0f, 230.0f, 90.0f};
      label.text = "HORIZON";
      label.font_size = 28.0f;
      label.color = {1.0f, 1.0f, 1.0f, 1.0f};
      cmds.push_back(label);
    }

    ui::List out;
    bridge.emit_to_ui_list(nullptr, nullptr, "", cmds, 1280.0f, 720.0f, 0.0f, 0.0f, 1280.0f, 720.0f, out);
    // Expect: 1 textured quad + 1 small rect + glyph instances for "HORIZON" (no grey/white full-screen rects).
    CHECK(out.items().size() >= 3u);
    CHECK(out.items()[0].kind == ui::kImage);
    CHECK(out.items()[1].kind == ui::kRoundRect);
    CHECK(std::fabs((out.items()[1].rect[2] - out.items()[1].rect[0]) - 200.0f) < 1e-2f);
  }
}

// ---- Test 5: Pillar 5A — Interactive FH2 World Map state (zoom and pan clamps) ----

void test_fh2_world_map_state() {
  using namespace carview;

  MultiGameUi4Host host;
  const MultiGameUi4Host& chost = host;

  // 5a. Default state matches Fh2WorldMapState contract.
  CHECK(std::fabs(chost.fh2_map_state().zoom - 1.0f) < 1e-5f);
  CHECK(std::fabs(chost.fh2_map_state().pan_u) < 1e-5f);
  CHECK(std::fabs(chost.fh2_map_state().pan_v) < 1e-5f);
  CHECK(chost.fh2_map_state().filter_mode == 0);
  CHECK(chost.fh2_map_state().fast_travel_cost_cr == 10000);
  CHECK(!chost.fh2_map_state().fast_travel_free);

  // 5c. Pan delta clamping to [-0.35..+0.35].
  host.fh2_map_pan_delta(0.20f, -0.15f);
  CHECK(std::fabs(host.fh2_map_state().pan_u - 0.20f) < 1e-5f);
  CHECK(std::fabs(host.fh2_map_state().pan_v - (-0.15f)) < 1e-5f);
  host.fh2_map_pan_delta(1.0f, -1.0f);
  CHECK(std::fabs(host.fh2_map_state().pan_u - 0.35f) < 1e-5f);
  CHECK(std::fabs(host.fh2_map_state().pan_v - (-0.35f)) < 1e-5f);
  host.fh2_map_pan_delta(-2.0f, 2.0f);
  CHECK(std::fabs(host.fh2_map_state().pan_u - (-0.35f)) < 1e-5f);
  CHECK(std::fabs(host.fh2_map_state().pan_v - 0.35f) < 1e-5f);
}

// ---- Test 6: FH2-29 — Boot / Title, Loading (LoadingDefs.xml & 035_D_LOADING), Controls & Gamma ----

void test_fh2_boot_loading_controls_screens() {
  using namespace carview;

  // 6a. Synthetic VFS mount containing retail FH2 scene stems + Media/ui/LoadingDefs.xml.
  std::vector<std::pair<std::string, std::vector<uint8_t>>> members;
  const auto bsg = make_synthetic_bsg();
  const std::array<std::string_view, 4> stems = {
      "fh2_hud_driving",
      "035_D_LOADING",
      "16_DYNAMIC_LOADING_CONTROLLER",
      "h_title_pressstart",
  };
  for (std::string_view stem : stems) {
    const std::string base = "scenes/ui4/" + std::string(stem);
    members.emplace_back(base + ".fbf", make_synthetic_fbf("LOADING", "txt_tip"));
    members.emplace_back(base + ".bsg", bsg);
  }
  const auto zip_bytes = make_stored_zip(members);

  const std::string loading_defs_xml =
      "<LoadingDefs>\n"
      "  <LoadingGroup name=\"freeroam\" tipcount=\"2\" order=\"random\">\n"
      "    <Tip title=\"Tips:IDS_SkillChainTitle\" message=\"Tips:IDS_SkillChainBody\" layout=\"1\" displaytime=\"8\"/>\n"
      "    <Tip title=\"Tips:IDS_RoadTripTitle\" message=\"Tips:IDS_RoadTripBody\" layout=\"1\" displaytime=\"8\"/>\n"
      "  </LoadingGroup>\n"
      "  <LoadingGroup name=\"festivalevent\" tipcount=\"1\" order=\"sequential\">\n"
      "    <Tip title=\"Tips:IDS_HeadToHeadTitle\" message=\"Tips:IDS_HeadToHeadBody\" layout=\"2\"/>\n"
      "  </LoadingGroup>\n"
      "</LoadingDefs>\n";
  const std::vector<uint8_t> xml_bytes(loading_defs_xml.begin(), loading_defs_xml.end());

  auto mem = std::make_shared<shift::vfs::MemoryMount>("synth_fh2_boot");
  mem->add_file("media/ui.zip", zip_bytes);
  mem->add_file("Media/ui/LoadingDefs.xml", xml_bytes);
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  MultiGameUi4Host host;
  std::string err;
  CHECK(host.init(vfs, "fh2", &err));
  CHECK(host.has_disc_scene(MultiGameUiScreen::kLoading));
  CHECK(host.scene_name(MultiGameUiScreen::kLoading).find("035_d_loading") != std::string::npos);
  CHECK(host.has_disc_scene(MultiGameUiScreen::kControls));
  CHECK(host.scene_name(MultiGameUiScreen::kControls).find("16_dynamic_loading_controller") != std::string::npos);
  CHECK(host.has_disc_scene(MultiGameUiScreen::kTitle));

  // Verify LoadingDefs.xml tip parsing.
  CHECK(host.loading_tip_count() == 3u);
  const auto tip0 = host.loading_tip_keys(0);
  const auto tip1 = host.loading_tip_keys(1);
  const auto tip2 = host.loading_tip_keys(2);
  const auto tip_wrap = host.loading_tip_keys(3);
  CHECK(tip0.first == "Tips:IDS_SkillChainTitle" && tip0.second == "Tips:IDS_SkillChainBody");
  CHECK(tip1.first == "Tips:IDS_RoadTripTitle" && tip1.second == "Tips:IDS_RoadTripBody");
  CHECK(tip2.first == "Tips:IDS_HeadToHeadTitle" && tip2.second == "Tips:IDS_HeadToHeadBody");
  CHECK(tip_wrap == tip0);

  // 6b. Verify kTitle, kLoading, and kControls emit valid, non-empty, finite, in-bounds ui::List items
  //     at both 1280x720 and 2560x1440 (both with default fallback VM and populated VM).
  auto verify_bounds_and_finite = [&](const ui::List& list, uint32_t fb_w, uint32_t fb_h, const char* tag) {
    CHECK(!list.empty());
    const float fw = float(fb_w);
    const float fh = float(fb_h);
    for (const auto& it : list.items()) {
      for (int k = 0; k < 4; ++k) {
        CHECK(std::isfinite(it.rect[k]));
        CHECK(std::isfinite(it.p[k]));
        CHECK(std::isfinite(it.q[k]));
        CHECK(std::isfinite(it.r[k]));
        CHECK(std::isfinite(it.m[k]));
      }
      CHECK(it.rect[0] <= it.rect[2]);
      CHECK(it.rect[1] <= it.rect[3]);
      if (it.rect[0] < -0.5f || it.rect[1] < -0.5f || it.rect[2] > fw + 0.5f || it.rect[3] > fh + 0.5f) {
        std::fprintf(stderr, "OOB %s (%ux%u): rect=[%.2f, %.2f, %.2f, %.2f] kind=%u\n", tag, fb_w, fb_h,
                     double(it.rect[0]), double(it.rect[1]), double(it.rect[2]), double(it.rect[3]), it.kind);
        ++g_failures;
        break;
      }
    }
  };

  shift::ui::UiViewModel vm_populated{};
  vm_populated.set_string("track_name", "Anthem");
  vm_populated.set_string("loading_tip_title", "SKILL CHAINS");
  vm_populated.set_string(
      "loading_tip_body",
      "COMBINE DRIFTS, NEAR MISSES, AND JUMPS ACROSS SOUTHERN EUROPE TO MULTIPLY YOUR SKILL SCORE.");
  vm_populated.set_number("loading_progress", 0.64f);
  vm_populated.set_number("gamma", 2.2f);

  const shift::ui::UiViewModel vm_empty{};
  Ui4GpuBridge bridge;

  const std::array<std::pair<uint32_t, uint32_t>, 2> resolutions = {{{1280u, 720u}, {2560u, 1440u}}};
  const std::array<MultiGameUiScreen, 3> screens = {
      MultiGameUiScreen::kTitle,
      MultiGameUiScreen::kLoading,
      MultiGameUiScreen::kControls,
  };

  for (const auto& [w, h] : resolutions) {
    for (const auto scr : screens) {
      host.set_screen(scr);
      {
        ui::List out_default;
        CHECK(host.render_active(nullptr, bridge, vm_empty, 1.0f / 60.0f, w, h, out_default));
        verify_bounds_and_finite(out_default, w, h, multi_game_ui_screen_name(scr));
      }
      {
        ui::List out_pop;
        CHECK(host.render_active(nullptr, bridge, vm_populated, 1.0f / 60.0f, w, h, out_pop));
        verify_bounds_and_finite(out_pop, w, h, multi_game_ui_screen_name(scr));
      }
    }
  }
}

// ---- Optional --corpus mode: mount live FH2 & FM3 ISOs/folders ----

int run_corpus() {
  const char* fh2_env = std::getenv("SHIFT_FH2_ISO");
  if (!fh2_env || !*fh2_env) fh2_env = std::getenv("SHIFT_FH2_ROOT");
  const char* fm3_env = std::getenv("SHIFT_FM3_ISO");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ROOT");

  if ((!fh2_env || !*fh2_env) && (!fm3_env || !*fm3_env)) {
    return 77;
  }

  auto audit_live_title = [&](std::string_view game_id, const fs::path& src) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    std::error_code ec;
    if (fs::is_directory(src, ec)) {
      auto m = shift::vfs::DirectoryMount::open(src, &err);
      CHECK(m != nullptr);
      if (!m) return;
      vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
    } else {
      auto m = shift::vfs::XisoMount::open(src, &err);
      CHECK(m != nullptr);
      if (!m) return;
      vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
    }

    carview::MultiGameUi4Host host;
    CHECK(host.init(vfs, game_id, &err));
    CHECK(host.loaded_scene_count() >= 3u);

    carview::Ui4GpuBridge bridge;
    shift::ui::UiViewModel vm{};
    vm.set_string("speed_text", "194");
    vm.set_string("rpm_text", "6850");
    vm.set_string("gear_text", "4");
    vm.set_string("lap_text", "2/3");
    vm.set_string("position_text", "1/8");
    vm.set_string("car_name", "fer_458italia_10");
    vm.set_string("track_name", game_id == "fh2" ? "Anthem" : "LagunaSeca");
    vm.set_string("credits_text", "250000 CR");

    size_t screens_emitted = 0;
    for (size_t i = 0; i < carview::MultiGameUi4Host::kScreenCount; ++i) {
      const auto scr = static_cast<carview::MultiGameUiScreen>(i);
      if (!host.has_disc_scene(scr)) continue;
      host.set_screen(scr);
      carview::ui::List out_ui;
      const bool ok = host.render_active(nullptr, bridge, vm, 1.0f / 60.0f, 1280, 720, out_ui);
      std::printf("[multi_game_ui4_corpus] %.*s screen=%s scene=%s cmds=%zu gpu_items=%zu\n",
                  int(game_id.size()), game_id.data(), carview::multi_game_ui_screen_name(scr),
                  host.active_scene_name().c_str(), host.last_cmd_count(), out_ui.items().size());
      CHECK(ok);
      CHECK(host.last_cmd_count() > 0u);
      CHECK(!out_ui.empty());
      ++screens_emitted;
    }
    CHECK(screens_emitted >= 3u);
  };

  if (fh2_env && *fh2_env) audit_live_title("fh2", fs::path(fh2_env));
  if (fm3_env && *fm3_env) audit_live_title("fm3", fs::path(fm3_env));
  return g_failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      return run_corpus();
    }
  }

  test_ui4_gpu_bridge_fidelity();
  test_screen_enum_and_controls();
  test_synthetic_multi_game_ui4_host();
  test_atlas_downsample_wrap_and_filters();
  test_fh2_world_map_state();
  test_fh2_boot_loading_controls_screens();

  if (g_failures != 0) {
    std::fprintf(stderr, "multi_game_ui4_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("multi_game_ui4_tests: ALL PASSED\n");
  return 0;
}
