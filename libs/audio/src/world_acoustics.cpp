#include "audio/world_acoustics.h"

#include "shift/core/xbox_content_paths.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <span>
#include <sstream>
#include <system_error>
#include <tuple>

#include "audio/bake.h"
#include "audio/fev.h"
#include "audio/fh1_bank_catalog.h"
#include "audio/fsb4.h"
#include "audio/stream.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xma_decode.h"
#include "audio/xml.h"
#include "cars/mods.h"
#include "fh1data/archive.h"
#include "fh1data/cpu_features.h"
#include "multititle_acoustics_loader.h"

namespace audio {
namespace {

std::string read_text(const std::filesystem::path& p) {
  return io_read_text(p);
}
std::string lower_str(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}
// Barycentric point-in-triangle test in XZ; writes weights (w0, w1, w2).
bool barycentric_xz(float px, float pz, const std::array<float, 3>& tx, const std::array<float, 3>& tz, float& w0,
                    float& w1, float& w2) {
  const float v0x = tx[1] - tx[0], v0z = tz[1] - tz[0];
  const float v1x = tx[2] - tx[0], v1z = tz[2] - tz[0];
  const float v2x = px - tx[0], v2z = pz - tz[0];
  const float denom = v0x * v1z - v1x * v0z;
  if (std::fabs(denom) < 1e-6f) return false;
  const float inv = 1.0f / denom;
  w1 = (v2x * v1z - v1x * v2z) * inv;
  w2 = (v0x * v2z - v2x * v0z) * inv;
  w0 = 1.0f - w1 - w2;
  constexpr float kEps = -1e-4f;
  return w0 >= kEps && w1 >= kEps && w2 >= kEps;
}

ReverbTemplate lerp_reverb(const ReverbTemplate& a, const ReverbTemplate& b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto L = [t](float u, float v) { return u + (v - u) * t; };
  ReverbTemplate r = t >= 0.5f ? b : a;
  r.decay_time_s = L(a.decay_time_s, b.decay_time_s);
  r.decay_hf_ratio = L(a.decay_hf_ratio, b.decay_hf_ratio);
  r.density_pct = L(a.density_pct, b.density_pct);
  r.diffusion_pct = L(a.diffusion_pct, b.diffusion_pct);
  r.dry_level_mb = L(a.dry_level_mb, b.dry_level_mb);
  r.room_level_mb = L(a.room_level_mb, b.room_level_mb);
  r.room_hf_level_mb = L(a.room_hf_level_mb, b.room_hf_level_mb);
  r.reflections_level_mb = L(a.reflections_level_mb, b.reflections_level_mb);
  r.reflections_delay_s = L(a.reflections_delay_s, b.reflections_delay_s);
  r.reverb_level_mb = L(a.reverb_level_mb, b.reverb_level_mb);
  r.reverb_delay_s = L(a.reverb_delay_s, b.reverb_delay_s);
  r.hf_reference_hz = L(a.hf_reference_hz, b.hf_reference_hz);
  r.near_dist = L(a.near_dist, b.near_dist);
  r.far_dist = L(a.far_dist, b.far_dist);
  r.near_dry = L(a.near_dry, b.near_dry);
  r.near_wet = L(a.near_wet, b.near_wet);
  r.far_dry = L(a.far_dry, b.far_dry);
  r.far_wet = L(a.far_wet, b.far_wet);
  return r;
}

uint32_t hash_emitter(std::string_view a, std::string_view b, size_t idx) {
  uint32_t h = 2166136261u ^ uint32_t(idx * 131u);
  for (char c : a) h = (h ^ uint8_t(c)) * 16777619u;
  for (char c : b) h = (h ^ uint8_t(c)) * 16777619u;
  return h == 0u ? 1u : h;
}

int32_t grid_coord(float v) {
  return int32_t(std::floor(v / WorldAcousticsData::kEmitterGridCellM));
}

uint64_t pack_grid_cell(int32_t cx, int32_t cz) {
  return (uint64_t(uint32_t(cx)) << 32) | uint64_t(uint32_t(cz));
}

// Pre-classifies emitter tags once at load/insert time so evaluate() runs with
// zero lower_str() calls or heap allocations.
void classify_emitter(AmbientEmitter3D& e, size_t idx) {
  const std::string low = lower_str(e.event_name + " " + e.object_name);
  e.is_festival = (low.find("festival") != std::string::npos || low.find("stage") != std::string::npos);
  e.is_crowd = (low.find("crowd") != std::string::npos || low.find("cheer") != std::string::npos);
  e.is_reflection = (low.find("reflections") != std::string::npos);
  if (e.is_festival) {
    e.kind = AmbientEmitterKind::kFestival;
  } else if (e.is_crowd) {
    e.kind = AmbientEmitterKind::kCrowd;
  } else if (low.find("water") != std::string::npos || low.find("river") != std::string::npos ||
             low.find("dam") != std::string::npos || low.find("stream") != std::string::npos) {
    e.kind = AmbientEmitterKind::kWater;
  } else if (low.find("tree") != std::string::npos || low.find("forest") != std::string::npos ||
             low.find("wind") != std::string::npos) {
    e.kind = AmbientEmitterKind::kTrees;
  } else {
    e.kind = AmbientEmitterKind::kGeneric;
  }
  if (e.event_hash == 0u) e.event_hash = ambience_event_hash(e.event_name);
  if (e.id_hash == 0u) e.id_hash = hash_emitter(e.event_name, e.object_name, idx);
}

void parse_track3d_node(const XmlNode& track3d, std::vector<AmbientEmitter3D>& out) {
  for (const auto& obj : track3d.children) {
    if (!iequals(obj.name, "Object")) continue;
    AmbientEmitter3D e;
    e.object_name = obj.attr("objectName");
    e.event_path = obj.attr("eventPath");
    e.event_name = obj.attr("eventName");
    if (const XmlNode* p1 = obj.child("Position1")) {
      e.pos1 = {float(p1->number("x")), float(p1->number("y")), float(p1->number("z"))};
      e.pos2 = e.pos1;
    }
    if (const XmlNode* p2 = obj.child("Position2")) {
      e.pos2 = {float(p2->number("x")), float(p2->number("y")), float(p2->number("z"))};
    }
    classify_emitter(e, out.size());
    if (e.is_festival) {
      e.max_distance = 380.0f;
    } else if (e.is_crowd) {
      e.max_distance = 220.0f;
    } else if (e.is_reflection) {
      e.max_distance = 45.0f;
    } else {
      e.max_distance = 120.0f;
    }
    out.push_back(std::move(e));
  }
}

// The ambience FEVs load in fh1_ambience_fev_names() priority order.
constexpr int kEventSampleCap = 1024;  // AmbienceBedPlayer::kMaxEventSamples
// AMB_Quads' events are the region beds, which play from their own slots,
// so their sound defs are not decoded again as event loops.
bool decodes_event_loops(std::string_view fev_name) { return lower_str(fev_name) != "amb_quads.fev"; }
// Resolves the first wavetable entry whose bank exists for a sound def
// (both continuous loops and spawned one-shots).
bool event_sounddef_bank(const FevProject& proj, size_t sd, std::filesystem::path& bank, uint32_t& sub,
                         bool* is_spawned_out = nullptr) {
  if (sd >= proj.sound_defs.size()) return false;
  const FevSoundDefTemplate* tpl = proj.template_of(proj.sound_defs[sd]);
  if (is_spawned_out) *is_spawned_out = (tpl && tpl->spawned());
  for (const auto& en : proj.sound_defs[sd].entries) {
    if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
    bank = cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb"));
    if (!io_exists(bank)) return false;
    sub = en.subsound_index;
    return true;
  }
  return false;
}

}  // namespace

uint32_t ambience_event_hash(std::string_view event_name) {
  uint32_t h = 2166136261u;
  for (char c : event_name) h = (h ^ uint8_t(std::tolower(static_cast<unsigned char>(c)))) * 16777619u;
  return h == 0u ? 1u : h;
}

int8_t AmbienceParams::id_of(std::string_view name) {
  auto is = [&](std::string_view n) {
    if (n.size() != name.size()) return false;
    for (size_t i = 0; i < n.size(); ++i)
      if (std::tolower(static_cast<unsigned char>(n[i])) != std::tolower(static_cast<unsigned char>(name[i])))
        return false;
    return true;
  };
  if (is("(distance)")) return kDistance;
  if (is("CurrentTime")) return 0;
  if (is("CarSpeed")) return 1;
  if (is("Speed")) return 2;
  if (is("InRace")) return 3;
  if (is("PreRaceAmbience") || is("PreRace")) return 4;
  if (is("CameraType")) return 5;
  if (is("RadioIsPlaying")) return 6;
  if (is("Engine_RPM")) return 7;
  if (is("CrowdExcitement")) return 8;
  return kNone;
}

float AmbienceParams::value(int8_t id) const {
  switch (id) {
    case 0: return current_time_s;
    case 1: return car_speed_mph;
    case 2: return speed;
    case 3: return in_race;
    case 4: return pre_race_ambience;
    case 5: return camera_type;
    case 6: return radio_is_playing;
    case 7: return engine_rpm;
    case 8: return crowd_excitement;
    default: return std::numeric_limits<float>::quiet_NaN();
  }
}

bool parse_reverb_xml(std::string_view xml, std::vector<ReverbTemplate>& out, std::string* error) {
  out.clear();
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  const XmlNode* list = root.child("ReverbTemplates");
  if (!list) list = &root;
  for (const auto& c : list->children) {
    if (!iequals(c.name, "Template")) continue;
    ReverbTemplate t;
    t.name = c.attr("Name");
    t.snapshot_mix = c.attr("SnapshotMix");
    if (t.snapshot_mix.empty()) t.snapshot_mix = "NotInTunnel";
    t.decay_time_s = float(c.number("DecayTimeSec", 1.2));
    t.decay_hf_ratio = float(c.number("DecayHFRatio", 1.0));
    t.density_pct = float(c.number("DensityPercent", 100.0));
    t.diffusion_pct = float(c.number("DiffusionPercent", 100.0));
    t.dry_level_mb = float(c.number("DryLevelmB", 0.0));
    t.room_level_mb = float(c.number("RoomLevelmB", -800.0));
    t.room_hf_level_mb = float(c.number("RoomHFLevelmB", -1500.0));
    t.reflections_level_mb = float(c.number("ReflectionsLevelmB", -3000.0));
    t.reflections_delay_s = float(c.number("ReflectionsDelaySec", 0.0));
    t.reverb_level_mb = float(c.number("ReverbLevelmB", 0.0));
    t.reverb_delay_s = float(c.number("ReverbDelaySec", 0.0));
    t.hf_reference_hz = float(c.number("HFReferenceHz", 6260.0));
    t.near_dist = float(c.number("NearDist", 10.0));
    t.far_dist = float(c.number("FarDist", 60.0));
    t.near_dry = float(c.number("NearDry", 1.0));
    t.near_wet = float(c.number("NearWet", 0.0));
    t.far_dry = float(c.number("FarDry", 0.8));
    t.far_wet = float(c.number("FarWet", 0.8));
    out.push_back(std::move(t));
  }
  return !out.empty();
}

bool parse_ambience_xml(std::string_view xml, std::vector<AmbienceTemplate>& out, std::string* error) {
  out.clear();
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  const XmlNode* list = root.child("AmbienceTemplates");
  if (!list) list = &root;
  for (const auto& c : list->children) {
    if (!iequals(c.name, "Template")) continue;
    AmbienceTemplate t;
    t.name = c.attr("Name");
    t.snapshot_mix = c.attr("SnapshotMix");
    if (t.snapshot_mix.empty()) t.snapshot_mix = "DefaultLocation";
    t.background_stream_name = c.attr("BackgroundStreamName");
    t.background_stream_path = c.attr("BackgroundStreamPath");
    t.start_below_speed_mph = float(c.number("BackgroundStreamStartBelowSpeed", 35.0));
    t.stop_above_speed_mph = float(c.number("BackgroundStreamStopAboveSpeed", 40.0));
    t.crowd_event_name = c.attr("CrowdEventName");
    t.tree_event_name = c.attr("TreeEventName");
    out.push_back(std::move(t));
  }
  return !out.empty();
}

bool parse_ribbon_audio_xml(std::string_view xml, std::vector<AmbientEmitter3D>& out, std::string* error) {
  out.clear();
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  if (const XmlNode* t3d = root.child("Track3D")) parse_track3d_node(*t3d, out);
  return !out.empty();
}

bool parse_soundscape_xml(std::string_view xml, SoundscapeTile& out, std::string* error) {
  out = SoundscapeTile{};
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;

  if (const XmlNode* ta = root.child("TrackAudio")) {
    if (const XmlNode* t3d = ta->child("Track3D")) parse_track3d_node(*t3d, out.emitters);
  }
  if (const XmlNode* rzs = root.child("ReverbZones")) {
    for (const auto& rz : rzs->children) {
      if (!iequals(rz.name, "ReverbZone")) continue;
      ReverbZone zone;
      zone.template0 = int(rz.number("Template0", 0));
      zone.template1 = int(rz.number("Template1", zone.template0));
      zone.min_height = float(rz.number("MinHeight", -1e6));
      zone.max_height = float(rz.number("MaxHeight", 1e6));
      bool first = true;
      for (const auto& tri : rz.children) {
        if (!iequals(tri.name, "ReverbTriangle")) continue;
        ReverbTriangle rt;
        int idx = 0;
        for (const auto& pt : tri.children) {
          if (!iequals(pt.name, "ReverbTrianglePoint") || idx >= 3) continue;
          const float px = float(pt.number("positionX"));
          const float pz = float(pt.number("positionZ"));
          const float val = float(pt.number("value"));
          rt.x[size_t(idx)] = px;
          rt.z[size_t(idx)] = pz;
          rt.value[size_t(idx)] = val;
          if (first) {
            zone.min_x = zone.max_x = px;
            zone.min_z = zone.max_z = pz;
            first = false;
          } else {
            zone.min_x = std::min(zone.min_x, px);
            zone.max_x = std::max(zone.max_x, px);
            zone.min_z = std::min(zone.min_z, pz);
            zone.max_z = std::max(zone.max_z, pz);
          }
          ++idx;
        }
        if (idx == 3) zone.triangles.push_back(rt);
      }
      if (!zone.triangles.empty()) out.reverb_zones.push_back(std::move(zone));
    }
  }
  if (const XmlNode* azs = root.child("AmbienceZones")) {
    for (const auto& az : azs->children) {
      if (!iequals(az.name, "AmbienceZone")) continue;
      AmbienceZone zone;
      zone.template_idx = int(az.number("Template", 0));
      zone.min_height = float(az.number("MinHeight", -1e6));
      zone.max_height = float(az.number("MaxHeight", 1e6));
      bool first = true;
      for (const auto& tri : az.children) {
        if (!iequals(tri.name, "AmbienceTriangle")) continue;
        AmbienceTriangle at;
        int idx = 0;
        for (const auto& pt : tri.children) {
          if (!iequals(pt.name, "AmbienceTrianglePoint") || idx >= 3) continue;
          const float px = float(pt.number("positionX"));
          const float pz = float(pt.number("positionZ"));
          at.x[size_t(idx)] = px;
          at.z[size_t(idx)] = pz;
          if (first) {
            zone.min_x = zone.max_x = px;
            zone.min_z = zone.max_z = pz;
            first = false;
          } else {
            zone.min_x = std::min(zone.min_x, px);
            zone.max_x = std::max(zone.max_x, px);
            zone.min_z = std::min(zone.min_z, pz);
            zone.max_z = std::max(zone.max_z, pz);
          }
          ++idx;
        }
        if (idx == 3) zone.triangles.push_back(at);
      }
      if (!zone.triangles.empty()) out.ambience_zones.push_back(std::move(zone));
    }
  }
  if (const XmlNode* trees = root.child("Trees")) out.tree_count = int(trees->children.size());
  if (const XmlNode* crowds = root.child("Crowds")) out.crowd_count = int(crowds->children.size());
  return true;
}

bool WorldAcousticsData::load_configs(const std::filesystem::path& game_root, std::string* note,
                                      std::string_view world_name, std::string_view ribbon_name) {
  if (game_root.empty()) return false;
  const std::string low_root = lower_str(game_root.string());
  const bool want_rally = rally_world_ || low_root.find("coloradodirt") != std::string::npos ||
                          low_root.find("1600_pri_65") != std::string::npos;
  if (want_rally && load_rally_configs(game_root, note)) return true;
  if (!world_name.empty()) {
    reverb_templates_.clear(), ambience_templates_.clear(), emitters_.clear(), emitter_grid_.clear(),
        large_emitters_.clear();
    default_reverb_idx_ = 0;
  }
  std::filesystem::path rev_path, amb_path, rib_path;
  resolve_track_acoustics_files(game_root, world_name, ribbon_name, rev_path, amb_path, rib_path);
  bool ok = false;
  if (io_exists(rev_path)) {
    const std::string rev_txt = read_text(rev_path);
    if (parse_reverb_xml(rev_txt, reverb_templates_)) {
      apply_reverb_start_index(rev_txt, reverb_templates_, default_reverb_idx_);
      ok = true;
    }
  }
  if (io_exists(amb_path)) ok |= parse_ambience_xml(read_text(amb_path), ambience_templates_);
  if (!want_rally && io_exists(rib_path)) {
    std::vector<AmbientEmitter3D> rib;
    if (parse_ribbon_audio_xml(read_text(rib_path), rib)) {
      for (auto& em : rib) add_emitter(std::move(em));
      ok = true;
    }
  }
  if (!want_rally) set_event_reach(load_ambience_event_reach(game_root, world_name));
  if (note) {
    *note = "acoustics: " + std::to_string(reverb_templates_.size()) + " reverb templates, " +
            std::to_string(ambience_templates_.size()) + " ambience templates, " +
            std::to_string(emitters_.size()) + " ribbon emitters";
  }
  return ok;
}

bool WorldAcousticsData::load_rally_configs(const std::filesystem::path& rally_root_or_state_root, std::string* note) {
  if (rally_root_or_state_root.empty()) return false;
  std::error_code ec;
  std::vector<std::filesystem::path> track_dirs = {
      rally_root_or_state_root,
      rally_root_or_state_root / "media" / "tracks" / "coloradodirt",
      rally_root_or_state_root / "Media" / "tracks" / "ColoradoDirt",
      rally_root_or_state_root / "Media" / "DLCZips" / "1600_pri_65" / "Media" / "tracks" / "ColoradoDirt",
  };
  std::vector<std::filesystem::path> zip_cands;
  if (lower_str(rally_root_or_state_root.extension().string()) == ".zip" &&
      std::filesystem::exists(rally_root_or_state_root, ec)) {
    zip_cands.push_back(rally_root_or_state_root);
  }
  zip_cands.push_back(rally_root_or_state_root / "Media" / "DLCZips" / "1600_pri_65.zip");
  zip_cands.push_back(rally_root_or_state_root / "1600_pri_65.zip");
  auto push_pkg_tracks = [&](const std::filesystem::path& pr) {
    if (!std::filesystem::is_directory(pr, ec)) return;
    for (const auto& pkg : std::filesystem::directory_iterator(pr, ec)) {
      if (!pkg.is_directory(ec)) continue;
      const auto dz = pkg.path() / "Media" / "DLCZips";
      if (!std::filesystem::is_directory(dz, ec)) continue;
      for (const auto& z : std::filesystem::directory_iterator(dz, ec)) {
        if (z.is_directory(ec)) {
          track_dirs.push_back(z.path() / "Media" / "tracks" / "ColoradoDirt");
        } else if (z.is_regular_file(ec) && lower_str(z.path().filename().string()) == "1600_pri_65.zip") {
          zip_cands.push_back(z.path());
        }
      }
    }
  };
  for (const auto& td : shift::core::find_xbox_dlc_package_roots(rally_root_or_state_root)) push_pkg_tracks(td);

  bool ok = false;
  for (const auto& d : track_dirs) {
    if (!std::filesystem::is_directory(d, ec)) continue;
    const auto rev = d / "coloradodirt_reverb.xml";
    const auto amb = d / "coloradodirt_ambience.xml";
    if (std::filesystem::exists(rev, ec)) {
      std::vector<ReverbTemplate> rt;
      if (parse_reverb_xml(read_text(rev), rt)) {
        reverb_templates_ = std::move(rt);
        ok = true;
      }
    }
    if (std::filesystem::exists(amb, ec)) {
      std::vector<AmbienceTemplate> at;
      if (parse_ambience_xml(read_text(amb), at)) {
        ambience_templates_ = std::move(at);
        ok = true;
      }
    }
    if (ok) break;
  }
  if (!ok) {
    // Also check Rally DLC archive (`1600_pri_65.zip`) directly when XMLs are not unpacked loose.
    for (const auto& zp : zip_cands) {
      if (!std::filesystem::exists(zp, ec)) continue;
      auto arc = fh1::Archive::open_shared(zp, nullptr);
      if (!arc) continue;
      for (const auto& m : arc->members()) {
        std::string low = lower_str(m.name);
        for (char& c : low) {
          if (c == '\\') c = '/';
        }
        if (low.ends_with("coloradodirt_reverb.xml")) {
          const auto rd = arc->read(m);
          std::vector<ReverbTemplate> rt;
          if (rd.ok() && parse_reverb_xml(std::string_view(reinterpret_cast<const char*>(rd.data.data()), rd.data.size()), rt)) {
            reverb_templates_ = std::move(rt);
            ok = true;
          }
        } else if (low.ends_with("coloradodirt_ambience.xml")) {
          const auto rd = arc->read(m);
          std::vector<AmbienceTemplate> at;
          if (rd.ok() && parse_ambience_xml(std::string_view(reinterpret_cast<const char*>(rd.data.data()), rd.data.size()), at)) {
            ambience_templates_ = std::move(at);
            ok = true;
          }
        }
      }
      if (ok) break;
    }
  }
  if (ok) rally_world_ = true;
  if (note) {
    *note = "rally acoustics: " + std::to_string(reverb_templates_.size()) + " reverb templates, " +
            std::to_string(ambience_templates_.size()) + " ambience templates";
  }
  return ok;
}

int WorldAcousticsData::load_soundscapes_from_archive(const std::filesystem::path& bin_zip, int max_tiles) {
  std::error_code ec;
  if (bin_zip.empty() || !std::filesystem::exists(bin_zip, ec)) return 0;
  auto arc = fh1::Archive::open_shared(bin_zip, nullptr);
  if (!arc) return 0;
  int loaded = 0;
  for (const auto& m : arc->members()) {
    const std::string low = lower_str(m.name);
    if (low.size() < 11 || low.compare(low.size() - 11, 11, ".soundscape") != 0) continue;
    auto rd = arc->read(m);
    if (!rd.ok()) continue;
    std::string_view sv(reinterpret_cast<const char*>(rd.data.data()), rd.data.size());
    SoundscapeTile tile;
    if (parse_soundscape_xml(sv, tile)) {
      add_tile(std::move(tile));
      ++loaded;
      if (max_tiles > 0 && loaded >= max_tiles) break;
    }
  }
  return loaded;
}

void WorldAcousticsData::clear_soundscapes() {
  reverb_zones_.clear();
  ambience_zones_.clear();
  reflection_emitters_.clear();
  reflection_grid_.clear();
  reflection_max_radius_m_ = 60.0f;
}

std::vector<std::pair<uint32_t, AmbienceEventReach>> load_ambience_event_reach(const std::filesystem::path& game_root,
                                                                               std::string_view world_key) {
  std::vector<std::pair<uint32_t, AmbienceEventReach>> out;
  if (game_root.empty()) return out;
  int base = 0;
  for (const auto& fev_path : collect_ambience_fev_paths(game_root, world_key)) {
    FevProject proj;
    if (!load_fev(fev_path, proj, nullptr)) continue;
    const bool loops = decodes_event_loops(fev_path.filename().string());
    for (const auto& ev : proj.events) {
      AmbienceEventReach r;
      for (const auto& prm : ev.params)
        if (lower_str(prm.name) == "(distance)") r.distance_m = prm.max_val;
      if (!(r.distance_m > 0.0f) && (ev.mode & 0x10u)) r.distance_m = ev.max_distance;
      if (loops) {
        for (const auto& ly : ev.layers) {
          for (const auto& si : ly.instances) {
            std::filesystem::path bank;
            uint32_t sub = 0;
            if (base + int(si.sound_def_index) < kEventSampleCap &&
                event_sounddef_bank(proj, si.sound_def_index, bank, sub, nullptr))
              r.playable = true;
          }
        }
      }
      out.push_back({ambience_event_hash(ev.name), r});
    }
    base += int(proj.sound_defs.size());
  }
  return out;
}

void WorldAcousticsData::set_event_reach(std::vector<std::pair<uint32_t, AmbienceEventReach>> reach) {
  // One entry per name; the earlier project wins, as in the bed player.
  std::stable_sort(reach.begin(), reach.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  reach.erase(std::unique(reach.begin(), reach.end(), [](const auto& a, const auto& b) { return a.first == b.first; }),
              reach.end());
  event_reach_ = std::move(reach);
  for (auto& em : emitters_) apply_reach(em);
  rebuild_emitter_grid();
}

const AmbienceEventReach* WorldAcousticsData::event_reach(uint32_t hash) const {
  auto it = std::lower_bound(event_reach_.begin(), event_reach_.end(), hash,
                             [](const auto& e, uint32_t h) { return e.first < h; });
  return it != event_reach_.end() && it->first == hash ? &it->second : nullptr;
}

void WorldAcousticsData::apply_reach(AmbientEmitter3D& e) const {
  if (e.event_hash == 0u) e.event_hash = ambience_event_hash(e.event_name);
  if (event_reach_.empty()) return;
  const AmbienceEventReach* r = event_reach(e.event_hash);
  e.reach_m = r ? r->distance_m : 0.0f;
  e.playable = r && r->playable;
}

void WorldAcousticsData::index_emitter(uint32_t idx) {
  if (idx >= emitters_.size()) return;
  AmbientEmitter3D& em = emitters_[idx];
  const float eff_r = std::max(em.max_distance, em.reach_m);
  constexpr float kLargeRadiusThresholdM = 160.0f;
  const int32_t cx0 = grid_coord(std::min(em.pos1[0], em.pos2[0]));
  const int32_t cx1 = grid_coord(std::max(em.pos1[0], em.pos2[0]));
  const int32_t cz0 = grid_coord(std::min(em.pos1[2], em.pos2[2]));
  const int32_t cz1 = grid_coord(std::max(em.pos1[2], em.pos2[2]));
  const int64_t span_cells = int64_t(cx1 - cx0 + 1) * int64_t(cz1 - cz0 + 1);
  if (eff_r > kLargeRadiusThresholdM || span_cells > 16) {
    em.multi_cell = false;
    large_emitters_.push_back(idx);
    return;
  }
  grid_max_radius_m_ = std::max(grid_max_radius_m_, eff_r);
  em.multi_cell = (cx0 != cx1 || cz0 != cz1);
  for (int32_t cz = cz0; cz <= cz1; ++cz) {
    for (int32_t cx = cx0; cx <= cx1; ++cx) {
      emitter_grid_[pack_grid_cell(cx, cz)].push_back(idx);
    }
  }
}

void WorldAcousticsData::index_reflection_emitter(uint32_t idx) {
  if (idx >= reflection_emitters_.size()) return;
  AmbientEmitter3D& em = reflection_emitters_[idx];
  const float eff_r = std::clamp(em.max_distance, 12.0f, 120.0f);
  reflection_max_radius_m_ = std::max(reflection_max_radius_m_, eff_r);
  const int32_t cx0 = grid_coord(std::min(em.pos1[0], em.pos2[0]));
  const int32_t cx1 = grid_coord(std::max(em.pos1[0], em.pos2[0]));
  const int32_t cz0 = grid_coord(std::min(em.pos1[2], em.pos2[2]));
  const int32_t cz1 = grid_coord(std::max(em.pos1[2], em.pos2[2]));
  const int32_t clamped_x1 = std::min(cx1, cx0 + 4);
  const int32_t clamped_z1 = std::min(cz1, cz0 + 4);
  em.multi_cell = (cx0 != clamped_x1 || cz0 != clamped_z1);
  for (int32_t cz = cz0; cz <= clamped_z1; ++cz) {
    for (int32_t cx = cx0; cx <= clamped_x1; ++cx) {
      reflection_grid_[pack_grid_cell(cx, cz)].push_back(idx);
    }
  }
}

void WorldAcousticsData::rebuild_emitter_grid() {
  emitter_grid_.clear();
  large_emitters_.clear();
  grid_max_radius_m_ = 120.0f;
  for (uint32_t i = 0; i < uint32_t(emitters_.size()); ++i) {
    index_emitter(i);
  }
}

void WorldAcousticsData::add_emitter(AmbientEmitter3D e) {
  const size_t idx = emitters_.size();
  e.id_hash = 0u;
  classify_emitter(e, idx);
  apply_reach(e);
  emitters_.push_back(std::move(e));
  index_emitter(uint32_t(idx));
}

void WorldAcousticsData::add_tile(SoundscapeTile tile) {
  for (auto& rz : tile.reverb_zones) reverb_zones_.push_back(std::move(rz));
  for (auto& az : tile.ambience_zones) ambience_zones_.push_back(std::move(az));
  // Index BOTH placed ambient Track3D events AND Default_Reflections_* roadside
  // reflection zones into dedicated 64 m spatial hash grids.
  for (auto& em : tile.emitters) {
    em.event_hash = 0u;
    em.id_hash = 0u;
    classify_emitter(em, em.is_reflection ? reflection_emitters_.size() : emitters_.size());
    if (em.is_reflection) {
      const uint32_t ridx = uint32_t(reflection_emitters_.size());
      em.id_hash = hash_emitter(em.event_name, em.object_name, ridx);
      reflection_emitters_.push_back(std::move(em));
      index_reflection_emitter(ridx);
      continue;
    }
    const uint32_t eidx = uint32_t(emitters_.size());
    em.id_hash = hash_emitter(em.event_name, em.object_name, eidx);
    apply_reach(em);
    emitters_.push_back(std::move(em));
    index_emitter(eidx);
  }
}

AcousticsSample WorldAcousticsData::evaluate(float x, float y, float z, float listener_heading_rad) const {
  AcousticsSample out;
  out.is_rally_world = rally_world_;
  if (!reverb_templates_.empty()) {
    const int di = std::clamp(default_reverb_idx_, 0, int(reverb_templates_.size()) - 1);
    out.reverb = reverb_templates_[size_t(di)];
    out.reverb_template_idx = di;
  }
  if (!ambience_templates_.empty()) out.ambience_snapshot = ambience_templates_[0].snapshot_mix;

  // Evaluate reverb zones (barycentric blend between Template0 and Template1).
  // Prioritize any overlapping InTunnel zone over outdoor reverb zones.
  bool found_reverb = false;
  for (const auto& rz : reverb_zones_) {
    if (x < rz.min_x || x > rz.max_x || z < rz.min_z || z > rz.max_z) continue;
    if (y < rz.min_height || y > rz.max_height) continue;
    for (const auto& tri : rz.triangles) {
      float w0 = 0, w1 = 0, w2 = 0;
      if (!barycentric_xz(x, z, tri.x, tri.z, w0, w1, w2)) continue;
      const float blend = std::clamp(w0 * tri.value[0] + w1 * tri.value[1] + w2 * tri.value[2], 0.0f, 1.0f);
      const int idx0 = std::clamp(rz.template0, 0, std::max(0, int(reverb_templates_.size()) - 1));
      const int idx1 = std::clamp(rz.template1, 0, std::max(0, int(reverb_templates_.size()) - 1));
      ReverbTemplate cand_reverb = out.reverb;
      int cand_idx = out.reverb_template_idx;
      bool cand_tunnel = false;
      if (!reverb_templates_.empty()) {
        cand_reverb = lerp_reverb(reverb_templates_[size_t(idx0)], reverb_templates_[size_t(idx1)], blend);
        cand_idx = blend >= 0.5f ? idx1 : idx0;
        cand_tunnel = iequals(cand_reverb.snapshot_mix, "InTunnel") ||
                      (blend >= 0.35f && iequals(reverb_templates_[size_t(idx1)].snapshot_mix, "InTunnel")) ||
                      (blend <= 0.65f && iequals(reverb_templates_[size_t(idx0)].snapshot_mix, "InTunnel"));
      }
      if (!found_reverb || (cand_tunnel && !out.in_tunnel)) {
        out.reverb = cand_reverb;
        out.reverb_template_idx = cand_idx;
        out.in_tunnel = cand_tunnel;
        found_reverb = true;
      }
      break;
    }
    if (found_reverb && out.in_tunnel) break;
  }

  // Evaluate ambience zones.
  for (const auto& az : ambience_zones_) {
    if (x < az.min_x || x > az.max_x || z < az.min_z || z > az.max_z) continue;
    if (y < az.min_height || y > az.max_height) continue;
    bool hit = false;
    for (const auto& tri : az.triangles) {
      float w0 = 0, w1 = 0, w2 = 0;
      if (!barycentric_xz(x, z, tri.x, tri.z, w0, w1, w2)) continue;
      if (!ambience_templates_.empty()) {
        const int idx = std::clamp(az.template_idx, 0, int(ambience_templates_.size()) - 1);
        out.ambience_template_idx = idx;
        out.ambience_snapshot = ambience_templates_[size_t(idx)].snapshot_mix;
      }
      hit = true;
      break;
    }
    if (hit) break;
  }

  // Evaluate festival / crowd proximity and nearest distance-culled 3D ambient
  // emitters from the 64 m 2D spatial hash grid (zero hot-loop string allocs).
  const float rx = std::cos(listener_heading_rad);
  const float rz = -std::sin(listener_heading_rad);

  uint32_t seen_multi[64]{};
  int seen_multi_n = 0;
  auto visit_emitter = [&](uint32_t ei) {
    const auto& em = emitters_[ei];
    if (em.multi_cell) {
      for (int s = 0; s < seen_multi_n; ++s) {
        if (seen_multi[s] == ei) return;
      }
      if (seen_multi_n < 64) seen_multi[seen_multi_n++] = ei;
    }
    std::array<float, 3> delta{};
    const float d = dist_point_to_segment(x, y, z, em.pos1, em.pos2, &delta);
    // The pool takes playable placements within their event's own reach;
    // the festival and crowd proximities keep the placement's max_distance.
    const float reach = em.reach_m > 0.0f ? em.reach_m : em.max_distance;
    const bool poolable = em.playable && d < reach;
    if (d >= em.max_distance && !poolable) return;
    if (d < em.max_distance) {
      const float prox = std::clamp(1.0f - d / std::max(1.0f, em.max_distance), 0.0f, 1.0f);
      if (em.is_festival) out.festival_proximity = std::max(out.festival_proximity, prox);
      if (em.is_crowd) out.crowd_proximity = std::max(out.crowd_proximity, prox);
    }
    const float near = std::clamp(1.0f - d / std::max(1.0f, reach), 0.0f, 1.0f);
    const float att = near * near;
    if (poolable && att > 1e-4f) {
      float pan = 0.0f, pan2 = 0.0f;
      compute_emitter_segment_pans(x, z, rx, rz, em.pos1, em.pos2, delta, d, pan, pan2);
      int slot = -1;
      float max_d = d;
      for (int s = 0; s < AcousticsSample::kMaxActiveEmitters; ++s) {
        if (!out.active_emitters[size_t(s)].active) {
          slot = s;
          break;
        }
        if (out.active_emitters[size_t(s)].distance_m > max_d) {
          max_d = out.active_emitters[size_t(s)].distance_m;
          slot = s;
        }
      }
      if (slot >= 0) {
        auto& dst = out.active_emitters[size_t(slot)];
        dst.active = true;
        dst.kind = em.kind;
        dst.gain = att;
        dst.pan = pan;
        dst.pan2 = pan2;
        dst.id_hash = em.id_hash;
        dst.event_hash = em.event_hash;
        dst.distance_m = d;
      }
    }
  };

  const int32_t lcx = grid_coord(x);
  const int32_t lcz = grid_coord(z);
  if (!emitter_grid_.empty()) {
    const int32_t rcells = std::clamp(int32_t(std::ceil(grid_max_radius_m_ / kEmitterGridCellM)), 1, 4);
    for (int32_t dz = -rcells; dz <= rcells; ++dz) {
      for (int32_t dx = -rcells; dx <= rcells; ++dx) {
        auto it = emitter_grid_.find(pack_grid_cell(lcx + dx, lcz + dz));
        if (it == emitter_grid_.end()) continue;
        for (uint32_t ei : it->second) visit_emitter(ei);
      }
    }
  }
  for (uint32_t ei : large_emitters_) visit_emitter(ei);

  // Query indexed Default_Reflections_* roadside reflection zones in O(local cells).
  if (!reflection_grid_.empty()) {
    const int32_t refl_cells = std::clamp(int32_t(std::ceil(reflection_max_radius_m_ / kEmitterGridCellM)), 1, 2);
    for (int32_t dz = -refl_cells; dz <= refl_cells; ++dz) {
      for (int32_t dx = -refl_cells; dx <= refl_cells; ++dx) {
        auto it = reflection_grid_.find(pack_grid_cell(lcx + dx, lcz + dz));
        if (it == reflection_grid_.end()) continue;
        for (uint32_t ri : it->second) {
          const auto& em = reflection_emitters_[ri];
          std::array<float, 3> delta{};
          const float d = dist_point_to_segment(x, y, z, em.pos1, em.pos2, &delta);
          if (d >= em.max_distance) continue;
          const float prox = std::clamp(1.0f - d / std::max(1.0f, em.max_distance), 0.0f, 1.0f);
          const float side = d > 1e-3f ? std::clamp((delta[0] * rx + delta[2] * rz) / d, -1.0f, 1.0f) : 0.0f;
          const float w_l = 0.5f * (1.0f - side);
          const float w_r = 0.5f * (1.0f + side);
          out.reflection_proximity_l = std::max(out.reflection_proximity_l, prox * std::clamp(w_l * 1.4f, 0.25f, 1.0f));
          out.reflection_proximity_r = std::max(out.reflection_proximity_r, prox * std::clamp(w_r * 1.4f, 0.25f, 1.0f));
        }
      }
    }
  }

  if (out.festival_proximity > 0.35f) out.ambience_snapshot = "Festival";
  return out;
}

// ------------------------------------------------ RtReverbParams / RtAcousticsSample

RtReverbParams RtReverbParams::from_template(const ReverbTemplate& t) {
  RtReverbParams r{};
  r.decay_time_s = t.decay_time_s;
  r.decay_hf_ratio = t.decay_hf_ratio;
  r.density_pct = t.density_pct;
  r.diffusion_pct = t.diffusion_pct;
  r.dry_level_mb = t.dry_level_mb;
  r.room_level_mb = t.room_level_mb;
  r.room_hf_level_mb = t.room_hf_level_mb;
  r.reflections_level_mb = t.reflections_level_mb;
  r.reflections_delay_s = t.reflections_delay_s;
  r.reverb_level_mb = t.reverb_level_mb;
  r.reverb_delay_s = t.reverb_delay_s;
  r.hf_reference_hz = t.hf_reference_hz;
  r.near_dry = t.near_dry;
  r.near_wet = t.near_wet;
  r.far_dry = t.far_dry;
  r.far_wet = t.far_wet;
  r.near_dist = t.near_dist;
  r.far_dist = t.far_dist;
  r.circuit_reverb = t.circuit_reverb;
  return r;
}

RtAcousticsSample RtAcousticsSample::from_sample(const AcousticsSample& s) {
  RtAcousticsSample out{};
  out.reverb = RtReverbParams::from_template(s.reverb);
  out.reverb_template_idx = s.reverb_template_idx;
  out.in_tunnel = s.in_tunnel;
  out.ambience_template_idx = s.ambience_template_idx;
  const size_t n = std::min(s.ambience_snapshot.size(), out.ambience_snapshot.size() - 1);
  if (n > 0) std::memcpy(out.ambience_snapshot.data(), s.ambience_snapshot.data(), n);
  out.ambience_snapshot[n] = '\0';
  out.festival_proximity = s.festival_proximity;
  out.crowd_proximity = s.crowd_proximity;
  out.is_rally_world = s.is_rally_world;
  out.active_emitters = s.active_emitters;
  out.reflection_proximity_l = s.reflection_proximity_l;
  out.reflection_proximity_r = s.reflection_proximity_r;
  return out;
}

std::string_view RtAcousticsSample::ambience_snapshot_view() const {
  const size_t len = strnlen(ambience_snapshot.data(), ambience_snapshot.size());
  return std::string_view(ambience_snapshot.data(), len);
}

// ------------------------------------------------ EnvironmentalReverb

namespace {
size_t next_pow2_sz(size_t v) {
  size_t p = 1;
  while (p < v) p <<= 1;
  return p;
}

#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
struct alignas(32) ReverbAsmParams {
  const float* in_stereo;
  float* out_stereo;
  float* early_l;
  float* early_r;
  float* predelay_l;
  float* predelay_r;
  float* comb_ring;
  float* ap_l0_buf;
  float* ap_l1_buf;
  float* ap_r0_buf;
  float* ap_r1_buf;
  int32_t frames;
  int32_t add_dry;
  uint32_t er_mask;
  uint32_t er_idx;
  uint32_t pre_mask;
  uint32_t pre_idx;
  uint32_t pre_delay;
  uint32_t comb_mask;
  uint32_t comb_widx;
  uint32_t ap_l0_len;
  uint32_t ap_l0_idx;
  uint32_t ap_l1_len;
  uint32_t ap_l1_idx;
  uint32_t ap_r0_len;
  uint32_t ap_r0_idx;
  uint32_t ap_r1_len;
  uint32_t ap_r1_idx;
  float ap_fb;
  float sm;
  float target_wet;
  float target_dry;
  float target_early;
  float wet_smooth;
  float dry_smooth;
  float early_smooth;
  uint32_t pad0;
  uint32_t er_taps_l[4];
  uint32_t er_taps_r[4];
  uint32_t comb_delays[8];
  float comb_store[8];
  float comb_fb[8];
  float comb_damp[8];
  float comb_one_m_damp[8];
};
static_assert(offsetof(ReverbAsmParams, in_stereo) == 0);
static_assert(offsetof(ReverbAsmParams, frames) == 88);
static_assert(offsetof(ReverbAsmParams, er_mask) == 96);
static_assert(offsetof(ReverbAsmParams, ap_fb) == 156);
static_assert(offsetof(ReverbAsmParams, er_taps_l) == 192);
static_assert(offsetof(ReverbAsmParams, comb_delays) == 224);
static_assert(offsetof(ReverbAsmParams, comb_store) == 256);
static_assert(offsetof(ReverbAsmParams, comb_fb) == 288);
static_assert(offsetof(ReverbAsmParams, comb_damp) == 320);
static_assert(offsetof(ReverbAsmParams, comb_one_m_damp) == 352);

extern "C" {
#if defined(SHIFT_HAVE_X64_ASM)
void shift_reverb_process_avx2(ReverbAsmParams* params);
#elif defined(SHIFT_HAVE_ARM64_ASM)
void shift_reverb_process_neon(ReverbAsmParams* params);
#endif
}
#endif
}  // namespace

float EnvironmentalReverb::Comb::tick(float in) {
  if (buf.empty()) return in;
  const float out = buf[idx];
  filter_store = out * (1.0f - damp) + filter_store * damp;
  buf[idx] = in + filter_store * feedback;
  if (++idx >= buf.size()) idx = 0;
  return out;
}

float EnvironmentalReverb::Allpass::tick(float in) {
  if (buf.empty()) return in;
  const float bufout = buf[idx];
  const float g = feedback;
  const float v = in + g * bufout;
  buf[idx] = v;
  if (++idx >= buf.size()) idx = 0;
  return bufout - g * v;
}

void EnvironmentalReverb::prepare(int rate) {
  rate_ = std::max(8000, rate);
  const float scale = float(rate_) / 44100.0f;
  // Classic stereo-decorrelated prime delay lengths (wide R spread decorrelates low/mid engine frequencies).
  static constexpr int kCombBaseL[4] = {1116, 1188, 1277, 1356};
  static constexpr int kCombBaseR[4] = {1223, 1307, 1427, 1559};
  static constexpr int kApBaseL[2] = {556, 441};
  static constexpr int kApBaseR[2] = {613, 499};
  size_t max_comb_delay = 16;
  for (int i = 0; i < 4; ++i) {
    const size_t len_l = size_t(std::max(16, int(kCombBaseL[i] * scale)));
    const size_t len_r = size_t(std::max(16, int(kCombBaseR[i] * scale)));
    comb_l_[size_t(i)].buf.assign(len_l, 0.0f);
    comb_r_[size_t(i)].buf.assign(len_r, 0.0f);
    comb_l_[size_t(i)].idx = comb_r_[size_t(i)].idx = 0;
    comb_l_[size_t(i)].filter_store = comb_r_[size_t(i)].filter_store = 0.0f;
    comb_delays_[size_t(i)] = uint32_t(len_l);
    comb_delays_[size_t(i + 4)] = uint32_t(len_r);
    max_comb_delay = std::max(max_comb_delay, std::max(len_l, len_r));
  }
  const size_t comb_cap = next_pow2_sz(max_comb_delay + 1u);
  comb_ring_.assign(comb_cap * 8u, 0.0f);
  comb_mask_ = uint32_t(comb_cap - 1u);
  comb_widx_ = 0;
  comb_store_.fill(0.0f);

  for (int i = 0; i < 2; ++i) {
    ap_l_[size_t(i)].buf.assign(size_t(std::max(8, int(kApBaseL[i] * scale))), 0.0f);
    ap_r_[size_t(i)].buf.assign(size_t(std::max(8, int(kApBaseR[i] * scale))), 0.0f);
    ap_l_[size_t(i)].idx = ap_r_[size_t(i)].idx = 0;
  }
  const size_t max_pre = next_pow2_sz(size_t(std::max(64, int(0.12f * rate_))));
  predelay_l_.assign(max_pre, 0.0f);
  predelay_r_.assign(max_pre, 0.0f);
  predelay_idx_ = 0;
  const size_t max_early = next_pow2_sz(size_t(std::max(128, int(0.14f * rate_))));
  early_l_.assign(max_early, 0.0f);
  early_r_.assign(max_early, 0.0f);
  early_idx_ = 0;
  ReverbTemplate def{};
  set_parameters(def);
}

void EnvironmentalReverb::reset() {
  for (auto& c : comb_l_) {
    std::fill(c.buf.begin(), c.buf.end(), 0.0f);
    c.filter_store = 0.0f;
  }
  for (auto& c : comb_r_) {
    std::fill(c.buf.begin(), c.buf.end(), 0.0f);
    c.filter_store = 0.0f;
  }
  std::fill(comb_ring_.begin(), comb_ring_.end(), 0.0f);
  comb_widx_ = 0;
  comb_store_.fill(0.0f);
  for (auto& a : ap_l_) std::fill(a.buf.begin(), a.buf.end(), 0.0f);
  for (auto& a : ap_r_) std::fill(a.buf.begin(), a.buf.end(), 0.0f);
  std::fill(predelay_l_.begin(), predelay_l_.end(), 0.0f);
  std::fill(predelay_r_.begin(), predelay_r_.end(), 0.0f);
  std::fill(early_l_.begin(), early_l_.end(), 0.0f);
  std::fill(early_r_.begin(), early_r_.end(), 0.0f);
  room_hf_z_[0] = room_hf_z_[1] = 0.0f;
}

void EnvironmentalReverb::set_parameters(const ReverbTemplate& tmpl) {
  set_parameters(RtReverbParams::from_template(tmpl), -1.0f);
}

void EnvironmentalReverb::set_parameters(const RtReverbParams& tmpl) {
  set_parameters(tmpl, -1.0f);
}

void EnvironmentalReverb::set_parameters(const RtReverbParams& tmpl, float listener_distance_m) {
  decay_time_ = std::clamp(tmpl.decay_time_s, 0.15f, 6.0f);
  // Distance-based near/far wet & dry blending (35 m nominal reference when distance < 0).
  const float near_d = std::max(0.0f, tmpl.near_dist);
  const float far_d = std::max(near_d + 1.0f, tmpl.far_dist);
  const float ref_d = listener_distance_m >= 0.0f ? listener_distance_m : 35.0f;
  const float dist_t = std::clamp((ref_d - near_d) / (far_d - near_d), 0.0f, 1.0f);

  const float room_lin = std::pow(10.0f, std::clamp(tmpl.room_level_mb, -6000.0f, 0.0f) / 2000.0f);
  const float rev_lin = std::pow(10.0f, std::clamp(tmpl.reverb_level_mb, -6000.0f, 1500.0f) / 2000.0f);
  const float dist_wet = tmpl.near_wet + (tmpl.far_wet - tmpl.near_wet) * dist_t;
  const float eff_wet = std::clamp(std::max(dist_wet, std::max(tmpl.near_wet * 0.85f, 0.45f * tmpl.far_wet)), 0.0f, 1.0f);
  target_wet_ = tmpl.circuit_reverb ? std::clamp(eff_wet * room_lin * rev_lin, 0.0f, 0.85f)
                                    : std::clamp(eff_wet * room_lin * std::min(rev_lin, 1.5f) * 0.45f, 0.0f, 0.65f);
  const float dist_dry = tmpl.near_dry + (tmpl.far_dry - tmpl.near_dry) * dist_t;
  target_dry_ = std::clamp(dist_dry, 0.2f, 1.0f);

  // Modal echo density (density_pct) shapes early reflection tap spread and allpass dispersion.
  const float density_norm = std::clamp(tmpl.density_pct / 100.0f, 0.1f, 1.0f);

  // Early slap-back reflections driven by I3DL2 reflections_level_mb, reflections_delay_s, and density_pct.
  const float early_lin = std::pow(10.0f, std::clamp(tmpl.reflections_level_mb, -6000.0f, 1000.0f) / 2000.0f);
  const float er_presence = eff_wet > 1e-3f ? std::max(eff_wet, 0.35f)
                                            : (tmpl.reflections_level_mb > -2400.0f ? 0.65f : 0.0f);
  target_early_ = std::clamp(er_presence * room_lin * std::min(early_lin, 1.8f) * 0.55f, 0.0f, 0.65f);
  if (!early_l_.empty()) {
    const float base_s = std::clamp(tmpl.reflections_delay_s, 0.004f, 0.080f);
    const float tap_spread = 1.35f - 0.50f * density_norm;
    static constexpr float kTapOffL[4] = {0.0f, 0.0073f, 0.0157f, 0.0241f};
    static constexpr float kTapOffR[4] = {0.0031f, 0.0113f, 0.0199f, 0.0293f};
    const size_t max_tap = early_l_.size() - 1;
    for (int t = 0; t < 4; ++t) {
      early_taps_l_[size_t(t)] =
          std::clamp(size_t((base_s + kTapOffL[t] * tap_spread) * float(rate_)), size_t(1), max_tap);
      early_taps_r_[size_t(t)] =
          std::clamp(size_t((base_s + kTapOffR[t] * tap_spread) * float(rate_)), size_t(1), max_tap);
    }
  }

  // HF damping incorporates hf_reference_hz (corner frequency), decay_hf_ratio, and room_hf_level_mb.
  const float hf_ref = std::clamp(tmpl.hf_reference_hz, 800.0f, 0.45f * float(rate_));
  const float hf_ref_pole = std::exp(-6.28318530718f * hf_ref / float(rate_));
  const float hf_decay_term = std::clamp(1.0f - 0.35f * std::clamp(tmpl.decay_hf_ratio, 0.1f, 2.0f), 0.05f, 0.95f);
  const float room_hf_term = std::clamp(-tmpl.room_hf_level_mb / 6000.0f, 0.0f, 1.0f);
  const float hf_damp =
      tmpl.circuit_reverb
          ? compute_circuit_comb_hf_damp(tmpl.decay_hf_ratio, hf_ref_pole)
          : std::clamp(0.55f * hf_ref_pole + 0.30f * hf_decay_term + 0.25f * room_hf_term - 0.15f, 0.05f, 0.85f);
  for (int i = 0; i < 4; ++i) {
    const float delay_s = float(std::max<size_t>(1, comb_l_[size_t(i)].buf.size())) / float(rate_);
    const float fb = std::clamp(std::pow(10.0f, -3.0f * delay_s / decay_time_), 0.25f, 0.96f);
    comb_l_[size_t(i)].feedback = comb_r_[size_t(i)].feedback = fb;
    comb_l_[size_t(i)].damp = comb_r_[size_t(i)].damp = hf_damp;
  }
  const float diff_norm = std::clamp(tmpl.diffusion_pct / 100.0f, 0.2f, 1.0f);
  const float diff = std::clamp((0.25f + 0.75f * density_norm) * diff_norm * 0.52f, 0.12f, 0.55f);
  for (int i = 0; i < 2; ++i) ap_l_[size_t(i)].feedback = ap_r_[size_t(i)].feedback = diff;

  const float pre_s = std::clamp(tmpl.reverb_delay_s + tmpl.reflections_delay_s, 0.0f, 0.10f);
  predelay_samples_ = std::min(predelay_l_.empty() ? size_t(0) : predelay_l_.size() - 1, size_t(pre_s * rate_));
  const I3dl2RoomHfShelf sh =
      compute_i3dl2_room_hf_shelf(tmpl.room_hf_level_mb, tmpl.hf_reference_hz, rate_, tmpl.circuit_reverb);
  room_hf_b0_ = sh.b0, room_hf_b1_ = sh.b1, room_hf_a1_ = sh.a1, room_hf_active_ = sh.active;
}
void EnvironmentalReverb::process(float* io, int frames) {
  if (!io || frames <= 0 || comb_l_[0].buf.empty()) return;
  if (target_wet_ < 1e-4f && wet_smooth_ < 1e-4f && target_early_ < 1e-4f && early_smooth_ < 1e-4f) return;

  const float sm = 1.0f - std::exp(-1.0f / (0.04f * float(rate_)));
#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
  if (fh1::use_asm_kernels() && !room_hf_active_ && !comb_ring_.empty() && !early_l_.empty() && !predelay_l_.empty()) {
    ReverbAsmParams p{};
    p.in_stereo = io, p.out_stereo = io, p.early_l = early_l_.data(), p.early_r = early_r_.data();
    p.predelay_l = predelay_l_.data(), p.predelay_r = predelay_r_.data(), p.comb_ring = comb_ring_.data();
    p.ap_l0_buf = ap_l_[0].buf.data(), p.ap_l1_buf = ap_l_[1].buf.data();
    p.ap_r0_buf = ap_r_[0].buf.data(), p.ap_r1_buf = ap_r_[1].buf.data();
    p.frames = frames;
    p.add_dry = 1;
    p.er_mask = uint32_t(early_l_.size() - 1u);
    p.er_idx = uint32_t(early_idx_);
    p.pre_mask = uint32_t(predelay_l_.size() - 1u);
    p.pre_idx = uint32_t(predelay_idx_);
    p.pre_delay = uint32_t(predelay_samples_);
    p.comb_mask = comb_mask_;
    p.comb_widx = comb_widx_;
    p.ap_l0_len = uint32_t(ap_l_[0].buf.size());
    p.ap_l0_idx = uint32_t(ap_l_[0].idx);
    p.ap_l1_len = uint32_t(ap_l_[1].buf.size());
    p.ap_l1_idx = uint32_t(ap_l_[1].idx);
    p.ap_r0_len = uint32_t(ap_r_[0].buf.size());
    p.ap_r0_idx = uint32_t(ap_r_[0].idx);
    p.ap_r1_len = uint32_t(ap_r_[1].buf.size());
    p.ap_r1_idx = uint32_t(ap_r_[1].idx);
    p.ap_fb = ap_l_[0].feedback;
    p.sm = sm;
    p.target_wet = target_wet_;
    p.target_dry = target_dry_;
    p.target_early = target_early_;
    p.wet_smooth = wet_smooth_;
    p.dry_smooth = dry_smooth_;
    p.early_smooth = early_smooth_;
    for (int t = 0; t < 4; ++t) {
      p.er_taps_l[t] = uint32_t(early_taps_l_[size_t(t)]);
      p.er_taps_r[t] = uint32_t(early_taps_r_[size_t(t)]);
    }
    for (int c = 0; c < 4; ++c) {
      p.comb_delays[c] = comb_delays_[size_t(c)];
      p.comb_delays[c + 4] = comb_delays_[size_t(c + 4)];
      p.comb_store[c] = comb_store_[size_t(c)];
      p.comb_store[c + 4] = comb_store_[size_t(c + 4)];
      p.comb_fb[c] = comb_l_[size_t(c)].feedback;
      p.comb_fb[c + 4] = comb_r_[size_t(c)].feedback;
      p.comb_damp[c] = comb_l_[size_t(c)].damp;
      p.comb_damp[c + 4] = comb_r_[size_t(c)].damp;
      p.comb_one_m_damp[c] = 1.0f - comb_l_[size_t(c)].damp;
      p.comb_one_m_damp[c + 4] = 1.0f - comb_r_[size_t(c)].damp;
    }
#if defined(SHIFT_HAVE_X64_ASM)
    shift_reverb_process_avx2(&p);
#else
    shift_reverb_process_neon(&p);
#endif
    early_idx_ = p.er_idx;
    predelay_idx_ = p.pre_idx;
    comb_widx_ = p.comb_widx;
    ap_l_[0].idx = p.ap_l0_idx;
    ap_l_[1].idx = p.ap_l1_idx;
    ap_r_[0].idx = p.ap_r0_idx;
    ap_r_[1].idx = p.ap_r1_idx;
    wet_smooth_ = p.wet_smooth;
    dry_smooth_ = p.dry_smooth;
    early_smooth_ = p.early_smooth;
    for (int c = 0; c < 8; ++c) comb_store_[size_t(c)] = p.comb_store[c];
    return;
  }
#endif
  const size_t pre_cap = predelay_l_.size();
  const size_t er_cap = early_l_.size();
  static constexpr float kErWeight[4] = {0.50f, -0.35f, 0.25f, -0.18f};
  for (int i = 0; i < frames; ++i) {
    wet_smooth_ += (target_wet_ - wet_smooth_) * sm;
    dry_smooth_ += (target_dry_ - dry_smooth_) * sm;
    early_smooth_ += (target_early_ - early_smooth_) * sm;
    const float in_l = io[2 * i];
    const float in_r = io[2 * i + 1];

    float er_l = 0.0f, er_r = 0.0f;
    if (er_cap > 0) {
      early_l_[early_idx_] = in_l;
      early_r_[early_idx_] = in_r;
      if (early_smooth_ > 1e-5f) {
        for (int t = 0; t < 4; ++t) {
          const size_t rl = (early_idx_ + er_cap - early_taps_l_[size_t(t)]) % er_cap;
          const size_t rr = (early_idx_ + er_cap - early_taps_r_[size_t(t)]) % er_cap;
          er_l += early_l_[rl] * kErWeight[t];
          er_r += early_r_[rr] * kErWeight[t];
        }
      }
      if (++early_idx_ >= er_cap) early_idx_ = 0;
    }

    float pre_l = in_l, pre_r = in_r;
    if (pre_cap > 0) {
      predelay_l_[predelay_idx_] = in_l;
      predelay_r_[predelay_idx_] = in_r;
      const size_t ridx = (predelay_idx_ + pre_cap - predelay_samples_) % pre_cap;
      pre_l = predelay_l_[ridx];
      pre_r = predelay_r_[ridx];
      if (++predelay_idx_ >= pre_cap) predelay_idx_ = 0;
    }

    const float mono_in = 0.5f * (pre_l + pre_r);
    float wl = 0.0f, wr = 0.0f;
    for (int c = 0; c < 4; ++c) {
      wl += comb_l_[size_t(c)].tick(mono_in);
      wr += comb_r_[size_t(c)].tick(mono_in);
    }
    wl *= 0.25f;
    wr *= 0.25f;
    for (int a = 0; a < 2; ++a) {
      wl = ap_l_[size_t(a)].tick(wl);
      wr = ap_r_[size_t(a)].tick(wr);
    }
    float wet_l = er_l * early_smooth_ + wl * wet_smooth_, wet_r = er_r * early_smooth_ + wr * wet_smooth_;
    if (room_hf_active_) {
      const float yl = room_hf_b0_ * wet_l + room_hf_z_[0], yr = room_hf_b0_ * wet_r + room_hf_z_[1];
      room_hf_z_[0] = room_hf_b1_ * wet_l - room_hf_a1_ * yl, room_hf_z_[1] = room_hf_b1_ * wet_r - room_hf_a1_ * yr;
      wet_l = yl, wet_r = yr;
    }
    io[2 * i] = in_l * dry_smooth_ + wet_l;
    io[2 * i + 1] = in_r * dry_smooth_ + wet_r;
  }
}

bool EnvironmentalReverb::process_wet(const float* in_stereo, float* out_wet_stereo, int frames) {
  if (!in_stereo || !out_wet_stereo || frames <= 0 || comb_l_[0].buf.empty()) return false;
  if (target_wet_ < 1e-4f && wet_smooth_ < 1e-4f && target_early_ < 1e-4f && early_smooth_ < 1e-4f) {
    std::fill(out_wet_stereo, out_wet_stereo + size_t(frames) * 2, 0.0f);
    return false;
  }

  const float sm = 1.0f - std::exp(-1.0f / (0.04f * float(rate_)));
#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
  if (fh1::use_asm_kernels() && !comb_ring_.empty() && !early_l_.empty() && !predelay_l_.empty()) {
    ReverbAsmParams p{};
    p.in_stereo = in_stereo;
    p.out_stereo = out_wet_stereo;
    p.early_l = early_l_.data();
    p.early_r = early_r_.data();
    p.predelay_l = predelay_l_.data();
    p.predelay_r = predelay_r_.data();
    p.comb_ring = comb_ring_.data();
    p.ap_l0_buf = ap_l_[0].buf.data();
    p.ap_l1_buf = ap_l_[1].buf.data();
    p.ap_r0_buf = ap_r_[0].buf.data();
    p.ap_r1_buf = ap_r_[1].buf.data();
    p.frames = frames;
    p.add_dry = 0;
    p.er_mask = uint32_t(early_l_.size() - 1u);
    p.er_idx = uint32_t(early_idx_);
    p.pre_mask = uint32_t(predelay_l_.size() - 1u);
    p.pre_idx = uint32_t(predelay_idx_);
    p.pre_delay = uint32_t(predelay_samples_);
    p.comb_mask = comb_mask_;
    p.comb_widx = comb_widx_;
    p.ap_l0_len = uint32_t(ap_l_[0].buf.size());
    p.ap_l0_idx = uint32_t(ap_l_[0].idx);
    p.ap_l1_len = uint32_t(ap_l_[1].buf.size());
    p.ap_l1_idx = uint32_t(ap_l_[1].idx);
    p.ap_r0_len = uint32_t(ap_r_[0].buf.size());
    p.ap_r0_idx = uint32_t(ap_r_[0].idx);
    p.ap_r1_len = uint32_t(ap_r_[1].buf.size());
    p.ap_r1_idx = uint32_t(ap_r_[1].idx);
    p.ap_fb = ap_l_[0].feedback;
    p.sm = sm;
    p.target_wet = target_wet_;
    p.target_dry = target_dry_;
    p.target_early = target_early_;
    p.wet_smooth = wet_smooth_;
    p.dry_smooth = dry_smooth_;
    p.early_smooth = early_smooth_;
    for (int t = 0; t < 4; ++t) {
      p.er_taps_l[t] = uint32_t(early_taps_l_[size_t(t)]);
      p.er_taps_r[t] = uint32_t(early_taps_r_[size_t(t)]);
    }
    for (int c = 0; c < 4; ++c) {
      p.comb_delays[c] = comb_delays_[size_t(c)];
      p.comb_delays[c + 4] = comb_delays_[size_t(c + 4)];
      p.comb_store[c] = comb_store_[size_t(c)];
      p.comb_store[c + 4] = comb_store_[size_t(c + 4)];
      p.comb_fb[c] = comb_l_[size_t(c)].feedback;
      p.comb_fb[c + 4] = comb_r_[size_t(c)].feedback;
      p.comb_damp[c] = comb_l_[size_t(c)].damp;
      p.comb_damp[c + 4] = comb_r_[size_t(c)].damp;
      p.comb_one_m_damp[c] = 1.0f - comb_l_[size_t(c)].damp;
      p.comb_one_m_damp[c + 4] = 1.0f - comb_r_[size_t(c)].damp;
    }
#if defined(SHIFT_HAVE_X64_ASM)
    shift_reverb_process_avx2(&p);
#else
    shift_reverb_process_neon(&p);
#endif
    early_idx_ = p.er_idx;
    predelay_idx_ = p.pre_idx;
    comb_widx_ = p.comb_widx;
    ap_l_[0].idx = p.ap_l0_idx;
    ap_l_[1].idx = p.ap_l1_idx;
    ap_r_[0].idx = p.ap_r0_idx;
    ap_r_[1].idx = p.ap_r1_idx;
    wet_smooth_ = p.wet_smooth;
    dry_smooth_ = p.dry_smooth;
    early_smooth_ = p.early_smooth;
    for (int c = 0; c < 8; ++c) comb_store_[size_t(c)] = p.comb_store[c];
    apply_i3dl2_room_hf_shelf_stereo(out_wet_stereo, frames, {room_hf_b0_, room_hf_b1_, room_hf_a1_, room_hf_active_},
                                     room_hf_z_);
    return true;
  }
#endif
  const size_t pre_cap = predelay_l_.size();
  const size_t er_cap = early_l_.size();
  static constexpr float kErWeight[4] = {0.50f, -0.35f, 0.25f, -0.18f};
  for (int i = 0; i < frames; ++i) {
    wet_smooth_ += (target_wet_ - wet_smooth_) * sm;
    dry_smooth_ += (target_dry_ - dry_smooth_) * sm;
    early_smooth_ += (target_early_ - early_smooth_) * sm;
    const float in_l = in_stereo[2 * i];
    const float in_r = in_stereo[2 * i + 1];

    float er_l = 0.0f, er_r = 0.0f;
    if (er_cap > 0) {
      early_l_[early_idx_] = in_l;
      early_r_[early_idx_] = in_r;
      if (early_smooth_ > 1e-5f) {
        for (int t = 0; t < 4; ++t) {
          const size_t rl = (early_idx_ + er_cap - early_taps_l_[size_t(t)]) % er_cap;
          const size_t rr = (early_idx_ + er_cap - early_taps_r_[size_t(t)]) % er_cap;
          er_l += early_l_[rl] * kErWeight[t];
          er_r += early_r_[rr] * kErWeight[t];
        }
      }
      if (++early_idx_ >= er_cap) early_idx_ = 0;
    }

    float pre_l = in_l, pre_r = in_r;
    if (pre_cap > 0) {
      predelay_l_[predelay_idx_] = in_l;
      predelay_r_[predelay_idx_] = in_r;
      const size_t ridx = (predelay_idx_ + pre_cap - predelay_samples_) % pre_cap;
      pre_l = predelay_l_[ridx];
      pre_r = predelay_r_[ridx];
      if (++predelay_idx_ >= pre_cap) predelay_idx_ = 0;
    }

    const float mono_in = 0.5f * (pre_l + pre_r);
    float wl = 0.0f, wr = 0.0f;
    for (int c = 0; c < 4; ++c) {
      wl += comb_l_[size_t(c)].tick(mono_in);
      wr += comb_r_[size_t(c)].tick(mono_in);
    }
    wl *= 0.25f;
    wr *= 0.25f;
    for (int a = 0; a < 2; ++a) {
      wl = ap_l_[size_t(a)].tick(wl);
      wr = ap_r_[size_t(a)].tick(wr);
    }
    out_wet_stereo[2 * i] = er_l * early_smooth_ + wl * wet_smooth_;
    out_wet_stereo[2 * i + 1] = er_r * early_smooth_ + wr * wet_smooth_;
  }
  apply_i3dl2_room_hf_shelf_stereo(out_wet_stereo, frames, {room_hf_b0_, room_hf_b1_, room_hf_a1_, room_hf_active_},
                                   room_hf_z_);
  return true;
}

// ------------------------------------------------ AmbienceBedPlayer

namespace {

bool read_bytes_amb(const std::filesystem::path& p, std::vector<uint8_t>& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return !out.empty();
}

bool write_bytes_amb(const std::filesystem::path& p, const void* data, size_t n) {
  std::ofstream f(p, std::ios::binary);
  f.write(static_cast<const char*>(data), std::streamsize(n));
  return bool(f);
}

bool read_cached_amb(const std::filesystem::path& p, PcmSample& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  int32_t rate = 0;
  uint32_t frames = 0;
  f.read(reinterpret_cast<char*>(&rate), 4);
  f.read(reinterpret_cast<char*>(&frames), 4);
  if (!f || rate <= 0 || frames == 0 || frames > 48000u * 60u) return false;
  std::vector<int16_t> s16(frames);
  f.read(reinterpret_cast<char*>(s16.data()), std::streamsize(frames * 2));
  if (!f) return false;
  out.rate = rate;
  out.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) out.data[i] = float(s16[i]) / 32768.0f;
  return true;
}

void write_cached_amb(const std::filesystem::path& p, const PcmSample& s) {
  if (p.empty() || s.rate <= 0 || s.data.empty()) return;
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return;
  const int32_t rate = s.rate;
  const uint32_t frames = uint32_t(s.data.size());
  f.write(reinterpret_cast<const char*>(&rate), 4);
  f.write(reinterpret_cast<const char*>(&frames), 4);
  std::vector<int16_t> s16(frames);
  for (size_t i = 0; i < frames; ++i)
    s16[i] = int16_t(std::clamp(std::lround(double(s.data[i]) * 32767.0), -32768l, 32767l));
  f.write(reinterpret_cast<char*>(s16.data()), std::streamsize(frames * 2));
}

void make_seamless_loop(PcmSample& pcm) {
  const size_t n = pcm.data.size();
  if (n < 1024) return;
  const size_t max_xf = size_t(std::max(1, pcm.rate)) / 2;  // up to 0.5 s crossfade on 25 s beds
  const size_t xfade = std::clamp<size_t>(std::min(n / 8, max_xf), 64, n / 4);
  const size_t keep = n - xfade;
  constexpr double kPi = 3.14159265358979323846;
  for (size_t i = 0; i < xfade; ++i) {
    const float w = 0.5f * (1.0f - float(std::cos(kPi * double(i) / double(xfade))));
    pcm.data[i] = pcm.data[i] * w + pcm.data[keep + i] * (1.0f - w);
  }
  pcm.data.resize(keep);
}

bool read_cached_amb_stereo(const std::filesystem::path& p, PcmSample& out_l, PcmSample& out_r) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  int32_t rate = 0;
  uint32_t frames = 0;
  f.read(reinterpret_cast<char*>(&rate), 4);
  f.read(reinterpret_cast<char*>(&frames), 4);
  if (!f || rate <= 0 || frames == 0 || frames > 48000u * 60u) return false;
  std::vector<int16_t> s16(size_t(frames) * 2u);
  f.read(reinterpret_cast<char*>(s16.data()), std::streamsize(size_t(frames) * 4u));
  if (!f) return false;
  out_l.rate = rate;
  out_r.rate = rate;
  out_l.data.resize(frames);
  out_r.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) {
    out_l.data[i] = float(s16[2 * i]) / 32768.0f;
    out_r.data[i] = float(s16[2 * i + 1]) / 32768.0f;
  }
  return true;
}

