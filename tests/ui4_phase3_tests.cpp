// Phase 3 unit tests: LoadingDefsCatalog, Ui4ScreenStack / Ui4WorkTransition,
// ui4hud::fit_title_tape, and SceneDraw::model visible_width cropping.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>
#include "fh1data/ui_scene.h"
#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "screens/map/driving_minimap.h"
#include "screens/map/map_profile.h"
#include "shift/core/string_utils.h"
#include "shift/ui/loading_defs.h"
#include "ui.h"
#include "ui/driving_hud_widgets.h"

#include "screens/map/world_map_ux.h"
#include "ui/map_cursor.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_screen_stack.h"

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++g_failures;
  }
}

bool near_f(float a, float b, float eps = 0.5f) {
  return std::fabs(a - b) <= eps;
}

void test_loading_defs_catalog() {
  const auto p1 = shift::ui::split_loading_string_key("Tips:IDS_Tip_Title_01");
  check(p1.first == "Tips" && p1.second == "IDS_Tip_Title_01", "split_loading_string_key parses explicit table");
  const auto p2 = shift::ui::split_loading_string_key("IDS_Bare_Key");
  check(p2.first == "Tips" && p2.second == "IDS_Bare_Key", "split_loading_string_key defaults table to Tips");
  const auto p3 = shift::ui::split_loading_string_key("Main:IDS_Saving_Short");
  check(p3.first == "Main" && p3.second == "IDS_Saving_Short", "split_loading_string_key preserves Main table");

  static constexpr std::string_view kXml = R"(
    <LoadingDefs>
      <!-- Group comments should be ignored -->
      <LoadingGroup name="freeroam" tipcount="2" order="sequential">
        <Tip layout="1" displaytime="5.0" title="Tips:IDS_FR_Title1" message="Tips:IDS_FR_Msg1" />
        <Tip layout="2" title="Tips:IDS_FR_Title2" message="IDS_FR_Msg2" />
      </LoadingGroup>
      <LoadingGroup name="workshop" tipcount="1" order="random">
        <Tip layout="3" displaytime="6.0" title="Tips:IDS_WS_Title" message="Tips:IDS_WS_Msg" />
      </LoadingGroup>
    </LoadingDefs>
  )";
  shift::ui::LoadingDefsCatalog cat;
  check(cat.parse_xml(kXml), "LoadingDefsCatalog parses valid XML");
  check(cat.group_count() == 2u, "parsed 2 loading groups");
  check(cat.total_tip_count() == 3u, "parsed 3 total tips");

  const auto* ws = cat.select_tip("WORKSHOP", 0.0);
  check(ws != nullptr && ws->layout == 3 && ws->title_id == "IDS_WS_Title" && ws->message_table == "Tips",
        "select_tip matches workshop case-insensitively");

  const auto* fr0 = cat.select_tip("unknown_group", 2.0);
  check(fr0 != nullptr && fr0->layout == 1 && fr0->title_id == "IDS_FR_Title1",
        "unknown group falls back to freeroam tip 0 at t=2s");
  const auto* fr1 = cat.select_tip("freeroam", 6.0);
  check(fr1 != nullptr && fr1->layout == 2 && fr1->title_id == "IDS_FR_Title2" && fr1->message_table == "Tips" &&
            fr1->message_id == "IDS_FR_Msg2" && near_f(fr1->display_time_s, 8.0f, 0.01f),
        "select_tip advances after displaytime=5s and defaults omitted displaytime to 8s");
  const auto* fr_wrap = cat.select_tip("freeroam", 14.0);
  check(fr_wrap != nullptr && fr_wrap->title_id == "IDS_FR_Title1",
        "select_tip wraps cleanly around total group duration (5+8=13s)");

  // Catalog without a "freeroam" group falls back to the first group.
  shift::ui::LoadingDefsCatalog no_fr;
  check(
      no_fr.parse_xml(
          R"(<LoadingDefs><LoadingGroup name="paintshop"><Tip layout="1" title="Tips:IDS_P" message="Tips:IDS_PM"/></LoadingGroup></LoadingDefs>)"),
      "single non-freeroam group parses");
  const auto* fb = no_fr.select_tip("missing", 0.0);
  check(fb != nullptr && fb->title_id == "IDS_P", "missing freeroam falls back to first group");
}

void test_screen_stack_and_work_transition() {
  carview::Ui4ScreenStack st;
  check(st.empty() && st.input_owner() == nullptr && st.footer_owner() == nullptr, "empty stack has no owners");

  st.push({"garage_base", carview::Ui4LayerKind::kScreen, true, true, false, true, 0.0, 0.0});
  check(st.should_draw_footer("garage_base"), "base garage layer owns footer initially");
  check(st.input_owner() != nullptr && st.input_owner()->id == "garage_base", "base garage owns input");

  // Push modal that suppresses underlying footer (e.g. LEAVING GARAGE over garage grid).
  st.push({"leaving_modal", carview::Ui4LayerKind::kModal, true, true, true, true, 0.0, 0.0});
  check(!st.should_draw_footer("garage_base"), "modal suppresses underlying garage footer");
  check(st.should_draw_footer("leaving_modal"), "modal owns single active footer");
  check(st.input_owner() != nullptr && st.input_owner()->id == "leaving_modal", "topmost modal owns input");

  // Non-footer toast overlay above modal does not steal footer ownership.
  st.push({"toast", carview::Ui4LayerKind::kOverlay, false, false, false, true, 0.0, 0.0});
  check(st.should_draw_footer("leaving_modal"), "non-footer overlay preserves modal footer owner");
  check(st.input_owner() != nullptr && st.input_owner()->id == "leaving_modal",
        "non-blocking overlay preserves modal input owner");

  check(st.pop_id("leaving_modal"), "pop_id removes modal");
  check(st.should_draw_footer("garage_base"), "popping modal restores garage_base footer ownership");

  // Work-driven loading layer completion.
  st.push({"bay_load", carview::Ui4LayerKind::kLoading, true, false, true, false, 0.0, 1.0});
  check(st.has_active_loading(), "active loading layer reported");
  check(!st.should_draw_footer("garage_base"), "loading layer suppresses footer below");
  check(st.advance(1.5).empty(), "loading layer stays while work_ready == false");
  st.set_layer_work_ready("bay_load", true);
  const auto popped = st.advance(0.05);
  check(popped.size() == 1u && popped[0] == "bay_load", "loading layer auto-pops once work_ready && elapsed >= min");
  check(!st.has_active_loading(), "loading layer removed after completion");

  carview::Ui4WorkTransition tx;
  tx.begin(1.0);
  check(!tx.ready_for_work(), "work transition defers heavy work until first-paint frames present");
  check(!tx.step(0.6), "work transition waits for work_ready and min_display_s");
  check(!tx.ready_for_work(), "work transition waits for second presented frame before running work");
  check(!tx.step(0.6), "work transition waits when work_ready is still false");
  check(tx.ready_for_work(), "work transition becomes ready_for_work after kMinFirstPaintFrames");
  tx.mark_work_done();
  check(!tx.ready_for_work(), "work transition is no longer ready_for_work once work is marked done");
  check(tx.step(0.01), "work transition completes once work_ready && elapsed >= min_display_s");
  check(!tx.active, "work transition deactivates on completion");
}

