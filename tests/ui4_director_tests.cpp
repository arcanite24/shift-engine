// M5.2 Layer 2 Unified Anark Evaluator, Contracts, Behaviors & Director Tests:
//   - Cubic Bezier & dynamic_start curve rescaling
//   - kStartTime / kEndTime / kTimeOffset active visibility windows
//   - Child auto-enter into slide 1 (fireExit = false) & finite timeline -> GOTONEXTSLIDE (clamped)
//   - All 9 retail contracts (SUPER_STACKER, SUPER_STACKER_LINKAGE, PROGRESS_BAR, SPINNER,
//     PAUSE_MENU_BUTTON, SCROLL_BAR, SLIDER, LIST, HUD_COMBINED_NOTIFICATION)
//   - DataBoundText rich markup + PromptGlyphMapper + Localizable + EventFire
//   - AspectLayout framing (1280x720, 1920x1035, 2560x1080) + edge-to-edge full-bleed backdrops
//   - Ui4SceneDirector persistent OUTRO -> swap -> INTRO stack, focus memory, ResPack epoch switch,
//     BackdropBlurProfile fade, and ui4audio cue emission
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "shift/ui/ui4_director.h"

namespace v4 = shift::ui::v4;

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

v4::PropertyValue make_float_prop(uint32_t h, float v) {
  v4::PropertyValue pv{};
  pv.attr_hash = h;
  pv.type = v4::ValueType::kFloat;
  std::memcpy(&pv.raw_u32, &v, sizeof(v));
  return pv;
}

v4::PropertyValue make_int_prop(uint32_t h, int32_t v) {
  v4::PropertyValue pv{};
  pv.attr_hash = h;
  pv.type = v4::ValueType::kInt;
  pv.raw_u32 = static_cast<uint32_t>(v);
  return pv;
}

v4::PropertyValue make_str_prop(uint32_t h, std::string s, bool custom = false) {
  v4::PropertyValue pv{};
  pv.attr_hash = h;
  pv.type = v4::ValueType::kString;
  pv.is_custom = custom;
  pv.str_value = std::move(s);
  return pv;
}