void write_cached_amb_stereo(const std::filesystem::path& p, const PcmSample& l, const PcmSample& r) {
  if (p.empty() || l.rate <= 0 || l.data.empty() || r.data.size() != l.data.size()) return;
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return;
  const int32_t rate = l.rate;
  const uint32_t frames = uint32_t(l.data.size());
  f.write(reinterpret_cast<const char*>(&rate), 4);
  f.write(reinterpret_cast<const char*>(&frames), 4);
  std::vector<int16_t> s16(size_t(frames) * 2u);
  for (size_t i = 0; i < frames; ++i) {
    s16[2 * i] = int16_t(std::clamp(std::lround(double(l.data[i]) * 32767.0), -32768l, 32767l));
    s16[2 * i + 1] = int16_t(std::clamp(std::lround(double(r.data[i]) * 32767.0), -32768l, 32767l));
  }
  f.write(reinterpret_cast<const char*>(s16.data()), std::streamsize(size_t(frames) * 4u));
}

bool decode_amb_subsound(const std::filesystem::path& bank_path, uint32_t subsound, const std::filesystem::path& ffmpeg,
                         const std::filesystem::path& temp_dir, PcmSample& out) {
  constexpr size_t kMaxAmbFrames = 48000u * 25u;  // cap ambient bed decode to 25 s loop
  if (!decode_fsb_subsound_mono(bank_path, subsound, out, ffmpeg, temp_dir)) return false;
  if (out.data.size() > kMaxAmbFrames) out.data.resize(kMaxAmbFrames);
  make_seamless_loop(out);
  return !out.data.empty();
}