fh1::UiScene make_synthetic_ui_scene() {
  fh1::UiScene sc;
  auto add_obj = [&](fh1::UiObject obj) -> int {
    obj.id = uint32_t(sc.objects.size() + 1u);
    sc.objects.push_back(std::move(obj));
    return int(sc.objects.size() - 1u);
  };
  auto add_node = [&](int parent, int obj_idx, float x, float y, float half_w, float half_h) -> int {
    fh1::UiNode n{};
    n.parent = parent;
    n.object = sc.objects[size_t(obj_idx)].id;
    n.object_index = obj_idx;
    n.x = x;
    n.y = y;
    n.sx = 1.0f;
    n.sy = 1.0f;
    n.sz = 1.0f;
    n.alpha = 1.0f;
    n.opacity = 1.0f;
    n.drawable = true;
    n.bounds_min = {-half_w, -half_h, 0.0f};
    n.bounds_max = {half_w, half_h, 0.0f};
    sc.nodes.push_back(n);
    return int(sc.nodes.size() - 1u);
  };

  // Node 0: TitleTape (group)
  fh1::UiObject g_tt{};
  g_tt.kind = fh1::UiObjectKind::kGroup;
  g_tt.name = "TitleTape";
  const int n_tt = add_node(-1, add_obj(g_tt), 0.0f, 0.0f, 0.0f, 0.0f);

  // Node 1: Group under TitleTape
  fh1::UiObject g_grp{};
  g_grp.kind = fh1::UiObjectKind::kGroup;
  g_grp.name = "Group";
  const int n_grp = add_node(n_tt, add_obj(g_grp), 0.0f, 0.0f, 0.0f, 0.0f);

  // Node 2: TitleTapeText at canvas x=100 (x = -540), y=60 (y = +300)
  fh1::UiObject t_obj{};
  t_obj.kind = fh1::UiObjectKind::kText;
  t_obj.name = "TitleTapeText";
  t_obj.text_size = 28;
  t_obj.text_align = 0;
  (void)add_node(n_grp, add_obj(t_obj), -540.0f, 300.0f, 200.0f, 20.0f);

  // Nodes 3..5: Crisp_Tape, Smudge_Tape, ScreenTitleBg (600px wide: canvas x=80..680 -> center x=380 -> n.x=-260)
  for (const char* nm : {"Crisp_Tape", "Smudge_Tape", "ScreenTitleBg"}) {
    fh1::UiObject m{};
    m.kind = fh1::UiObjectKind::kModel;
    m.name = nm;
    (void)add_node(n_grp, add_obj(m), -260.0f, 300.0f, 300.0f, 22.0f);
  }
  // Node 6: Clipon
  fh1::UiObject clip{};
  clip.kind = fh1::UiObjectKind::kModel;
  clip.name = "Clipon";
  (void)add_node(n_grp, add_obj(clip), -260.0f, 300.0f, 20.0f, 20.0f);

  // Node 7: SolidQuad (ntex == 0, canvas x=540..740, width 200px)
  fh1::UiObject m_solid{};
  m_solid.kind = fh1::UiObjectKind::kModel;
  m_solid.name = "SolidQuad";
  const int o_solid = add_obj(m_solid);
  fh1::UiObject mat_solid{};
  mat_solid.kind = fh1::UiObjectKind::kMaterial;
  mat_solid.name = "MatSolid";
  mat_solid.colour = {1.0f, 0.5f, 0.2f, 1.0f};
  (void)add_obj(mat_solid);
  (void)add_node(-1, o_solid, 0.0f, 0.0f, 100.0f, 10.0f);

  // Node 8: Tex1Quad (ntex == 1, canvas x=540..740, width 200px)
  fh1::UiObject m_tex1{};
  m_tex1.kind = fh1::UiObjectKind::kModel;
  m_tex1.name = "Tex1Quad";
  const int o_tex1 = add_obj(m_tex1);
  fh1::UiObject mat_tex1{};
  mat_tex1.kind = fh1::UiObjectKind::kMaterial;
  mat_tex1.name = "MatTex1";
  mat_tex1.colour = {1.0f, 1.0f, 1.0f, 1.0f};
  const int o_mat1 = add_obj(mat_tex1);
  fh1::UiObject tex1{};
  tex1.kind = fh1::UiObjectKind::kTexture;
  tex1.name = "Tex1";
  tex1.owner = sc.objects[size_t(o_mat1)].id;
  tex1.path = "T:UI4/Common/StatBar.xds";
  tex1.matrix = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  tex1.tex_sampler_enums = {0, 0, 1, 1};
  (void)add_obj(tex1);
  (void)add_node(-1, o_tex1, 0.0f, 0.0f, 100.0f, 10.0f);

  return sc;
}