std::shared_ptr<v4::AnarkSceneV4> make_menu_scene(std::string_view title_text, bool with_backdrop = true) {
  auto sc = std::make_shared<v4::AnarkSceneV4>();
  sc->has_fbf = true;
  sc->has_bsg = true;
  sc->has_bgf = true;
  sc->fbf.version = 1008u;

  // Unit quad geometry
  v4::Geometry quad{};
  quad.index = 0u;
  quad.vertex_count = 4u;
  quad.aabb_min = {-0.5f, -0.5f, 0.0f};
  quad.aabb_max = {0.5f, 0.5f, 0.0f};
  quad.is_unit_quad = true;
  quad.vertices = {
      {{-0.5f, -0.5f, 0.0f}, {0, 0, 1}, {0, 1}},
      {{0.5f, -0.5f, 0.0f}, {0, 0, 1}, {1, 1}},
      {{0.5f, 0.5f, 0.0f}, {0, 0, 1}, {1, 0}},
      {{-0.5f, 0.5f, 0.0f}, {0, 0, 1}, {0, 0}},
  };
  quad.submeshes.push_back({6u, 0u, {0, 1, 2, 0, 2, 3}});
  sc->fbf.geometries.push_back(quad);

  // Objects: 1=root, 10=backdrop model, 11=backdrop mat, 20=title text, 30=stacker, 31/32=items
  v4::FbfObject root{};
  root.kind = 0u;
  root.object_id = 1u;
  root.name = "Root";
  sc->fbf.objects.push_back(root);

  v4::FbfObject bg{};
  bg.kind = 4u;
  bg.object_id = 10u;
  bg.name = "Backdrop";
  bg.model.geometry_index = 0u;
  bg.model.base_opacity = 1.0f;
  sc->fbf.objects.push_back(bg);

  v4::FbfObject mat{};
  mat.kind = 5u;
  mat.object_id = 11u;
  mat.name = "BackdropMat";
  mat.material.owner_model_id = 10u;
  mat.material.diffuse = {0.05f, 0.06f, 0.08f, 0.85f};
  sc->fbf.objects.push_back(mat);

  v4::FbfObject txt{};
  txt.kind = 1u;
  txt.object_id = 20u;
  txt.name = "Title";
  txt.text.default_text = std::string(title_text);
  txt.text.box_width = 0.4f;
  txt.text.box_height = 0.1f;
  txt.text.font_name = "B";
  txt.text.font_size = 28u;
  txt.text.effect.has_effects = true;
  txt.text.effect.outline_enable = true;
  txt.text.effect.outline_width = 2.0f;
  sc->fbf.objects.push_back(txt);

  // BSG nodes
  sc->bsg.nodes.push_back(
      {-1, 1u, 1u, {0, 0, 0}, {0, 0, 0}, {1, 1, 1}, {0, 0, 0}, {}, {}, 1.0f, 0xFFu, 4, 0, 0, false});
  if (with_backdrop) {
    sc->bsg.nodes.push_back(
        {0, 10u, 2u, {0, 0, 0}, {0, 0, 0}, {1280, 720, 1}, {0, 0, 0}, {}, {}, 1.0f, 0u, 4, 0, 0, true});
  }
  sc->bsg.nodes.push_back({0, 20u, 5u, {0, 200, 0}, {0, 0, 0}, {1, 1, 1}, {0, 0, 0}, {}, {}, 1.0f, 0u, 4, 0, 0, true});

  // BGF elements: 0=Root (INTRO/SHOWN/OUTRO), 1=Backdrop, 2=Title (DataBoundText), 3=Stacker, 4=Item0, 5=Item1
  sc->bgf.elements.resize(6u);
  sc->bgf.elements[0] = {v4::hash31("Root"), -1, 1u, 7u, 0x05u, true, true, 0u, 200u, {}};
  sc->bgf.elements[1] = {v4::hash31("Backdrop"), 0, 10u, 4u, 0x01u, true, false, 0u, 0u, {}};
  sc->bgf.elements[2] = {v4::hash31("Title"),
                         0,
                         20u,
                         1u,
                         0x01u,
                         true,
                         false,
                         0u,
                         0u,
                         {make_str_prop(v4::attr_hash27("BehaviorScripts"), "DataBoundText.lua"),
                          make_str_prop(v4::attr_hash27("DataKey"), "screen_title", true)}};
  sc->bgf.elements[3] = {v4::hash31("MenuStacker"), 0, 30u, 8u, 0x01u, true, false, 0u, 0u, {}};
  sc->bgf.elements[4] = {
      v4::hash31("Item0"), 3, 31u, 7u, 0x01u, true, true, 0u, 100u, {make_float_prop(v4::prop_hash::kPosY, 100.0f)}};
  sc->bgf.elements[5] = {
      v4::hash31("Item1"), 3, 32u, 7u, 0x01u, true, true, 0u, 100u, {make_float_prop(v4::prop_hash::kPosY, 40.0f)}};

  sc->bgf.contracts.push_back({3u, {"SUPER_STACKER"}});

  // Root slides: 0=Master, 1=INTRO (150ms), 2=SHOWN (0ms), 3=OUTRO (120ms)
  auto add_slide = [&](uint32_t owner, const char* name, uint32_t dur_ms) {
    v4::BgfSlide sl{};
    sl.owner_elem_idx = owner;
    sl.name = name;
    sl.duration_ms = dur_ms;
    // Retail Anark BGF SlideClock flags: bits 0..1 = loop_count (0=infinite, 1=play once).
    sl.flags = (dur_ms > 0u) ? 1u : 0u;
    sl.tracks.push_back({owner, true, {}, {}});
    sc->bgf.slides.push_back(std::move(sl));
  };
  add_slide(0u, "Master Slide", 0u);
  add_slide(0u, "INTRO", 150u);
  add_slide(0u, "SHOWN", 0u);
  add_slide(0u, "OUTRO", 120u);

  // Item slides: Master, BLUR, FOCUS, SELECT
  for (uint32_t item : {4u, 5u}) {
    add_slide(item, "Master Slide", 0u);
    add_slide(item, "BLUR", 100u);
    add_slide(item, "FOCUS", 100u);
    add_slide(item, "SELECT", 100u);
  }
  return sc;
}

