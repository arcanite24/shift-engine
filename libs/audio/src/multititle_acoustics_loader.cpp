#include "multititle_acoustics_loader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <system_error>
#include <vector>

#include "audio/engine_player.h"
#include "audio/fev.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/world_acoustics.h"
#include "audio/xml.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"
#include "shift/core/xbox_content_paths.h"

namespace audio {
namespace {

namespace fs = std::filesystem;

void scan_ribbon_dir_for_xmls(const fs::path& rib_dir, std::string_view rib_lo, fs::path& out_rev_path,
                              fs::path& out_rib_path) {
  for (const auto& entry : io_list_dir(rib_dir)) {
    const std::string fn = shift::core::lower_ascii(entry.filename().string());
    if (!shift::core::iends_with_ascii(fn, ".xml")) continue;
    if (fn.find("occlusion") != std::string::npos) continue;
    if (out_rev_path.empty() && shift::core::iends_with_ascii(fn, "reverb.xml")) {
      if (rib_lo.empty() || fn.find(rib_lo) != std::string::npos) out_rev_path = cars::mods::resolve(entry);
    } else if (out_rib_path.empty() && !shift::core::iends_with_ascii(fn, "reverb.xml")) {
      if (rib_lo.empty() || shift::core::iends_with_ascii(fn, std::string(rib_lo) + ".xml")) {
        out_rib_path = cars::mods::resolve(entry);
      }
    }
  }
}

}  // namespace

int parse_reverb_start_index(std::string_view xml, size_t template_count) {
  if (xml.empty() || template_count == 0u) return -1;
  XmlNode root;
  if (!parse_xml(xml, root, nullptr)) return -1;
  const XmlNode* entries = root.child("ReverbEntries");
  if (!entries) return -1;
  for (const auto& e : entries->children) {
    if (!iequals(e.name, "ReverbEntry")) continue;
    const int idx = int(std::lround(e.number("Index", -1.0)));
    if (idx >= 0) return std::clamp(idx, 0, int(template_count) - 1);
  }
  return -1;
}

void apply_reverb_start_index(std::string_view xml, std::vector<ReverbTemplate>& templates, int& out_default_idx) {
  const int idx = parse_reverb_start_index(xml, templates.size());
  if (idx >= 0) {
    out_default_idx = idx;
    for (auto& t : templates) t.circuit_reverb = true;
  } else {
    out_default_idx = 0;
  }
}

void resolve_track_acoustics_files(const fs::path& game_root, std::string_view world_name, std::string_view ribbon_name,
                                   fs::path& out_rev_path, fs::path& out_amb_path, fs::path& out_rib_path) {
  out_rev_path.clear();
  out_amb_path.clear();
  out_rib_path.clear();
  if (game_root.empty()) return;

  if (!world_name.empty()) {
    const std::string w(world_name);
    const std::string w_lo = shift::core::lower_ascii(world_name);
    const std::string r = ribbon_name.empty() ? std::string("Ribbon_00") : std::string(ribbon_name);
    const std::string r_lo = shift::core::lower_ascii(r);

    // 1. FH1 / FH2 track-level <world>_reverb.xml and <world>_ambience.xml.
    const fs::path track_dir = game_root / "media" / "tracks" / w;
    const fs::path rev_cand = cars::mods::resolve(track_dir / (w + "_reverb.xml"));
    if (io_exists(rev_cand)) out_rev_path = rev_cand;
    const fs::path amb_cand = cars::mods::resolve(track_dir / (w + "_ambience.xml"));
    if (io_exists(amb_cand)) out_amb_path = amb_cand;
    if (out_rev_path.empty() || out_amb_path.empty()) {
      for (const auto& entry : io_list_dir(track_dir)) {
        const std::string fn = shift::core::lower_ascii(entry.filename().string());
        if (out_rev_path.empty() && shift::core::iends_with_ascii(fn, "_reverb.xml")) {
          out_rev_path = cars::mods::resolve(entry);
        } else if (out_amb_path.empty() && shift::core::iends_with_ascii(fn, "_ambience.xml")) {
          out_amb_path = cars::mods::resolve(entry);
        }
      }
    }

    // 2. FM3 / FH2 active track + active ribbon XMLs under media/audio/tracks/<world>/<ribbon>/.
    const fs::path rib_dir = game_root / "media" / "audio" / "tracks" / w / r;
    const fs::path direct_rib = cars::mods::resolve(rib_dir / (w_lo + r_lo + ".xml"));
    if (io_exists(direct_rib)) out_rib_path = direct_rib;
    if (out_rev_path.empty()) {
      const fs::path direct_rev = cars::mods::resolve(rib_dir / (w_lo + r_lo + "reverb.xml"));
      if (io_exists(direct_rev)) out_rev_path = direct_rev;
    }
    if (out_rib_path.empty() || out_rev_path.empty()) {
      scan_ribbon_dir_for_xmls(rib_dir, r_lo, out_rev_path, out_rib_path);
    }
    return;
  }

  // Legacy single-world fallback when caller omits world_name (e.g. FH1 Colorado).
  out_rev_path =
      cars::mods::resolve(shift::core::find_track_file_by_suffix(game_root / "media" / "tracks", "_reverb.xml"));
  out_amb_path =
      cars::mods::resolve(shift::core::find_track_file_by_suffix(game_root / "media" / "tracks", "_ambience.xml"));
  std::error_code ec;
  for (const auto& tdir : shift::core::find_track_subdirs(game_root / "media" / "audio" / "tracks")) {
    for (const auto& entry : fs::directory_iterator(tdir / "Ribbon_00", ec)) {
      if (!entry.is_regular_file(ec)) continue;
      const std::string fn = shift::core::lower_ascii(entry.path().filename().string());
      if (out_rib_path.empty() && shift::core::iends_with_ascii(fn, "ribbon_00.xml")) {
        out_rib_path = cars::mods::resolve(entry.path());
      } else if (out_rev_path.empty() && shift::core::iends_with_ascii(fn, "ribbon_00reverb.xml")) {
        out_rev_path = cars::mods::resolve(entry.path());
      }
    }
    if (!out_rib_path.empty()) break;
  }
}

void resample_pcm_to_match(PcmSample& dst, const PcmSample& ref) {
  const size_t n_ref = ref.frame_count();
  const size_t n_dst = dst.frame_count();
  if (n_ref == 0u || n_dst == 0u || ref.rate <= 0 || dst.rate <= 0) return;
  if (dst.rate == ref.rate && n_dst == n_ref) return;
  std::vector<float> out(n_ref, 0.0f);
  const double step = double(dst.rate) / double(ref.rate);
  for (size_t i = 0; i < n_ref; ++i) {
    const double pos = std::fmod(double(i) * step, double(n_dst));
    const size_t s0 = size_t(pos) % n_dst;
    const size_t s1 = (s0 + 1u) % n_dst;
    const float frac = float(pos - std::floor(pos));
    const float a = dst.sample_at(s0);
    out[i] = a + (dst.sample_at(s1) - a) * frac;
  }
  dst.rate = ref.rate;
  dst.data = std::move(out);
  dst.s16.clear();
}

float dist_point_to_segment(float px, float py, float pz, const std::array<float, 3>& a, const std::array<float, 3>& b,
                            std::array<float, 3>* closest_delta) {
  const float abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
  const float len2 = abx * abx + aby * aby + abz * abz;
  float t = 0.0f;
  if (len2 > 1e-4f) {
    t = std::clamp(((px - a[0]) * abx + (py - a[1]) * aby + (pz - a[2]) * abz) / len2, 0.0f, 1.0f);
  }
  const float cx = a[0] + abx * t - px;
  const float cy = a[1] + aby * t - py;
  const float cz = a[2] + abz * t - pz;
  if (closest_delta) *closest_delta = {cx, cy, cz};
  return std::sqrt(cx * cx + cy * cy + cz * cz);
}

void compute_emitter_segment_pans(float lx, float lz, float rx, float rz, const std::array<float, 3>& pos1,
                                  const std::array<float, 3>& pos2, const std::array<float, 3>& closest_delta,
                                  float closest_dist, float& out_pan1, float& out_pan2) {
  const float p_center = closest_dist > 1e-3f
                             ? std::clamp((closest_delta[0] * rx + closest_delta[2] * rz) / closest_dist, -1.0f, 1.0f)
                             : 0.0f;
  const float sx = pos2[0] - pos1[0];
  const float sz = pos2[2] - pos1[2];
  if (sx * sx + sz * sz <= 1.0f) {
    out_pan1 = p_center;
    out_pan2 = p_center;
    return;
  }
  auto endpoint_pan = [&](const std::array<float, 3>& pt) -> float {
    const float dx = pt[0] - lx;
    const float dz = pt[2] - lz;
    const float d = std::hypot(dx, dz);
    return d > 1e-3f ? std::clamp((dx * rx + dz * rz) / d, -1.0f, 1.0f) : p_center;
  };
  out_pan1 = endpoint_pan(pos1);
  out_pan2 = endpoint_pan(pos2);
}

void mix_emitter_layer_stereo(const PcmSample& pcm, int out_rate, double& ph, float g0, float g1, float pan1,
                              float pan2, float pk, bool spread_segment, float* out_stereo, int frames) {
  const size_t len = pcm.frame_count();
  if (len == 0u || !out_stereo || frames <= 0) return;
  const double step = double(std::max(1, pcm.rate)) / double(std::max(1, out_rate));
  ph = std::fmod(ph, double(len));
  if (ph < 0.0) ph += double(len);
  const float inv_frames = 1.0f / float(frames);
  if (spread_segment && std::fabs(pan2 - pan1) > 0.15f && len >= 64u) {
    constexpr float kHalfPower = 0.70710678f;
    const float p1 = std::clamp(pan1, -1.0f, 1.0f);
    const float p2 = std::clamp(pan2, -1.0f, 1.0f);
    const float l1 = std::sqrt(0.5f * (1.0f - p1)) * kHalfPower;
    const float r1 = std::sqrt(0.5f * (1.0f + p1)) * kHalfPower;
    const float l2 = std::sqrt(0.5f * (1.0f - p2)) * kHalfPower;
    const float r2 = std::sqrt(0.5f * (1.0f + p2)) * kHalfPower;
    const size_t half = len / 2u;
    for (int i = 0; i < frames; ++i) {
      const float gi = g0 + (g1 - g0) * (float(i + 1) * inv_frames);
      const size_t s0 = size_t(ph) % len;
      const float frac = float(ph - std::floor(ph));
      const float a0 = pcm.sample_at(s0);
      const float x1 = (a0 + (pcm.sample_at((s0 + 1u) % len) - a0) * frac) * gi;
      const size_t s2 = (s0 + half) % len;
      const float b0 = pcm.sample_at(s2);
      const float x2 = (b0 + (pcm.sample_at((s2 + 1u) % len) - b0) * frac) * gi;
      out_stereo[2 * i] += x1 * l1 + x2 * l2;
      out_stereo[2 * i + 1] += x1 * r1 + x2 * r2;
      ph += step;
      if (ph >= double(len)) ph = std::fmod(ph, double(len));
    }
    return;
  }
  const float pan_l = std::sqrt(0.5f * (1.0f - pk));
  const float pan_r = std::sqrt(0.5f * (1.0f + pk));
  for (int i = 0; i < frames; ++i) {
    const float gi = g0 + (g1 - g0) * (float(i + 1) * inv_frames);
    const size_t s0 = size_t(ph) % len;
    const float frac = float(ph - std::floor(ph));
    const float x0 = pcm.sample_at(s0);
    const float x = (x0 + (pcm.sample_at((s0 + 1u) % len) - x0) * frac) * gi;
    out_stereo[2 * i] += x * pan_l;
    out_stereo[2 * i + 1] += x * pan_r;
    ph += step;
    if (ph >= double(len)) ph = std::fmod(ph, double(len));
  }
}

I3dl2RoomHfShelf compute_i3dl2_room_hf_shelf(float room_hf_mb, float hf_ref_hz, int rate, bool enabled) {
  I3dl2RoomHfShelf s{};
  if (!enabled || room_hf_mb >= -1.0f || rate <= 0) return s;
  const double g = std::pow(10.0, double(std::clamp(room_hf_mb, -6000.0f, -1.0f)) / 2000.0);
  const double sqrt_g = std::sqrt(g);
  const double f = std::clamp(double(hf_ref_hz), 400.0, 0.45 * double(rate));
  const double k = std::tan(3.141592653589793 * f / double(rate));
  const double ksg = k * sqrt_g;
  const double inv_a0 = 1.0 / (1.0 + ksg);
  s.b0 = float((g + ksg) * inv_a0);
  s.b1 = float((ksg - g) * inv_a0);
  s.a1 = float((ksg - 1.0) * inv_a0);
  s.active = true;
  return s;
}

void apply_i3dl2_room_hf_shelf_stereo(float* stereo, int frames, const I3dl2RoomHfShelf& shelf, float state[2]) {
  if (!stereo || frames <= 0 || !shelf.active) return;
  const float b0 = shelf.b0, b1 = shelf.b1, a1 = shelf.a1;
  float zl = state[0], zr = state[1];
  for (int i = 0; i < frames; ++i) {
    const float xl = stereo[2 * i], xr = stereo[2 * i + 1];
    const float yl = b0 * xl + zl;
    const float yr = b0 * xr + zr;
    zl = b1 * xl - a1 * yl;
    zr = b1 * xr - a1 * yr;
    stereo[2 * i] = yl;
    stereo[2 * i + 1] = yr;
  }
  state[0] = (std::fabs(zl) < 1e-20f) ? 0.0f : zl;
  state[1] = (std::fabs(zr) < 1e-20f) ? 0.0f : zr;
}

float compute_circuit_comb_hf_damp(float decay_hf_ratio, float hf_ref_pole) {
  if (decay_hf_ratio >= 1.0f) return 0.0f;
  const float r = std::clamp(decay_hf_ratio, 0.1f, 1.0f);
  return std::clamp((1.0f - r) * 0.65f * (0.4f + 0.6f * std::clamp(hf_ref_pole, 0.0f, 1.0f)), 0.0f, 0.75f);
}

float scale_track_wind_bed_gain(const FevEvent& ev, float base_gain, double bed_phase, int bed_rate) {
  if (base_gain <= 0.0f) return 0.0f;
  float g = base_gain;
  // Retail FM3 Track2D W2D_WIND stores front channel trim in speaker_level[1..2] (0.40).
  const float sp_front = 0.5f * (ev.speaker_level[1] + ev.speaker_level[2]);
  if (sp_front > 0.01f && sp_front < 0.99f) g *= sp_front;
  // Evaluate automatic Timer1 velocity parameter against layer-0 volume envelope when present.
  if (!ev.params.empty() && ev.params[0].velocity > 1e-5f && !ev.layers.empty() && bed_rate > 0) {
    const double t_s = std::max(0.0, bed_phase) / double(bed_rate);
    const double span = std::max(1e-4, double(ev.params[0].max_val - ev.params[0].min_val));
    const float u = float(std::fmod(t_s * double(ev.params[0].velocity) / span, 1.0));
    for (const auto& env : ev.layers[0].envelopes) {
      if (env.dsp_name.empty() && env.param_index == 0u && (env.flags & 0x0Cu) == 0x0Cu) {
        const float e0 = std::max(1e-3f, env.eval(0.0f));
        g *= std::clamp(env.eval(u) / e0, 0.0f, 1.5f);
        break;
      }
    }
  }
  return g;
}

}  // namespace audio