void test_fit_title_tape_and_visible_width() {
  const fh1::UiScene synth = make_synthetic_ui_scene();
  carview::set_ui_scenes(
      [&](const std::string& name) -> const fh1::UiScene* { return (name == "SYNTH_TEST") ? &synth : nullptr; });
  carview::set_ui_textures([](const std::string& key, std::array<float, 4>& uv) -> bool {
    if (key.empty()) return false;
    uv = {0.1f, 0.2f, 0.9f, 0.8f};  // u_span = 0.8
    return true;
  });

  // 1) fit_title_tape crops all 3 tape strips tightly and hides Clipon.
  carview::SceneScreen sc("SYNTH_TEST");
  check(sc.ok(), "synthetic SceneScreen resolves");
  const int tt = sc.node("TitleTape");
  carview::ui4hud::fit_title_tape(sc, tt, "VIDEO", 36.0f);
  for (const char* strip_nm : {"Crisp_Tape", "Smudge_Tape", "ScreenTitleBg"}) {
    const int n = sc.node(strip_nm);
    const auto it = sc.bindings().by_node.find(n);
    check(it != sc.bindings().by_node.end() && it->second.visible_width.has_value(),
          "fit_title_tape sets visible_width on tape strip");
    if (it != sc.bindings().by_node.end() && it->second.visible_width.has_value()) {
      const float vw = *it->second.visible_width;
      check(vw >= 120.0f && vw < 320.0f, "fit_title_tape crops 600px strip tightly to short VIDEO label");
    }
  }
  const int clipon = sc.node("Clipon");
  const auto cit = sc.bindings().by_node.find(clipon);
  check(cit != sc.bindings().by_node.end() && cit->second.visible.has_value() && !*cit->second.visible,
        "fit_title_tape hides Clipon");

  // 2) SceneDraw::model visible_width cropping for ntex == 0, tex_override, and ntex == 1.
  const carview::SceneDraw sd(&synth);
  const carview::SceneFrame f{0.0f, 0.0f, 1.0f};
  const int solid_n = sd.find("SolidQuad");
  const int tex1_n = sd.find("Tex1Quad");

  carview::ui::List list_solid;
  check(sd.model(list_solid, f, solid_n, 1.0f, 0.0f, 0.0f, /*visible=*/80.0f),
        "ntex==0 model draws with visible_width");
  check(list_solid.items().size() == 1u && near_f(list_solid.items()[0].rect[0], 540.0f) &&
            near_f(list_solid.items()[0].rect[2], 620.0f),
        "ntex==0 rect cropped from 200px to visible_width=80px");

  carview::ui::List list_ovr;
  check(sd.model(list_ovr, f, solid_n, 1.0f, 0.0f, 0.0f, /*visible=*/50.0f, 0u, "TEST/BAR"),
        "tex_override model draws with visible_width");
  check(list_ovr.items().size() == 1u && near_f(list_ovr.items()[0].rect[0], 540.0f) &&
            near_f(list_ovr.items()[0].rect[2], 590.0f) && near_f(list_ovr.items()[0].q[2], 0.3f, 0.01f),
        "tex_override crops quad to 50px and scales UV u1 proportionally (0.1 + 0.8 * 0.25 = 0.3)");

  carview::ui::List list_t1;
  check(sd.model(list_t1, f, tex1_n, 1.0f, 0.0f, 0.0f, /*visible=*/100.0f), "ntex==1 model draws with visible_width");
  check(list_t1.items().size() == 1u && near_f(list_t1.items()[0].rect[0], 540.0f) &&
            near_f(list_t1.items()[0].rect[2], 640.0f) && near_f(list_t1.items()[0].q[2], 0.5f, 0.01f),
        "ntex==1 crops quad to 100px and scales UV u1 proportionally (0.1 + 0.8 * 0.5 = 0.5)");

  // 3) NodeOverride::dz defaults to 0 and shifts draw_subtree Z-sort order (negative dz draws in front).
  const carview::NodeOverride def_ov{};
  check(def_ov.dz == 0.0f, "NodeOverride::dz defaults to 0.0f");
  carview::SceneBindings zb;
  zb.index(solid_n).dz = -21.0f;
  carview::ui::List list_z;
  check(sd.draw_subtree(list_z, f, -1, zb) >= 2, "draw_subtree emits both SolidQuad and Tex1Quad");
  check(list_z.items().size() >= 2u && list_z.items().back().kind == carview::ui::kRoundRect,
        "negative NodeOverride::dz brings SolidQuad (kRoundRect) in front of Tex1Quad");

  carview::set_ui_scenes(nullptr);
  carview::set_ui_textures(nullptr);
}

int add_hud_node(fh1::UiScene& scene, const char* name, fh1::UiObjectKind kind, int parent, float x, float y,
                 float width = 0.0f, float height = 0.0f) {
  const int index = static_cast<int>(scene.nodes.size());
  fh1::UiObject obj{};
  obj.id = static_cast<uint32_t>(scene.objects.size() + 1);
  obj.kind = kind;
  obj.name = name;
  obj.text_size = 20;
  scene.objects.push_back(std::move(obj));
  fh1::UiNode node{};
  node.object = scene.objects.back().id;
  node.object_index = static_cast<int>(scene.objects.size() - 1);
  node.parent = parent;
  node.x = x - 640.0f;
  node.y = 360.0f - y;
  node.sx = node.sy = node.sz = 1.0f;
  node.drawable = kind != fh1::UiObjectKind::kGroup;
  node.bounds_min = {-width / 2.0f, -height / 2.0f, 0.0f};
  node.bounds_max = {width / 2.0f, height / 2.0f, 0.0f};
  scene.nodes.push_back(node);
  return index;
}