void test_bezier_and_dynamic_start() {
  v4::BgfCurve c{};
  c.enabled = true;
  c.dynamic_start = true;
  c.keys = {
      {0u, 0.0f, 100u, 25.0f, 200u, 75.0f},
      {300u, 100.0f, 0u, 0.0f, 0u, 0.0f},
  };
  CHECK(std::fabs(v4::evaluate_curve_v4(c, 0.0f) - 0.0f) < 1e-3f);
  CHECK(std::fabs(v4::evaluate_curve_v4(c, 150.0f) - 50.0f) < 1e-2f);
  CHECK(std::fabs(v4::evaluate_curve_v4(c, 300.0f) - 100.0f) < 1e-3f);

  // Interrupted mid-flight at live_value = 50 -> key[0] captures 50, handles rescale proportionally
  v4::restart_dynamic_curve_v4(c, 50.0f);
  CHECK(std::fabs(c.keys[0].value - 50.0f) < 1e-4f);
  CHECK(std::fabs(c.keys[0].c1_value - 62.5f) < 1e-3f);
  CHECK(std::fabs(c.keys[0].c2_value - 87.5f) < 1e-3f);
}

void test_child_auto_enter_and_time_windows() {
  auto sc = make_menu_scene("WINDOW_TEST", false);
  // Give element 2 (Title) a [50ms..120ms] active window
  sc->bgf.elements[2].properties.push_back(make_int_prop(v4::prop_hash::kStartTime, 50));
  sc->bgf.elements[2].properties.push_back(make_int_prop(v4::prop_hash::kEndTime, 120));

  v4::AnarkSceneInstance inst;
  CHECK(inst.init("test_win", sc));
  inst.mutable_element(0u)->auto_advance_on_end = true;

  // First tick: auto-enters slide 1 ("INTRO") with fireExit=false, clock at 20ms (< 50ms window)
  inst.tick(0.02f);
  CHECK(inst.current_slide_name(0u) == "INTRO");
  CHECK(inst.current_slide_name(4u) == "BLUR");  // child auto-enter slide 1!
  CHECK(inst.last_frame_lists().slide_exit.empty());

  v4::Ui4DrawList dl;
  const auto aspect = shift::ui::AspectLayout::compute(1280.0f, 720.0f);
  inst.emit_draw_list(aspect, nullptr, nullptr, dl);
  CHECK(dl.commands.empty());  // t=20ms < start_time=50ms -> hidden!

  // Advance to 80ms (inside [50..120]) -> visible!
  inst.tick(0.06f);
  dl.clear();
  inst.emit_draw_list(aspect, nullptr, nullptr, dl);
  CHECK(dl.commands.size() == 1u && dl.commands[0].kind == v4::DrawCmdKind::kText);

  // Advance past 150ms -> finite slide completes and auto-queues COMMAND_GOTONEXTSLIDE -> "SHOWN"
  inst.tick(0.10f);
  CHECK(inst.current_slide_name(0u) == "SHOWN");

  // GOTONEXTSLIDE clamps at last slide (does NOT wrap to slide 1)
  CHECK(inst.goto_next_slide(0u));
  CHECK(inst.current_slide_name(0u) == "OUTRO");
  CHECK(!inst.goto_next_slide(0u));
  CHECK(inst.current_slide_name(0u) == "OUTRO");
}

