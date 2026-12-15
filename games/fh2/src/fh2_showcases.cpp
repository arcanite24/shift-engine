#include "games/fh2/fh2_showcases.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <utility>

#include "fh1data/car_recording.h"
#include "race/owt.h"
#include "race/showcase.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

struct RetailShowcaseMeta {
  int index, event_id, reward_xp, dest_order, track_id, route_id, car_class;
  int64_t reward_cr, set_id, car_id;
  float sx, sy, sz, heading_rad, rival_scale;
  double duration_s, car_pi;
  const char *tok1, *tok2, *slug, *title, *rival, *hub, *pgeo, *rec_vpath, *car_media;
};

// clang-format off
constexpr std::array<RetailShowcaseMeta, 4> kRetailShowcases{{
    {0, 561, 4600, 1, 911, 8005, 0, 52000, 1, 513, 9544.5f, 3.8f, -7944.3f, 1.25f, 2.8f, 175.4, 0.522825,
     "crop_duster", "biplane", "crop_duster", "Crop Duster Showcase", "Crop Duster", "Castelletto",
     "ANIM_Crop_Duster_Showcase", "media/carrecordings/jetty_drive_car_01.fcx", "DOD_ChargerRT_69"},
    {1, 544, 3800, 2, 904, 8002, 3, 42000, 3, 1494, 5221.8f, 181.5f, -3423.0f, 3.14f, 3.5f, 163.33, 0.710951,
     "helicopter", "chopper", "helicopter", "Attack Helicopter Showcase", "Attack Helicopter", "San Giovanni",
     "ANIM_Attack_Helicopter_Showcase", "media/carrecordings/roadtrip_destinationsisteron_playercar.fcx",
     "BOW_NemesisEXR_12"},
    {2, 92, 3200, 5, 578, 8001, 0, 35000, 6, 1093, 1965.0f, 146.0f, -3075.0f, 0.35f, 3.2f, 152.906, 0.506257,
     "wbtrain", "train", "train", "Horizon Express Showcase", "Horizon Express", "Saint-Martin",
     "Anim_WBTrain", "media/carrecordings/showcase_playercar.fcx", "CHE_Corvette_60"},
    {3, 210, 3600, 9, 902, 8003, 4, 40000, 9, 1683, 9544.5f, 3.8f, -7944.3f, 0.78f, 2.6f, 122.849, 0.767595,
     "red_arrows", "jet", "jets", "Red Arrows Showcase", "Red Arrows Jet Team", "Castelletto",
     "Red_Arrows", "media/carrecordings/showcase_displayteam_playercar.fcx", "AST_Vanquish_13"},
}};
// clang-format on

uint16_t rd_u16_be(const uint8_t* p) {
  return static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}