void test_install_upgrades_modal() {
  fh1::UiScene scene;
  auto add = [&scene](const char* name, fh1::UiObjectKind kind, int parent, float x, float y, float width = 0.0f,
                      float height = 0.0f) { return add_hud_node(scene, name, kind, parent, x, y, width, height); };
  using Kind = fh1::UiObjectKind;
  const int popup = add("Popup", Kind::kGroup, -1, 640, 360);
  const int group = add("Group", Kind::kGroup, popup, 640, 360);
  add("TitleTapeText", Kind::kText, group, 423, 159);
  add("MainPanel", Kind::kModel, group, 640, 331, 434, 192);
  add("MainPanel02", Kind::kModel, group, 640, 660, 434, 68);
  const int dialog = add("Group_DIALOG", Kind::kGroup, group, 640, 360);
  const int previous = add("Group_PREVIOUS", Kind::kGroup, dialog, 443, 290);
  add("TEXT_WEIGHT_PREVIOUS", Kind::kText, previous, 443, 275);
  const int updated = add("Group_NEW", Kind::kGroup, dialog, 833, 290);
  add("TEXT_WEIGHT_NEW", Kind::kText, updated, 833, 275);
  const int price = add("GroupPrice", Kind::kGroup, dialog, 640, 521);
  add("TEXT_PRICE", Kind::kText, price, 822, 521);
  const int bar = add("Bar", Kind::kGroup, price, 640, 521);
  add("Rectangle", Kind::kModel, bar, 640, 521, 450, 34);
  carview::set_ui_scenes([&scene](const std::string& name) -> const fh1::UiScene* {
    return name == "554_I_INSTALL_UPGRADES" ? &scene : nullptr;
  });

  carview::ui4hud::InstallUpgradesModalSpec spec{
      .prev_weight = "1,397 kg", .new_weight = "1,290 kg", .price_text = "45,800 Cr", .draw_footer = false};
  carview::ui::List out;
  check(carview::ui4hud::draw_install_upgrades_modal(out, spec, 1280, 720), "closed retail branches draw bound fields");
  carview::ui::HitZone hit{};
  check(out.hit_test(640, 547, hit) && hit.group == carview::ui::kHitConfirm, "Buy hit follows the comparison panel");
  for (const float x : {423.0f, 443.0f, 833.0f, 822.0f}) {
    const auto at_bound_text = [x](const auto& item) {
      return item.kind == carview::ui::kGlyph && item.rect[0] >= x - 5.0f && item.rect[0] < x + 20.0f;
    };
    check(std::ranges::any_of(out.items(), at_bound_text), "modal renders title, both weights and price");
  }
  carview::set_ui_scenes(nullptr);
}

void test_driving_objective_safe_area() {
  using Kind = fh1::UiObjectKind;
  fh1::UiScene scene;
  const int root = add_hud_node(scene, "HUDInstruction", Kind::kGroup, -1, 0, 0);
  const int instruction = add_hud_node(scene, "InstructionText", Kind::kGroup, root, 0, 0);
  const int line = add_hud_node(scene, "Line1", Kind::kGroup, instruction, 0, 0);
  const int bar = add_hud_node(scene, "Bar", Kind::kGroup, line, 0, 0);
  add_hud_node(scene, "Text", Kind::kText, bar, -25, -3);
  add_hud_node(scene, "Icon", Kind::kModel, bar, -48, -3, 16, 16);
  const int bottom = add_hud_node(scene, "ObjectiveBottom", Kind::kGroup, root, 640, 675);
  const int states = add_hud_node(scene, "States", Kind::kGroup, bottom, 640, 675);
  const int subtitle = add_hud_node(scene, "Bar", Kind::kGroup, states, 640, 675);
  add_hud_node(scene, "Text", Kind::kText, subtitle, 605, 675);
  carview::set_ui_scenes([&scene](const std::string& name) { return name == "947_HUD" ? &scene : nullptr; });

  carview::ui4hud::HudInstructionSpec spec{.text = "Drive to the Festival"};
  carview::ui::List out;
  check(carview::ui4hud::render_hud_instruction(out, spec, 1280, 720, 1), "renders native arrival instruction");
  check(std::ranges::all_of(out.items(),
                            [](const auto& item) {
                              return item.rect[0] >= 23 && item.rect[1] >= 23 && item.rect[2] < 600 &&
                                     item.rect[3] < 150;
                            }),
        "arrival label and icon remain within the top-left safe area");
  check(std::ranges::any_of(out.items(), [](const auto& item) { return item.kind == carview::ui::kRoundRect; }),
        "arrival binds Bar/Icon alongside Bar/Text");
  out.clear();
  spec.text = "Subtitle";
  spec.bottom_subtitle = true;
  check(carview::ui4hud::render_hud_instruction(out, spec, 1280, 720, 1), "renders native subtitle bar");
  check(std::ranges::all_of(out.items(), [](const auto& item) { return item.rect[0] > 550 && item.rect[1] > 610; }),
        "subtitle binds ObjectiveBottom/States/Bar without drawing arrival");
  carview::set_ui_scenes(nullptr);
}