void test_director_stack_contracts_aspect_and_audio() {
  v4::Ui4SceneDirector dir;
  dir.set_title_id("fh2");
  dir.set_viewport(1920.0f, 1035.0f);  // non-16:9 (1.854:1)
  dir.set_hdr_paper_white_nits(250.0f);

  const std::string rp_xml = R"(
    <resource>
      <package name="Global" useHeap="fixed"/>
      <package name="HubPkg" useHeap="compressed"><package name="Global"/></package>
      <package name="GaragePkg" useHeap="vehicle"><package name="Global"/></package>
    </resource>)";
  const std::string ss_xml = R"(
    <StateGroup id="UIShowScreens">
      <State id="Hub"><Attribute id="resource_package" value="HubPkg"/></State>
      <State id="Garage"><Attribute id="resource_package" value="GaragePkg"/></State>
    </StateGroup>)";
  const std::string aud_xml = R"(
    <ui4audio>
      <defaults>
        <event play="FOCUS" group="UI/Nav" cue="Nav_Focus"/>
        <event play="SELECT" group="UI/Nav" cue="Nav_Select"/>
        <event play="INTRO" group="UI/Nav" cue="Screen_In"/>
      </defaults>
    </ui4audio>)";
  CHECK(dir.respack().parse_xml(rp_xml));
  CHECK(dir.respack().set_global_package("Global"));
  CHECK(dir.show_screens().parse_xml(ss_xml));
  CHECK(dir.audio_config().parse_xml(aud_xml));

  auto hub_asset = make_menu_scene("HUB");
  auto garage_asset = make_menu_scene("GARAGE");
  CHECK(
      dir.mount_layer(v4::DirectorLayer::kScreenBase, "Hub", hub_asset, true, shift::ui::BackdropOverlayKind::kPause));
  CHECK(dir.respack().is_package_loaded("HubPkg"));

  // Focus second item in Hub SUPER_STACKER, then push Garage
  auto* base = dir.layer_slot(v4::DirectorLayer::kScreenBase);
  CHECK(base != nullptr);
  auto* stacker = base->contracts.find_first(v4::ContractKind::kSuperStacker);
  CHECK(stacker != nullptr);
  CHECK(base->contracts.move_focus(base->instance, stacker->owner_elem_idx, 1));
  CHECK(stacker->focus_index == 1);

  v4::Ui4ViewModel vm;
  vm.set_title_id("fh2");
  vm.set_prompt_family(shift::ui::PromptFamily::kPlayStation);
  vm.set_text("screen_title", "{A} FESTIVAL HUB");

  dir.tick(0.20f, &vm);  // Hub finishes INTRO -> ACTIVE
  CHECK(base->phase == v4::ScreenPhase::kActive);
  const auto cues = dir.drain_audio_events();
  CHECK(!cues.empty());

  // Emit draw list at 1920x1035: backdrop stretches full [-1..1] edge-to-edge, text carries PlayStation glyph
  v4::Ui4DrawList dl;
  dir.emit_draw_list(&vm, dl);
  CHECK(dl.has_backdrop_blur && dl.backdrop_alpha > 0.5f);
  CHECK(std::fabs(dl.paper_white_nits - 250.0f) < 1e-3f);
  bool saw_full_bleed = false;
  bool saw_ps_prompt = false;
  for (const auto& cmd : dl.commands) {
    if (cmd.kind == v4::DrawCmdKind::kMesh && cmd.vertex_count == 4u) {
      const float x0 = dl.vertices[cmd.first_vertex].clip_pos[0];
      const float x1 = dl.vertices[cmd.first_vertex + 1u].clip_pos[0];
      if (std::fabs(x0 + 1.0f) < 1e-3f && std::fabs(x1 - 1.0f) < 1e-3f) saw_full_bleed = true;
    } else if (cmd.kind == v4::DrawCmdKind::kText) {
      if (cmd.text.find("CROSS") != std::string::npos) saw_ps_prompt = true;
    }
  }
  CHECK(saw_full_bleed);
  CHECK(saw_ps_prompt);

  // Push Garage -> Hub plays OUTRO (120ms), swaps to Garage (GaragePkg loaded, HubPkg unloaded!)
  CHECK(dir.push_screen("Garage", garage_asset));
  CHECK(base->phase == v4::ScreenPhase::kOutro);
  dir.tick(0.15f, &vm);
  CHECK(base->screen_id == "Garage");
  CHECK(dir.respack().is_package_loaded("GaragePkg"));
  CHECK(!dir.respack().is_package_loaded("HubPkg"));

  // Pop back to Hub -> restores saved_focus == 1!
  CHECK(dir.pop_screen());
  dir.tick(0.15f, &vm);
  CHECK(base->screen_id == "Hub");
  auto* restored_stacker = base->contracts.find_first(v4::ContractKind::kSuperStacker);
  CHECK(restored_stacker != nullptr && restored_stacker->focus_index == 1);
}

