// P3 structural + motion verification tests for guest-authoritative animated `.pgeo`
// ownership, stable instance_id reconciliation, exact TU4 kind-4 `.pgeo` decoding,
// and mandatory negative controls.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "fh1data/archive.h"
#include "fh1data/placements.h"
#include "fh1data/world_texture.h"
#include "forzatech_pgeo_reconcile.h"
#include "shift/core/string_utils.h"
#include "world/pgeo_skinning.h"
#include "world/world_anim.h"

namespace {

using shift::forzatech_render::reconcile_runtime_pgeos;
using shift::forzatech_render::resolve_animated_object_pgeo;

int g_fails = 0;

void fail_msg(const char* name, const std::string& detail) {
  std::fprintf(stderr, "FAIL [%s]: %s\n", name, detail.c_str());
  ++g_fails;
}

world::AnimatedPgeoObject make_dummy_pgeo(const char* name, world::AnimatedPgeoCategory cat, int n_groups) {
  world::AnimatedPgeoObject obj{};
  obj.name = name;
  obj.kind = 4u;
  obj.category = cat;
  obj.textures = {"tex0", "tex1"};
  for (int g = 0; g < n_groups; ++g) {
    world::AnimatedPgeoSubmesh sm{};
    sm.mesh_group = int16_t(g);
    sm.tex_index = 0;
    sm.has_uvs = true;
    sm.box_min = {-1.0f, 0.0f, -1.0f};
    sm.box_max = {1.0f, 2.0f, 1.0f};
    sm.vertices = {{{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
                   {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
                   {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}}};
    sm.indices = {0, 1, 2};
    obj.submeshes.push_back(std::move(sm));
  }
  return obj;
}

ShiftAnimatedObjectState make_guest_ao(const char* name, uint64_t instance_id, uint16_t mesh_group, double x, double y,
                                       double z, float angle_rad) {
  ShiftAnimatedObjectState ao{};
  std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "%s", name);
  ao.pos[0] = x;
  ao.pos[1] = y;
  ao.pos[2] = z;
  ao.scale = 1.0f;
  ao.quat[3] = 1.0f;
  ao.kind = 0u;
  ao.flags = SHIFT_ANIM_OBJ_FLAG_MESH_GROUP | SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM | SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4;
  ao.mesh_group = mesh_group;
  ao.instance_id = instance_id;
  const float c = std::cos(angle_rad);
  const float s = std::sin(angle_rad);
  ao.basis_3x3[0] = c;
  ao.basis_3x3[1] = s;
  ao.basis_3x3[2] = 0.0f;
  ao.basis_3x3[3] = -s;
  ao.basis_3x3[4] = c;
  ao.basis_3x3[5] = 0.0f;
  ao.basis_3x3[6] = 0.0f;
  ao.basis_3x3[7] = 0.0f;
  ao.basis_3x3[8] = 1.0f;
  return ao;
}

bool verify_rotor_motion(const std::vector<world::AnimatedPgeoInstance>& f0,
                         const std::vector<world::AnimatedPgeoInstance>& f1, uint64_t rotor_id,
                         std::string& out_error) {
  const world::AnimatedPgeoInstance* i0 = nullptr;
  const world::AnimatedPgeoInstance* i1 = nullptr;
  for (const auto& inst : f0) {
    if (inst.instance_id == rotor_id) i0 = &inst;
  }
  for (const auto& inst : f1) {
    if (inst.instance_id == rotor_id) i1 = &inst;
  }
  if (!i0 || !i1) {
    out_error = "missing rotor instance_id=" + std::to_string(rotor_id);
    return false;
  }
  float max_delta = 0.0f;
  for (int k : {0, 1, 2, 4, 5, 6, 8, 9, 10}) {
    max_delta = std::max(max_delta, std::fabs(i1->model[k] - i0->model[k]));
  }
  if (max_delta < 0.1f) {
    out_error = "frozen rotor detected on instance_id=" + std::to_string(rotor_id) +
                " max_basis_delta=" + std::to_string(max_delta);
    return false;
  }
  return true;
}

void test_authoritative_ownership_and_no_fakes() {
  world::SpectatorCatalog cat{};
  cat.pgeo_objects.push_back(make_dummy_pgeo("ANIM_FARM_WindmillMetal", world::AnimatedPgeoCategory::kWindmill, 3));
  cat.pgeo_objects.push_back(
      make_dummy_pgeo("ANIM_Showcase_Event_Helicopter_Race_2", world::AnimatedPgeoCategory::kAircraft, 2));

  // Pre-seed `out` with a stale standalone `world_anim` placement to verify authoritative mode clears it.
  world::AnimatedPgeoInstance stale{};
  stale.obj = &cat.pgeo_objects[0];
  stale.submesh_index = 0;
  stale.category = world::AnimatedPgeoCategory::kWindmill;
  stale.model[12] = 999.0f;

  ShiftFrameDesc empty_auth{};
  empty_auth.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
  empty_auth.animated_object_count = 0u;
  std::vector<world::AnimatedPgeoInstance> out{stale};
  reconcile_runtime_pgeos(cat, empty_auth, nullptr, out);
  if (!out.empty()) {
    fail_msg("auth_empty_clears_stale",
             "expected 0 instances under SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO with 0 guest "
             "animated objects, got " +
                 std::to_string(out.size()));
  }

  // Two distinct windmills with stable instance_ids: both must survive with exact instance_ids and transforms.
  ShiftAnimatedObjectState aos[2] = {
      make_guest_ao("ANIM_FARM_WindmillMetal", 0x10010002ull, 2u, 100.0, 10.0, 200.0, 0.0f),
      make_guest_ao("ANIM_FARM_WindmillMetal", 0x20020002ull, 2u, 400.0, 15.0, -50.0, 0.5f),
  };
  ShiftFrameDesc f0{};
  f0.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
  f0.animated_object_count = 2u;
  f0.animated_objects = aos;
  std::vector<world::AnimatedPgeoInstance> insts_t0{stale};
  reconcile_runtime_pgeos(cat, f0, nullptr, insts_t0);
  if (insts_t0.size() != 2u) {
    fail_msg("auth_two_windmills", "expected 2 instances, got " + std::to_string(insts_t0.size()));
    return;
  }
  if (insts_t0[0].instance_id != 0x10010002ull || insts_t0[1].instance_id != 0x20020002ull) {
    fail_msg("stable_instance_id", "instance_ids not propagated (" + std::to_string(insts_t0[0].instance_id) + ", " +
                                       std::to_string(insts_t0[1].instance_id) + ")");
  }
  if (std::fabs(insts_t0[0].model[12] - 100.0f) > 1e-3f || std::fabs(insts_t0[1].model[12] - 400.0f) > 1e-3f) {
    fail_msg("distinct_positions", "windmill positions did not match guest transforms");
  }

  // Temporal motion check: advance rotor angle on instance 0x10010002.
  ShiftAnimatedObjectState aos_t1[2] = {
      make_guest_ao("ANIM_FARM_WindmillMetal", 0x10010002ull, 2u, 100.0, 10.0, 200.0, 0.9f),
      make_guest_ao("ANIM_FARM_WindmillMetal", 0x20020002ull, 2u, 400.0, 15.0, -50.0, 1.4f),
  };
  ShiftFrameDesc f1 = f0;
  f1.animated_objects = aos_t1;
  std::vector<world::AnimatedPgeoInstance> insts_t1;
  reconcile_runtime_pgeos(cat, f1, nullptr, insts_t1);

  std::string err;
  if (!verify_rotor_motion(insts_t0, insts_t1, 0x10010002ull, err)) {
    fail_msg("rotor_motion_positive", err);
  }

  // NEGATIVE CONTROL 1: deliberately freeze rotor 0x10010002 and prove verify_rotor_motion FAILS and names it.
  ShiftAnimatedObjectState aos_frozen[2] = {aos[0], aos_t1[1]};
  ShiftFrameDesc f_frozen = f0;
  f_frozen.animated_objects = aos_frozen;
  std::vector<world::AnimatedPgeoInstance> insts_frozen;
  reconcile_runtime_pgeos(cat, f_frozen, nullptr, insts_frozen);
  std::string neg_err;
  if (verify_rotor_motion(insts_t0, insts_frozen, 0x10010002ull, neg_err)) {
    fail_msg("neg_control_frozen_rotor", "negative control failed to detect frozen rotor");
  } else if (neg_err.find(std::to_string(0x10010002ull)) == std::string::npos) {
    fail_msg("neg_control_frozen_rotor_name", "negative control did not name frozen instance_id: " + neg_err);
  }

  // NEGATIVE CONTROL 2: unknown pgeo_name with kind==0 must resolve to nullptr (zero silent fallback).
  ShiftAnimatedObjectState unknown{};
  std::snprintf(unknown.pgeo_name, sizeof(unknown.pgeo_name), "ANIM_NonExistent_Asset_999");
  unknown.kind = 0u;
  if (resolve_animated_object_pgeo(cat, unknown) != nullptr) {
    fail_msg("zero_silent_fallback_pgeo", "unknown pgeo_name unexpectedly resolved to an object");
  }
  // And an explicit pgeo_name that is NOT found must NEVER silently substitute a helicopter via ao.kind!
  ShiftAnimatedObjectState wrong_heli = unknown;
  wrong_heli.kind = 1u;
  if (resolve_animated_object_pgeo(cat, wrong_heli) != nullptr) {
    fail_msg("no_wrong_kind_heli_fallback", "explicit unresolved pgeo_name silently substituted helicopter");
  }
}

void test_retail_kind4_pgeo_corpus_contract() {
  const std::filesystem::path zip_path =
      R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media\animatedobjects.zip)";
  if (!std::filesystem::exists(zip_path)) {
    std::printf("SKIP retail animatedobjects.zip contract (archive not present at %s)\n", zip_path.string().c_str());
    return;
  }
  std::string err;
  auto ar = fh1::Archive::open(zip_path, &err);
  if (!ar) {
    fail_msg("open_animatedobjects_zip", err);
    return;
  }

  const char* required_assets[] = {
      "anim_biplanestearmanhrzn_001.pgeo",
      "anim_planebanner_001.pgeo",
      "anim_mainstage_lights.pgeo",
      "anim_cablecars_001.pgeo",
      "anim_farm_windmillmetal.pgeo",
      "anim_airwalker_001.pgeo",
      "anim_showcase_event_helicopter_race_2.pgeo",
      "anim_gply_laser_checkpoint.pgeo",
      "anim_gply_final_laser.pgeo",
  };
  for (const char* target : required_assets) {
    const fh1::ArchiveMember* found = nullptr;
    for (const auto& m : ar->members()) {
      std::string lo = m.name;
      for (char& ch : lo) ch = char(std::tolower(static_cast<unsigned char>(ch)));
      if (lo.ends_with(target)) {
        found = &m;
        break;
      }
    }
    if (!found) {
      fail_msg("locate_retail_pgeo", std::string("missing member ") + target);
      continue;
    }
    auto rd = ar->read(*found);
    if (!rd.ok()) {
      fail_msg("read_retail_pgeo", std::string("failed to read ") + target + ": " + rd.error);
      continue;
    }
    world::AnimatedPgeoObject obj{};
    if (!world::parse_animated_pgeo(rd.data, obj, true)) {
      fail_msg("parse_retail_pgeo", std::string("parse_animated_pgeo returned false for ") + target);
      continue;
    }
    if (obj.submeshes.empty()) {
      fail_msg("retail_pgeo_submeshes",
               std::string(target) + " decoded 0 submeshes (geom_bytes=" + std::to_string(obj.geom_bytes) + ")");
      continue;
    }
    size_t missing_uv = 0u;
    size_t bad_tex = 0u;
    for (const auto& sm : obj.submeshes) {
      if (!sm.has_uvs) ++missing_uv;
      if (sm.tex_index >= 0 && static_cast<size_t>(sm.tex_index) >= obj.textures.size()) ++bad_tex;
    }
    if (missing_uv > 0u) {
      fail_msg("retail_pgeo_uvs", std::string(target) + " has " + std::to_string(missing_uv) + "/" +
                                      std::to_string(obj.submeshes.size()) + " submeshes without UVs");
    }
    if (bad_tex > 0u) {
      fail_msg("retail_pgeo_tex_index", std::string(target) + " has out-of-range tex_index");
    }
  }

  // Full 290-file animatedobjects.zip corpus contract: every kind-4 .pgeo with geom_bytes > 0
  // and at least one non-empty draw must decode non-zero submeshes with UVs!
  size_t kind4_with_geom = 0u, zero_sm_with_geom = 0u, no_uv_subs = 0u, total_subs = 0u;
  for (const auto& m : ar->members()) {
    std::string lo = m.name;
    for (char& ch : lo) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    if (!lo.ends_with(".pgeo")) continue;
    auto rd = ar->read(m);
    if (!rd.ok()) continue;
    world::AnimatedPgeoObject obj{};
    if (!world::parse_animated_pgeo(rd.data, obj, true)) continue;
    if (obj.kind == 4u && obj.geom_bytes >= 16u) {
      ++kind4_with_geom;
      if (obj.submeshes.empty()) ++zero_sm_with_geom;
      for (const auto& sm : obj.submeshes) {
        ++total_subs;
        if (!sm.has_uvs) ++no_uv_subs;
      }
    }
  }
  std::printf("CORPUS_PGEO: kind4_with_geom=%zu zero_sm=%zu total_subs=%zu no_uv=%zu\n", kind4_with_geom,
              zero_sm_with_geom, total_subs, no_uv_subs);
  if (zero_sm_with_geom > 0u) {
    fail_msg("corpus_zero_sm",
             std::to_string(zero_sm_with_geom) + " kind-4 .pgeo files with geometry decoded 0 submeshes");
  }
  if (no_uv_subs > 0u) {
    fail_msg("corpus_no_uv", std::to_string(no_uv_subs) + " decoded submeshes have has_uvs == false");
  }
}

void test_gap3_stage_searchlight_beam_contract() {
  const std::filesystem::path vfx_path =
      std::filesystem::path(__FILE__).parent_path().parent_path() / "apps" / "carview" / "showroom_vfx.cpp";
  std::ifstream ifs(vfx_path, std::ios::binary);
  const std::string vfx_src((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  auto audit = [](std::string_view src) -> std::string {
    if (src.find("!inst.is_balloon_flame && !is_beam && !pgeo_root.empty()") != std::string_view::npos) {
      return "stage_beam_skips_retail_texture: showroom_vfx.cpp blocks retail beam .xds texture lookup via !is_beam";
    }
    if (src.find("pgeo_tex_set != VK_NULL_HANDLE || expect_tex") == std::string_view::npos) {
      return "stage_beam_async_alpha_crush: async-textured .pgeo bakes alpha=48 permanently before decode completes";
    }
    if (src.find("ppc.uv0[3] =\n          is_beam ?") != std::string_view::npos ||
        src.find("ppc.uv1[3] =") == std::string_view::npos) {
      return "stage_beam_wrong_intensity_slot: beam intensity must write ppc.uv1[3] (draw.up.w), not ppc.uv0[3]";
    }
    return {};
  };
  if (const std::string err = audit(vfx_src); !err.empty()) {
    fail_msg("gap3_stage_beams", err);
  }
  // Negative controls.
  const std::string nc_a =
      audit("if (sm.has_uvs && !inst.is_balloon_flame && !is_beam && !pgeo_root.empty()) ppc.uv1[3] = 1;");
  if (nc_a.find("stage_beam_skips_retail_texture") == std::string::npos) {
    fail_msg("NC-G3a", "blocking stage beam texture lookup must fail");
  }
  const std::string nc_b = audit("if (pgeo_tex_set != VK_NULL_HANDLE) rgba={255}; ppc.uv1[3] = 1;");
  if (nc_b.find("stage_beam_async_alpha_crush") == std::string::npos) {
    fail_msg("NC-G3b", "missing expect_tex guard for async .pgeo vertex color must fail");
  }
  const std::string nc_c =
      audit("pgeo_tex_set != VK_NULL_HANDLE || expect_tex; ppc.uv0[3] =\n          is_beam ? 1 : 2;");
  if (nc_c.find("stage_beam_wrong_intensity_slot") == std::string::npos) {
    fail_msg("NC-G3c", "writing beam intensity into ppc.uv0[3] must fail");
  }
}

void test_gap3_world_kind4_anim_prefix_resolution() {
  // Synthetic contract + negative control (always runs, even without retail zips).
  world::SpectatorCatalog syn;
  syn.pgeo_objects.push_back(make_dummy_pgeo("ANIM_MainStage_Lights", world::AnimatedPgeoCategory::kStageLight, 4));
  syn.pgeo_objects.push_back(make_dummy_pgeo("ANIM_Airwalker_001", world::AnimatedPgeoCategory::kAirwalker, 1));
  syn.pgeo_objects.push_back(make_dummy_pgeo("ANIM_WindTurbine_001", world::AnimatedPgeoCategory::kWindmill, 1));

  const std::pair<const char*, const char*> cases[] = {
      {"Anim_ANIM_MainStage_Lights21", "ANIM_MainStage_Lights"},
      {"Anim_ANIM_Airwalker_0010", "ANIM_Airwalker_001"},
      {"Anim_ANIM_WindTurbine_00130", "ANIM_WindTurbine_001"},
  };
  for (const auto& [guest_name, expected] : cases) {
    ShiftAnimatedObjectState ao{};
    std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "%s", guest_name);
    const auto* hit = resolve_animated_object_pgeo(syn, ao);
    if (!hit || hit->name != expected) {
      fail_msg("world_kind4_anim_resolve",
               std::string(guest_name) + " -> " + (hit ? hit->name : "nullptr") + " (expected " + expected + ")");
    }
  }
  // NC-G3d: Unknown Anim_* name must NOT fall back to an unrelated asset.
  ShiftAnimatedObjectState bogus{};
  std::snprintf(bogus.pgeo_name, sizeof(bogus.pgeo_name), "%s", "Anim_ANIM_NonExistent_99");
  if (resolve_animated_object_pgeo(syn, bogus) != nullptr) {
    fail_msg("NC-G3d", "unknown Anim_* name unexpectedly resolved to a non-null asset");
  }

  // Retail Colorado bin.zip -> animatedobjects.zip contract: all stage-light, wind, farm,
  // and airwalker world dependencies ("Anim_<name><serial>") must resolve to their textured
  // animatedobjects.zip counterpart and emit beam instances via reconcile_runtime_pgeos.
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  if (!std::filesystem::exists(media_dir / "animatedobjects.zip")) return;
  world::SpectatorCatalog cat;
  std::string err;
  if (!cat.load_from_media(media_dir, &err)) {
    fail_msg("load_media_for_bin_kind4", err);
    return;
  }
  const std::pair<const char*, bool> required_world_deps[] = {
      {"Anim_ANIM_MainStage_Lights21", true},    {"Anim_ANIM_SubStage_Lights25", true},
      {"Anim_ANIM_Autoshow_Lights19", true},     {"Anim_ANIM_MainStage_Lasers23", true},
      {"Anim_ANIM_Airwalker_0010", false},       {"Anim_ANIM_Airwalker_0021", false},
      {"Anim_ANIM_FARM_WindmillMetal31", false}, {"Anim_ANIM_FARM_WindmillWood32", false},
      {"Anim_ANIM_WindTurbine_00130", false},    {"Anim_ANIM_CropDuster_Zone_05_00128", false},
      {"Anim_ANIM_Tractor_00116", false},        {"Anim_ANIM_CombineHarvester_0019", false},
  };
  for (const auto& [guest_name, expect_beam] : required_world_deps) {
    ShiftAnimatedObjectState ao{};
    std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "%s", guest_name);
    ao.scale = 1.0f;
    ao.quat[3] = 1.0f;
    const auto* hit = resolve_animated_object_pgeo(cat, ao);
    if (!hit || hit->submeshes.empty() || hit->textures.empty()) {
      fail_msg("colorado_bin_kind4_resolve", std::string(guest_name) + " failed to resolve to textured pgeo");
      continue;
    }
    if (expect_beam) {
      ShiftFrameDesc f{};
      f.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
      f.animated_objects = &ao;
      f.animated_object_count = 1u;
      std::vector<world::AnimatedPgeoInstance> out;
      reconcile_runtime_pgeos(cat, f, nullptr, out);
      const size_t n_beams = static_cast<size_t>(std::count_if(
          out.begin(), out.end(), [](const world::AnimatedPgeoInstance& i) { return i.is_stage_light_beam; }));
      if (n_beams == 0u) {
        fail_msg("colorado_stage_beam_emit", std::string(guest_name) + " emitted 0 stage_light_beam submeshes");
      }
    }
  }
}

void test_gap3_retail_additive_beam_flag() {
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  if (!std::filesystem::exists(media_dir / "animatedobjects.zip")) return;
  world::SpectatorCatalog cat;
  std::string err;
  if (!cat.load_from_media(media_dir, &err)) return;
  // Retail activation-zone overhead truss (cat=kOther, NOT kStageLight!) MUST emit its 4
  // OBJ_Light_DIFF additive cones via retail draw-record word +28 (additive_beam=true),
  // while keeping its 4 opaque metal fixture submeshes non-beam.
  {
    ShiftFrameDesc f{};
    f.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
    ShiftAnimatedObjectState ao{};
    ao.flags = SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM;
    ao.scale = 1.0f;
    ao.quat[3] = 1.0f;
    ao.pos[0] = -865.5;
    ao.pos[1] = -8.3;
    ao.pos[2] = -142.7;
    std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "Anim_ANIM_Autoshow_Activation_Zone18");
    f.animated_objects = &ao;
    f.animated_object_count = 1u;
    std::vector<world::AnimatedPgeoInstance> out;
    reconcile_runtime_pgeos(cat, f, nullptr, out);
    const size_t n_beams = static_cast<size_t>(std::count_if(
        out.begin(), out.end(), [](const world::AnimatedPgeoInstance& i) { return i.is_stage_light_beam; }));
    const size_t n_solid = out.size() - n_beams;
    if (n_beams != 4u || n_solid != 4u) {
      fail_msg("gap3_activation_zone_additive_beam", "expected 4 additive cones + 4 opaque housings, got beams=" +
                                                         std::to_string(n_beams) + " solid=" + std::to_string(n_solid));
    }
  }
  // NC-G3e: alpha-blended character hair (alpha_blend=1, additive_beam=0) MUST NOT be tagged as light beam.
  {
    ShiftFrameDesc f{};
    f.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
    ShiftAnimatedObjectState ao{};
    ao.flags = SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM;
    ao.scale = 1.0f;
    ao.quat[3] = 1.0f;
    std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "Street_male_startrace_01A");
    f.animated_objects = &ao;
    f.animated_object_count = 1u;
    std::vector<world::AnimatedPgeoInstance> out;
    reconcile_runtime_pgeos(cat, f, nullptr, out);
    const size_t n_beams = static_cast<size_t>(std::count_if(
        out.begin(), out.end(), [](const world::AnimatedPgeoInstance& i) { return i.is_stage_light_beam; }));
    if (out.empty() || n_beams != 0u) {
      fail_msg("nc_g3e_hair_not_beam", "alpha-blended hair misclassified as additive stage light beam");
    }
  }
}