void test_native_radio_binding() {
  using Kind = fh1::UiObjectKind;
  fh1::UiScene scene;
  const int root = add_hud_node(scene, "RadioStation", Kind::kGroup, -1, 0, 0);
  const int full = add_hud_node(scene, "CompleteElement", Kind::kGroup, root, 0, 0);
  const int content = add_hud_node(scene, "Content", Kind::kGroup, full, 0, 0);
  const int logos = add_hud_node(scene, "RSLogos", Kind::kGroup, content, 0, 0);
  const int off = add_hud_node(scene, "RadioOffIcon", Kind::kGroup, logos, 0, 0);
  add_hud_node(scene, "Text", Kind::kText, off, 985, 350);
  for (const char* logo : {"Hud/Radio/RS_BassArena.tga", "Hud/Radio/RS_Pulse.tga"}) {
    add_hud_node(scene, "Logo", Kind::kModel, logos, 1000, 350, 80, 30);
    const auto mat_id = uint32_t(scene.objects.size() + 1);
    scene.objects.push_back({.kind = Kind::kMaterial, .id = mat_id, .colour = {1, 1, 1, 1}});
    scene.objects.push_back({.kind = Kind::kTexture,
                             .owner = mat_id,
                             .path = logo,
                             .matrix = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},
                             .tex_sampler_enums = {0, 0, 1, 1}});
  }
  const int track = add_hud_node(scene, "Track", Kind::kGroup, content, 0, 0);
  const int artist = add_hud_node(scene, "Artist", Kind::kGroup, content, 0, 0);
  add_hud_node(scene, "Text", Kind::kText, track, 985, 395);
  add_hud_node(scene, "Text", Kind::kText, artist, 985, 430);
  carview::set_ui_scenes([&scene](const std::string& name) { return name == "H_RADIO_ONLY" ? &scene : nullptr; });
  carview::set_ui_textures([](const std::string& key, std::array<float, 4>& uv) {
    const bool pulse = shift::core::iends_with_ascii(key, "RS_Pulse");
    uv = pulse ? std::array{0.5f, 0.5f, 0.8f, 0.8f} : std::array{0.1f, 0.1f, 0.4f, 0.4f};
    return true;
  });
  carview::ui::List out;
  check(carview::render_radio_hud(out, {"Luna", "Bombay Bicycle Club", "RS_Pulse"}, 1280, 720),
        "renders native radio with track and artist");
  check(std::ranges::count_if(out.items(), [](const auto& item) { return item.kind == carview::ui::kImage; }) == 1 &&
            std::ranges::any_of(
                out.items(),
                [](const auto& item) { return item.kind == carview::ui::kImage && near_f(item.q[0], 0.5f, 0.01f); }),
        "binds the authored Pulse texture rather than the first station");
  for (const float y : {395.0f, 430.0f}) {
    check(std::ranges::any_of(out.items(),
                              [y](const auto& item) {
                                return item.kind == carview::ui::kGlyph && std::fabs(item.rect[1] - y) < 16.0f;
                              }),
          "radio binds both metadata lines");
  }
  out.clear();
  check(carview::render_radio_hud(out, {.title = "RADIO OFF", .off = true}, 1280, 720), "renders the native off pill");
  check(std::ranges::all_of(out.items(),
                            [](const auto& item) {
                              return item.kind == carview::ui::kGlyph && std::fabs(item.rect[1] - 350.0f) < 16.0f;
                            }),
        "RadioOffIcon suppresses station logo, artist, and track");
  carview::set_ui_scenes(nullptr);
  carview::set_ui_textures(nullptr);
}

void test_driving_map_profile_and_cursor() {
  carview::MapProfileStyle profile;
  const auto xml = R"(<MapRenderProfiles><Profile>
    <animations><animation name='visit'>
      <frame><key type='posX' value='10'/><key type='posY' value='30'/>
        <key type='posX2' value='20'/><key type='posY2' value='40'/></frame>
      <frame advance='0.6'><trigger type='reveal' value='next'/></frame>
      <frame advance='0.6'><trigger type='set_cursor' value='set'/></frame>
    </animation></animations>
    <Group><Filter tag='road_type' value='freeway'/>
      <Symbolizer type='line_coloured_noalpha' sort_order='130'><Size value='14'/>
        <ColourSecondary r='199' g='182' b='99' a='255'/></Symbolizer>
      <Symbolizer type='line_fade_lr' sort_order='90'><Size value='14'/></Symbolizer></Group>
    <Group><Filter tag='road_type' value='dirt'/>
      <Symbolizer type='line_coloured' sort_order='100'><Size value='10'/></Symbolizer></Group>
    <Group><Filter tag='type' value='route'/>
      <Symbolizer type='line_coloured' sort_order='165'><Size value='14'/><ColourPrimary r='74' g='238' b='97'/>
        <ColourSecondary r='74' g='238' b='97' a='0'/></Symbolizer>
      <Symbolizer type='icon_facing'><DynamicSize value='75'/><Atlas x='3' y='5'/></Symbolizer></Group>
    <Group><Filter tag='grid_control' value='north'/>
      <Symbolizer type='tiles'><Texture value='terrain/fine.tga'/><Tiles horizontal='5' vertical='3'/>
        <Size value='12000'/><Offset x='-7000' z='-11000'/></Symbolizer></Group>
    <Group><Filter tag='activity_type' value='destinationarea'/>
      <Symbolizer type='icon_up'><DynamicSize value='45'/><DynamicSnapSize value='35'/>
        <Atlas x='5' y='0' h='2' x_slots='8' y_slots='8'/>
        <ColourPrimary r='192' g='190' b='195' a='230'/></Symbolizer></Group>
    <Group><Filter tag='activity_type' value='bucket_list_slot'/>
      <Symbolizer type='icon_facing_stunt' sort_order='480'><DynamicSize value='45'/><DynamicSnapSize value='36'/>
        <Atlas x='1' y='1' x_slots='8' y_slots='8'/></Symbolizer></Group>
  </Profile></MapRenderProfiles>)";
  check(carview::parse_map_profile(xml, profile), "map profile parses retail wrapper and symbolizers");
  const auto reveal = profile.reveals.find("visit");
  check(reveal != profile.reveals.end() && reveal->second.cues.size() == 2, "reads the authored reveal cues");
  if (reveal != profile.reveals.end()) {
    carview::MapRevealPlayback playback;
    playback.pending = {{1, {11.0, 0.0, 30.0}}, {2, {20.0, 4.0, 40.0}}};
    for (int tick = 0; tick < 17; ++tick) (void)playback.step(reveal->second, 0.10f);
    check(playback.hides(1) && playback.hides(2), "long render frames cannot skip a reveal cue");
    (void)playback.step(reveal->second, 0.10f);
    check(playback.hides(1) && !playback.hides(2), "reveals the marker nearest the secondary focus first");
    std::optional<std::array<double, 2>> cursor;
    for (int tick = 0; tick < 19; ++tick)
      if (auto next = playback.step(reveal->second, 0.10f)) cursor = next;
    check(!playback.hides(1) && cursor && *cursor == std::array{20.0, 40.0},
          "final cursor cue uses the secondary focus and drains unconsumed markers");
  }
  check(profile.roads.size() == 3 && profile.roads[0].fade && profile.roads[1].filter_value == "dirt" &&
            profile.roads[2].color.r == 199,
        "road passes honor sort_order across road groups");
  check(profile.route.size() == 1 && profile.route[0].width == 14 && profile.route[0].color.g == 238 &&
            profile.route[0].color.a == 255,
        "route keeps the opaque green stroke and profile width");
  check(profile.endpoint.valid() && profile.endpoint.cell_x == 3 && profile.endpoint.cell_y == 5,
        "route endpoint gets its atlas cell");
  check(profile.backgrounds.size() == 1, "map profile carries the authored background");
  if (!profile.backgrounds.empty()) {
    const auto& layer = profile.backgrounds.front();
    const auto bounds = layer.bounds();
    check(layer.texture == "terrain/fine.tga" && bounds.west_x == -7000.0 && bounds.width_x == 20000.0 &&
              bounds.north_z == 1000.0 && bounds.height_z == 12000.0,
          "tile grid and offset define the same world extent for roads and imagery");
    float u = 0.0f, v = 0.0f;
    check(carview::world_to_map_uv(bounds, 13000.0, -11000.0, u, v) && u == 1.0f && v == 1.0f,
          "authored southeast corner reaches the southeast map pixel");
  }
  const auto destination = profile.activity_icons.find("destinationarea");
  check(destination != profile.activity_icons.end() && destination->second.h == 2 &&
            destination->second.size == 45.0f && destination->second.snap_size == 35.0f &&
            destination->second.color.a == 230,
        "destination marker carries its two-cell extent, authored size, snap and tint");
  const auto bucket = profile.activity_icons.find("bucket_list_slot");
  check(bucket != profile.activity_icons.end() && bucket->second.x == 1 && bucket->second.y == 1 &&
            bucket->second.size == 45.0f && bucket->second.snap_size == 36.0f && bucket->second.sort_order == 480,
        "stunt markers use their authored atlas icon, snap radius and drawing order");

  carview::MapCursorParams params;
  carview::SharedMapCursor cursor;
  cursor.reset(0.5f, 0.5f);
  cursor.step(0.15f, -0.15f, 0.1f, params);
  check(cursor.u() == 0.5f && cursor.v() == 0.5f, "cursor ignores stick input inside the dead zone");
  cursor.reset(0.98f, 0.02f);
  const auto view = cursor.update_viewport(0.25f, 0.20f, params);
  check(near_f(view[0], 0.5f, 1e-5f) && view[1] == 0.0f && view[2] == 1.0f && near_f(view[3], 0.4f, 1e-5f),
        "viewport follows the cursor without sampling beyond the map");
  const auto snap = cursor.snap_to_poi({{0.98f, 0.02f, 7, true}}, view, 1280, 720, params);
  check(snap.snapped && snap.poi_id == 7, "POI snapping uses the clamped viewport");

  const carview::DrivingMinimapProjection projection(10.0, 20.0, 0.0, 155.0);
  const auto p = projection.project(50.0, 80.0);
  const auto raster = projection.to_radar(p, 112.0f, 112.0f, 112.0f);
  const auto radar = projection.to_radar(p, 179.0f, 537.0f, 104.0f);
  check(near_f((raster[0] - 112.0f) / 112.0f, (radar[0] - 179.0f) / 104.0f, 1e-5f) &&
            near_f((raster[1] - 112.0f) / 112.0f, (radar[1] - 537.0f) / 104.0f, 1e-5f),
        "raster and icon positions use the same perspective");
}