bool decode_amb_subsound_stereo(const std::filesystem::path& bank_path, uint32_t subsound,
                                const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                                PcmSample& out_l, PcmSample& out_r) {
  constexpr size_t kMaxAmbFrames = 48000u * 25u;
  std::vector<float> inter;
  int rate = 0;
  if (!decode_fsb_subsound_stereo(bank_path, subsound, inter, rate, ffmpeg, temp_dir) || inter.size() < 2 || rate <= 0) {
    if (!decode_amb_subsound(bank_path, subsound, ffmpeg, temp_dir, out_l)) return false;
    out_r = PcmSample{};
    return true;
  }
  const size_t frames = std::min(inter.size() / 2u, kMaxAmbFrames);
  out_l.rate = rate;
  out_r.rate = rate;
  out_l.data.resize(frames);
  out_r.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) {
    out_l.data[i] = inter[2 * i];
    out_r.data[i] = inter[2 * i + 1];
  }
  make_seamless_loop(out_l);
  make_seamless_loop(out_r);
  return !out_l.data.empty();
}

bool decode_oneshot_subsound(const std::filesystem::path& bank_path, uint32_t subsound,
                             const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                             PcmSample& out) {
  constexpr size_t kMaxOneShotFrames = 48000u * 12u;  // cap spawned one-shots at 12 s
  if (!decode_fsb_subsound_mono(bank_path, subsound, out, ffmpeg, temp_dir)) return false;
  if (out.data.size() > kMaxOneShotFrames) out.data.resize(kMaxOneShotFrames);
  return !out.data.empty();
}

