// Slice R2 Gate: FM4 100% Geometry Integrity (706 cars + 442 wheels w/ dk=2 morphs + tracks),
// UV-baked voxel-damage seam parity, and wheel suspension clamp continuity + mandatory negative controls.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cars/bake.h"
#include "fh1data/carbin.h"
#include "forzatech_content_mount.h"
#include "render/showroom_damage_deform.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "titles/shared/vfs_car_shared_cache.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "world/fm4_circuit_manifest.h"
#include "world/vfx.h"
#include "world/vfx_vfs_loader.h"
#include "world/world_backend.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

struct GeomAuditReport {
  size_t cars = 0u;
  size_t carbins = 0u;
  size_t wheels = 0u;
  size_t tracks = 0u;
  size_t nan_verts = 0u;
  size_t oob_indices = 0u;
  size_t huge_aabb = 0u;
  size_t huge_edge = 0u;
  size_t wheel_morph_nans = 0u;
  size_t parse_failures = 0u;
  std::vector<std::string> failures;

  void add_fail(const std::string& msg) {
    if (failures.size() < 64u) failures.push_back(msg);
  }

  bool ok() const {
    return nan_verts == 0u && oob_indices == 0u && huge_aabb == 0u && huge_edge == 0u && wheel_morph_nans == 0u &&
           parse_failures == 0u && failures.empty();
  }
};

std::array<float, 3> decode_carbin_pos(const fh1::CarbinPart& part, const fh1::CarbinVertex& v) {
  constexpr float kInv = 1.0f / 32767.0f;
  return {
      part.bounds[0] + float(v.position[0]) * kInv * part.bounds[3],
      part.bounds[1] + float(v.position[1]) * kInv * part.bounds[4],
      part.bounds[2] + float(v.position[2]) * kInv * part.bounds[5],
  };
}

void audit_carbin_pool(const fh1::CarbinPart& part, const fh1::CarbinPool& pool, int lod_filter, std::string_view label,
                       float max_aabb_m, float max_edge_m, GeomAuditReport& rep) {
  const size_t nv = pool.vertices.size();
  if (nv == 0u) return;
  std::array<float, 3> bmin{1e30f, 1e30f, 1e30f};
  std::array<float, 3> bmax{-1e30f, -1e30f, -1e30f};
  std::vector<std::array<float, 3>> pos(nv);
  bool any_nan = false;
  for (size_t i = 0u; i < nv; ++i) {
    pos[i] = decode_carbin_pos(part, pool.vertices[i]);
    if (!std::isfinite(pos[i][0]) || !std::isfinite(pos[i][1]) || !std::isfinite(pos[i][2])) {
      ++rep.nan_verts;
      any_nan = true;
      continue;
    }
    for (int a = 0; a < 3; ++a) {
      bmin[size_t(a)] = std::min(bmin[size_t(a)], pos[i][size_t(a)]);
      bmax[size_t(a)] = std::max(bmax[size_t(a)], pos[i][size_t(a)]);
    }
  }
  if (any_nan) rep.add_fail(std::string(label) + "/" + part.name + ": NaN/Inf vertex position");
  const float ext = std::max({bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]});
  if (std::isfinite(ext) && ext > max_aabb_m) {
    ++rep.huge_aabb;
    rep.add_fail(std::string(label) + "/" + part.name + ": AABB extent " + std::to_string(ext) + "m > " +
                 std::to_string(max_aabb_m) + "m");
  }
  for (const auto& sub : part.subsections) {
    const bool is_lod0 = (sub.lod == 0);
    if ((lod_filter == 0) != is_lod0) continue;
    const bool is_strip = (sub.index_type == uint32_t(fh1::CarbinIndexType::kTriangleStrip));
    const uint32_t restart = (sub.index_size == 2) ? 0xFFFFu : 0x00FFFFFFu;
    const auto check_tri = [&](uint32_t i0, uint32_t i1, uint32_t i2) -> bool {
      if (i0 >= nv || i1 >= nv || i2 >= nv) {
        ++rep.oob_indices;
        rep.add_fail(std::string(label) + "/" + part.name + ": OOB index");
        return false;
      }
      auto edge_len = [&](uint32_t a, uint32_t b) {
        const float dx = pos[a][0] - pos[b][0], dy = pos[a][1] - pos[b][1], dz = pos[a][2] - pos[b][2];
        return std::sqrt(dx * dx + dy * dy + dz * dz);
      };
      const float me = std::max({edge_len(i0, i1), edge_len(i1, i2), edge_len(i2, i0)});
      if (std::isfinite(me) && me > max_edge_m) {
        ++rep.huge_edge;
        rep.add_fail(std::string(label) + "/" + part.name + ": tri edge " + std::to_string(me) + "m > " +
                     std::to_string(max_edge_m) + "m");
        return false;
      }
      return true;
    };
    if (is_strip) {
      for (size_t k = 0u; k + 2u < sub.indices.size(); ++k) {
        const uint32_t i0 = sub.indices[k], i1 = sub.indices[k + 1u], i2 = sub.indices[k + 2u];
        if (i0 == restart || i1 == restart || i2 == restart) continue;
        if (i0 == i1 || i1 == i2 || i2 == i0) continue;
        if (!check_tri(i0, i1, i2)) break;
      }
    } else {
      for (size_t k = 0u; k + 2u < sub.indices.size(); k += 3u) {
        if (!check_tri(sub.indices[k], sub.indices[k + 1u], sub.indices[k + 2u])) break;
      }
    }
  }
}