void test_fh2_world_map_cursor_travel() {
  const carview::MapCursorParams params{.pan_speed_u_per_s = 0.2526f,
                                        .pan_speed_v_per_s = 0.2529f,
                                        .min_u = 0.1029f,
                                        .max_u = 0.9270f,
                                        .min_v = 0.2129f,
                                        .max_v = 0.7871f,
                                        .snap_radius_px = 64.0f,
                                        .follow_margin_x = 0.18f,
                                        .follow_margin_y = 0.18f};
  constexpr float kSisteronU = 0.1372745f;
  constexpr float kSisteronV = 0.2272808f;
  constexpr float kCornerStick = 32000.0f / 32767.0f;
  constexpr float kGlideStick = 22000.0f / 32767.0f;
  constexpr float kHalfU = 0.5f / 1.51f;
  constexpr float kHalfV = kHalfU * 0.9375f;
  const std::vector<carview::MapCursorPoi> hubs{{0.794535f, 0.322108f, 0, true}, {0.3327375f, 0.567711f, 1, true}};
  carview::SharedMapCursor cursor;
  const auto hold = [&cursor, &params](float x, float y, int ticks) {
    for (int tick = 0; tick < ticks; ++tick) {
      cursor.step(x, y, 0.02f, params);
      cursor.update_viewport(kHalfU, kHalfV, params);
    }
  };

  cursor.reset(kSisteronU, kSisteronV);
  hold(kCornerStick, -kCornerStick, 190);  // 3.80 s to the northeast corner.
  check(cursor.u() == params.max_u && cursor.v() == params.min_v, "Montellino approach reaches the northeast bounds");
  hold(0.0f, kGlideStick, 61);
  hold(-kGlideStick, 0.0f, 63);
  check(near_f(cursor.u() - params.max_u, -0.1129711f, 1e-5f) && near_f(cursor.v() - params.min_v, 0.1095147f, 1e-5f),
        "Montellino approach travels the calibrated UV distance in 1.22 s south and 1.26 s west");
  const auto montellino = cursor.snap_to_poi(hubs, cursor.update_viewport(kHalfU, kHalfV, params), 1280, 720, params);
  check(montellino.snapped && montellino.poi_id == 0 && montellino.dist_px < 40.0f, "cursor snaps to Montellino Hub");

  cursor.reset(kSisteronU, kSisteronV);
  hold(-kCornerStick, kCornerStick, 175);  // 3.50 s to the southwest corner.
  check(cursor.u() == params.min_u && cursor.v() == params.max_v, "Nice approach reaches the southwest bounds");
  hold(kGlideStick, 0.0f, 139);
  hold(0.0f, -kGlideStick, 122);
  check(near_f(cursor.u() - params.min_u, 0.2492538f, 1e-5f) && near_f(cursor.v() - params.max_v, -0.2190293f, 1e-5f),
        "Nice approach travels the calibrated UV distance in 2.78 s east and 2.44 s north");
  const auto nice = cursor.snap_to_poi(hubs, cursor.update_viewport(kHalfU, kHalfV, params), 1280, 720, params);
  check(nice.snapped && nice.poi_id == 1 && nice.dist_px < 40.0f, "cursor snaps to Nice Massena Hub");
}