bool pick_first_fev_sample(const FevProject& proj, const FevEvent& ev, std::filesystem::path& bank_out,
                           uint32_t& sub_out, int* layer_out = nullptr, int* inst_out = nullptr) {
  auto pick = [&](const std::vector<FevSoundInstance>& insts, int layer) -> bool {
    for (size_t ii = 0; ii < insts.size(); ++ii) {
      const auto& si = insts[ii];
      if (si.sound_def_index >= proj.sound_defs.size()) continue;
      for (const auto& en : proj.sound_defs[si.sound_def_index].entries) {
        if (en.entry_type == 0 && !en.wavebank_name.empty()) {
          bank_out = cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb"));
          sub_out = en.subsound_index;
          if (layer_out) *layer_out = layer;
          if (inst_out) *inst_out = int(ii);
          return true;
        }
      }
    }
    return false;
  };
  if (pick(ev.simple_instances, -1)) return true;
  for (size_t li = 0; li < ev.layers.size(); ++li)
    if (pick(ev.layers[li].instances, int(li))) return true;
  return false;
}

bool dir_has_rally_amb(const std::filesystem::path& dir) {
  std::error_code ec;
  if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return false;
  for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string fn = lower_str(e.path().filename().string());
    const std::string ext = lower_str(e.path().extension().string());
    if (fn.rfind("amb_", 0) == 0 && (ext == ".fev" || ext == ".fsb")) return true;
  }
  return false;
}