void audit_carbin_bytes(std::span<const uint8_t> raw, std::string_view label, float max_aabb_m, float max_edge_m,
                        GeomAuditReport& rep) {
  fh1::Carbin cb{};
  std::string err;
  if (!fh1::parse_carbin(raw, cb, &err)) {
    ++rep.parse_failures;
    rep.add_fail(std::string(label) + ": parse_carbin failed: " + err);
    return;
  }
  ++rep.carbins;
  for (const auto& part : cb.parts) {
    if (part.empty_box()) continue;
    audit_carbin_pool(part, part.lod_pool, 1, label, max_aabb_m, max_edge_m, rep);
    audit_carbin_pool(part, part.lod0_pool, 0, label, max_aabb_m, max_edge_m, rep);
  }
}

void audit_wheel_bake(const cars::bake::Bake& wheel, std::string_view wheel_stem, GeomAuditReport& rep) {
  ++rep.wheels;
  auto check_morphs = [&](const std::vector<cars::bake::MorphTarget>& targets, const char* pool_name,
                          const std::string& part_name) {
    for (size_t ti = 0u; ti < targets.size(); ++ti) {
      size_t bad = 0u;
      for (const auto& p : targets[ti]) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) ++bad;
      }
      if (bad > 0u) {
        rep.wheel_morph_nans += bad;
        rep.add_fail(std::string(wheel_stem) + "/" + part_name + " (" + pool_name + " target " + std::to_string(ti) +
                     "): " + std::to_string(bad) + " NaN/Inf morph vertices");
      }
    }
  };
  for (const auto& mdl : wheel.models) {
    for (const auto& part : mdl.parts) {
      check_morphs(part.lod_morphs, "lod", part.name);
      check_morphs(part.lod0_morphs, "lod0", part.name);
      for (const auto& v : part.lod_vertices) {
        if (!std::isfinite(v.position[0]) || !std::isfinite(v.position[1]) || !std::isfinite(v.position[2])) {
          ++rep.nan_verts;
          rep.add_fail(std::string(wheel_stem) + "/" + part.name + ": NaN/Inf base vertex");
          break;
        }
      }
      for (const auto& v : part.lod0_vertices) {
        if (!std::isfinite(v.position[0]) || !std::isfinite(v.position[1]) || !std::isfinite(v.position[2])) {
          ++rep.nan_verts;
          rep.add_fail(std::string(wheel_stem) + "/" + part.name + ": NaN/Inf lod0 vertex");
          break;
        }
      }
    }
  }
}

void audit_baked_voxel_damage_seam(bool clone_uv_baked_vert, bool expect_pass, const char* label) {
  const auto* fake_owner = reinterpret_cast<const carview::Showroom*>(uintptr_t(0x12345678u));
  carview::clear_showroom_damage_morphs(fake_owner);

  std::vector<cars::bake::Vertex> verts(2u);
  verts[0].position = {0.0f, 0.5f, 1.0f};
  verts[1].position = {0.0f, 0.5f, 1.0f};  // UV-baked duplicate appended during merge.
  std::vector<cars::bake::DamageVertex> dmg(1u);
  dmg[0].displacement = {0.0f, 0.0f, -0.25f};

  // Record morph only for original vertex 0 (mimicking Showroom::add_model before append_baked_uv).
  carview::record_showroom_part_morphs(fake_owner, 0u, std::span<const cars::bake::Vertex>(verts.data(), 1u), dmg,
                                       1.0f);
  if (clone_uv_baked_vert) {
    carview::clone_showroom_vertex_morph(fake_owner, 0u, 1u);
  }

  carview::CarVoxelDamagePayload payload{};
  payload.has_voxel_grid = true;
  payload.bbox_min = {-2.0f, -1.0f, -2.5f};
  payload.bbox_max = {2.0f, 2.0f, 2.5f};
  payload.voxel_grid.assign(8000u, 0.5f);
  bool active = false;
  (void)carview::apply_showroom_voxel_damage(fake_owner, payload, verts, active);
  carview::clear_showroom_damage_morphs(fake_owner);

  const float dz = std::fabs(verts[0].position[2] - verts[1].position[2]);
  const bool seamless = active && verts[0].position[2] < 0.9f && dz < 1e-4f;
  check(seamless == expect_pass, label);
}