int16_t rd_i16_be(const uint8_t* p) {
  return static_cast<int16_t>(rd_u16_be(p));
}
uint32_t rd_u32_be(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
float rd_f32_be(const uint8_t* p) {
  const uint32_t u = rd_u32_be(p);
  float f = 0.0f;
  std::memcpy(&f, &u, sizeof(f));
  return f;
}

float wrap_angle(float rad) {
  return std::remainder(rad, kTwoPi);
}

float lerp_angle(float a, float b, float t) {
  const float delta = wrap_angle(b - a);
  return wrap_angle(a + delta * t);
}

void populate_waypoint_kinematics(std::vector<Fh2ShowcaseWaypoint>& wps,
                                  const std::vector<std::array<int16_t, 3>>* ori_q) {
  const size_t n = wps.size();
  for (size_t i = 0; i < n; ++i) {
    const size_t i0 = (i + 1 < n) ? i : (i > 0 ? i - 1 : 0);
    const size_t i1 = (i + 1 < n) ? (i + 1) : i;
    const double dt = std::max(1e-3, wps[i1].time_s - wps[i0].time_s);
    const float dx = wps[i1].pos[0] - wps[i0].pos[0];
    const float dy = wps[i1].pos[1] - wps[i0].pos[1];
    const float dz = wps[i1].pos[2] - wps[i0].pos[2];
    const float horiz = std::hypot(dx, dz);
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    wps[i].speed_mps = static_cast<float>(dist / dt);

    if (horiz > 1e-4f) {
      wps[i].yaw_rad = std::atan2(dx, dz);
      wps[i].pitch_rad = std::atan2(dy, horiz);
    } else if (ori_q && i < ori_q->size()) {
      wps[i].pitch_rad = static_cast<float>((*ori_q)[i][0]) * (kPi / 32768.0f);
      wps[i].yaw_rad = static_cast<float>((*ori_q)[i][1]) * (kPi / 32768.0f);
    }
    if (ori_q && i < ori_q->size()) {
      wps[i].roll_rad = std::clamp(static_cast<float>((*ori_q)[i][2]) * (kPi / 32768.0f), -1.25f, 1.25f);
    }
  }
}

bool parse_fcx_with_preroll(std::span<const uint8_t> bytes, std::vector<Fh2ShowcaseWaypoint>& out) {
  if (bytes.size() < 28u + 34u || rd_u32_be(bytes.data()) != 2u) return false;

  struct RawFrame {
    float t = 0.0f;
    std::array<float, 3> pos{};
    std::array<int16_t, 3> q{};
  };
  std::vector<RawFrame> frames;
  frames.reserve((bytes.size() - 28u) / 34u);

  for (size_t off = 28u; off + 31u <= bytes.size(); off += 34u) {
    const uint8_t* p = bytes.data() + off;
    const float t = rd_f32_be(p + 6), x = rd_f32_be(p + 13), y = rd_f32_be(p + 17), z = rd_f32_be(p + 21);
    const int16_t q0 = rd_i16_be(p + 25), q1 = rd_i16_be(p + 27), q2 = rd_i16_be(p + 29);
    if (!std::isfinite(t) || t < -120.0f || t > 36000.0f) break;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) break;
    if (frames.size() == 1u && frames[0].t == 0.0f && t < -0.01f) {
      frames.clear();
    } else if (!frames.empty() && t + 0.5f < frames.back().t) {
      break;
    }
    if (frames.empty() || t > frames.back().t) frames.push_back(RawFrame{t, {x, y, z}, {q0, q1, q2}});
  }

  if (frames.size() < 2u) return false;
  const double t0 = static_cast<double>(frames.front().t);
  out.clear();
  out.reserve(frames.size());
  std::vector<std::array<int16_t, 3>> ori;
  ori.reserve(frames.size());
  for (const auto& fr : frames) {
    Fh2ShowcaseWaypoint wp{};
    wp.time_s = std::max(0.0, static_cast<double>(fr.t) - t0);
    wp.pos = fr.pos;
    out.push_back(wp);
    ori.push_back(fr.q);
  }
  populate_waypoint_kinematics(out, &ori);
  return true;
}

float showcase_altitude_offset(std::string_view slug) {
  if (slug == "jets") return 18.0f;
  if (slug == "helicopter") return 16.0f;
  if (slug == "crop_duster") return 15.0f;
  return 0.0f;  // Horizon Express train runs on ground rails
}

std::vector<Fh2ShowcaseWaypoint> build_fallback_spline(const Fh2ShowcaseEventDef& ev,
                                                       const std::array<float, 3>& anchor, float heading_rad) {
  constexpr size_t kSteps = 64u;
  const double duration = (ev.duration_s > 5.0) ? ev.duration_s : 50.0;
  struct SplineShape {
    const char* slug;
    float length_m, curve_amp, alt_amp, bank_amp;
  };
  static constexpr std::array<SplineShape, 4> kShapes{{
      {"train", 1650.0f, 75.0f, 4.0f, 0.04f},
      {"jets", 2200.0f, 160.0f, 22.0f, 0.65f},
      {"helicopter", 1550.0f, 125.0f, 14.0f, 0.28f},
      {"crop_duster", 1750.0f, 145.0f, 18.0f, 0.52f},
  }};
  float length_m = 1600.0f, curve_amp = 95.0f, alt_amp = 0.0f, bank_amp = 0.0f;
  for (const auto& sh : kShapes) {
    if (ev.slug == sh.slug) {
      length_m = sh.length_m;
      curve_amp = sh.curve_amp;
      alt_amp = sh.alt_amp;
      bank_amp = sh.bank_amp;
      break;
    }
  }
  const float base_alt = showcase_altitude_offset(ev.slug);
  const float sin_h = std::sin(heading_rad), cos_h = std::cos(heading_rad);

  std::vector<Fh2ShowcaseWaypoint> track;
  track.reserve(kSteps + 1u);
  for (size_t i = 0; i <= kSteps; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(kSteps);
    const float local_z = u * length_m;
    const float local_x = std::sin(u * kTwoPi * 1.25f) * curve_amp * std::sin(u * kPi);
    const float local_y = base_alt + std::sin(u * kTwoPi) * alt_amp;

    Fh2ShowcaseWaypoint wp{};
    wp.time_s = duration * static_cast<double>(u);
    wp.pos[0] = anchor[0] + local_x * cos_h + local_z * sin_h;
    wp.pos[1] = anchor[1] + local_y;
    wp.pos[2] = anchor[2] - local_x * sin_h + local_z * cos_h;
    wp.roll_rad = std::cos(u * kTwoPi * 1.25f) * bank_amp;
    track.push_back(wp);
  }
  populate_waypoint_kinematics(track, nullptr);
  return track;
}