void test_fullscreen_map_zoom_and_snap() {
  carview::MapZoom zoom;
  check(near_f(zoom.step(0.0f, 0.0f), 1.0f, 1e-5f), "map zoom starts at authored overview");
  float rate = 1.0f;
  for (int i = 0; i < 60; ++i) rate = zoom.step(1.0f, 1.0f / 60.0f);
  check(near_f(rate, 3.8f, 0.01f), "continuous input reaches authors' nearest zoom");
  for (int i = 0; i < 60; ++i) rate = zoom.step(-1.0f, 1.0f / 60.0f);
  check(near_f(rate, 1.0f, 0.01f), "reversing the input restores the overview");

  const auto view = carview::clamp_map_viewport(0.01f, 0.99f, 0.2f, 0.3f, {0.10f, 0.12f, 0.9f, 0.88f});
  check(near_f(view[0], 0.1f, 1e-5f) && near_f(view[3], 0.88f, 1e-5f),
        "camera pans to authored image edges without sampling past them");
  carview::SharedMapCursor cursor;
  cursor.reset(0.5f, 0.5f);
  const auto snap = cursor.snap_to_poi({{0.522f, 0.5f, 1, false, 20.0f}, {0.522f, 0.5f, 2, false, 35.0f}},
                                       carview::kWholeMapUv, 1280.0f, 720.0f, {});
  check(snap.poi_id == 2, "a race acquires the cursor outside an overlapping board's smaller authored radius");
}

void test_career_map_completion_icons() {
  carview::MapProfileStyle profile;
  const auto xml = R"(<MapRenderProfiles><Profile>
    <Group name='career event'><Filter tag='activity_type' value='race'/>
      <Symbolizer type='icon_up_career' sort_order='530'><DynamicSize value='45'/><DynamicSnapSize value='35'/>
        <Atlas x='1' y='0' x_slots='8' y_slots='8'/></Symbolizer>
      <Symbolizer type='icon_up_career_new' sort_order='545'><DynamicSize value='45'/>
        <DynamicFinalOffset x='0' y='0' z='37'/><Atlas x='3' y='4' x_slots='8' y_slots='8'/></Symbolizer>
    </Group>
    <Group name='street race'><Filter tag='activity_type' value='streetrace'/>
      <Symbolizer type='icon_up_career' sort_order='520'><DynamicSize value='45'/>
        <Atlas x='2' y='1' x_slots='8' y_slots='8'/></Symbolizer>
      <Symbolizer type='icon_up_career_new' sort_order='525'><DynamicSize value='45'/>
        <DynamicFinalOffset x='0' y='0' z='37'/><Atlas x='3' y='4' x_slots='8' y_slots='8'/></Symbolizer>
    </Group>
    <Group name='exhibition_plane'><Filter tag='activity_type' value='exhibition_plane'/>
      <Symbolizer type='icon_up_career' sort_order='530'><DynamicSize value='45'/>
        <Atlas x='2' y='2' w='2' h='1' x_slots='8' y_slots='8'/></Symbolizer>
      <Symbolizer type='icon_up_career_new' sort_order='535'><DynamicSize value='45'/>
        <Atlas x='3' y='4' x_slots='8' y_slots='8'/></Symbolizer>
    </Group>
  </Profile></MapRenderProfiles>)";
  check(carview::parse_map_profile(xml, profile), "career profile parses base and NEW badge symbolizers");

  carview::ResolvedMapActivityIcon out{};
  // Unplayed circuit: orange circuit (2, 0) with NEW badge (3, 4).
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kCircuit, false, false},
                                           out) &&
            out.icon.x == 2 && out.icon.y == 0 && out.show_new_badge && out.new_badge.x == 3 && out.new_badge.y == 4 &&
            near_f(out.new_badge_offset_z, 37.0f, 1e-3f),
        "unplayed circuit uses orange circuit icon and NEW badge");
  // Finished outside podium (e.g. P8): stays orange circuit (2, 0), clears NEW badge.
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kCircuit, false, true},
                                           out) &&
            out.icon.x == 2 && out.icon.y == 0 && !out.show_new_badge,
        "non-podium finished circuit stays orange without NEW badge");
  // Podiumed circuit (P1-P3): turns blue circuit (3, 0), clears NEW badge.
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kCircuit, true, true},
                                           out) &&
            out.icon.x == 3 && out.icon.y == 0 && !out.show_new_badge,
        "podiumed circuit turns blue without NEW badge");
  // Sprint unplayed vs podiumed: (1, 0) orange -> (0, 0) blue.
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kSprint, false, false},
                                           out) &&
            out.icon.x == 1 && out.icon.y == 0 && out.show_new_badge,
        "unplayed sprint uses orange sprint icon");
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kSprint, true, true},
                                           out) &&
            out.icon.x == 0 && out.icon.y == 0 && !out.show_new_badge,
        "podiumed sprint turns blue");
  // Street race unplayed vs podiumed: (2, 1) orange -> (4, 0) blue.
  check(carview::resolve_map_activity_icon(
            profile, {8u, "streetrace", carview::MapCareerEventStyle::kStreet, false, true}, out) &&
            out.icon.x == 2 && out.icon.y == 1 && !out.show_new_badge,
        "non-podium street race stays orange without NEW badge");
  check(carview::resolve_map_activity_icon(
            profile, {8u, "streetrace", carview::MapCareerEventStyle::kStreet, true, true}, out) &&
            out.icon.x == 4 && out.icon.y == 0 && !out.show_new_badge,
        "podiumed street race turns blue");
  // Finale uses gold Horizon rosette (0, 1); completed showcase ghosts alpha to 89.
  check(carview::resolve_map_activity_icon(profile, {8u, "race", carview::MapCareerEventStyle::kFinale, false, false},
                                           out) &&
            out.icon.x == 0 && out.icon.y == 1,
        "finale uses Horizon rosette cell");
  check(carview::resolve_map_activity_icon(
            profile, {8u, "exhibition_plane", carview::MapCareerEventStyle::kShowcase, true, true}, out) &&
            out.icon.x == 2 && out.icon.y == 2 && out.icon.w == 2 && out.icon.color.a == 89 && !out.show_new_badge,
        "completed showcase ghosts icon alpha and clears NEW badge");
}