void test_unit_and_negative_controls() {
  // NC1: Inject NaN into a carbin part -> audit MUST FAIL naming car & part.
  {
    fh1::CarbinPart p{};
    p.name = "hood_a";
    p.bounds = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    p.lod0_pool.vertices.push_back(fh1::CarbinVertex{});
    GeomAuditReport rep{};
    audit_carbin_pool(p, p.lod0_pool, 0, "FER_F142_10", 10.0f, 6.0f, rep);
    check(!rep.ok() && rep.nan_verts == 1u && !rep.failures.empty() &&
              rep.failures[0].find("FER_F142_10/hood_a") != std::string::npos,
          "R2 NC1: NaN car vertex fails loudly naming car/part");
  }

  // NC2: Inject >6m exploded triangle edge + >10m AABB -> audit MUST FAIL naming car & part.
  {
    fh1::CarbinPart p{};
    p.name = "bumperF_a";
    p.bounds = {0.0f, 0.0f, 0.0f, 12.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    fh1::CarbinVertex v0{}, v1{}, v2{};
    v0.position = {int16_t(-32767), 0, 0, 0};
    v1.position = {int16_t(32767), 0, 0, 0};
    v2.position = {0, int16_t(32767), 0, 0};
    p.lod0_pool.vertices = {v0, v1, v2};
    fh1::CarbinSubsection sub{};
    sub.lod = 0;
    sub.indices = {0u, 1u, 2u};
    p.subsections.push_back(sub);
    GeomAuditReport rep{};
    audit_carbin_pool(p, p.lod0_pool, 0, "FER_F142_10", 10.0f, 6.0f, rep);
    check(!rep.ok() && rep.huge_aabb == 1u && rep.huge_edge == 1u &&
              rep.failures[0].find("FER_F142_10/bumperF_a") != std::string::npos,
          "R2 NC2: exploded AABB & >6m edge fail loudly naming car/part");
  }

  // NC3: Inject NaN in wheel morph target -> audit_wheel_bake MUST FAIL naming wheel & part.
  {
    cars::bake::Bake wb{};
    cars::bake::Model mdl{};
    cars::bake::Part part{};
    part.name = "wheel";
    part.lod_morphs.push_back({{std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}});
    mdl.parts.push_back(std::move(part));
    wb.models.push_back(std::move(mdl));
    GeomAuditReport rep{};
    audit_wheel_bake(wb, "ame_torqthrust", rep);
    check(!rep.ok() && rep.wheel_morph_nans == 1u && !rep.failures.empty() &&
              rep.failures[0].find("ame_torqthrust/wheel") != std::string::npos,
          "R2 NC3: NaN wheel morph fails loudly naming wheel/part");
  }

  // NC4: Un-cloned UV-baked vertex under active voxel damage MUST fail seam parity (negative control).
  audit_baked_voxel_damage_seam(/*clone_uv_baked_vert=*/false, /*expect_pass=*/false,
                                "R2 NC4: un-cloned UV-baked vertex tears seam under voxel damage");
  audit_baked_voxel_damage_seam(/*clone_uv_baked_vert=*/true, /*expect_pass=*/true,
                                "R2: cloned UV-baked vertex deforms seamlessly under voxel damage");

  // R5 unit test: VFS car shared/tyre session cache invokes builder ONCE per VFS instance.
  {
    shift::vfs::VirtualFileSystem dummy_vfs;
    carview::clear_vfs_car_shared_cache(&dummy_vfs);
    int build_calls = 0;
    auto builder = [&build_calls](carview::VfsCarSharedPayload& p) {
      ++build_calls;
      p.base_shader_settings.loaded_from_xml = true;
    };
    const auto p1 = carview::get_or_build_vfs_car_shared_cache(dummy_vfs, builder);
    const auto p2 = carview::get_or_build_vfs_car_shared_cache(dummy_vfs, builder);
    check(build_calls == 1 && p1 && p1.get() == p2.get() && p1->base_shader_settings.loaded_from_xml,
          "R5: get_or_build_vfs_car_shared_cache builds shared/tyre payload once per VFS");
    carview::clear_vfs_car_shared_cache(&dummy_vfs);
  }

  // R5 unit test: refresh_particle_library_world_from_vfs updates is_rally & per-world ribbon XMLs cleanly.
  {
    auto mem = std::make_shared<shift::vfs::MemoryMount>("vfx_refresh_test");
    mem->add_text(
        "media/tracks/colorado/ribbon_00/particleemitters.xml",
        "<ParticleEmitters><Emitter name=\"e1\" effect=\"smoke\" x=\"1\" y=\"2\" z=\"3\"/></ParticleEmitters>");
    mem->add_text("media/tracks/coloradodirt/ribbon_00/particleemitters.xml",
                  "<ParticleEmitters><Emitter name=\"e1\" effect=\"dust\" x=\"4\" y=\"5\" z=\"6\"/>"
                  "<Emitter name=\"e2\" effect=\"dust\" x=\"7\" y=\"8\" z=\"9\"/></ParticleEmitters>");
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
    world::ParticleLibrary lib;
    world::refresh_particle_library_world_from_vfs(lib, vfs, "colorado", "colorado");
    check(!lib.is_rally_world(), "R5 VFX refresh: colorado is_rally=false");
    const uint64_t g1 = lib.generation();
    world::refresh_particle_library_world_from_vfs(lib, vfs, "coloradodirt", "colorado");
    check(lib.is_rally_world() && lib.generation() > g1,
          "R5 VFX refresh: coloradodirt flips is_rally=true and bumps generation");
  }

  // Real mounted regression probe (runs in default ctest when FM4 disc is present):
  // `ame_torqthrust` is one of the 13 FM4 retail wheels with 0xFFFF/0x0000 center-cap morph vertices.
  namespace fs = std::filesystem;
  std::error_code ec;
  const char* env_root = std::getenv("SHIFT_FM4_ROOT");
  const fs::path root =
      (env_root && *env_root) ? fs::path(env_root) : fs::path("C:/Users/neri/code/crimson-shift/.local/game/disc");
  if (fs::exists(root / "Media/wheels/ame_torqthrust.zip", ec)) {
    cars::bake::Bake wb{};
    std::string werr;
    check(cars::load_wheel_from_disc(root, "ame_torqthrust", false, wb, &werr),
          "R2 mounted probe: load ame_torqthrust.zip");
    GeomAuditReport rep{};
    audit_wheel_bake(wb, "ame_torqthrust", rep);
    if (!rep.ok()) {
      for (const auto& f : rep.failures) std::fprintf(stderr, "  [WHEEL_FAIL] %s\n", f.c_str());
    }
    check(rep.ok(), "R2 mounted probe: ame_torqthrust has 0 NaN wheel morph vertices");
  }
}

void audit_corpus_tracks(const shift::vfs::VirtualFileSystem& vfs, GeomAuditReport& rep) {
  struct TrackSpec {
    const char* name;
    const char* ribbon;
  };
  constexpr TrackSpec kTracks[] = {
      {"Alps", "ribbon_00"},
      {"TopGear", "ribbon_00"},
      {"LeMans", "ribbon_02"},
      {"HomeSpace02", "ribbon_00"},
  };
  for (const auto& trk : kTracks) {
    world::WorldManifest mf = world::make_fm4_circuit_manifest(trk.name, trk.ribbon);
    world::CircuitTrackBackend cb;
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    if (!cb.open_from_vfs(vfs, mf, 0u, &err)) {
      ++rep.parse_failures;
      rep.add_fail(std::string("track ") + trk.name + ": open_from_vfs failed: " + err);
      continue;
    }
    const double open_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("R5 track open %s/%s: %.1f ms (batches=%zu)\n", trk.name, trk.ribbon, open_ms,
                cb.visual_batches().size());
    ++rep.tracks;
    for (const auto& b : cb.visual_batches()) {
      for (const auto& v : b.vertices) {
        if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2])) {
          ++rep.nan_verts;
          rep.add_fail(std::string("track ") + trk.name + ": NaN vertex in rmb " + std::to_string(b.rmb_member));
          break;
        }
      }
      for (uint32_t idx : b.indices) {
        if (idx >= b.vertices.size()) {
          ++rep.oob_indices;
          rep.add_fail(std::string("track ") + trk.name + ": OOB index in rmb " + std::to_string(b.rmb_member));
          break;
        }
      }
    }
  }
}