std::vector<Fh2ShowcaseWaypoint> anchor_recording_track(const std::vector<Fh2ShowcaseWaypoint>& local_track,
                                                        const std::array<float, 3>& anchor, float heading_rad,
                                                        float extra_altitude_m) {
  if (local_track.empty()) return {};
  const auto& p0 = local_track.front().pos;
  const bool world_space_rec = (std::hypot(p0[0], p0[2]) > 100.0f);
  const float ox = world_space_rec ? p0[0] : 0.0f;
  const float oy = world_space_rec ? p0[1] : 0.0f;
  const float oz = world_space_rec ? p0[2] : 0.0f;
  const float rot = world_space_rec ? (heading_rad - local_track.front().yaw_rad) : heading_rad;
  const float sin_r = std::sin(rot), cos_r = std::cos(rot);

  std::vector<Fh2ShowcaseWaypoint> out;
  out.reserve(local_track.size());
  for (const auto& src : local_track) {
    Fh2ShowcaseWaypoint wp = src;
    const float lx = src.pos[0] - ox, ly = src.pos[1] - oy, lz = src.pos[2] - oz;
    wp.pos[0] = anchor[0] + lx * cos_r + lz * sin_r;
    wp.pos[1] = anchor[1] + ly + extra_altitude_m;
    wp.pos[2] = anchor[2] - lx * sin_r + lz * cos_r;
    wp.yaw_rad = wrap_angle(src.yaw_rad + rot);
    out.push_back(wp);
  }
  return out;
}

bool load_owt_showcase_track(const shift::vfs::VirtualFileSystem& vfs, int route_id, double duration_s,
                             std::vector<Fh2ShowcaseWaypoint>& out) {
  out.clear();
  race::AiLineFile owt{};
  if (route_id <= 0 || !race::load_owt_route(vfs, route_id, "anthem", "ribbon_00", {}, owt, nullptr)) return false;
  const auto pts = race::centre_waypoints(owt);
  if (pts.size() < 2u) return false;
  std::vector<double> cum(pts.size(), 0.0);
  for (size_t i = 1; i < pts.size(); ++i)
    cum[i] = cum[i - 1] + std::hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1], pts[i][2] - pts[i - 1][2]);
  if (cum.back() < 1.0) return false;
  const double dur = std::max(10.0, duration_s);
  out.reserve(pts.size());
  for (size_t i = 0; i < pts.size(); ++i) {
    Fh2ShowcaseWaypoint wp{};
    wp.time_s = (cum[i] / cum.back()) * dur;
    wp.pos = {static_cast<float>(pts[i][0]), static_cast<float>(pts[i][1]), static_cast<float>(pts[i][2])};
    out.push_back(wp);
  }
  populate_waypoint_kinematics(out, nullptr);
  return true;
}

void merge_showcase_spec(Fh2ShowcaseEventDef& dst, const Fh2ShowcaseSpec& sp) {
  const bool authored =
      sp.in_race_anim_cross_finish_time > sp.in_race_anim_cross_start_time || sp.timing_checkpoints.size() >= 2u;
  dst.has_authored_duration = dst.has_authored_duration || authored;
  if (sp.event_id > 0) dst.event_id = sp.event_id;
  if (!sp.pgeo_stem.empty()) dst.pgeo_stem = sp.pgeo_stem;
  if (sp.duration_s > 1.0) dst.duration_s = sp.duration_s;
  if (!sp.title.empty()) dst.title = sp.title;
  if (!sp.rival_vehicle.empty()) dst.rival_vehicle = sp.rival_vehicle;
  if (!sp.hub.empty()) dst.hub = sp.hub;
  if (!sp.timing_checkpoints.empty()) dst.timing_checkpoints = sp.timing_checkpoints;
  if (sp.destination_event_set_id > 0) dst.destination_event_set_id = sp.destination_event_set_id;
  if (sp.route_id > 0) dst.route_id = sp.route_id;
  if (sp.player_car_id > 0) dst.player_car_id = sp.player_car_id;
  if (!sp.player_car_media.empty()) dst.player_car_media = sp.player_car_media;
  if (sp.reward_car_id > 0) dst.reward_car_id = sp.reward_car_id;
}

}  // namespace