void test_gap4_skinned_pgeo_decoding_and_skinning() {
  // 1. Verify exact row-vector 4-bone linear-blend skinning math + negative controls.
  world::AnimatedPgeoSubmesh sm{};
  sm.is_skinned = true;
  world::AnimatedPgeoSubmesh::Vertex v0{};
  v0.pos = {1.0f, 0.0f, 0.0f};
  v0.normal = {0.0f, 1.0f, 0.0f};
  v0.uv = {0.25f, 0.75f};
  v0.bone_weights = {191u, 64u, 0u, 0u};
  v0.bone_indices = {0u, 1u, 0u, 0u};
  sm.vertices.push_back(v0);

  auto make_bone = [](float tx, float ty, float tz, const std::array<float, 9>& r) {
    world::PgeoBone32 b{};
    b.trans[0] = tx;
    b.trans[1] = ty;
    b.trans[2] = tz;
    for (int k = 0; k < 9; ++k) b.rot_f16[k] = world::pgeo_float_to_half(r[size_t(k)]);
    return b;
  };
  // Bone 0: identity + translate (2, 0, 0).
  // Bone 1: 90 deg rotation around Z in row-vector convention: x' = -y, y' = x => r0=(0,1,0), r1=(-1,0,0), r2=(0,0,1).
  const world::PgeoBone32 bones[2] = {
      make_bone(2.0f, 0.0f, 0.0f, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}),
      make_bone(0.0f, 1.0f, 0.0f, {0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}),
  };
  std::vector<world::SkinnedPgeoVertex> out;
  float max_r = 0.0f;
  if (world::skin_pgeo_submesh(sm, bones, 2u, out, &max_r) != 1u) {
    fail_msg("gap4_skin_eval", "expected 1 skinned vertex");
  } else {
    // Row-vector: b0*(1,0,0) = (3,0,0); b1*(1,0,0) = (0,2,0). Blend 191/255 & 64/255 => (2.247, 0.502, 0).
    const float exp_x = (191.0f / 255.0f) * 3.0f;
    const float exp_y = (64.0f / 255.0f) * 2.0f;
    if (std::fabs(out[0].pos[0] - exp_x) > 0.01f || std::fabs(out[0].pos[1] - exp_y) > 0.01f) {
      fail_msg("gap4_skin_row_vec", "skinned position mismatch: got (" + std::to_string(out[0].pos[0]) + "," +
                                        std::to_string(out[0].pos[1]) + ")");
    }
  }
  // NC-G4a: missing/empty bone palette MUST fail loudly (return 0, never emit unskinned bind pose).
  if (world::skin_pgeo_submesh(sm, nullptr, 0u, out) != 0u) {
    fail_msg("nc_g4a_empty_palette", "expected 0 vertices when bone palette is null");
  }
  // NC-G4b: out-of-range bone index MUST fail loudly (return 0).
  if (world::skin_pgeo_submesh(sm, bones, 1u, out) != 0u) {
    fail_msg("nc_g4b_oob_bone", "expected 0 vertices when bone_indices references bone >= bone_count");
  }

  // 2. Verify retail pre-race grid NPC skinned `.pgeo` files decode bone weights & indices cleanly.
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  if (!std::filesystem::exists(media_dir / "animatedobjects.zip")) return;
  world::SpectatorCatalog cat;
  std::string err;
  if (!cat.load_from_media(media_dir, &err)) return;
  for (const char* npc_name : {"Fest_photographer_03A", "Fest_photographer_06A", "Street_male_startrace_01A"}) {
    const auto* obj = cat.find_pgeo(npc_name);
    if (!obj || obj->submeshes.empty()) {
      fail_msg("gap4_npc_missing", std::string("missing retail NPC pgeo: ") + npc_name);
      continue;
    }
    size_t skinned_sms = 0u, weighted_verts = 0u;
    for (const auto& s : obj->submeshes) {
      if (!s.is_skinned) continue;
      ++skinned_sms;
      for (const auto& vt : s.vertices) {
        const uint32_t ws = uint32_t(vt.bone_weights[0]) + vt.bone_weights[1] + vt.bone_weights[2] + vt.bone_weights[3];
        if (ws >= 250u) ++weighted_verts;
      }
    }
    if (skinned_sms == 0u || weighted_verts == 0u) {
      fail_msg("gap4_npc_unskinned", std::string(npc_name) + " decoded skinned_sms=" + std::to_string(skinned_sms) +
                                         " weighted_verts=" + std::to_string(weighted_verts));
    }
  }
}