std::filesystem::path find_colorado_dirt_amb_dir(const std::filesystem::path& root) {
  std::error_code ec;
  if (root.empty() || !std::filesystem::exists(root, ec)) return {};
  const std::filesystem::path direct[] = {
      root,
      root / "ColoradoDirt",
      root / "Tracks" / "ColoradoDirt",
      root / "audio" / "Tracks" / "ColoradoDirt",
      root / "Media" / "audio" / "Tracks" / "ColoradoDirt",
      root / "media" / "audio" / "Tracks" / "ColoradoDirt",
  };
  for (const auto& d : direct) {
    if (dir_has_rally_amb(d)) return d;
  }
  auto scan_dlczips = [&](const std::filesystem::path& dz) -> std::filesystem::path {
    if (!std::filesystem::is_directory(dz, ec)) return {};
    for (const auto& z : std::filesystem::directory_iterator(dz, ec)) {
      if (!z.is_directory(ec)) continue;
      for (const auto& cand : {z.path() / "Media" / "audio" / "Tracks" / "ColoradoDirt",
                               z.path() / "Media" / "audio" / "tracks" / "coloradodirt"}) {
        if (dir_has_rally_amb(cand)) return cand;
      }
    }
    return {};
  };
  if (auto hit = scan_dlczips(root / "Media" / "DLCZips"); !hit.empty()) return hit;
  for (const auto& pr : shift::core::find_xbox_dlc_package_roots(root)) {
    for (const auto& pkg : std::filesystem::directory_iterator(pr, ec)) {
      if (!pkg.is_directory(ec)) continue;
      if (auto hit = scan_dlczips(pkg.path() / "Media" / "DLCZips"); !hit.empty()) return hit;
    }
  }
  return {};
}

std::string normalize_region_token(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (std::isalnum(u)) out.push_back(char(std::tolower(u)));
  }
  if (out.rfind("amb", 0) == 0 && out.size() > 3) out.erase(0, 3);
  return out;
}

}  // namespace

AmbienceBedPlayer::AmbienceBedPlayer(int rate) : rate_(std::max(8000, rate)) {
  beds_.fill(nullptr);
  bed_phase_.fill(0.0);
  bed_gain_.fill(0.0f);
  rally_beds_.fill(nullptr);
  rally_phase_.fill(0.0);
  rally_gain_.fill(0.0f);
  zone_oneshots_.fill(nullptr);
  zone_oneshot_min_s_.fill(2.0f);
  zone_oneshot_max_s_.fill(8.0f);
  zone_oneshot_timer_.fill(-1.0f);
  for (size_t i = 0; i < emitter_voices_.size(); ++i) {
    emitter_voices_[i].rng = 0x9E3779B9u ^ uint32_t((i + 1) * 0x85EBCA6Bu);
    emitter_voices_[i].ev_spawn_timer_.fill(-1.0f);
  }
}

AmbienceBedPlayer::~AmbienceBedPlayer() {
  stop_worker();
  stop_rally_worker();
  drain_loaded();
  reclaim_retired();
  for (BedPcm*& p : beds_) {
    delete p;
    p = nullptr;
  }
  for (BedPcm*& p : rally_beds_) {
    delete p;
    p = nullptr;
  }
  for (PcmSample*& p : event_pcm_) {
    delete p;
    p = nullptr;
  }
  for (PcmSample*& p : zone_oneshots_) {
    delete p;
    p = nullptr;
  }
}

void AmbienceBedPlayer::stop_worker() {
  std::lock_guard<std::mutex> lk(lifecycle_mu_);
  stop_worker_.store(true, std::memory_order_release);
  if (worker_.joinable()) worker_.join();
}

void AmbienceBedPlayer::stop_rally_worker() {
  std::lock_guard<std::mutex> lk(lifecycle_mu_);
  stop_rally_worker_.store(true, std::memory_order_release);
  if (rally_worker_.joinable()) rally_worker_.join();
}

void AmbienceBedPlayer::retire_pcm(PcmSample* pcm) {
  if (!pcm) return;
  for (auto& ov : oneshot_voices_) {
    if (ov.active && ov.pcm == pcm) {
      ov.active = false;
      ov.pcm = nullptr;
    }
  }
  if (!retired_pcms_.push(pcm)) {
    delete pcm;
  }
}

void AmbienceBedPlayer::retire_bed(BedPcm* bed) {
  if (!bed) return;
  if (!retired_beds_.push(bed)) {
    delete bed;
  }
}

void AmbienceBedPlayer::reclaim_retired() {
  PcmSample* p = nullptr;
  while (retired_pcms_.pop(p)) {
    delete p;
  }
  BedPcm* b = nullptr;
  while (retired_beds_.pop(b)) {
    delete b;
  }
}

void AmbienceBedPlayer::drain_loaded() {
  auto drain_bed = [&](SpscQueue<LoadedBed>& q) {
    LoadedBed lb;
    while (q.pop(lb)) {
      const size_t idx = size_t(lb.slot);
      if (idx < beds_.size()) {
        retire_bed(beds_[idx]);
        beds_[idx] = lb.pcm;
      } else {
        retire_bed(lb.pcm);
      }
    }
  };
  drain_bed(loaded_q_);
  drain_bed(direct_loaded_q_);
  LoadedEventPcm le;
  while (event_loaded_q_.pop(le)) {
    if (le.id >= 0 && le.id < kMaxEventSamples) {
      retire_pcm(event_pcm_[size_t(le.id)]);
      event_pcm_[size_t(le.id)] = le.pcm;
    } else {
      retire_pcm(le.pcm);
    }
  }
  auto drain_rally = [&](SpscQueue<LoadedRallyBed>& q) {
    LoadedRallyBed rb;
    while (q.pop(rb)) {
      if (rb.region_idx >= 0 && rb.region_idx < kMaxRallyRegions) {
        const size_t idx = size_t(rb.region_idx);
        retire_bed(rally_beds_[idx]);
        rally_beds_[idx] = rb.pcm;
        rally_names_[idx] = rb.name;
      } else {
        retire_bed(rb.pcm);
      }
    }
  };
  drain_rally(rally_loaded_q_);
  drain_rally(rally_direct_q_);
  LoadedZoneOneShot zos;
  while (zone_oneshot_q_.pop(zos)) {
    const size_t idx = size_t(zos.slot);
    if (idx < zone_oneshots_.size()) {
      retire_pcm(zone_oneshots_[idx]);
      zone_oneshots_[idx] = zos.pcm;
      zone_oneshot_min_s_[idx] = std::max(0.05f, zos.min_interval_s);
      zone_oneshot_max_s_[idx] = std::max(zone_oneshot_min_s_[idx], zos.max_interval_s);
      zone_oneshot_timer_[idx] = -1.0f;
    } else {
      retire_pcm(zos.pcm);
    }
  }
}

void AmbienceBedPlayer::set_bed_sample(AmbienceBedSlot slot, PcmSample pcm) {
  reclaim_retired();
  const size_t idx = size_t(slot);
  if (idx >= beds_.size()) return;
  if (pcm.data.size() >= 1024 && std::fabs(pcm.data.back() - pcm.data.front()) > 0.02f) {
    make_seamless_loop(pcm);
  }
  auto* bed = new BedPcm();
  bed->left = std::move(pcm);
  std::lock_guard<std::mutex> lk(direct_q_mu_);
  if (!direct_loaded_q_.push({slot, bed})) delete bed;
}

void AmbienceBedPlayer::set_bed_sample_stereo(AmbienceBedSlot slot, PcmSample left, PcmSample right) {
  reclaim_retired();
  const size_t idx = size_t(slot);
  if (idx >= beds_.size()) return;
  if (left.data.size() >= 1024 && std::fabs(left.data.back() - left.data.front()) > 0.02f) {
    make_seamless_loop(left);
    if (right.data.size() >= 1024) make_seamless_loop(right);
  }
  auto* bed = new BedPcm();
  bed->left = std::move(left);
  bed->right = std::move(right);
  std::lock_guard<std::mutex> lk(direct_q_mu_);
  if (!direct_loaded_q_.push({slot, bed})) delete bed;
}

void AmbienceBedPlayer::set_rally_bed_sample(int region_idx, std::string_view region_name, PcmSample pcm) {
  reclaim_retired();
  if (region_idx < 0 || region_idx >= kMaxRallyRegions) return;
  if (pcm.data.size() >= 1024 && std::fabs(pcm.data.back() - pcm.data.front()) > 0.02f) {
    make_seamless_loop(pcm);
  }
  LoadedRallyBed item{};
  item.region_idx = region_idx;
  const std::string tok = normalize_region_token(region_name);
  const size_t n = std::min(tok.size(), item.name.size() - 1);
  if (n > 0) std::memcpy(item.name.data(), tok.data(), n);
  item.name[n] = '\0';
  item.pcm = new BedPcm();
  item.pcm->left = std::move(pcm);
  std::lock_guard<std::mutex> lk(direct_q_mu_);
  if (!rally_direct_q_.push(item)) delete item.pcm;
}

void AmbienceBedPlayer::set_oneshot_sample(AmbienceBedSlot slot, PcmSample pcm, float min_interval_s,
                                           float max_interval_s) {
  reclaim_retired();
  const size_t idx = size_t(slot);
  if (idx >= zone_oneshots_.size()) return;
  LoadedZoneOneShot item{};
  item.slot = slot;
  item.pcm = new PcmSample(std::move(pcm));
  item.min_interval_s = std::max(0.05f, min_interval_s);
  item.max_interval_s = std::max(item.min_interval_s, max_interval_s);
  std::lock_guard<std::mutex> lk(direct_q_mu_);
  if (!zone_oneshot_q_.push(item)) delete item.pcm;
}

