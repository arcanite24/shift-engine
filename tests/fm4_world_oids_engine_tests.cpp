// Wave 2 M3 Engine Tests: FM4 FPVS 0x1B + .pvspatch AUTH_WORLD_OIDS ownership,
// SmashHideTracker OID zero/restore parity, and zero spatial hide-sphere fallback.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#include "fh1data/placements.h"
#include "fh1data/pvs_patch.h"
#include "world_gpu_logic.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_fm4_fpvs_and_pvspatch_oid_sync() {
  // Simulate FM4 FPVS 0x1B + Le Mans .pvspatch resident draw spans keyed by world_oid
  // (static prop OIDs 10, 42, 77 + .pvspatch added instance OID 108 + untracked terrain OID 0xFFFFFFFF).
  carview::gpuworld::SmashHideTracker tracker;
  constexpr uint64_t kDrawKeyA = 0x1001ull;
  constexpr uint64_t kDrawKeyB = 0x1002ull;

  auto make_span = [](uint32_t oid, uint32_t rel_off, uint32_t count) {
    carview::gpuworld::PropSpan sp{};
    sp.world_oid = oid;
    sp.rel_index_offset = rel_off;
    sp.index_count = count;
    sp.saved_indices.resize(count);
    for (uint32_t i = 0; i < count; ++i) sp.saved_indices[i] = 100u + rel_off + i;
    return sp;
  };

  tracker.by_draw_key[kDrawKeyA] = {
      make_span(10u, 0u, 6u),
      make_span(42u, 6u, 9u),
      make_span(0xFFFFFFFFu, 15u, 12u),
  };
  tracker.by_draw_key[kDrawKeyB] = {
      make_span(77u, 0u, 6u),
      make_span(108u, 6u, 12u),  // .pvspatch appended instance OID
  };

  const std::vector<uint64_t> keys{kDrawKeyA, kDrawKeyB};
  std::unordered_map<uint64_t, uint32_t> bases{{kDrawKeyA, 1000u}, {kDrawKeyB, 2000u}};
  std::vector<std::pair<uint32_t, uint32_t>> zeroed;
  std::vector<std::pair<uint32_t, size_t>> restored;

  auto lookup = [&](uint64_t k, uint32_t& base) {
    auto it = bases.find(k);
    if (it == bases.end()) return false;
    base = it->second;
    return true;
  };
  auto q_zero = [&](uint32_t first, uint32_t count) { zeroed.push_back({first, count}); };
  auto q_restore = [&](uint32_t first, const std::vector<uint32_t>& idx) { restored.push_back({first, idx.size()}); };

  // 1. Hide FM4 smashable OID 42 and .pvspatch OID 108 simultaneously.
  const size_t c1 = tracker.sync_hidden_oids({42u, 108u}, keys, lookup, q_zero, q_restore);
  check(c1 == 2u && zeroed.size() == 2u && restored.empty(),
        "M3: sync_hidden_oids zeroes exactly the 2 requested FM4 OIDs (42 + .pvspatch 108)");
  check(zeroed[0].first == 1006u && zeroed[0].second == 9u && zeroed[1].first == 2006u && zeroed[1].second == 12u,
        "M3: exact index ranges zeroed for OID 42 and .pvspatch OID 108");
  check(!tracker.by_draw_key[kDrawKeyA][0].hidden && tracker.by_draw_key[kDrawKeyA][1].hidden &&
            !tracker.by_draw_key[kDrawKeyA][2].hidden && !tracker.by_draw_key[kDrawKeyB][0].hidden &&
            tracker.by_draw_key[kDrawKeyB][1].hidden,
        "M3: sibling OIDs (10, 77) and untracked terrain (0xFFFFFFFF) stay visible");

  // 2. Negative Control 1: requesting an unknown OID (999) does NOT hide any sibling or change state.
  zeroed.clear();
  restored.clear();
  const size_t c_nc = tracker.sync_hidden_oids({42u, 108u, 999u}, keys, lookup, q_zero, q_restore);
  check(c_nc == 0u && zeroed.empty() && restored.empty(),
        "M3 NC1: unknown OID 999 makes zero unintended modifications");

  // 3. Unhide OID 42 while keeping .pvspatch OID 108 hidden (e.g. Rewind / lap reset).
  const size_t c2 = tracker.sync_hidden_oids({108u}, keys, lookup, q_zero, q_restore);
  check(c2 == 1u && zeroed.empty() && restored.size() == 1u && restored[0].first == 1006u && restored[0].second == 9u,
        "M3: removing OID 42 restores its exact 9 indices while keeping .pvspatch OID 108 hidden");

  // 4. Clear all hidden OIDs -> restores OID 108 cleanly.
  restored.clear();
  const size_t c3 = tracker.sync_hidden_oids({}, keys, lookup, q_zero, q_restore);
  check(c3 == 1u && restored.size() == 1u && restored[0].first == 2006u && restored[0].second == 12u,
        "M3: clearing hidden OID list restores .pvspatch OID 108 cleanly");
}