int run_full_corpus_gate() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const char* env_root = std::getenv("SHIFT_FM4_ROOT");
  const fs::path root =
      (env_root && *env_root) ? fs::path(env_root) : fs::path("C:/Users/neri/code/crimson-shift/.local/game/disc");
  if (!fs::exists(root, ec)) {
    std::printf("fm4_geometry_integrity_tests --corpus: FM4 Disc 1 root absent, skipping (77)\n");
    return 77;
  }
  const fs::path parent = root.parent_path();
  const fs::path tu = parent / "update";
  const fs::path disc2 = parent / "disc2-raw";
  const fs::path dlc = parent / "dlc-raw";

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, root, fs::exists(tu, ec) ? &tu : nullptr,
                                                         fs::exists(dlc, ec) ? &dlc : nullptr, &err,
                                                         fs::exists(disc2, ec) ? &disc2 : nullptr),
        "R2 corpus: mount FM4 Disc 1 + TU4 + Disc 2 + DLCs");

  GeomAuditReport rep{};
  // 1. ALL 442 FM4 wheels (decoded through real cars::load_wheel_from_disc -> morph_targets!).
  std::set<std::string> seen_wheels;
  for (const auto& wf : vfs.list_files("media/wheels")) {
    const std::string lo = shift::core::lower_ascii(wf);
    if (!shift::core::iends_with_ascii(lo, ".zip")) continue;
    const size_t sl = lo.rfind('/');
    std::string stem = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
    stem.resize(stem.size() - 4u);
    if (!seen_wheels.insert(stem).second) continue;
    const bool is_tyre = (stem.find("tire") != std::string::npos);
    cars::bake::Bake wb{};
    std::string werr;
    if (cars::load_wheel_from_disc(root, stem, is_tyre, wb, &werr)) {
      audit_wheel_bake(wb, stem, rep);
    }
  }

  // 2. ALL 706 FM4 cars (318 zipped Disc 1 + 388 loose Disc 2/DLC).
  std::set<std::string> seen_cars;
  for (const auto& vp : vfs.list_files("media/cars")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (shift::core::iends_with_ascii(lo, ".zip")) {
      const size_t sl = lo.rfind('/');
      std::string stem = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
      stem.resize(stem.size() - 4u);
      if (stem == "shared" || stem == "nullcar" || stem == "nul_car_00") continue;
      seen_cars.insert(stem);
      shift::vfs::StreamingZipArchive sz;
      if (!sz.open(vfs, vp, &err)) {
        ++rep.parse_failures;
        rep.add_fail(vp + ": open zip failed");
        continue;
      }
      for (const auto& m : sz.list_members()) {
        const std::string ml = shift::core::lower_ascii(m);
        const size_t msl = ml.find_last_of("/\\");
        const std::string leaf = (msl == std::string::npos) ? ml : ml.substr(msl + 1u);
        if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
        std::vector<uint8_t> raw;
        if (sz.read_member(m, raw, &err)) audit_carbin_bytes(raw, stem + "/" + leaf, 10.0f, 6.0f, rep);
      }
      continue;
    }
    constexpr std::string_view kCarsPfx = "media/cars/";
    if (lo.size() <= kCarsPfx.size() || lo.compare(0, kCarsPfx.size(), kCarsPfx) != 0) continue;
    const size_t sl = lo.find('/', kCarsPfx.size());
    if (sl == std::string::npos) continue;
    const std::string car = lo.substr(kCarsPfx.size(), sl - kCarsPfx.size());
    const std::string leaf = lo.substr(lo.rfind('/') + 1u);
    if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
    seen_cars.insert(car);
    std::vector<uint8_t> raw;
    if (vfs.read_file(vp, raw, &err)) audit_carbin_bytes(raw, car + "/" + leaf, 10.0f, 6.0f, rep);
  }
  rep.cars = seen_cars.size();

  // 3. Key FM4 circuit tracks (NaN/Inf & OOB vertex check + R5 parallel load timing).
  audit_corpus_tracks(vfs, rep);

  std::printf(
      "R2 FM4 geometry corpus: cars=%zu carbins=%zu wheels=%zu tracks=%zu "
      "nan=%zu oob=%zu huge_aabb=%zu huge_edge=%zu wheel_morph_nans=%zu parse_fail=%zu\n",
      rep.cars, rep.carbins, rep.wheels, rep.tracks, rep.nan_verts, rep.oob_indices, rep.huge_aabb, rep.huge_edge,
      rep.wheel_morph_nans, rep.parse_failures);
  for (const auto& f : rep.failures) std::fprintf(stderr, "  [CORPUS_FAIL] %s\n", f.c_str());

  check(rep.cars >= 700u, "R2 corpus: scanned >= 700 FM4 cars (Disc 1 + Disc 2 + DLC)");
  check(rep.wheels >= 400u, "R2 corpus: scanned >= 400 FM4 wheels");
  check(rep.tracks >= 3u, "R2 corpus: scanned >= 3 FM4 tracks");
  check(rep.ok(), "R2 corpus: 0 NaNs, 0 OOB indices, 0 >10m car AABBs, 0 >6m car edges, 0 wheel morph NaNs");
  return g_fail == 0 ? 0 : 1;
}