void apply_fh2_showcase_metadata(Fh2ShowcaseSpec& spec) {
  if (iends_with_ascii(spec.pgeo_stem, ".pgeo")) spec.pgeo_stem.resize(spec.pgeo_stem.size() - 5u);
  const std::string lo = lower_ascii(spec.pgeo_stem + " " + spec.ref_name);
  for (const auto& m : kRetailShowcases) {
    if (spec.event_id == m.event_id || lo.find(m.tok1) != std::string::npos || lo.find(m.tok2) != std::string::npos) {
      if (spec.event_id == 0) spec.event_id = m.event_id;
      spec.slug = m.slug;
      spec.title = m.title;
      spec.rival_vehicle = m.rival;
      if (spec.hub.empty()) spec.hub = m.hub;
      if (spec.pgeo_stem.empty()) spec.pgeo_stem = m.pgeo;
      if (spec.destination_event_set_id <= 0) spec.destination_event_set_id = m.set_id;
      if (spec.itinerary_destination_order <= 0) spec.itinerary_destination_order = m.dest_order;
      if (spec.track_id <= 0) spec.track_id = m.track_id;
      if (spec.route_id <= 0) spec.route_id = m.route_id;
      if (spec.player_car_id <= 0) spec.player_car_id = m.car_id;
      if (spec.player_car_media.empty()) spec.player_car_media = m.car_media;
      if (spec.reward_car_id <= 0) spec.reward_car_id = m.car_id;
      spec.reward_car_class = m.car_class;
      spec.reward_car_pi = m.car_pi;
      return;
    }
  }
  if (spec.slug.empty()) spec.slug = "showcase_" + std::to_string(spec.event_id);
  if (spec.title.empty()) {
    spec.title = spec.ref_name.empty() ? ("Showcase #" + std::to_string(spec.event_id)) : spec.ref_name;
  }
  if (spec.rival_vehicle.empty()) spec.rival_vehicle = spec.pgeo_stem.empty() ? spec.title : spec.pgeo_stem;
  if (spec.hub.empty()) spec.hub = "Castelletto";
}

bool parse_fh2_airborne_challenges_xml(std::string_view xml, std::vector<Fh2ShowcaseSpec>& out, std::string* error) {
  out.clear();
  std::vector<race::ShowcaseSpec> parsed;
  if (!race::parse_airborne_challenges_xml(xml, parsed, error)) return false;
  for (const auto& src : parsed) {
    Fh2ShowcaseSpec sp{};
    sp.event_id = static_cast<int>(src.event_id);
    sp.ref_name = src.ref_name;
    sp.pgeo_stem = src.anim_pgeo;
    sp.anim_in_race = src.anim_in_race;
    sp.pilot_name_ids = src.pilot_name_ids;
    sp.vehicle_name_ids = src.vehicle_name_ids;
    sp.in_race_anim_cross_start_time = src.cross_start_time_s;
    sp.in_race_anim_cross_finish_time = src.cross_finish_time_s;
    for (const auto& cp : src.timing_checkpoints)
      sp.timing_checkpoints.push_back({cp.time_s, cp.spline_dist_to_next, cp.additional_rb_offset});
    if (sp.in_race_anim_cross_finish_time > sp.in_race_anim_cross_start_time) {
      sp.duration_s = sp.in_race_anim_cross_finish_time - sp.in_race_anim_cross_start_time;
    } else if (sp.timing_checkpoints.size() >= 2u &&
               sp.timing_checkpoints.back().time_s > sp.timing_checkpoints.front().time_s) {
      sp.duration_s = sp.timing_checkpoints.back().time_s - sp.timing_checkpoints.front().time_s;
    } else {
      sp.duration_s = 50.0;
    }
    apply_fh2_showcase_metadata(sp);
    out.push_back(std::move(sp));
  }
  return !out.empty();
}