bool decode_pvs_world_tex(fh1::Archive& bin_ar, const fh1::PvsObjectTable& pvs, uint32_t rec_id,
                          fh1::WorldTexture& out) {
  if (rec_id >= pvs.textures.size()) return false;
  const uint32_t hex_id = pvs.textures[rec_id].id;
  char name_bix[32], name_base[32], name_bin[32];
  std::snprintf(name_bix, sizeof(name_bix), "_0x%08x.bix", hex_id);
  std::snprintf(name_base, sizeof(name_base), "_0x%08x_b.bix", hex_id);
  std::snprintf(name_bin, sizeof(name_bin), "_0x%08x.bin", hex_id);
  const auto idx = bin_ar.base_name_index();
  if (auto it = idx->by_name.find(name_bix); it != idx->by_name.end()) {
    const auto rd_bix = bin_ar.read(*it->second);
    if (!rd_bix.ok()) return false;
    std::vector<uint8_t> base_bytes;
    if (auto bit = idx->by_name.find(name_base); bit != idx->by_name.end()) {
      const auto rd_base = bin_ar.read(*bit->second);
      if (rd_base.ok()) base_bytes = rd_base.data;
    }
    return fh1::decode_bix(rd_bix.data, base_bytes, out, nullptr) && out.width > 0u && out.height > 0u &&
           !out.blocks.levels.empty();
  }
  if (auto it = idx->by_name.find(name_bin); it != idx->by_name.end()) {
    const auto rd_bin = bin_ar.read(*it->second);
    return rd_bin.ok() && fh1::decode_caff(rd_bin.data, out, nullptr) && out.width > 0u && out.height > 0u &&
           !out.blocks.levels.empty();
  }
  return false;
}

