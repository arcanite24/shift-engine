// Phase 3 unit tests: LoadingDefsCatalog, Ui4ScreenStack / Ui4WorkTransition,
// ui4hud::fit_title_tape, and SceneDraw::model visible_width cropping.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

#include "fh1data/ui_scene.h"
#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "shift/ui/loading_defs.h"
#include "ui.h"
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
  check(!tx.step(0.6), "work transition waits for work_ready and min_display_s");
  check(!tx.step(0.6), "work transition waits when work_ready is still false");
  tx.mark_work_done();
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

void test_install_upgrades_modal() {
  fh1::UiScene scene;
  auto add = [&](const char* name, fh1::UiObjectKind kind, int parent, float x, float y, float width = 0.0f,
                 float height = 0.0f) {
    const int index = static_cast<int>(scene.nodes.size());
    fh1::UiObject obj{};
    obj.id = static_cast<uint32_t>(index + 1);
    obj.kind = kind;
    obj.name = name;
    obj.text_size = 20;
    scene.objects.push_back(std::move(obj));
    fh1::UiNode node{};
    node.object = scene.objects.back().id;
    node.object_index = index;
    node.parent = parent;
    node.x = x - 640.0f;
    node.y = 360.0f - y;
    node.sx = node.sy = node.sz = 1.0f;
    node.drawable = kind != fh1::UiObjectKind::kGroup;
    node.bounds_min = {-width / 2.0f, -height / 2.0f, 0.0f};
    node.bounds_max = {width / 2.0f, height / 2.0f, 0.0f};
    scene.nodes.push_back(node);
    return index;
  };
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

}  // namespace

int main() {
  test_loading_defs_catalog();
  test_screen_stack_and_work_transition();
  test_fit_title_tape_and_visible_width();
  test_install_upgrades_modal();
  if (g_failures > 0) {
    std::fprintf(stderr, "ui4_phase3_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_phase3_tests: ALL PASSED\n");
  return 0;
}