int AmbienceBedPlayer::loaded_bed_count() const {
  int n = 0;
  for (const BedPcm* p : beds_)
    if (p && !p->empty()) ++n;
  return n;
}

int AmbienceBedPlayer::active_oneshot_count() const {
  int n = 0;
  for (const auto& ov : oneshot_voices_)
    if (ov.active) ++n;
  return n;
}

int AmbienceBedPlayer::loaded_event_count() const {
  const EventTable* t = events_.load(std::memory_order_acquire);
  return t ? int(t->by_name.size()) : 0;
}

int AmbienceBedPlayer::loaded_event_sample_count() const { return event_sample_count_.load(std::memory_order_acquire); }

int AmbienceBedPlayer::want_events(const std::vector<uint32_t>& event_hashes) {
  const EventTable* t = events_.load(std::memory_order_acquire);
  if (!t) return 0;
  for (uint32_t h : event_hashes) {
    const EventTable::Ref* ref = t->find(h);
    if (!ref) continue;
    const FevEvent& ev = t->projects[ref->proj].events[ref->ev];
    for (const auto& ly : ev.layers) {
      for (const auto& si : ly.instances) {
        const int id = t->sd_base[ref->proj] + int(si.sound_def_index);
        if (id >= 0 && id < kMaxEventSamples && size_t(id) < t->has_loop.size() && t->has_loop[size_t(id)])
          event_wanted_[size_t(id)].store(true, std::memory_order_release);
      }
    }
  }
  int n = 0;
  for (size_t id = 0; id < t->has_loop.size() && id < event_wanted_.size(); ++id)
    n += (t->has_loop[id] && event_wanted_[id].load(std::memory_order_acquire)) ? 1 : 0;
  return n;
}

const AmbienceBedPlayer::EventTable::Ref* AmbienceBedPlayer::EventTable::find(uint32_t hash) const {
  const auto it = std::lower_bound(by_name.begin(), by_name.end(), hash,
                                   [](const Ref& r, uint32_t h) { return r.hash < h; });
  return (it != by_name.end() && it->hash == hash) ? &*it : nullptr;
}

int AmbienceBedPlayer::rally_bed_count() const {
  int n = 0;
  for (const BedPcm* p : rally_beds_)
    if (p && !p->empty()) ++n;
  return n;
}

namespace {
bool decode_bed_slot_pcm(const std::filesystem::path& bank, uint32_t sub, const std::filesystem::path& bank_r,
                         uint32_t sub_r, const std::filesystem::path& amb_cache,
                         const std::filesystem::path& prebaked_amb, const std::filesystem::path& ffmpeg,
                         const std::filesystem::path& temp_dir, PcmSample& left, PcmSample& right) {
  auto load_one = [&](const std::filesystem::path& b, uint32_t s, PcmSample& dst) -> bool {
    const std::string fn = lower_str(b.stem().string()) + "." + std::to_string(s) + ".s16";
    if ((!amb_cache.empty() && read_cached_amb(amb_cache / fn, dst)) || read_cached_amb(prebaked_amb / fn, dst))
      return true;
    const bool ok = decode_amb_subsound(b, s, ffmpeg, temp_dir, dst);
    if (ok && !amb_cache.empty()) write_cached_amb(amb_cache / fn, dst);
    return ok;
  };
  if (sub_r != UINT32_MAX && !bank_r.empty()) {
    if (!load_one(bank, sub, left) || !load_one(bank_r, sub_r, right)) return false;
    resample_pcm_to_match(right, left);
    return true;
  }
  const std::string stem = lower_str(bank.stem().string()) + "." + std::to_string(sub);
  const auto cf_st = amb_cache.empty() ? std::filesystem::path{} : (amb_cache / (stem + ".s16st"));
  if ((!cf_st.empty() && read_cached_amb_stereo(cf_st, left, right)) ||
      read_cached_amb_stereo(prebaked_amb / (stem + ".s16st"), left, right))
    return true;
  if (decode_amb_subsound_stereo(bank, sub, ffmpeg, temp_dir, left, right)) {
    if (!cf_st.empty() && !right.empty()) write_cached_amb_stereo(cf_st, left, right);
    return true;
  }
  return read_cached_amb(prebaked_amb / (stem + ".s16"), left);
}
}  // namespace