void test_retail_world_map_ux() {
  // 1. Zoom-scaled pan speed & critically-damped cursor spring inertia.
  carview::MapCursorParams p{};
  p.pan_speed_min_u_per_s = 0.05f;
  p.pan_speed_max_u_per_s = 0.55f;
  p.pan_speed_min_v_per_s = 0.05f;
  p.pan_speed_max_v_per_s = 0.55f;
  p.position_spring = 100.0f;
  p.position_damping = 20.0f;
  p.stick_power = 2.0f;
  carview::SharedMapCursor near_c, far_c;
  near_c.reset(0.5f, 0.5f);
  far_c.reset(0.5f, 0.5f);
  for (int i = 0; i < 30; ++i) {
    near_c.step_with_zoom(1.0f, 0.0f, 0.10f, 1.0f / 60.0f, p);
    far_c.step_with_zoom(1.0f, 0.0f, 0.38f, 1.0f / 60.0f, p);
  }
  check(far_c.u() - 0.5f > (near_c.u() - 0.5f) * 2.0f, "panning zoomed out moves >2x faster than zoomed in");
  const float release_u = far_c.u();
  for (int i = 0; i < 15; ++i) far_c.step_with_zoom(0.0f, 0.0f, 0.38f, 1.0f / 60.0f, p);
  check(far_c.u() > release_u && far_c.u() <= far_c.target_u() + 1e-4f,
        "position spring glides smoothly into target after stick release without overshoot");

  // 2. Right Stick Y zooms (up = in, down = out); LT/RT triggers and RB do NOT zoom.
  carview::WorldMapInputState in{};
  carview::WorldMapFilterSet filter{};
  carview::MapZoom zoom;
  zoom.reset({});
  SDL_Event ev{};
  ev.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
  ev.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  ev.gaxis.value = 32767;
  auto r = carview::ui4retail::handle_world_map_sdl_event(ev, in, filter, zoom, true);
  check(r.consumed && near_f(in.zoom_axis(), 0.0f, 1e-5f), "RT trigger does not drive map zoom");
  ev.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
  (void)carview::ui4retail::handle_world_map_sdl_event(ev, in, filter, zoom, true);
  check(near_f(in.zoom_axis(), 0.0f, 1e-5f), "LT trigger does not drive map zoom");
  SDL_Event rb{};
  rb.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  rb.gbutton.button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
  const float before_rb = zoom.target_scale();
  (void)carview::ui4retail::handle_world_map_sdl_event(rb, in, filter, zoom, true);
  check(near_f(zoom.target_scale(), before_rb, 1e-5f), "RB does not zoom the map");

  ev.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHTY;
  ev.gaxis.value = -32767;  // Push Right Stick UP -> zoom IN.
  r = carview::ui4retail::handle_world_map_sdl_event(ev, in, filter, zoom, true);
  check(r.consumed && in.zoom_axis() > 0.99f, "Right Stick UP maps to positive zoom-in axis");
  float rate = 1.0f;
  for (int i = 0; i < 60; ++i) rate = zoom.step_shaped(in.zoom_axis(), 0.2f, 2.0f, 1.0f / 60.0f);
  check(rate > 3.7f, "Right Stick UP zooms in to near scale");

  // 3. Retail 9-row Filter popup: LB opens, Down/A/Left/Right toggle, B closes.
  SDL_Event btn{};
  btn.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  btn.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
  r = carview::ui4retail::handle_world_map_sdl_event(btn, in, filter, zoom, true);
  check(r.consumed && filter.open && r.action == carview::WorldMapAction::kOpenFilter, "LB opens filter popup");
  check(filter.to_bitmask() == carview::kDefaultWorldMapFilterMask, "default filter mask has All + 7 categories on");
  check(filter.matches(8u, 5u, true) && filter.matches(2u, 0u, false), "default filter shows completed & new POIs");
  btn.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_DOWN;  // focus row 1 (New)
  (void)carview::ui4retail::handle_world_map_sdl_event(btn, in, filter, zoom, true);
  btn.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;  // toggle New ON
  r = carview::ui4retail::handle_world_map_sdl_event(btn, in, filter, zoom, true);
  check(r.filter_changed && !filter.matches(8u, 5u, true) && filter.matches(8u, 5u, false),
        "New filter hides completed POIs and keeps uncompleted POIs");
  btn.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_LEFT;  // turn New OFF
  r = carview::ui4retail::handle_world_map_sdl_event(btn, in, filter, zoom, true);
  check(r.filter_changed && filter.ticked[0] && filter.matches(8u, 5u, true), "Left turns row OFF and restores All");
  btn.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;  // close filter popup
  r = carview::ui4retail::handle_world_map_sdl_event(btn, in, filter, zoom, true);
  check(!filter.open && r.action == carview::WorldMapAction::kCloseFilter, "B closes filter popup");
}

}  // namespace

int main() {
  test_loading_defs_catalog();
  test_screen_stack_and_work_transition();
  test_fit_title_tape_and_visible_width();
  test_install_upgrades_modal();
  test_driving_objective_safe_area();
  test_native_radio_binding();
  test_driving_map_profile_and_cursor();
  test_fh2_world_map_cursor_travel();
  test_fullscreen_map_zoom_and_snap();
  test_career_map_completion_icons();
  test_retail_world_map_ux();
  if (g_failures > 0) {
    std::fprintf(stderr, "ui4_phase3_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_phase3_tests: ALL PASSED\n");
  return 0;
}