void test_contract_classifications_and_notifications() {
  CHECK(v4::AnarkContractEngine::classify_contract("SUPER_STACKER") == v4::ContractKind::kSuperStacker);
  CHECK(v4::AnarkContractEngine::classify_contract("SUPER_STACKER_LINKAGE") == v4::ContractKind::kSuperStackerLinkage);
  CHECK(v4::AnarkContractEngine::classify_contract("PROGRESS_BAR") == v4::ContractKind::kProgressBar);
  CHECK(v4::AnarkContractEngine::classify_contract("SPINNER") == v4::ContractKind::kSpinner);
  CHECK(v4::AnarkContractEngine::classify_contract("PAUSE_MENU_BUTTON") == v4::ContractKind::kPauseMenuButton);
  CHECK(v4::AnarkContractEngine::classify_contract("SCROLL_BAR") == v4::ContractKind::kScrollBar);
  CHECK(v4::AnarkContractEngine::classify_contract("SLIDER") == v4::ContractKind::kSlider);
  CHECK(v4::AnarkContractEngine::classify_contract("LIST") == v4::ContractKind::kList);
  CHECK(v4::AnarkContractEngine::classify_contract("HUD_COMBINED_NOTIFICATION") ==
        v4::ContractKind::kHudCombinedNotification);

  v4::AnarkContractEngine eng;
  eng.push_notification({"LEVEL UP", "Level 5", {}, 2.0f, 0.0f});
  CHECK(eng.queued_notification_count() == 1u);
  CHECK(eng.active_notification()->title == "LEVEL UP");
}