int AmbienceBedPlayer::load_from_disc(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                                      std::string_view world_key) {
  stop_worker();
  reclaim_retired();
  if (game_root.empty()) return 0;
  struct Job {
    AmbienceBedSlot slot;
    std::filesystem::path bank;
    uint32_t sub = 0;
    int event_sample = -1;
    bool is_spawned = false;
    std::filesystem::path bank_r;
    uint32_t sub_r = UINT32_MAX;
  };
  std::vector<Job> jobs;
  std::array<bool, int(AmbienceBedSlot::kCount)> assigned{};
  auto table = std::make_unique<EventTable>();
  EventTable::SlotRef cur_ref{};
  auto assign_slot = [&](AmbienceBedSlot slot, const std::filesystem::path& bank, uint32_t sub,
                         const std::filesystem::path& bank_r = {}, uint32_t sub_r = UINT32_MAX) {
    if (!io_exists(bank) || assigned[size_t(slot)]) return;
    assigned[size_t(slot)] = true;
    jobs.push_back({slot, bank, sub, -1, false, bank_r, sub_r});
    table->slots[size_t(slot)] = cur_ref;
  };
  auto param_ids = [](const FevEvent& ev) {
    std::array<int8_t, 12> ids{};
    ids.fill(AmbienceParams::kNone);
    for (size_t i = 0; i < ev.params.size() && i < ids.size(); ++i) ids[i] = AmbienceParams::id_of(ev.params[i].name);
    return ids;
  };
  static_assert(kMaxEventSamples == kEventSampleCap);
  for (const auto& fev_path : collect_ambience_fev_paths(game_root, world_key)) {
    FevProject proj;
    if (!load_fev(fev_path, proj, nullptr)) continue;
    const int pi = int(table->projects.size());
    const int base = table->sample_count;
    table->sd_base.push_back(base);
    table->sample_count += int(proj.sound_defs.size());
    std::vector<bool> queued_sd(proj.sound_defs.size(), false);
    const bool loops = decodes_event_loops(fev_path.filename().string());
    for (size_t ei = 0; ei < proj.events.size(); ++ei) {
      const FevEvent& ev = proj.events[ei];
      table->by_name.push_back({ambience_event_hash(ev.name), uint16_t(pi), uint16_t(ei), param_ids(ev)});
      if (!loops) continue;
      for (const auto& ly : ev.layers) {
        for (const auto& si : ly.instances) {
          const size_t sd = si.sound_def_index;
          if (sd >= proj.sound_defs.size() || queued_sd[sd] || base + int(sd) >= kMaxEventSamples) continue;
          std::filesystem::path bank;
          uint32_t sub = 0;
          bool is_spawned = false;
          if (!event_sounddef_bank(proj, sd, bank, sub, &is_spawned) &&
              (lower_str(ev.name).find("horn") == std::string::npos ||
               !resolve_fh1_horn_sample(game_root, int(sd % 6), false, bank, sub)))
            continue;
          queued_sd[sd] = true;
          jobs.push_back({AmbienceBedSlot::kCount, bank, sub, base + int(sd), is_spawned});
          const size_t id = size_t(base) + sd;
          if (table->has_loop.size() <= id) table->has_loop.resize(id + 1, false);
          if (table->is_spawned.size() <= id) table->is_spawned.resize(id + 1, false);
          table->has_loop[id] = true;
          table->is_spawned[id] = is_spawned;
        }
      }
    }
    for (size_t ei = 0; ei < proj.events.size(); ++ei) {
      const FevEvent& ev = proj.events[ei];
      std::filesystem::path bank;
      uint32_t sub = 0;
      int layer = 0, inst = 0;
      if (!pick_first_fev_sample(proj, ev, bank, sub, &layer, &inst)) continue;
      cur_ref = {pi, int(ei), layer, inst};
      const std::string lp = lower_str(ev.path);
      const int slot_idx = classify_ambience_bed_slot_index(lp);
      if (slot_idx >= 0) {
        std::filesystem::path bank_r;
        uint32_t sub_r = UINT32_MAX;
        const bool is_ambgen = lp.find("w2d_ambgen") != std::string::npos;
        if (slot_idx == int(AmbienceBedSlot::kDefault) && is_ambgen && ev.layers.size() >= 2 &&
            !ev.layers[1].instances.empty()) {
          uint32_t sr = 0;
          if (event_sounddef_bank(proj, ev.layers[1].instances[0].sound_def_index, bank_r, sr) &&
              (bank_r != bank || sr != sub))
            sub_r = sr;
        }
        assign_slot(static_cast<AmbienceBedSlot>(slot_idx), bank, sub, bank_r, sub_r);
      }
    }
    table->projects.push_back(std::move(proj));
  }
  cur_ref = {};
  for (const auto& amb_dir : ambience_fev_search_dirs(game_root, world_key)) {
    const auto quad_fsb = cars::mods::resolve(amb_dir / "AMB_Quads_Stream.fsb");
    if (io_exists(quad_fsb)) {
      std::vector<FsbSample> fsb_s;
      if (read_fsb4_file_headers(quad_fsb, fsb_s, nullptr)) {
        for (uint32_t i = 0; i < fsb_s.size(); ++i) {
          const std::string nm = lower_str(fsb_s[i].name);
          if (nm.find("mountain") != std::string::npos) assign_slot(AmbienceBedSlot::kMountains, quad_fsb, i);
          else if (nm.find("redrock") != std::string::npos || nm.find("canyon") != std::string::npos)
            assign_slot(AmbienceBedSlot::kRedRock, quad_fsb, i);
          else if (nm.find("town") != std::string::npos) assign_slot(AmbienceBedSlot::kMainTown, quad_fsb, i);
          else if (nm.find("festival") != std::string::npos) assign_slot(AmbienceBedSlot::kFestival, quad_fsb, i);
          else if (nm.find("crowd") != std::string::npos) assign_slot(AmbienceBedSlot::kCrowd, quad_fsb, i);
          else if (!assigned[size_t(AmbienceBedSlot::kDefault)]) assign_slot(AmbienceBedSlot::kDefault, quad_fsb, i);
        }
      }
    }
  }

  const int queued = int(jobs.size());
  if (jobs.empty()) return 0;

  std::lock_guard<std::mutex> lk(lifecycle_mu_);
  stop_worker_.store(true, std::memory_order_release);
  if (worker_.joinable()) worker_.join();
  stop_worker_.store(false, std::memory_order_release);
  for (auto& w : event_wanted_) w.store(false, std::memory_order_relaxed);
  if (!table->projects.empty()) {
    // One name per event; the earlier project (AMB_Default before
    // Colorado_Festival) wins a shared name.
    std::stable_sort(table->by_name.begin(), table->by_name.end(),
                     [](const EventTable::Ref& a, const EventTable::Ref& b) { return a.hash < b.hash; });
    table->by_name.erase(std::unique(table->by_name.begin(), table->by_name.end(),
                                     [](const EventTable::Ref& a, const EventTable::Ref& b) { return a.hash == b.hash; }),
                         table->by_name.end());
    for (size_t s = 0; s < table->slots.size(); ++s) {
      const auto& sr = table->slots[s];
      table->slot_param_id[s].fill(AmbienceParams::kNone);
      if (sr.proj >= 0) table->slot_param_id[s] = param_ids(table->projects[size_t(sr.proj)].events[size_t(sr.ev)]);
    }
    event_tables_.push_back(std::move(table));
    events_.store(event_tables_.back().get(), std::memory_order_release);
  }
  worker_ = std::thread([this, jobs = std::move(jobs), cache_dir, game_root]() {
    const std::filesystem::path ffmpeg = has_inprocess_xma2_decoder() ? std::filesystem::path{} : find_ffmpeg();
    std::error_code tec;
    const std::filesystem::path amb_cache = cache_dir.empty() ? std::filesystem::path{} : (cache_dir / "ambience");
    const std::filesystem::path prebaked_amb = game_root / "play" / "sound" / "ambience";
    const std::filesystem::path temp_dir =
        std::filesystem::temp_directory_path(tec) /
        ("shift-amb-decode-" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::create_directories(temp_dir, tec);
    auto run = [&](const Job& j) {
      if (j.event_sample < 0) {
        auto bed = std::make_unique<BedPcm>();
        if (decode_bed_slot_pcm(j.bank, j.sub, j.bank_r, j.sub_r, amb_cache, prebaked_amb, ffmpeg, temp_dir, bed->left,
                                bed->right) &&
            !bed->empty()) {
#ifdef __ANDROID__
          bed->left.compact_to_s16();
          if (!bed->right.empty()) bed->right.compact_to_s16();
#endif
          BedPcm* raw = bed.release();
          if (!loaded_q_.push({j.slot, raw})) delete raw;
        }
        return;
      }

      const std::string ext = j.is_spawned ? ".os.s16" : ".s16";
      const std::string fname = lower_str(j.bank.stem().string()) + "." + std::to_string(j.sub) + ext;
      const std::filesystem::path cf = amb_cache.empty() ? std::filesystem::path{} : (amb_cache / fname);
      auto pcm = std::make_unique<PcmSample>();
      bool ok = (!cf.empty() && read_cached_amb(cf, *pcm)) || read_cached_amb(prebaked_amb / fname, *pcm);
      if (ok && !j.is_spawned && pcm->data.size() >= 1024 && std::fabs(pcm->data.back() - pcm->data.front()) > 0.02f) {
        make_seamless_loop(*pcm);
      }
      if (!ok) {
        ok = j.is_spawned ? decode_oneshot_subsound(j.bank, j.sub, ffmpeg, temp_dir, *pcm)
                          : decode_amb_subsound(j.bank, j.sub, ffmpeg, temp_dir, *pcm);
        if (ok && !cf.empty()) write_cached_amb(cf, *pcm);
      }
      if (ok && !pcm->empty()) {
#ifdef __ANDROID__
        pcm->compact_to_s16();
#endif
        PcmSample* raw = pcm.release();
        const size_t bytes = raw->byte_size();
        if (event_loaded_q_.push({j.event_sample, raw})) {
          event_sample_bytes_.fetch_add(bytes, std::memory_order_acq_rel);
          event_sample_count_.fetch_add(1, std::memory_order_acq_rel);
        } else {
          delete raw;
        }
      }
    };
    // The beds first, then each event loop/one-shot once want_events names it (only
    // the events the map places are held in memory).
    std::vector<bool> done(jobs.size(), false);
    size_t left = jobs.size();
    for (size_t i = 0; i < jobs.size() && !stop_worker_.load(std::memory_order_acquire); ++i) {
      if (jobs[i].event_sample >= 0) continue;
      run(jobs[i]);
      done[i] = true;
      --left;
    }
    while (left > 0 && !stop_worker_.load(std::memory_order_acquire)) {
      bool any = false;
      for (size_t i = 0; i < jobs.size() && !stop_worker_.load(std::memory_order_acquire); ++i) {
        if (done[i] || !event_wanted_[size_t(jobs[i].event_sample)].load(std::memory_order_acquire)) continue;
        run(jobs[i]);
        done[i] = true;
        --left;
        any = true;
      }
      if (!any) std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    std::filesystem::remove_all(temp_dir, tec);
  });
  return queued;
}

int AmbienceBedPlayer::load_rally_from_disc(const std::filesystem::path& rally_root_or_state_root,
                                            const std::filesystem::path& cache_dir) {
  stop_rally_worker();
  reclaim_retired();
  const auto amb_dir = find_colorado_dirt_amb_dir(rally_root_or_state_root);
  if (amb_dir.empty()) return 0;

  struct RallyJob {
    int region_idx = 0;
    std::string region_name;
    std::filesystem::path bank;
    uint32_t sub = 0;
  };

  std::error_code ec;
  std::vector<std::filesystem::path> fevs;
  std::vector<std::filesystem::path> fsbs;
  for (const auto& e : std::filesystem::directory_iterator(amb_dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string fn = lower_str(e.path().filename().string());
    const std::string ext = lower_str(e.path().extension().string());
    if (fn.rfind("amb_", 0) != 0) continue;
    if (ext == ".fev") fevs.push_back(e.path());
    else if (ext == ".fsb") fsbs.push_back(e.path());
  }
  auto by_lower_name = [](const std::filesystem::path& a, const std::filesystem::path& b) {
    const std::string la = lower_str(a.filename().string());
    const std::string lb = lower_str(b.filename().string());
    const int pa = fh1_ambience_fev_priority(la);
    const int pb = fh1_ambience_fev_priority(lb);
    return pa != pb ? pa < pb : la < lb;
  };
  std::sort(fevs.begin(), fevs.end(), by_lower_name);
  std::sort(fsbs.begin(), fsbs.end(), by_lower_name);

  std::vector<RallyJob> jobs;
  std::vector<std::string> seen_stems;
  auto stem_seen = [&](const std::string& s) {
    return std::find(seen_stems.begin(), seen_stems.end(), s) != seen_stems.end();
  };

  for (const auto& fev_path : fevs) {
    if (int(jobs.size()) >= kMaxRallyRegions) break;
    const std::string stem = lower_str(fev_path.stem().string());
    FevProject proj;
    std::filesystem::path bank;
    uint32_t sub = 0;
    bool resolved = false;
    if (load_fev(fev_path, proj, nullptr)) {
      for (const auto& ev : proj.events) {
        if (pick_first_fev_sample(proj, ev, bank, sub) && std::filesystem::exists(bank, ec)) {
          resolved = true;
          break;
        }
      }
    }
    if (!resolved) {
      auto sib = fev_path;
      sib.replace_extension(".fsb");
      if (std::filesystem::exists(sib, ec)) {
        bank = sib;
        sub = 0;
        resolved = true;
      }
    }
    if (resolved) {
      seen_stems.push_back(stem);
      jobs.push_back({int(jobs.size()), normalize_region_token(stem), bank, sub});
    }
  }
  for (const auto& fsb_path : fsbs) {
    if (int(jobs.size()) >= kMaxRallyRegions) break;
    const std::string stem = lower_str(fsb_path.stem().string());
    if (stem_seen(stem)) continue;
    seen_stems.push_back(stem);
    jobs.push_back({int(jobs.size()), normalize_region_token(stem), fsb_path, 0});
  }

  const int queued = int(jobs.size());
  if (jobs.empty()) return 0;

  std::lock_guard<std::mutex> lk(lifecycle_mu_);
  stop_rally_worker_.store(true, std::memory_order_release);
  if (rally_worker_.joinable()) rally_worker_.join();
  stop_rally_worker_.store(false, std::memory_order_release);
  rally_worker_ = std::thread([this, jobs = std::move(jobs), cache_dir]() {
    const std::filesystem::path ffmpeg = has_inprocess_xma2_decoder() ? std::filesystem::path{} : find_ffmpeg();
    std::error_code tec;
    const std::filesystem::path amb_cache = cache_dir.empty() ? std::filesystem::path{} : (cache_dir / "ambience_rally");
    const std::filesystem::path temp_dir =
        std::filesystem::temp_directory_path(tec) /
        ("shift-rally-amb-decode-" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::create_directories(temp_dir, tec);
    for (const auto& j : jobs) {
      if (stop_rally_worker_.load(std::memory_order_acquire)) break;
      const std::string fname = lower_str(j.bank.stem().string()) + "." + std::to_string(j.sub) + ".s16st";
      const std::filesystem::path cf = amb_cache.empty() ? std::filesystem::path{} : (amb_cache / fname);
      auto bed = std::make_unique<BedPcm>();
      bool ok = !cf.empty() && read_cached_amb_stereo(cf, bed->left, bed->right);
      if (!ok) {
        ok = decode_amb_subsound_stereo(j.bank, j.sub, ffmpeg, temp_dir, bed->left, bed->right);
        if (ok && !cf.empty() && bed->is_stereo()) write_cached_amb_stereo(cf, bed->left, bed->right);
      }
      if (ok && !bed->empty()) {
#ifdef __ANDROID__
        bed->left.compact_to_s16();
        if (!bed->right.empty()) bed->right.compact_to_s16();
#endif
        LoadedRallyBed item{};
        item.region_idx = j.region_idx;
        const size_t n = std::min(j.region_name.size(), item.name.size() - 1);
        if (n > 0) std::memcpy(item.name.data(), j.region_name.data(), n);
        item.name[n] = '\0';
        item.pcm = bed.release();
        if (!rally_loaded_q_.push(item)) delete item.pcm;
      }
    }
    std::filesystem::remove_all(temp_dir, tec);
  });
  return queued;
}

float AmbienceBedPlayer::event_level(const EventTable& t, int proj, const FevEvent& ev,
                                     const std::array<int8_t, 12>& pid, const AmbienceParams& params, float distance,
                                     FevInstanceLevel* out, int& count) const {
  (void)t;
  (void)proj;
  float raw[12];
  const size_t np = std::min(ev.params.size(), size_t(12));
  for (size_t i = 0; i < np; ++i) {
    float x = pid[i] == AmbienceParams::kDistance ? distance : params.value(pid[i]);
    if (!std::isfinite(x)) x = ev.params[i].min_val;  // no source: the parameter's minimum
    raw[i] = x;
  }
  count = evaluate_fev_event(ev, raw, np, out, kMaxEventLevels);
  float sum = 0.0f;
  for (int k = 0; k < count; ++k) sum += out[k].gain;
  return sum;
}

void AmbienceBedPlayer::spawn_oneshot_voice(const PcmSample* pcm, int sample_id, uint32_t emitter_id, float gain,
                                            float pan, float pitch_ratio, uint32_t max_concurrent) {
  if (!pcm || pcm->empty() || gain <= 1e-4f) return;
  uint32_t active_same = 0;
  int free_idx = -1;
  int quietest_idx = -1;
  float quietest_g = gain;
  for (int i = 0; i < kMaxOneShotVoices; ++i) {
    const auto& ov = oneshot_voices_[size_t(i)];
    if (ov.active) {
      if (ov.sample_id == sample_id && ov.emitter_id == emitter_id) ++active_same;
      if (ov.gain < quietest_g) {
        quietest_g = ov.gain;
        quietest_idx = i;
      }
    } else if (free_idx < 0) {
      free_idx = i;
    }
  }
  if (active_same >= std::max<uint32_t>(1u, max_concurrent)) return;
  const int slot = free_idx >= 0 ? free_idx : quietest_idx;
  if (slot < 0) return;
  const float p = std::clamp(pan, -1.0f, 1.0f);
  OneShotVoice& dst = oneshot_voices_[size_t(slot)];
  dst.active = true;
  dst.pcm = pcm;
  dst.sample_id = sample_id;
  dst.emitter_id = emitter_id;
  dst.phase = 0.0;
  dst.gain = gain;
  dst.pan_l = std::sqrt(0.5f * (1.0f - p));
  dst.pan_r = std::sqrt(0.5f * (1.0f + p));
  dst.pitch_ratio = std::clamp(pitch_ratio, 0.5f, 2.0f);
}

void AmbienceBedPlayer::render_oneshot_voices(float* out_stereo, int frames) {
  if (!out_stereo || frames <= 0) return;
  for (auto& ov : oneshot_voices_) {
    if (!ov.active || !ov.pcm || ov.pcm->empty() || ov.pcm->rate <= 0) {
      ov.active = false;
      continue;
    }
    const size_t len = ov.pcm->frame_count();
    if (len < 2) {
      ov.active = false;
      continue;
    }
    const double step = (double(ov.pcm->rate) / double(rate_)) * double(ov.pitch_ratio);
    const double fade_in_src = std::max(1.0, 0.004 * double(ov.pcm->rate));
    const double fade_out_src = std::max(1.0, 0.008 * double(ov.pcm->rate));
    double ph = ov.phase;
    for (int i = 0; i < frames; ++i) {
      if (ph >= double(len - 1)) {
        ov.active = false;
        break;
      }
      const size_t s0 = size_t(ph);
      const float frac = float(ph - double(s0));
      const float x0 = ov.pcm->sample_at(s0);
      const float x1 = ov.pcm->sample_at(s0 + 1);
      float edge = 1.0f;
      if (ph < fade_in_src) edge = std::min(edge, float(ph / fade_in_src));
      const double rem = double(len - 1) - ph;
      if (rem < fade_out_src) edge = std::min(edge, float(std::max(0.0, rem) / fade_out_src));
      const float v = (x0 + (x1 - x0) * frac) * ov.gain * edge;
      out_stereo[2 * i] += v * ov.pan_l;
      out_stereo[2 * i + 1] += v * ov.pan_r;
      ph += step;
    }
    ov.phase = ph;
  }
}

namespace {
inline float xorshift_unit(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return float(s & 0xFFFFFFu) * (1.0f / 16777216.0f);
}
inline float xorshift_signed(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return float(int32_t(s)) * (1.0f / 2147483648.0f);
}
}  // namespace

void AmbienceBedPlayer::tick_zone_oneshots(AmbienceBedSlot region, float region_gain, float crowd_gain, float dt_s) {
  auto step_slot = [&](AmbienceBedSlot slot, float active_gain) {
    const size_t idx = size_t(slot);
    if (idx >= zone_oneshots_.size()) return;
    const PcmSample* pcm = zone_oneshots_[idx];
    if (!pcm || pcm->empty() || active_gain <= 1e-3f) return;
    const float lo = zone_oneshot_min_s_[idx];
    const float hi = std::max(lo, zone_oneshot_max_s_[idx]);
    float& timer = zone_oneshot_timer_[idx];
    if (timer < 0.0f) timer = lo * 0.25f + (hi - lo * 0.25f) * xorshift_unit(rng_);
    timer -= dt_s;
    if (timer <= 0.0f) {
      const float pan = -0.80f + 1.60f * xorshift_unit(rng_);
      const float pitch = 0.96f + 0.08f * xorshift_unit(rng_);
      spawn_oneshot_voice(pcm, -1 - int(idx), 0x5A0E0000u | uint32_t(idx), active_gain, pan, pitch, 2u);
      timer = lo + (hi - lo) * xorshift_unit(rng_);
    }
  };
  step_slot(region, region_gain);
  if (region != AmbienceBedSlot::kCrowd) step_slot(AmbienceBedSlot::kCrowd, crowd_gain);
}

bool AmbienceBedPlayer::render_event_emitter(const EventTable& t, const RtAmbientEmitter& em, EmitterVoice3D& v,
                                             const AmbienceParams& params, float* out_stereo, int frames,
                                             bool fade_out) {
  const EventTable::Ref* ref = em.active ? t.find(em.event_hash) : nullptr;
  FevInstanceLevel lv[kMaxEventLevels];
  int n = 0;
  const FevProject* pj = ref ? &t.projects[ref->proj] : nullptr;
  if (pj) event_level(t, ref->proj, pj->events[ref->ev], ref->param_id, params, em.distance_m, lv, n);
  if (em.active && em.id_hash != v.id_hash) {
    v.id_hash = em.id_hash;
    v.ev_gain.fill(0.0f);
    v.ev_spawn_timer_.fill(-1.0f);
    for (size_t k = 0; k < v.ev_phase.size(); ++k) v.ev_phase[k] = double(em.id_hash & 0x3FFFu) * 3.0 + double(k) * 7919.0;
  }
  const float dt_s = float(frames) / float(rate_);
  const float a = 1.0f - std::exp(-float(frames) / (0.06f * float(rate_)));
  if (em.active) {
    v.pan += (std::clamp(em.pan, -1.0f, 1.0f) - v.pan) * a;
    v.pan2 += (std::clamp(em.pan2, -1.0f, 1.0f) - v.pan2) * a;
  }
  const int active_layers = std::max(1, n);
  int cont_layers = 0;
  for (int j = 0; j < n && pj; ++j) {
    const FevSoundDefTemplate* tpl =
        lv[j].sound_def < pj->sound_defs.size() ? pj->template_of(pj->sound_defs[lv[j].sound_def]) : nullptr;
    if ((!tpl || !tpl->spawned()) && lv[j].gain > 1e-4f) ++cont_layers;
  }
  float total = 0.0f;
  for (int k = 0; k < kMaxEventLevels; ++k) {
    const float kt = active_layers > 1 ? (float(std::min(k, active_layers - 1)) / float(active_layers - 1)) : 0.5f;
    const float pk = std::clamp(v.pan + (v.pan2 - v.pan) * kt, -1.0f, 1.0f);
    const PcmSample* pcm = nullptr;
    float target = 0.0f;
    if (pj && k < n) {
      const int id = t.sd_base[ref->proj] + int(lv[k].sound_def);
      if (id >= 0 && id < kMaxEventSamples) pcm = event_pcm_[size_t(id)];
      const FevSoundDefTemplate* tpl =
          lv[k].sound_def < pj->sound_defs.size() ? pj->template_of(pj->sound_defs[lv[k].sound_def]) : nullptr;
      if (tpl && tpl->spawned()) {
        // Spawned ambient nature/crowd one-shot timer (birds, crickets, shouts, air horns).
        if (pcm && !pcm->empty() && !fade_out) {
          const float shot_gain = lv[k].gain * tpl->volume;
          if (shot_gain > 1e-4f) {
            const float min_s = std::max(0.05f, float(tpl->spawn_min_ms) * 0.001f);
            const float max_s = std::max(min_s + 0.05f, float(tpl->spawn_max_ms) * 0.001f);
            float& timer = v.ev_spawn_timer_[size_t(k)];
            if (timer < 0.0f) timer = min_s * 0.25f + (max_s - min_s * 0.25f) * xorshift_unit(v.rng);
            timer -= dt_s;
            if (timer <= 0.0f) {
              float oct = tpl->pitch * kFevPitchOctaves;
              if (lv[k].has_pitch_env) oct += (lv[k].pitch_env - 0.5f) * kFevPitchEnvOctaves;
              const float bp = std::pow(2.0f, std::clamp(oct, -1.5f, 1.5f));
              const float pitch = bp * (0.97f + 0.06f * xorshift_unit(v.rng));
              const float pan_jitter = std::clamp(v.pan + (-0.18f + 0.36f * xorshift_unit(v.rng)), -1.0f, 1.0f);
              spawn_oneshot_voice(pcm, id, v.id_hash, shot_gain, pan_jitter, pitch,
                                  std::max<uint32_t>(1u, tpl->max_spawned));
              timer = min_s + (max_s - min_s) * xorshift_unit(v.rng);
            }
          }
        }
        v.ev_gain[size_t(k)] = 0.0f;
        continue;
      }
      if (pcm && !fade_out) target = lv[k].gain * (tpl ? tpl->volume : 1.0f);
    }
    float& g = v.ev_gain[size_t(k)];
    if (!pcm || pcm->empty() || (target < 1e-5f && g < 1e-5f)) {
      g = 0.0f;
      continue;
    }
    const float g0 = g, g1 = g + (target - g) * a;
    mix_emitter_layer_stereo(*pcm, rate_, v.ev_phase[size_t(k)], g0, g1, v.pan, v.pan2, pk, cont_layers <= 1,
                             out_stereo, frames);
    g = g1;
    total += g1;
  }
  v.gain = total;
  return true;
}

void AmbienceBedPlayer::render_3d_emitters(const RtAcousticsSample& sample, float* out_stereo, int frames) {
  if (!out_stereo || frames <= 0) return;
  const float sm = 1.0f - std::exp(-1.0f / (0.06f * float(rate_)));
  const EventTable* tbl = events_.load(std::memory_order_acquire);
  if (tbl) {
    constexpr size_t kVoices = std::tuple_size_v<decltype(emitter_voices_)>;
    constexpr size_t kMaxEm = RtAcousticsSample::kMaxActiveEmitters;
    std::array<size_t, kMaxEm> order{};
    for (size_t i = 0; i < kMaxEm; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
      const auto& ea = sample.active_emitters[a];
      const auto& eb = sample.active_emitters[b];
      return (ea.active != eb.active) ? ea.active : (ea.distance_m < eb.distance_m);
    });
    std::array<bool, kMaxEm> allowed{};
    for (size_t oi = 0; oi < kMaxEm; ++oi) {
      const size_t ei = order[oi];
      const auto& em = sample.active_emitters[ei];
      if (!em.active || em.id_hash == 0u) continue;
      const EventTable::Ref* ref = tbl->find(em.event_hash);
      const uint32_t mp = ref ? tbl->projects[ref->proj].events[ref->ev].max_playbacks : 0u;
      uint32_t cnt = 0u;
      for (size_t pj = 0; pj < oi; ++pj)
        if (allowed[order[pj]] && sample.active_emitters[order[pj]].event_hash == em.event_hash) ++cnt;
      allowed[ei] = (mp == 0u || cnt < mp);
    }
    std::array<bool, kVoices> used{};
    std::array<int, kMaxEm> voice_of{};
    voice_of.fill(-1);
    for (size_t ei = 0; ei < kMaxEm; ++ei) {
      const auto& em = sample.active_emitters[ei];
      if (!allowed[ei]) continue;
      for (size_t vi = 0; vi < kVoices; ++vi) {
        if (!used[vi] && emitter_voices_[vi].id_hash == em.id_hash) {
          used[vi] = true;
          voice_of[ei] = int(vi);
          break;
        }
      }
    }
    for (size_t ei = 0; ei < kMaxEm; ++ei) {
      if (!allowed[ei] || voice_of[ei] >= 0) continue;
      int best = -1;
      for (size_t vi = 0; vi < kVoices; ++vi) {
        if (used[vi]) continue;
        if (best < 0 || emitter_voices_[vi].gain < emitter_voices_[size_t(best)].gain) best = int(vi);
        if (emitter_voices_[vi].gain <= 0.0f) break;
      }
      if (best < 0) continue;
      used[size_t(best)] = true;
      voice_of[ei] = best;
    }
    for (size_t ei = 0; ei < kMaxEm; ++ei) {
      if (voice_of[ei] < 0) continue;
      auto& v = emitter_voices_[size_t(voice_of[ei])];
      v.last = sample.active_emitters[ei];
      render_event_emitter(*tbl, v.last, v, params_, out_stereo, frames);
    }
    for (size_t vi = 0; vi < kVoices; ++vi) {
      auto& v = emitter_voices_[vi];
      if (used[vi] || v.id_hash == 0u) continue;
      render_event_emitter(*tbl, v.last, v, params_, out_stereo, frames, true);
      if (v.gain <= 0.0f) v.id_hash = 0u;
    }
    return;
  }
  for (size_t vi = 0; vi < size_t(RtAcousticsSample::kMaxActiveEmitters); ++vi) {
    const auto& em = sample.active_emitters[vi];
    auto& v = emitter_voices_[vi];
    const float target_g = em.active ? std::clamp(em.gain, 0.0f, 1.0f) : 0.0f;
    const float target_pan = em.active ? std::clamp(em.pan, -1.0f, 1.0f) : v.pan;
    if (em.active && em.id_hash != v.id_hash) {
      v.id_hash = em.id_hash;
      v.phase = double((em.id_hash & 0x3FFFu)) * 3.0;
    }
    if (target_g < 1e-4f && v.gain < 1e-4f) {
      v.gain = 0.0f;
      continue;
    }
    const PcmSample* pcm = nullptr;
    float base_scale = 0.055f, lp_a = 0.08f, bp_a = 0.012f;
    if (em.kind == AmbientEmitterKind::kCrowd || em.kind == AmbientEmitterKind::kFestival) {
      const bool fest = (em.kind == AmbientEmitterKind::kFestival);
      const BedPcm* b = beds_[size_t(fest ? AmbienceBedSlot::kFestival : AmbienceBedSlot::kCrowd)];
      if (fest && (!b || b->empty())) b = beds_[size_t(AmbienceBedSlot::kCrowd)];
      pcm = (b && !b->empty()) ? &b->left : nullptr;
      base_scale = pcm ? 0.14f : (fest ? 0.050f : 0.045f);
      lp_a = fest ? 0.12f : 0.10f;
      bp_a = fest ? 0.015f : 0.018f;
    } else if (em.kind == AmbientEmitterKind::kWater) {
      base_scale = 0.075f, lp_a = 0.16f, bp_a = 0.025f;
    } else if (em.kind == AmbientEmitterKind::kTrees) {
      base_scale = 0.040f, lp_a = 0.07f, bp_a = 0.010f;
    }
    if (pcm && !pcm->empty()) {
      const size_t n = pcm->frame_count();
      const double step = double(std::max(1, pcm->rate)) / double(rate_);
      double ph = std::fmod(v.phase, double(n));
      if (ph < 0.0) ph += double(n);
      for (int i = 0; i < frames; ++i) {
        v.gain += (target_g - v.gain) * sm;
        v.pan += (target_pan - v.pan) * sm;
        const float pan_l = std::sqrt(0.5f * (1.0f - v.pan)), pan_r = std::sqrt(0.5f * (1.0f + v.pan));
        const size_t k = size_t(ph) % n;
        const float s0 = pcm->sample_at(k);
        const float s = (s0 + (pcm->sample_at((k + 1) % n) - s0) * float(ph - std::floor(ph))) * v.gain * base_scale;
        out_stereo[2 * i] += s * pan_l;
        out_stereo[2 * i + 1] += s * pan_r;
        ph += step;
        if (ph >= double(n)) ph = std::fmod(ph, double(n));
      }
      v.phase = ph;
    } else {
      for (int i = 0; i < frames; ++i) {
        v.gain += (target_g - v.gain) * sm;
        v.pan += (target_pan - v.pan) * sm;
        const float pan_l = std::sqrt(0.5f * (1.0f - v.pan)), pan_r = std::sqrt(0.5f * (1.0f + v.pan));
        v.lp += (xorshift_signed(v.rng) - v.lp) * lp_a;
        v.bp += (v.lp - v.bp) * bp_a;
        const float s = (v.lp - v.bp) * v.gain * base_scale;
        out_stereo[2 * i] += s * pan_l;
        out_stereo[2 * i + 1] += s * pan_r;
      }
    }
  }
}

void AmbienceBedPlayer::render(const AcousticsSample& sample, float speed_mph, float* out_stereo, int frames,
                               float tod_hour) {
  render(RtAcousticsSample::from_sample(sample), speed_mph, out_stereo, frames, tod_hour);
}

void AmbienceBedPlayer::render(const RtAcousticsSample& sample, float speed_mph, float* out_stereo, int frames,
                               float tod_hour) {
  AmbienceParams p;
  float h = std::fmod(tod_hour, 24.0f);
  if (!(h >= 0.0f)) h = std::isfinite(h) ? h + 24.0f : 12.0f;
  p.current_time_s = h * 3600.0f;
  p.car_speed_mph = p.speed = speed_mph;
  render(sample, p, out_stereo, frames);
}

void AmbienceBedPlayer::render(const RtAcousticsSample& sample, const AmbienceParams& params, float* out_stereo,
                               int frames, float* out_dynamic_stereo) {
  if (!out_stereo || frames <= 0) return;
  float* const dyn_out = out_dynamic_stereo ? out_dynamic_stereo : out_stereo;
  drain_loaded();
  params_ = params;
  const float speed_mph = std::isfinite(params.car_speed_mph) ? params.car_speed_mph : 0.0f;
  const float dt_s = float(frames) / float(rate_);
  const EventTable* tbl = events_.load(std::memory_order_acquire);
  // A slot's gain from the event its bed came from (its CarSpeed curve, at
  // the parameters; the bed has no position, so (distance) reads its minimum).
  auto slot_gain = [&](int s, float* out) -> bool {
    if (!tbl) return false;
    const auto& sr = tbl->slots[size_t(s)];
    if (sr.proj < 0 || sr.layer < 0) return false;  // no event, or a simple one (no layer curves)
    const FevProject& pj = tbl->projects[size_t(sr.proj)];
    const FevEvent& ev = pj.events[size_t(sr.ev)];
    FevInstanceLevel lv[kMaxEventLevels];
    int n = 0;
    event_level(*tbl, sr.proj, ev, tbl->slot_param_id[size_t(s)], params, 0.0f, lv, n);
    float g = 0.0f;
    for (int k = 0; k < n; ++k) {
      if (int(lv[k].layer) != sr.layer || int(lv[k].instance) != sr.inst) continue;
      const FevSoundDefTemplate* tpl =
          lv[k].sound_def < pj.sound_defs.size() ? pj.template_of(pj.sound_defs[lv[k].sound_def]) : nullptr;
      g = lv[k].gain * (tpl ? tpl->volume : 1.0f);
    }
    if (s == int(AmbienceBedSlot::kTrackWind)) {
      const BedPcm* wb = beds_[size_t(s)];
      g = scale_track_wind_bed_gain(ev, g, bed_phase_[size_t(s)], wb ? wb->rate() : rate_);
    } else if (ev.is_3d() && ev.find_param("CarSpeed") < 0 && ev.find_param("Speed") < 0) {
      g *= std::clamp((40.0f - speed_mph) / 5.0f, 0.0f, 1.0f);
    }
    *out = g;
    return true;
  };
  float h = std::fmod(params.current_time_s / 3600.0f, 24.0f);
  if (!std::isfinite(h)) h = 12.0f;
  if (h < 0.0f) h += 24.0f;
  float night_amt = (h >= 21.0f || h <= 5.0f) ? 1.0f
                    : (h > 19.5f)             ? ((h - 19.5f) / 1.5f)
                    : (h < 6.5f)              ? ((6.5f - h) / 1.5f)
                                              : 0.0f;
  const float speed_target = speed_mph <= 35.0f   ? 1.0f
                             : speed_mph >= 55.0f ? 0.15f
                                                  : 1.0f - 0.85f * ((speed_mph - 35.0f) / 20.0f);
  const float fest_target =
      std::max(sample.festival_proximity, sample.crowd_proximity) * (tbl ? 1.0f : 1.0f + 0.15f * night_amt);
  const float nature_tod_scale = tbl ? 1.0f : 1.0f - 0.25f * night_amt;
  const float sm = 1.0f - std::exp(-1.0f / (0.15f * float(rate_)));
  const std::string_view snap_view = sample.ambience_snapshot_view();
  auto mix_bed = [&](const BedPcm* bed, double& ph_io, float& g_io, float target) {
    if (!bed || bed->empty() || (target < 1e-4f && g_io < 1e-4f)) {
      g_io = 0.0f;
      return;
    }
    const size_t n = bed->frame_count();
    const double step = double(std::max(1, bed->rate())) / double(rate_);
    const bool stereo = bed->is_stereo();
    double ph = ph_io;
    float g = g_io;
    for (int f = 0; f < frames; ++f) {
      g += (target - g) * sm;
      const size_t k = size_t(ph) % n;
      const size_t k1 = (k + 1) % n;
      const float frac = float(ph - std::floor(ph));
      const float sl0 = bed->left.sample_at(k);
      const float sl = sl0 + (bed->left.sample_at(k1) - sl0) * frac;
      float sr = sl;
      if (stereo) {
        const float sr0 = bed->right.sample_at(k);
        sr = sr0 + (bed->right.sample_at(k1) - sr0) * frac;
      }
      out_stereo[2 * f] += sl * g;
      out_stereo[2 * f + 1] += sr * g;
      ph += step;
      if (ph >= double(n)) ph = std::fmod(ph, double(n));
    }
    ph_io = ph;
    g_io = g;
  };

  // ColoradoDirt Rally world: select among the 13 regional AMB_*.fev/.fsb beds without heap allocation.
  const bool use_rally_beds = rally_world_.load(std::memory_order_acquire) || sample.is_rally_world;
  if (use_rally_beds) {
    int first_loaded = -1;
    int loaded_indices[kMaxRallyRegions]{};
    int loaded_count = 0;
    for (int i = 0; i < kMaxRallyRegions; ++i) {
      if (rally_beds_[size_t(i)] && !rally_beds_[size_t(i)]->empty()) {
        if (first_loaded < 0) first_loaded = i;
        loaded_indices[loaded_count++] = i;
      }
    }
    if (loaded_count > 0) {
      int active_r = -1;
      char want_buf[48]{};
      size_t want_len = 0;
      for (char c : snap_view) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) && want_len + 1 < sizeof(want_buf)) {
          want_buf[want_len++] = char(std::tolower(u));
        }
      }
      std::string_view want_tok(want_buf, want_len);
      if (want_tok.size() > 3 && want_tok.substr(0, 3) == "amb") want_tok.remove_prefix(3);
      if (!want_tok.empty()) {
        for (int i = 0; i < kMaxRallyRegions; ++i) {
          if (!rally_beds_[size_t(i)] || rally_beds_[size_t(i)]->empty()) continue;
          const std::string_view rname(rally_names_[size_t(i)].data());
          if (!rname.empty() && (rname == want_tok || rname.find(want_tok) != std::string_view::npos ||
                                 want_tok.find(rname) != std::string_view::npos)) {
            active_r = i;
            break;
          }
        }
      }
      if (active_r < 0 && sample.ambience_template_idx >= 0) {
        const int direct_idx = sample.ambience_template_idx;
        if (direct_idx < kMaxRallyRegions && rally_beds_[size_t(direct_idx)] &&
            !rally_beds_[size_t(direct_idx)]->empty()) {
          active_r = direct_idx;
        } else {
          active_r = loaded_indices[direct_idx % loaded_count];
        }
      }
      if (active_r < 0) active_r = first_loaded;
      last_rally_region_.store(active_r, std::memory_order_release);

      float rally_active_gain = 0.0f;
      for (int i = 0; i < kMaxRallyRegions; ++i) {
        const float target = (i == active_r) ? (0.20f * speed_target * nature_tod_scale) : 0.0f;
        mix_bed(rally_beds_[size_t(i)], rally_phase_[size_t(i)], rally_gain_[size_t(i)], target);
        if (i == active_r) rally_active_gain = target;
      }
      // Mix crowd bed on top if near rally spectators.
      const float crowd_target = fest_target > 1e-4f ? (0.28f * fest_target) : 0.0f;
      mix_bed(beds_[size_t(AmbienceBedSlot::kCrowd)], bed_phase_[size_t(AmbienceBedSlot::kCrowd)],
              bed_gain_[size_t(AmbienceBedSlot::kCrowd)], crowd_target);
      render_3d_emitters(sample, dyn_out, frames);
      tick_zone_oneshots(AmbienceBedSlot::kDefault, rally_active_gain, crowd_target, dt_s);
      render_oneshot_voices(dyn_out, frames);
      return;
    }
  } else {
    rally_gain_.fill(0.0f);
  }

  // Pick regional bed slot from active ambience snapshot.
  AmbienceBedSlot region = AmbienceBedSlot::kDefault;
  if (snap_view == "Mountains") region = AmbienceBedSlot::kMountains;
  else if (snap_view == "RedRock") region = AmbienceBedSlot::kRedRock;
  else if (snap_view == "MainTown") region = AmbienceBedSlot::kMainTown;
  else if (snap_view == "Festival") region = AmbienceBedSlot::kFestival;

  const BedPcm* active_reg_pcm = beds_[size_t(region)];
  if (!active_reg_pcm || active_reg_pcm->empty()) {
    region = AmbienceBedSlot::kDefault;
    active_reg_pcm = beds_[size_t(AmbienceBedSlot::kDefault)];
  }
  const bool have_reg_pcm = active_reg_pcm && !active_reg_pcm->empty();
  const bool have_crowd_pcm =
      beds_[size_t(AmbienceBedSlot::kCrowd)] && !beds_[size_t(AmbienceBedSlot::kCrowd)]->empty();
  const bool have_wind_pcm =
      beds_[size_t(AmbienceBedSlot::kTrackWind)] && !beds_[size_t(AmbienceBedSlot::kTrackWind)]->empty();
  float region_active_gain = 0.18f * speed_target * nature_tod_scale, crowd_active_gain = 0.28f * fest_target;
  if (have_reg_pcm || have_crowd_pcm || have_wind_pcm) {
    for (int s = 0; s < int(AmbienceBedSlot::kCount); ++s) {
      const BedPcm* bed = beds_[size_t(s)];
      if (!bed || bed->empty()) {
        bed_gain_[size_t(s)] = 0.0f;
        continue;
      }
      float target = (s == int(AmbienceBedSlot::kCrowd))       ? (0.28f * fest_target)
                     : (s == int(AmbienceBedSlot::kTrackWind)) ? (0.22f * speed_target)
                     : (s == int(region))                      ? (0.18f * speed_target * nature_tod_scale)
                                                               : 0.0f;
      if (tbl) {
        float eg = 0.0f;
        const auto& sr = tbl->slots[size_t(s)];
        const bool ok2d = sr.proj >= 0 && sr.ev >= 0 && !tbl->projects[size_t(sr.proj)].events[size_t(sr.ev)].is_3d();
        if (s == int(AmbienceBedSlot::kCrowd) || s == int(AmbienceBedSlot::kTrackWind))
          target = (ok2d && slot_gain(s, &eg)) ? eg : 0.0f;
        else
          target = (s == int(region) && slot_gain(s, &eg)) ? eg : (s == int(region) ? target : 0.0f);
      }
      if (s == int(region)) region_active_gain = target;
      if (s == int(AmbienceBedSlot::kCrowd)) crowd_active_gain = target;
      mix_bed(bed, bed_phase_[size_t(s)], bed_gain_[size_t(s)], target);
    }
  }

  // Only synthesize procedural fallback for layers missing real disc PCM beds.
  if (have_reg_pcm && (have_crowd_pcm || tbl)) {
    render_3d_emitters(sample, dyn_out, frames);
    tick_zone_oneshots(region, region_active_gain, crowd_active_gain, dt_s);
    render_oneshot_voices(dyn_out, frames);
    return;
  }

  // Regional filter cutoff character (Mountains: brisk wind, RedRock: warm desert, Festival: crowd murmur).
  float lp_a = 0.04f;
  if (snap_view == "Mountains") lp_a = 0.07f;
  else if (snap_view == "RedRock") lp_a = 0.03f;
  else if (snap_view == "MainTown") lp_a = 0.055f;
  else if (snap_view == "Festival") lp_a = 0.09f;

  for (int i = 0; i < frames; ++i) {
    env_speed_ += (speed_target - env_speed_) * sm;
    env_festival_ += (fest_target - env_festival_) * sm;
    lp_l_ += (xorshift_signed(rng_) - lp_l_) * lp_a;
    lp_r_ += (xorshift_signed(rng_) - lp_r_) * lp_a;
    bp_l_ += (lp_l_ - bp_l_) * 0.008f;
    bp_r_ += (lp_r_ - bp_r_) * 0.008f;
    phase_ = std::fmod(phase_ + 0.18 / double(rate_), 1.0);
    const float swell = 0.85f + 0.15f * (1.0f - 4.0f * std::fabs(float(phase_) - 0.5f));
    const float nature_gain = have_reg_pcm ? 0.0f : (0.018f * env_speed_ * swell);
    const float crowd_gain = (have_crowd_pcm || tbl) ? 0.0f : (0.045f * env_festival_);
    out_stereo[2 * i] += (lp_l_ - bp_l_) * nature_gain + lp_l_ * crowd_gain;
    out_stereo[2 * i + 1] += (lp_r_ - bp_r_) * nature_gain + lp_r_ * crowd_gain;
  }
  render_3d_emitters(sample, dyn_out, frames);
  tick_zone_oneshots(region, region_active_gain, crowd_active_gain, dt_s);
  render_oneshot_voices(dyn_out, frames);
}

}  // namespace audio