const std::vector<Fh2ShowcaseEventDef>& canonical_fh2_showcases() {
  static const std::vector<Fh2ShowcaseEventDef> kEvents = [] {
    std::vector<Fh2ShowcaseEventDef> out;
    out.reserve(kRetailShowcases.size());
    for (const auto& m : kRetailShowcases) {
      out.push_back(Fh2ShowcaseEventDef{
          m.index,       m.event_id,    m.slug,
          m.title,       m.rival,       m.hub,
          m.pgeo,        m.rec_vpath,   {m.sx, m.sy, m.sz},
          m.heading_rad, m.rival_scale, m.duration_s,
          m.reward_cr,   m.reward_xp,   {},
          false,         m.set_id,      m.route_id,
          m.car_id,      m.car_media,   m.car_id,
      });
    }
    return out;
  }();
  return kEvents;
}

bool parse_showcase_recording(std::span<const uint8_t> bytes, std::vector<Fh2ShowcaseWaypoint>& out,
                              std::string* error) {
  out.clear();
  if (bytes.size() < 28u) {
    if (error) *error = "showcase recording too small (<28 bytes)";
    return false;
  }

  fh1::CarRecording rec{};
  std::string fcx_err;
  if (fh1::parse_car_recording(bytes, rec, &fcx_err) && rec.frames.size() >= 2u) {
    out.reserve(rec.frames.size());
    std::vector<std::array<int16_t, 3>> ori;
    ori.reserve(rec.frames.size());
    const double t0 = static_cast<double>(rec.frames.front().time_s);
    for (const auto& fr : rec.frames) {
      Fh2ShowcaseWaypoint wp{};
      wp.time_s = std::max(0.0, static_cast<double>(fr.time_s) - t0);
      if (!out.empty() && wp.time_s <= out.back().time_s) continue;
      wp.pos = fr.position;
      out.push_back(wp);
      ori.push_back(fr.orientation_q);
    }
    if (out.size() >= 2u) {
      populate_waypoint_kinematics(out, &ori);
      return true;
    }
  }

  out.clear();
  if (parse_fcx_with_preroll(bytes, out)) return true;
  if (error) *error = fcx_err.empty() ? "showcase recording contains fewer than 2 valid keyframes" : fcx_err;
  return false;
}

Fh2ShowcaseWaypoint sample_showcase_waypoints(std::span<const Fh2ShowcaseWaypoint> waypoints, double time_s) {
  if (waypoints.empty() || !std::isfinite(time_s)) return {};
  if (waypoints.size() == 1u || time_s <= waypoints.front().time_s) return waypoints.front();
  if (time_s >= waypoints.back().time_s) return waypoints.back();

  auto it = std::lower_bound(waypoints.begin(), waypoints.end(), time_s,
                             [](const Fh2ShowcaseWaypoint& wp, double t) { return wp.time_s < t; });
  const size_t i1 = static_cast<size_t>(it - waypoints.begin());
  const size_t i0 = (i1 > 0u) ? (i1 - 1u) : 0u;
  const auto& a = waypoints[i0];
  const auto& b = waypoints[i1];
  const double dt = std::max(1e-6, b.time_s - a.time_s);
  const float alpha = std::clamp(static_cast<float>((time_s - a.time_s) / dt), 0.0f, 1.0f);

  Fh2ShowcaseWaypoint out{};
  out.time_s = time_s;
  for (size_t k = 0; k < 3u; ++k) out.pos[k] = a.pos[k] * (1.0f - alpha) + b.pos[k] * alpha;
  out.yaw_rad = lerp_angle(a.yaw_rad, b.yaw_rad, alpha);
  out.pitch_rad = lerp_angle(a.pitch_rad, b.pitch_rad, alpha);
  out.roll_rad = lerp_angle(a.roll_rad, b.roll_rad, alpha);
  out.speed_mps = a.speed_mps * (1.0f - alpha) + b.speed_mps * alpha;
  return out;
}

Fh2ShowcaseDirector::Fh2ShowcaseDirector() : events_(canonical_fh2_showcases()), vfs_tracks_(events_.size()) {}