void test_world_kind4_fairground_textures() {
  auto check = [](bool ok, const std::string& msg) {
    if (!ok) fail_msg("fairground_world_tex", msg);
  };
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  const auto bin_zip = media_dir / "tracks" / "colorado" / "bin.zip";
  const auto pvs_path = media_dir / "tracks" / "colorado" / "Ribbon_00" / "Colorado_00.pvs";
  if (!std::filesystem::exists(bin_zip) || !std::filesystem::exists(pvs_path)) return;

  std::ifstream pf(pvs_path, std::ios::binary | std::ios::ate);
  check(pf.is_open(), "Colorado_00.pvs opens");
  const size_t psz = size_t(pf.tellg());
  pf.seekg(0);
  std::vector<uint8_t> pvs_bytes(psz);
  pf.read(reinterpret_cast<char*>(pvs_bytes.data()), std::streamsize(psz));
  fh1::PvsObjectTable pvs{};
  std::string perr;
  check(fh1::parse_object_table(pvs_bytes, pvs, &perr) && !pvs.textures.empty(),
        "Colorado_00.pvs texture table parses: " + perr);

  std::string err;
  auto bin_ar = fh1::Archive::open_shared(bin_zip, &err);
  check(bin_ar != nullptr, "tracks/colorado/bin.zip opens: " + err);
  if (!bin_ar) return;

  // All 9 retail fairground attractions in tracks/colorado/bin.zip store PVS texture record
  // indices in the OEGP +0x40 table (n_tex_refs * 8-byte (u32 rec_id, u32 0) pairs) with
  // model_hdr +0x44 string count == 0.
  static constexpr const char* kFairgroundPgeos[] = {
      "__R00G00014.pgeo", "__R00G00015.pgeo", "__R00G00016.pgeo", "__R00G00017.pgeo", "__R00G00018.pgeo",
      "__R00G00020.pgeo", "__R00G00021.pgeo", "__R00G00022.pgeo", "__R00G00023.pgeo",
  };
  const auto bin_idx = bin_ar->base_name_index();
  std::unordered_set<uint32_t> decoded_recs;
  std::vector<uint8_t> ferris_bytes;
  for (const char* member : kFairgroundPgeos) {
    const auto it = bin_idx->by_name.find(shift::core::lower_ascii(member));
    check(it != bin_idx->by_name.end(), std::string("fairground member present: ") + member);
    if (it == bin_idx->by_name.end()) continue;
    const auto rd = bin_ar->read(*it->second);
    check(rd.ok() && rd.data.size() >= 0x60u, std::string("fairground member readable: ") + member);
    if (!rd.ok() || rd.data.size() < 0x60u) continue;
    if (std::string_view(member) == "__R00G00014.pgeo") ferris_bytes = rd.data;
    const uint32_t hdr_refs = (uint32_t(rd.data[0x40]) << 24) | (uint32_t(rd.data[0x41]) << 16) |
                              (uint32_t(rd.data[0x42]) << 8) | uint32_t(rd.data[0x43]);
    world::AnimatedPgeoObject obj{};
    check(world::parse_animated_pgeo(rd.data, obj, true) && !obj.submeshes.empty(),
          std::string("parse_animated_pgeo succeeds: ") + member);
    check(hdr_refs > 0u && obj.world_tex_ids.size() == hdr_refs,
          std::string(member) + " (" + obj.name + ") decodes all OEGP+0x40 world_tex_ids (" +
              std::to_string(obj.world_tex_ids.size()) + " vs " + std::to_string(hdr_refs) + ")");
    size_t textured_sm = 0u;
    for (size_t si = 0u; si < obj.submeshes.size(); ++si) {
      const auto& sm = obj.submeshes[si];
      if (sm.tex_index < 0) continue;
      const bool idx_ok = static_cast<size_t>(sm.tex_index) < obj.world_tex_ids.size();
      check(idx_ok, std::string(member) + " sm[" + std::to_string(si) +
                        "] tex_index=" + std::to_string(int(sm.tex_index)) +
                        " out of range (n=" + std::to_string(obj.world_tex_ids.size()) + ")");
      if (!idx_ok) continue;
      ++textured_sm;
      const uint32_t rec_id = obj.world_tex_ids[static_cast<size_t>(sm.tex_index)];
      if (decoded_recs.insert(rec_id).second) {
        fh1::WorldTexture wt{};
        check(decode_pvs_world_tex(*bin_ar, pvs, rec_id, wt),
              std::string(member) + " rec_id=" + std::to_string(rec_id) + " decodes from bin.zip via Colorado_00.pvs");
      }
    }
    check(textured_sm > 0u, std::string(member) + " has >= 1 textured submesh");
  }
  check(decoded_recs.size() >= 15u, "fairground attractions resolve >= 15 distinct retail BIX textures");

  // Negative control: corrupting OEGP+0x40 to 0 or injecting an invalid PVS record ID must fail loudly.
  if (!ferris_bytes.empty()) {
    std::vector<uint8_t> bad = ferris_bytes;
    bad[0x40] = bad[0x41] = bad[0x42] = bad[0x43] = 0u;
    world::AnimatedPgeoObject bad_obj{};
    (void)world::parse_animated_pgeo(bad, bad_obj, true);
    check(bad_obj.world_tex_ids.empty(), "negative control: zeroed OEGP+0x40 yields empty world_tex_ids");
    fh1::WorldTexture bad_wt{};
    check(!decode_pvs_world_tex(*bin_ar, pvs, 0xFFFFFFFEu, bad_wt),
          "negative control: bogus PVS texture record ID is rejected");
  }
}

