#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace carview::test_contracts {

inline std::string read_repo_file(const char* rel_path) {
  const auto root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::ifstream ifs(root / rel_path);
  std::ostringstream oss;
  if (ifs) oss << ifs.rdbuf();
  return oss.str();
}

inline bool check_pgeo_upload_cap(const std::string& src, std::string& offending) {
  if (src.find("new_pgeo_uploads > 8") != std::string::npos) {
    offending = "pgeo_upload_cap_regressed_to_8";
    return false;
  }
  if (src.find("new_pgeo_uploads >= 1") == std::string::npos &&
      (src.find("new_pgeo_uploads >= 2") == std::string::npos || src.find("ms >= 1.5") == std::string::npos)) {
    offending = "pgeo_upload_cap_or_budget_missing";
    return false;
  }
  return true;
}

inline bool check_showroom_draw_reuse(const std::string& src, std::string& offending) {
  if (src.find("s_draw_dmin2") == std::string::npos || src.find("cached_dist2") == std::string::npos) {
    offending = "showroom_draw_dmin2_reuse_missing";
    return false;
  }
  if (src.find("world_cpu_opaque_indices_.empty()") == std::string::npos ||
      src.find("world_cpu_blended_indices_.empty()") == std::string::npos) {
    offending = "showroom_draw_empty_cpu_list_early_return_missing";
    return false;
  }
  return true;
}

inline bool check_world_life_hotpaths(const std::string& life_cpp, const std::string& smash_cpp,
                                      std::string& offending) {
  if (smash_cpp.find("std::vector<world::ExternalSmashBody> ext;") != std::string::npos) {
    offending = "external_smash_body_per_frame_alloc";
    return false;
  }
  if (smash_cpp.find("ext_smash_scratch_") == std::string::npos) {
    offending = "ext_smash_scratch_missing";
    return false;
  }
  if (life_cpp.find("pgeo_updated || has_moving_aircraft") != std::string::npos) {
    offending = "unconditional_moving_aircraft_pgeo_rebuild";
    return false;
  }
  if (life_cpp.find("kind4_merged_ = true;") == std::string::npos) {
    offending = "kind4_merged_never_set_true";
    return false;
  }
  return true;
}

inline bool check_round7_audio_and_reconcile(const std::string& fmod_cpp, const std::string& pgeo_cpp,
                                             const std::string& part_cpp, const std::string& skid_cpp,
                                             std::string& offending) {
  if (fmod_cpp.find("telemetry_mu_") == std::string::npos ||
      fmod_cpp.find("flush_pending_telemetry_locked()") == std::string::npos) {
    offending = "fmod_telemetry_mu_handoff_missing";
    return false;
  }
  const std::string bad_lock =
      "void FmodSessionEngine::push_vehicle_frame(const SessionVehicleFrame& f) {\n"
      "  std::lock_guard<std::mutex> lock(render_mu_);";
  if (fmod_cpp.find(bad_lock) != std::string::npos) {
    offending = "fmod_push_vehicle_locks_render_mu";
    return false;
  }
  if (pgeo_cpp.find("CachedPgeoMeta") == std::string::npos || pgeo_cpp.find("SvHash") == std::string::npos) {
    offending = "pgeo_cached_meta_or_sv_lookup_missing";
    return false;
  }
  if (part_cpp.find("def_cache") == std::string::npos || part_cpp.find("RawSvHash") == std::string::npos) {
    offending = "particle_def_cache_missing";
    return false;
  }
  if (skid_cpp.find("out_rut_tris.reserve(") == std::string::npos) {
    offending = "skid_rut_reserve_missing";
    return false;
  }
  return true;
}

inline int run_native_cpu_hotpath_contracts() {
  int fails = 0;
  auto check = [&](bool ok, const char* name, const std::string& off = {}) {
    if (!ok) {
      std::printf("hotpath contract failed: %s (%s)\n", name, off.c_str());
      ++fails;
    }
  };
  std::string off;
  const std::string vfx = read_repo_file("apps/carview/showroom_vfx.cpp");
  const std::string draw = read_repo_file("apps/carview/showroom_draw.cpp");
  const std::string life = read_repo_file("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string smash = read_repo_file("libs/forzatech_render/src/forzatech_guest_smashables.cpp");
  const std::string fmod = read_repo_file("libs/audio/src/fmod_session_engine.cpp");
  const std::string pgeo = read_repo_file("libs/forzatech_render/src/forzatech_pgeo_reconcile.cpp");
  const std::string part = read_repo_file("libs/forzatech_render/src/forzatech_particle_reconcile.cpp");
  const std::string skid = read_repo_file("libs/forzatech_render/src/forzatech_skid_reconcile.cpp");
  check(!vfx.empty() && !draw.empty() && !life.empty() && !smash.empty() && !fmod.empty() && !pgeo.empty() &&
            !part.empty() && !skid.empty(),
        "sources_loaded");
  check(check_pgeo_upload_cap(vfx, off), "pgeo_upload_cap", off);
  check(check_showroom_draw_reuse(draw, off), "showroom_draw_reuse", off);
  check(check_world_life_hotpaths(life, smash, off), "world_life_hotpaths", off);
  check(check_round7_audio_and_reconcile(fmod, pgeo, part, skid, off), "round7_audio_and_reconcile", off);
  // Negative controls: deliberately injected regressions must fail and name the defect.
  const std::string neg_fmod =
      "void FmodSessionEngine::push_vehicle_frame(const SessionVehicleFrame& f) {\n"
      "  std::lock_guard<std::mutex> lock(render_mu_);";
  check(
      !check_round7_audio_and_reconcile(neg_fmod, pgeo, part, skid, off) && off == "fmod_telemetry_mu_handoff_missing",
      "neg_fmod_render_mu");
  check(!check_round7_audio_and_reconcile(fmod, "", part, skid, off) && off == "pgeo_cached_meta_or_sv_lookup_missing",
        "neg_pgeo_meta");
  check(!check_round7_audio_and_reconcile(fmod, pgeo, "", skid, off) && off == "particle_def_cache_missing",
        "neg_part_cache");
  check(!check_round7_audio_and_reconcile(fmod, pgeo, part, "", off) && off == "skid_rut_reserve_missing",
        "neg_skid_reserve");
  check(!check_pgeo_upload_cap("if (++new_pgeo_uploads > 8) continue;", off) && off == "pgeo_upload_cap_regressed_to_8",
        "neg_pgeo_cap");
  check(!check_showroom_draw_reuse("for (uint32_t di : bk) aabb_dist2(d);", off) &&
            off == "showroom_draw_dmin2_reuse_missing",
        "neg_draw_reuse");
  check(!check_world_life_hotpaths(life, "std::vector<world::ExternalSmashBody> ext;", off) &&
            off == "external_smash_body_per_frame_alloc",
        "neg_smash_alloc");
  check(!check_world_life_hotpaths("if (pgeo_updated || has_moving_aircraft)", smash, off) &&
            off == "unconditional_moving_aircraft_pgeo_rebuild",
        "neg_aircraft_rebuild");
  return fails;
}

}  // namespace carview::test_contracts