void test_viper_oem_stripe_selection() {
  // Bug 2A (#92): VIP_Viper_13 Combo_Colors stripe selection (Seq 6 plain, Seq 7 nodamageblack, Seq 8 nodamagegrey).
  cars::bake::CarInfo viper{};
  auto mk_col = [](int seq, uint32_t rgb, bool stripe, uint32_t srgb, const char* tex) {
    cars::bake::Colour c{};
    c.id = c.sequence = seq, c.rgb = rgb, c.has_stripe = stripe, c.stripe_rgb = srgb;
    c.atlas_lod0 = tex, c.atlas_lod = tex;
    return c;
  };
  viper.colours = {mk_col(6, 0xfdcf03u, false, 0u, "nodamage_lod0.xds"),
                   mk_col(7, 0xfdcf03u, true, 0x030405u, "nodamageblack_lod0.xds"),
                   mk_col(8, 0xfdcf03u, true, 0x333134u, "nodamagegrey_lod0.xds")};
  const std::array<float, 3> yel{253.0f / 255.0f, 207.0f / 255.0f, 3.0f / 255.0f};
  const std::array<float, 3> blk{3.0f / 255.0f, 4.0f / 255.0f, 5.0f / 255.0f};
  const std::array<float, 3> gry{51.0f / 255.0f, 49.0f / 255.0f, 52.0f / 255.0f};
  check(carview::vfs_oem_colour_index(viper, yel, 1, &blk) == 1u,
        "BUG2A-STRIPE: VIP_Viper_13 yellow+black stripe selects Seq 7 (nodamageblack_lod0.xds)");
  check(carview::vfs_oem_colour_index(viper, yel, 1, &gry) == 2u,
        "BUG2A-STRIPE-NC1: VIP_Viper_13 yellow+grey stripe selects Seq 8 (nodamagegrey_lod0.xds)");
  check(carview::vfs_oem_colour_index(viper, yel, 0, nullptr) == 0u,
        "BUG2A-STRIPE-NC2: prefer_stripe=0 selects unstriped Seq 6 (nodamage_lod0.xds)");
  check(carview::vfs_oem_colour_index(viper, yel, -1, nullptr, 7u) == 1u,
        "BUG2A-SEQ: guest CCar+12276 oem_color_seq=7 + yellow RGB selects Seq 7 (nodamageblack_lod0.xds)");
  check(carview::vfs_oem_colour_index(viper, yel, -1, nullptr, 6u) == 0u,
        "BUG2A-SEQ-NC1: guest oem_color_seq=6 + yellow RGB selects unstriped Seq 6");
  const std::array<float, 3> custom_blue{16.0f / 255.0f, 80.0f / 255.0f, 224.0f / 255.0f};
  check(carview::vfs_oem_colour_index(viper, custom_blue, -1, nullptr, 7u) == SIZE_MAX,
        "BUG2A-SEQ-NC2: custom Paint Shop repaint ignores stale oem_color_seq=7 when RGB diverges");
}

}  // namespace

int main(int argc, char** argv) {
  test_unit_and_negative_controls();
  test_viper_oem_stripe_selection();
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      const int rc = run_full_corpus_gate();
      if (rc != 0) return rc;
    }
  }
  if (g_fail != 0) {
    std::fprintf(stderr, "fm4_geometry_integrity_tests: %d check(s) failed\n", g_fail);
    return 1;
  }
  std::printf("fm4_geometry_integrity_tests: ALL PASS\n");
  return 0;
}