const Fh2ShowcaseEventDef* Fh2ShowcaseDirector::active_event() const {
  if (active_index_ < 0 || static_cast<size_t>(active_index_) >= events_.size()) return nullptr;
  return &events_[static_cast<size_t>(active_index_)];
}

size_t Fh2ShowcaseDirector::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const Fh2Catalog* catalog) {
  reset();
  events_ = canonical_fh2_showcases();
  vfs_tracks_.assign(events_.size(), {});
  discovered_recordings_.clear();
  loaded_airborne_xml_ = false;

  if (catalog) {
    for (const auto& sp : catalog->showcases)
      for (auto& ev : events_)
        if (sp.event_id > 0 && ev.event_id == sp.event_id) merge_showcase_spec(ev, sp);
  }
  for (std::string_view p : {"media/tracks/anthem/airborne_challenges.xml", "tracks/anthem/airborne_challenges.xml"}) {
    std::vector<uint8_t> xml_bytes;
    if (!vfs.read_file(p, xml_bytes) || xml_bytes.empty()) continue;
    std::string xml(xml_bytes.begin(), xml_bytes.end());
    std::vector<Fh2ShowcaseSpec> specs;
    if (parse_fh2_airborne_challenges_xml(xml, specs, nullptr) && !specs.empty()) {
      loaded_airborne_xml_ = true;
      for (const auto& sp : specs)
        for (auto& ev : events_)
          if ((sp.event_id > 0 && ev.event_id == sp.event_id) ||
              (!sp.slug.empty() && lower_ascii(ev.slug) == lower_ascii(sp.slug)))
            merge_showcase_spec(ev, sp);
    }
    break;
  }

  size_t paired_count = 0u;
  for (size_t i = 0; i < events_.size(); ++i) {
    if (load_owt_showcase_track(vfs, events_[i].route_id, events_[i].duration_s, vfs_tracks_[i])) {
      events_[i].start_pos = vfs_tracks_[i].front().pos;
      events_[i].start_heading_rad = vfs_tracks_[i].front().yaw_rad;
      ++paired_count;
    }
  }

  std::vector<std::string> candidates;
  for (const auto& vpath : vfs.list_files(""))
    if (iends_with_ascii(vpath, ".fcx") || iends_with_ascii(vpath, ".fcr")) candidates.push_back(vpath);
  std::sort(candidates.begin(), candidates.end());
  std::unordered_map<std::string, std::vector<Fh2ShowcaseWaypoint>> parsed_cache;
  std::vector<uint8_t> raw;
  for (const auto& vpath : candidates) {
    raw.clear();
    std::vector<Fh2ShowcaseWaypoint> wps;
    if (vfs.read_file(vpath, raw, nullptr) && parse_showcase_recording(raw, wps, nullptr) && wps.size() >= 2u) {
      discovered_recordings_.push_back(vpath);
      parsed_cache.emplace(vpath, std::move(wps));
    }
  }
  if (discovered_recordings_.empty()) return paired_count;

  const std::array<std::vector<std::string_view>, 4> kKeywords = {{
      {"jetty_drive", "crop_duster", "duster", "biplane"},
      {"destinationsisteron_playercar", "helicopter", "roadtrip_arrival"},
      {"showcase_playercar.fcx", "showcase_playercar.fcr", "train", "wbtrain", "showcase"},
      {"showcase_displayteam_playercar.fcx", "showcase_displayteam_playercar.fcr", "displayteam", "red_arrows", "jet"},
  }};
  for (size_t i = 0; i < events_.size(); ++i) {
    if (vfs_tracks_[i].size() >= 2u) continue;
    std::string chosen;
    const std::string preferred = lower_ascii(events_[i].recording_vpath);
    if (!preferred.empty() && parsed_cache.contains(preferred)) {
      chosen = preferred;
    } else if (i < kKeywords.size()) {
      for (std::string_view kw : kKeywords[i]) {
        for (const auto& vpath : discovered_recordings_)
          if (vpath.find(kw) != std::string::npos) {
            chosen = vpath;
            break;
          }
        if (!chosen.empty()) break;
      }
    }
    if (chosen.empty()) chosen = discovered_recordings_[i % discovered_recordings_.size()];
    if (const auto it = parsed_cache.find(chosen); it != parsed_cache.end() && it->second.size() >= 2u) {
      vfs_tracks_[i] = it->second;
      events_[i].recording_vpath = chosen;
      ++paired_count;
    }
  }
  return paired_count;
}