void test_checkpoint_laser_daytime_and_dedup() {
  auto make_laser = [](const char* name) {
    world::AnimatedPgeoObject o = make_dummy_pgeo(name, world::AnimatedPgeoCategory::kStageLight, 2);
    o.submeshes[0].additive_beam = false;  // opaque projector pod
    o.submeshes[1].additive_beam = true;   // 614m-757m additive laser card
    return o;
  };
  world::SpectatorCatalog cat;
  cat.pgeo_objects.push_back(make_laser("ANIM_GPLY_Laser_Checkpoint"));
  cat.pgeo_objects.push_back(make_laser("ANIM_GPLY_Final_Laser"));
  world::AnimatedPgeoObject stage =
      make_dummy_pgeo("ANIM_MainStage_Lasers", world::AnimatedPgeoCategory::kStageLight, 2);
  stage.submeshes[0].additive_beam = false;
  stage.submeshes[1].additive_beam = true;
  cat.pgeo_objects.push_back(stage);

  // 1. Live guest animated_objects path: checkpoint laser beams are daytime-visible; pods stay opaque;
  //    night-only stage searchlight beams keep is_daytime_beam == false (negative control).
  ShiftAnimatedObjectState aos[2]{};
  std::snprintf(aos[0].pgeo_name, sizeof(aos[0].pgeo_name), "ANIM_GPLY_Laser_Checkpoint");
  aos[0].instance_id = 0x5001ull;
  aos[0].pos[0] = 100.0;
  aos[0].pos[1] = 12.0;
  aos[0].pos[2] = -250.0;
  aos[0].scale = 1.0f;
  aos[0].quat[3] = 1.0f;

  std::snprintf(aos[1].pgeo_name, sizeof(aos[1].pgeo_name), "ANIM_MainStage_Lasers");
  aos[1].instance_id = 0x5002ull;
  aos[1].pos[0] = 200.0;
  aos[1].pos[1] = 15.0;
  aos[1].pos[2] = -300.0;
  aos[1].scale = 1.0f;
  aos[1].quat[3] = 1.0f;

  // Also include an active checkpoint on the same frame to verify deduplication (no double beacons).
  ShiftCheckpointState cp{};
  cp.center[0] = 100.0f;
  cp.center[1] = 12.0f;
  cp.center[2] = -250.0f;
  cp.indicator_a[0] = 92.0f;
  cp.indicator_a[1] = 12.0f;
  cp.indicator_a[2] = -250.0f;
  cp.indicator_b[0] = 108.0f;
  cp.indicator_b[1] = 12.0f;
  cp.indicator_b[2] = -250.0f;
  cp.indicator_count = 2u;
  cp.is_active = 1u;

  ShiftFrameDesc f{};
  f.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
  f.animated_objects = aos;
  f.animated_object_count = 2u;
  f.checkpoints = &cp;
  f.checkpoint_count = 1u;

  std::vector<world::AnimatedPgeoInstance> insts;
  reconcile_runtime_pgeos(cat, f, nullptr, insts);
  if (insts.size() != 4u) {
    fail_msg("cp_dedup_count",
             "expected 4 submesh instances (2 cp + 2 stage, deduped), got " + std::to_string(insts.size()));
    return;
  }
  // Checkpoint pod (opaque) vs beam (daytime additive).
  if (insts[0].is_stage_light_beam || insts[0].is_daytime_beam) {
    fail_msg("cp_pod_opaque", "checkpoint projector pod must stay opaque (not additive/daytime beam)");
  }
  if (!insts[1].is_stage_light_beam || !insts[1].is_daytime_beam) {
    fail_msg("cp_beam_daytime",
             "ANIM_GPLY_Laser_Checkpoint additive beam must set is_stage_light_beam && is_daytime_beam");
  }
  // NEGATIVE CONTROL: night-only festival stage laser MUST NOT set is_daytime_beam!
  if (!insts[3].is_stage_light_beam || insts[3].is_daytime_beam) {
    fail_msg("NC_stage_night_only", "ANIM_MainStage_Lasers must keep is_daytime_beam == false");
  }

  // 2. Fallback frame.checkpoints path when no guest laser is in animated_objects (e.g. finish gate).
  ShiftCheckpointState fin = cp;
  fin.is_finish = 1u;
  ShiftFrameDesc f_fb{};
  f_fb.frame_flags = SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO;
  f_fb.checkpoints = &fin;
  f_fb.checkpoint_count = 1u;
  reconcile_runtime_pgeos(cat, f_fb, nullptr, insts);
  if (insts.size() != 4u) {
    fail_msg("cp_fallback_finish",
             "expected 4 instances (2 beacons x 2 submeshes), got " + std::to_string(insts.size()));
  } else if (insts[0].is_stage_light_beam || insts[0].is_daytime_beam || !insts[1].is_stage_light_beam ||
             !insts[1].is_daytime_beam) {
    fail_msg("cp_fallback_flags", "fallback finish laser pod/beam flags wrong");
  }

  // NEGATIVE CONTROL: inactive checkpoint emits 0 instances.
  fin.is_active = 0u;
  reconcile_runtime_pgeos(cat, f_fb, nullptr, insts);
  if (!insts.empty()) fail_msg("NC_cp_inactive", "inactive checkpoint must emit 0 instances");

  // 3. Showroom VFX daytime draw guard contract + negative control.
  const std::filesystem::path vfx_path =
      std::filesystem::path(__FILE__).parent_path().parent_path() / "apps" / "carview" / "showroom_vfx.cpp";
  std::ifstream ifs(vfx_path, std::ios::binary);
  const std::string vfx_src((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  if (vfx_src.find("is_daytime_beam") == std::string::npos ||
      vfx_src.find("hide_day_beams && ad.mesh->is_stage_light_beam && !ad.mesh->is_daytime_beam") ==
          std::string::npos) {
    fail_msg("cp_vfx_daytime_guard", "showroom_vfx.cpp must exempt is_daytime_beam from hide_day_beams cull");
  }
}

}  // namespace

int main() {
  test_authoritative_ownership_and_no_fakes();
  test_retail_kind4_pgeo_corpus_contract();
  test_gap3_stage_searchlight_beam_contract();
  test_gap3_world_kind4_anim_prefix_resolution();
  test_gap3_retail_additive_beam_flag();
  test_gap4_skinned_pgeo_decoding_and_skinning();
  test_world_kind4_fairground_textures();
  test_checkpoint_laser_daytime_and_dedup();
  if (g_fails > 0) {
    std::fprintf(stderr, "pgeo_anim_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("pgeo_anim_ownership_tests PASS\n");
  return 0;
}