void test_pvs_patch_preserves_instance_oid_indexing() {
  fh1::PvsObjectTable tbl{};
  tbl.version = 0x1Bu;
  tbl.textures.resize(4u);
  tbl.fm3_instances.resize(3u);
  tbl.objects.resize(3u);
  for (size_t i = 0; i < 3u; ++i) {
    tbl.fm3_instances[i].member = uint16_t(i);
    tbl.objects[i].member = uint16_t(i);
  }
  fh1::PvsPatch patch{};
  patch.version = 1u;
  patch.removed_instances.push_back(0u);
  patch.removed_models.push_back(1u);
  fh1::PvsInstancePlacement added{};
  added.member = 99u;
  added.flags = 0x0FFFu;
  added.position = {10.0f, 1.0f, 20.0f};
  added.linear_col = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  patch.added_instance_indices.push_back(3u);
  patch.added_instances.push_back(added);

  std::string err;
  check(fh1::apply_pvs_patch(tbl, patch, &err),
        "M3: apply_pvs_patch tombstones removed base slots & merges added FM4 instance");
  check(tbl.fm3_instances.size() == 4u && tbl.fm3_instances[0].member == 0xFFFFu &&
            tbl.fm3_instances[1].member == 0xFFFFu && tbl.fm3_instances[2].member == 2u &&
            tbl.fm3_instances[3].member == 99u,
        "M3: uncompacted .pvspatch keeps surviving base world_oid=2 at index 2 and added instance at index 3");
  // Negative Control: legacy compaction would shrink size to 2 and shift surviving base OID 2 down to index 0!
  check(tbl.fm3_instances.size() != 2u && tbl.fm3_instances[0].member != 2u,
        "M3 NC-P32: .pvspatch never compacts base instances or shifts surviving Le Mans world_oids");

  // Negative Control 2: unsupported patch version fails loudly without mutating PvsObjectTable.
  fh1::PvsPatch bad{};
  bad.version = 99u;
  check(!fh1::apply_pvs_patch(tbl, bad, &err) && tbl.fm3_instances.size() == 4u,
        "M3 NC2: invalid .pvspatch version fails loudly without mutating PVS table");
}

void test_auth_world_oids_retires_spatial_spheres_contract() {
  // Structural contract check: verify forzatech_guest_smashables.cpp retires spatial hide-spheres
  // whenever SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS is active, and forzatech_race_helpers.cpp runs
  // set_guest_hidden_world_oids before the kCircuit early return.
  auto read_src = [](const char* path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string smash_src = read_src(SHIFT_SOURCE_ROOT "/libs/forzatech_render/src/forzatech_guest_smashables.cpp");
  const std::string race_src = read_src(SHIFT_SOURCE_ROOT "/libs/forzatech_render/src/forzatech_race_helpers.cpp");
  check(smash_src.find("SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS") != std::string::npos &&
            smash_src.find("if (!auth_oids)") != std::string::npos,
        "M3 NC3: guest smashables skip spatial hide_world_props_near under AUTH_WORLD_OIDS");
  const size_t oid_pos = race_src.find("set_guest_hidden_world_oids");
  const size_t circ_pos = race_src.find("WorldKind::kCircuit");
  const size_t poll_pos = race_src.find("poll_frame_world_stream");
  const size_t circ_in_poll =
      (poll_pos != std::string::npos) ? race_src.find("WorldKind::kCircuit", poll_pos) : std::string::npos;
  check(oid_pos != std::string::npos && circ_pos != std::string::npos && circ_in_poll != std::string::npos &&
            oid_pos < circ_in_poll,
        "M3: poll_frame_world_stream syncs AUTH_WORLD_OIDS before kCircuit early return");
}

}  // namespace

int main() {
  test_fm4_fpvs_and_pvspatch_oid_sync();
  test_pvs_patch_preserves_instance_oid_indexing();
  test_auth_world_oids_retires_spatial_spheres_contract();
  if (g_fail == 0) {
    std::printf("fm4_world_oids_engine_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_world_oids_engine_tests: %d FAILED\n", g_fail);
  return 1;
}