bool Fh2ShowcaseDirector::start_showcase(int index_or_id, const std::array<float, 3>* anchor_pos,
                                         float anchor_heading_rad) {
  if (active_ || (finished_ && !completion_claimed_)) return false;
  int resolved = -1;
  if (index_or_id >= 0 && static_cast<size_t>(index_or_id) < events_.size()) {
    resolved = index_or_id;
  } else {
    for (size_t i = 0; i < events_.size(); ++i) {
      if (events_[i].id == index_or_id || (events_[i].event_id > 0 && events_[i].event_id == index_or_id)) {
        resolved = static_cast<int>(i);
        break;
      }
    }
  }
  if (resolved < 0) return false;

  const auto& ev = events_[static_cast<size_t>(resolved)];
  const std::array<float, 3> anchor = anchor_pos ? *anchor_pos : ev.start_pos;
  const float heading = anchor_pos ? anchor_heading_rad : ev.start_heading_rad;

  if (!std::isfinite(heading) || !std::ranges::all_of(anchor, [](float v) { return std::isfinite(v); })) return false;
  reset();
  active_index_ = resolved;

  if (static_cast<size_t>(resolved) < vfs_tracks_.size() && vfs_tracks_[static_cast<size_t>(resolved)].size() >= 2u) {
    using_real_recording_ = true;
    active_track_ = anchor_recording_track(vfs_tracks_[static_cast<size_t>(resolved)], anchor, heading,
                                           showcase_altitude_offset(ev.slug));
    if (ev.has_authored_duration) {
      const double stretch = ev.duration_s / active_track_.back().time_s;
      for (auto& waypoint : active_track_) {
        waypoint.time_s *= stretch;
        waypoint.speed_mps = static_cast<float>(waypoint.speed_mps / stretch);
      }
      active_track_.back().time_s = ev.duration_s;
    }
  } else {
    using_real_recording_ = false;
    active_track_ = build_fallback_spline(ev, anchor, heading);
  }

  if (active_track_.size() < 2u || !(active_track_.back().time_s > 0.0)) {
    reset();
    return false;
  }
  duration_s_ = active_track_.back().time_s;
  const auto& finish = active_track_.back().pos;
  const float start_to_finish = std::hypot(finish[0] - anchor[0], finish[2] - anchor[2]);
  finish_radius_m_ = std::clamp(start_to_finish * 0.15f, 3.0f, 35.0f);
  finish_armed_ = start_to_finish > finish_radius_m_;
  active_ = true;
  return true;
}

bool Fh2ShowcaseDirector::start_showcase_by_name(std::string_view name, const std::array<float, 3>* anchor_pos,
                                                 float anchor_heading_rad) {
  if (name.empty()) return false;
  const std::string lo = lower_ascii(name);

  if (lo.find_first_not_of("0123456789") == std::string::npos) {
    int n = 0;
    if (std::from_chars(lo.data(), lo.data() + lo.size(), n).ec != std::errc{}) return false;
    if (start_showcase(n, anchor_pos, anchor_heading_rad)) return true;
    return n == static_cast<int>(events_.size()) && start_showcase(n - 1, anchor_pos, anchor_heading_rad);
  }
  for (size_t i = 0; i < events_.size(); ++i) {
    if (lower_ascii(events_[i].slug) == lo || lower_ascii(events_[i].pgeo_stem) == lo) {
      return start_showcase(static_cast<int>(i), anchor_pos, anchor_heading_rad);
    }
  }
  for (size_t i = 0; i < events_.size(); ++i) {
    if (lower_ascii(events_[i].title).find(lo) != std::string::npos ||
        lower_ascii(events_[i].rival_vehicle).find(lo) != std::string::npos ||
        lower_ascii(events_[i].hub).find(lo) != std::string::npos ||
        lower_ascii(events_[i].pgeo_stem).find(lo) != std::string::npos) {
      return start_showcase(static_cast<int>(i), anchor_pos, anchor_heading_rad);
    }
  }
  static constexpr std::array<std::pair<const char*, int>, 14> kAliases{{
      {"crop", 0},
      {"duster", 0},
      {"biplane", 0},
      {"heli", 1},
      {"chopper", 1},
      {"apache", 1},
      {"train", 2},
      {"express", 2},
      {"wbtrain", 2},
      {"jet", 3},
      {"arrows", 3},
      {"aerobatic", 3},
      {"displayteam", 3},
      {"plane", 3},
  }};
  for (const auto& [tok, idx] : kAliases) {
    if (lo.find(tok) != std::string::npos) return start_showcase(idx, anchor_pos, anchor_heading_rad);
  }
  return false;
}

