// Title identity, capability table, and gameplay-phase resolution for shift_forzatech_render.
#include "forzatech_title_profile.h"

#include <cstdio>

#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_render {

ShiftTitleId parse_title_id_string(std::string_view game_id) {
  const std::string lo = shift::core::lower_ascii(game_id);
  if (lo == "fh1") return SHIFT_TITLE_FH1;
  if (lo == "fh2") return SHIFT_TITLE_FH2;
  if (lo == "fm3") return SHIFT_TITLE_FM3;
  if (lo == "fm4") return SHIFT_TITLE_FM4;
  return SHIFT_TITLE_AUTO;
}

const char* title_id_to_game_id(ShiftTitleId id) {
  switch (id) {
    case SHIFT_TITLE_FH2:
      return "fh2";
    case SHIFT_TITLE_FM3:
      return "fm3";
    case SHIFT_TITLE_FM4:
      return "fm4";
    case SHIFT_TITLE_FH1:
    default:
      return "fh1";
  }
}

ShiftTitleId resolve_title_id(const shift::vfs::VirtualFileSystem& vfs, uint32_t explicit_title_id,
                              const char* explicit_game_id, const char* world_name) {
  if (explicit_title_id >= SHIFT_TITLE_FH1 && explicit_title_id <= SHIFT_TITLE_FM4) {
    return static_cast<ShiftTitleId>(explicit_title_id);
  }
  if (explicit_game_id && *explicit_game_id) {
    const ShiftTitleId parsed = parse_title_id_string(explicit_game_id);
    if (parsed != SHIFT_TITLE_AUTO) return parsed;
  }
  uint32_t xex_tid = 0u;
  if (shift::vfs::read_xex2_title_id(vfs, xex_tid)) {
    if (xex_tid == 0x4D530910u) return SHIFT_TITLE_FM4;
    if (xex_tid == 0x4D53084Du) return SHIFT_TITLE_FM3;
    if (xex_tid == 0x4D530AA4u) return SHIFT_TITLE_FH2;
    if (xex_tid == 0x4D5309C9u) return SHIFT_TITLE_FH1;
  }
  if (world_name && *world_name) {
    const std::string wlo = shift::core::lower_ascii(world_name);
    if (wlo == "anthem") return SHIFT_TITLE_FH2;
    if (wlo.find("bernesealps") != std::string::npos || wlo == "alps" || wlo.find("topgear") != std::string::npos ||
        wlo.find("hockenheim") != std::string::npos || wlo.find("physicstrack") != std::string::npos ||
        wlo.find("homespace_alps") != std::string::npos) {
      return SHIFT_TITLE_FM4;
    }
  }
  if (vfs.exists("media/tracks/anthem/bin.zip")) return SHIFT_TITLE_FH2;
  // Detect FM4 strictly BEFORE LagunaSeca (FM4 also ships LagunaSeca!).
  if (vfs.exists("media/tracks/bernesealps/bin.zip") || vfs.exists("media/tracks/alps/bin.zip") ||
      vfs.exists("media/tracks/topgear/bin.zip") || vfs.exists("media/tracks/hockenheim/bin.zip") ||
      vfs.exists("media/tracks/physicstrack/bin.zip") || vfs.exists("media/tracks/homespace_alps/bin.zip")) {
    return SHIFT_TITLE_FM4;
  }
  if (vfs.exists("media/digitalgauges") || vfs.exists("media/tracks/lagunaseca/bin.zip") ||
      vfs.exists("media/tracks/amalfigp/bin.zip")) {
    return SHIFT_TITLE_FM3;
  }
  return SHIFT_TITLE_FH1;
}

void fill_title_capabilities(ShiftTitleId id, ShiftTitleCapabilities& out) {
  out = {};
  const ShiftTitleId eff = (id >= SHIFT_TITLE_FH1 && id <= SHIFT_TITLE_FM4) ? id : SHIFT_TITLE_FH1;
  out.title_id = static_cast<uint32_t>(eff);
  if (eff == SHIFT_TITLE_FH2) {
    out.default_world_mode = SHIFT_WORLD_MODE_OPEN_WORLD;
    out.has_dynamic_tod = 1u;
    out.has_tod_preset_blend = 1u;
    out.has_horizon_skills = 1u;
    out.radio_player_stations = 3u;
    out.radio_off_index = 3u;
    out.radio_3d_pa_stations = 5u;
    std::snprintf(out.default_world, sizeof(out.default_world), "%s", "anthem");
    std::snprintf(out.fallback_car_media, sizeof(out.fallback_car_media), "%s", "lam_huracan_15");
  } else if (eff == SHIFT_TITLE_FM3) {
    out.default_world_mode = SHIFT_WORLD_MODE_CIRCUIT;
    out.has_circuit_ribbons = 1u;
    out.has_digital_gauges = 1u;
    out.has_disc2_stfs = 1u;
    out.uses_loose_xma_soundtrack = 1u;
    std::snprintf(out.default_world, sizeof(out.default_world), "%s", "lagunaseca");
    std::snprintf(out.fallback_car_media, sizeof(out.fallback_car_media), "%s", "fer_458_10");
  } else if (eff == SHIFT_TITLE_FM4) {
    out.default_world_mode = SHIFT_WORLD_MODE_CIRCUIT;
    out.has_circuit_ribbons = 1u;
    out.has_digital_gauges = 1u;
    out.has_disc2_stfs = 1u;
    out.uses_loose_xma_soundtrack = 1u;
    std::snprintf(out.default_world, sizeof(out.default_world), "%s", "bernesealps");
    std::snprintf(out.fallback_car_media, sizeof(out.fallback_car_media), "%s", "FER_458Italia_10");
  } else {
    out.default_world_mode = SHIFT_WORLD_MODE_OPEN_WORLD;
    out.has_dynamic_tod = 1u;
    out.has_horizon_skills = 1u;
    out.radio_player_stations = 3u;
    out.radio_off_index = 3u;
    out.radio_3d_pa_stations = 3u;
    std::snprintf(out.default_world, sizeof(out.default_world), "%s", "colorado");
    std::snprintf(out.fallback_car_media, sizeof(out.fallback_car_media), "%s", "cor_corrado_95");
  }
}

ShiftGameplayPhase resolve_gameplay_phase(const ShiftFrameDesc& frame, bool context_showroom_mode) {
  if (frame.gameplay_phase > SHIFT_GAMEPLAY_PHASE_FREEROAM && frame.gameplay_phase <= SHIFT_GAMEPLAY_PHASE_CUTSCENE) {
    return static_cast<ShiftGameplayPhase>(frame.gameplay_phase);
  }
  if (context_showroom_mode || frame.is_showroom != 0u) return SHIFT_GAMEPLAY_PHASE_SHOWROOM;
  if (frame.camera_mode == 6u) return SHIFT_GAMEPLAY_PHASE_PHOTO_MODE;
  if (frame.game_mode == 3u || frame.game_mode == 18u || frame.game_mode == 20u) {
    return (frame.race_started == 0u) ? SHIFT_GAMEPLAY_PHASE_PRERACE_GRID : SHIFT_GAMEPLAY_PHASE_RACING;
  }
  return SHIFT_GAMEPLAY_PHASE_FREEROAM;
}

}  // namespace shift::forzatech_render