std::shared_ptr<v4::AnarkSceneV4> build_perspective_test_asset() {
  auto asset = std::make_shared<v4::AnarkSceneV4>();
  asset->has_fbf = true;
  asset->has_bsg = true;
  asset->has_bgf = true;

  v4::FbfObject cam_obj{};
  cam_obj.kind = 2u;
  cam_obj.object_id = 6u;
  cam_obj.name = "Camera";
  cam_obj.camera_matrix = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 600.0f, 1};
  asset->fbf.objects.push_back(cam_obj);

  v4::FbfObject quad_obj{};
  quad_obj.kind = 4u;
  quad_obj.object_id = 10u;
  quad_obj.name = "FocusCard";
  quad_obj.model.geometry_index = 0u;
  quad_obj.model.base_opacity = 1.0f;
  asset->fbf.objects.push_back(quad_obj);

  v4::Geometry geom{};
  geom.vertex_count = 4u;
  geom.aabb_min = {-50.0f, -50.0f, 0.0f};
  geom.aabb_max = {50.0f, 50.0f, 0.0f};
  geom.vertices = {
      {{-50.0f, -50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
      {{50.0f, -50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
      {{50.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
      {{-50.0f, 50.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
  };
  geom.submeshes.push_back({6u, 0u, {0, 1, 2, 0, 2, 3}});
  asset->fbf.geometries.push_back(geom);

  v4::BsgNode cam_node{};
  cam_node.parent_index = -1;
  cam_node.object_id = 6u;
  cam_node.pos = {0.0f, 0.0f, -600.0f};
  asset->bsg.nodes.push_back(cam_node);

  // Stale BSG position [50, -50, 0] must be overridden by BGF rest position [200, 100, -150].
  v4::BsgNode card_node{};
  card_node.parent_index = -1;
  card_node.object_id = 10u;
  card_node.pos = {50.0f, -50.0f, 0.0f};
  card_node.bbox_min = {-50.0f, -50.0f, 0.0f};
  card_node.bbox_max = {50.0f, 50.0f, 0.0f};
  card_node.active_drawable = true;
  asset->bsg.nodes.push_back(card_node);

  auto make_float_prop = [](uint32_t hash, float v) {
    v4::PropertyValue pv{};
    pv.attr_hash = hash;
    pv.type = v4::ValueType::kFloat;
    std::memcpy(&pv.raw_u32, &v, sizeof(v));
    return pv;
  };
  auto make_bool_prop = [](uint32_t hash, bool b) {
    v4::PropertyValue pv{};
    pv.attr_hash = hash;
    pv.type = v4::ValueType::kBool;
    pv.raw_u32 = b ? 1u : 0u;
    return pv;
  };

  v4::BgfElement cam_el{};
  cam_el.native_id = 6u;
  cam_el.kind = 2u;
  cam_el.initially_active = true;
  cam_el.properties.push_back(make_bool_prop(v4::prop_hash::kOrthographic, false));
  cam_el.properties.push_back(make_float_prop(v4::prop_hash::kFov, 62.0f));
  cam_el.properties.push_back(make_float_prop(v4::prop_hash::kClipNear, 10.0f));
  cam_el.properties.push_back(make_float_prop(v4::prop_hash::kClipFar, 100000.0f));
  asset->bgf.elements.push_back(cam_el);

  v4::BgfElement card_el{};
  card_el.native_id = 10u;
  card_el.kind = 1u;
  card_el.initially_active = true;
  card_el.properties.push_back(make_float_prop(v4::prop_hash::kPosX, 200.0f));
  card_el.properties.push_back(make_float_prop(v4::prop_hash::kPosY, 100.0f));
  card_el.properties.push_back(make_float_prop(v4::prop_hash::kPosZ, -150.0f));
  asset->bgf.elements.push_back(card_el);
  return asset;
}

void test_camera_perspective_and_bgf_rest_overrides() {
  auto asset = build_perspective_test_asset();

  v4::AnarkSceneInstance inst;
  CHECK(inst.init("PerspTest", asset));

  // Verify BGF rest transform overrides stale BSG transform.
  const int card_idx = inst.find_element_by_name("FocusCard");
  CHECK(card_idx == 1);
  CHECK(std::fabs(inst.element(1u)->pos[0] - 200.0f) < 1e-3f);
  CHECK(std::fabs(inst.element(1u)->pos[1] - 100.0f) < 1e-3f);
  CHECK(std::fabs(inst.element(1u)->pos[2] + 150.0f) < 1e-3f);

  const v4::AnarkCameraState cam = inst.active_camera();
  CHECK(cam.valid && !cam.orthographic);
  CHECK(std::fabs(cam.fov_deg - 62.0f) < 1e-3f);
  CHECK(std::fabs(cam.pos[2] + 600.0f) < 1e-3f);

  const shift::ui::AspectLayout aspect_720 = shift::ui::AspectLayout::compute(1280.0f, 720.0f);
  float persp_z0 = 0.0f;
  (void)v4::project_point_px({0.0f, 0.0f, 0.0f}, cam, aspect_720, &persp_z0);
  CHECK(std::fabs(persp_z0 - 1.0f) < 0.01f);

  // At z = -150 (closer to camera at -600 -> depth = 450), perspective scale ~ 599.14 / 450 ~ 1.331x.
  const auto rect_persp = inst.element_screen_rect(1u, aspect_720);
  const float persp_w = rect_persp[2] - rect_persp[0];
  CHECK(persp_w > 130.0f && persp_w < 136.0f);

  // Emit draw list and verify homogeneous clip_w = depth / focal_y produces matching NDC width.
  v4::Ui4DrawList dl;
  inst.emit_draw_list(aspect_720, nullptr, nullptr, dl);
  CHECK(dl.commands.size() == 1u && dl.vertices.size() == 4u);
  const float ndc_x0 = dl.vertices[0].clip_pos[0] / dl.vertices[0].clip_pos[3];
  const float ndc_x1 = dl.vertices[1].clip_pos[0] / dl.vertices[1].clip_pos[3];
  const float px_w = (ndc_x1 - ndc_x0) * 640.0f;
  CHECK(std::fabs(px_w - persp_w) < 0.5f);

  // Switching camera to orthographic keeps width invariant of z (-150 -> still exactly 100 px).
  inst.mutable_element(0u)->cam_orthographic = true;
  const auto rect_ortho = inst.element_screen_rect(1u, aspect_720);
  CHECK(std::fabs((rect_ortho[2] - rect_ortho[0]) - 100.0f) < 0.5f);

  // Ultrawide 2560x1080 centering: origin maps to viewport center (1280, 540).
  const shift::ui::AspectLayout aspect_uw = shift::ui::AspectLayout::compute(2560.0f, 1080.0f);
  const auto c_clip = v4::project_point_clip({0.0f, 0.0f, 0.0f}, cam, aspect_uw);
  CHECK(std::fabs(c_clip[0] / c_clip[3]) < 1e-4f);
  CHECK(std::fabs(c_clip[1] / c_clip[3]) < 1e-4f);
}

}  // namespace

int main() {
  test_bezier_and_dynamic_start();
  test_child_auto_enter_and_time_windows();
  test_director_stack_contracts_aspect_and_audio();
  test_contract_classifications_and_notifications();
  test_camera_perspective_and_bgf_rest_overrides();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_director_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_director_tests: OK\n");
  return 0;
}
