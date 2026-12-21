// P3 structural + motion verification tests for guest-authoritative animated `.pgeo`
// ownership, stable instance_id reconciliation, exact TU4 kind-4 `.pgeo` decoding,
// and mandatory negative controls.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "fh1data/archive.h"
#include "forzatech_pgeo_reconcile.h"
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

}  // namespace

int main() {
  test_authoritative_ownership_and_no_fakes();
  test_retail_kind4_pgeo_corpus_contract();
  if (g_fails > 0) {
    std::fprintf(stderr, "pgeo_anim_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("pgeo_anim_ownership_tests PASS\n");
  return 0;
}