void Fh2ShowcaseDirector::step(double dt_sec, const std::array<float, 3>& player_pos) {
  if (!active_ || !std::isfinite(dt_sec) || dt_sec <= 0.0) return;
  elapsed_s_ += dt_sec;
  const auto fin = finish_pos();
  const float dist_xz = std::hypot(player_pos[0] - fin[0], player_pos[2] - fin[2]);
  if (dist_xz > finish_radius_m_) finish_armed_ = true;
  player_won_ = finish_armed_ && dist_xz <= finish_radius_m_ && elapsed_s_ <= duration_s_;
  if (player_won_ || elapsed_s_ >= duration_s_) {
    elapsed_s_ = std::min(elapsed_s_, duration_s_);
    finished_ = true;
    active_ = false;
  }
}

Fh2ShowcaseWaypoint Fh2ShowcaseDirector::rival_pose() const {
  return sample_showcase_waypoints(active_track_, elapsed_s_);
}

float Fh2ShowcaseDirector::progress_01() const {
  if (finished_) return 1.0f;
  if (!active_ || duration_s_ <= 0.0) return 0.0f;
  return std::clamp(static_cast<float>(elapsed_s_ / duration_s_), 0.0f, 1.0f);
}

std::array<float, 3> Fh2ShowcaseDirector::finish_pos() const {
  return active_track_.empty() ? std::array<float, 3>{0.0f, 0.0f, 0.0f} : active_track_.back().pos;
}

std::string Fh2ShowcaseDirector::hud_banner() const {
  const auto* ev = active_event();
  if (!ev || (!active_ && !finished_)) return {};

  char buf[256]{};
  if (finished_) {
    if (player_won_) {
      std::snprintf(buf, sizeof(buf), "SHOWCASE VICTORY: %s (+%llu CR, +%u XP)", ev->title.c_str(),
                    static_cast<unsigned long long>(ev->reward_cr), static_cast<unsigned>(ev->reward_xp));
    } else {
      std::snprintf(buf, sizeof(buf), "SHOWCASE FINISHED: %s - %s crossed first", ev->title.c_str(),
                    ev->rival_vehicle.c_str());
    }
    return buf;
  }
  const int pct = static_cast<int>(std::lround(progress_01() * 100.0f));
  const double rem = std::max(0.0, duration_s_ - elapsed_s_);
  std::snprintf(buf, sizeof(buf), "SHOWCASE: %s vs %s [%s] - %d%% (%.1fs) [%s]", ev->title.c_str(),
                ev->rival_vehicle.c_str(), ev->hub.c_str(), pct, rem, using_real_recording_ ? "FCX" : "SPLINE");
  return buf;
}

bool Fh2ShowcaseDirector::claim_completion(int64_t& out_cr, int& out_xp) {
  out_cr = 0;
  out_xp = 0;
  if (!finished_ || completion_claimed_) return false;
  const auto* ev = active_event();
  if (!ev) return false;
  completion_claimed_ = true;
  const int64_t event_key = ev->event_id > 0 ? ev->event_id : -int64_t(ev->id) - 1;
  int& paid = paid_reward_quarters_[event_key];
  const int earned = player_won_ ? 4 : 1;
  if (earned > paid) {
    out_cr = (earned == 4 ? ev->reward_cr : ev->reward_cr / 4) - (paid == 1 ? ev->reward_cr / 4 : 0);
    out_xp = (earned == 4 ? ev->reward_xp : ev->reward_xp / 4) - (paid == 1 ? ev->reward_xp / 4 : 0);
    paid = earned;
  }
  return true;
}

void Fh2ShowcaseDirector::reset() {
  active_index_ = -1;
  active_ = false;
  finished_ = false;
  player_won_ = false;
  completion_claimed_ = false;
  using_real_recording_ = false;
  elapsed_s_ = 0.0;
  duration_s_ = 0.0;
  finish_radius_m_ = 35.0f;
  finish_armed_ = false;
  active_track_.clear();
}

}  // namespace shift::games::fh2
