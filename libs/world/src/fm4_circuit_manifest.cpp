// FM4 circuit track manifest & TU v4 patch/Multi-TOD resolution helpers.
#include "world/fm4_circuit_manifest.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>

#include "fh1data/pvs_patch.h"
#include "shift/core/string_utils.h"

namespace world {
namespace {

using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

// Extracts ribbon numeric suffix (e.g. "ribbon_07_r" -> "07", "ribbon_00" -> "00")
// and whether the ribbon is a reverse variant (`_r`).
void parse_ribbon_stem(std::string_view ribbon, std::string& out_ribbon_dir, std::string& out_num, bool& out_reverse) {
  out_ribbon_dir = lower_ascii(ribbon.empty() ? "ribbon_00" : ribbon);
  out_reverse = (out_ribbon_dir.size() >= 2u && out_ribbon_dir.compare(out_ribbon_dir.size() - 2u, 2u, "_r") == 0);
  std::string_view core = out_ribbon_dir;
  if (out_reverse) core.remove_suffix(2u);
  const size_t us = core.rfind('_');
  if (us != std::string_view::npos && us + 1u < core.size()) {
    out_num = std::string(core.substr(us + 1u));
  } else {
    out_num = "00";
  }
}

std::string basename_lower(std::string_view path) {
  const size_t slash = path.find_last_of("/\\");
  return lower_ascii((slash == std::string_view::npos) ? path : path.substr(slash + 1u));
}

bool parse_hex_tex_id_from_name(std::string_view base_lo, uint32_t& out_id) {
  const size_t pos = base_lo.find("_0x");
  if (pos == std::string_view::npos || pos + 11u > base_lo.size()) return false;
  uint32_t val = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    const char c = base_lo[pos + 3u + i];
    uint32_t d = 0u;
    if (c >= '0' && c <= '9') {
      d = uint32_t(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      d = uint32_t(10 + (c - 'a'));
    } else {
      return false;
    }
    val = (val << 4u) | d;
  }
  out_id = val;
  return true;
}

void parse_fm4_ibl_tag(std::string_view xml, CircuitTrackLighting& out) {
  const std::string low = lower_ascii(xml);
  auto read_tag_float = [&](std::string_view tag, std::string_view key, float& dst) -> bool {
    const size_t kp = tag.find(key);
    if (kp == std::string_view::npos) return false;
    const size_t q0 = tag.find('"', kp + key.size());
    if (q0 == std::string_view::npos) return false;
    const size_t q1 = tag.find('"', q0 + 1u);
    if (q1 == std::string_view::npos || q1 <= q0 + 1u) return false;
    const std::string val(tag.substr(q0 + 1u, q1 - (q0 + 1u)));
    char* ep = nullptr;
    const float f = std::strtof(val.c_str(), &ep);
    if (ep != val.c_str() && std::isfinite(f)) {
      dst = f;
      return true;
    }
    return false;
  };
  if (const size_t pos = low.find("<skyboxindex"); pos != std::string::npos) {
    if (const size_t end = low.find('>', pos); end != std::string::npos) {
      const std::string_view tag = std::string_view(low).substr(pos, end - pos);
      float idx_f = 0.0f;
      if ((read_tag_float(tag, "value=", idx_f) || read_tag_float(tag, "val=", idx_f)) && idx_f >= 0.0f &&
          idx_f <= 32.0f) {
        out.skybox_index = static_cast<uint32_t>(std::lround(idx_f));
      }
    }
  }
  const size_t pos = low.find("<imagebasedlighting");
  if (pos == std::string::npos) return;
  const size_t end = low.find('>', pos);
  if (end == std::string::npos) return;
  const std::string_view tag = std::string_view(low).substr(pos, end - pos);
  bool any = false;
  any |= read_tag_float(tag, "iblambientscale", out.ibl_ambient_scale);
  any |= read_tag_float(tag, "ibldirectscale", out.ibl_direct_scale);
  if (any) out.has_ibl_settings = true;
}

}  // namespace

WorldManifest make_fm4_circuit_manifest(std::string_view track_name, std::string_view ribbon, uint32_t tod_index) {
  const std::string track = lower_ascii(track_name.empty() ? "bernesealps" : track_name);
  std::string rib;
  std::string num;
  bool is_rev = false;
  parse_ribbon_stem(ribbon, rib, num, is_rev);

  const std::string stem = track + "_" + num + (is_rev ? "_r" : "");
  const std::string base = "media/tracks/" + track;
  const std::string rib_dir = base + "/" + rib;

  WorldManifest m;
  m.game_id = "fm4";
  m.world_name = track;
  m.ribbon_name = rib;
  m.tod_index = tod_index;
  m.kind = WorldKind::kCircuit;
  m.bin_zip_vpath = base + "/bin.zip";
  m.col_vpath = rib_dir + "/" + track + "_track_" + num + (is_rev ? "_r" : "") + ".col";
  m.pvs_vpath = rib_dir + "/" + stem + ".pvs";
  m.pvs_patch_vpath = rib_dir + "/" + stem + ".pvspatch";
  m.patch_bin_prefix = base + "/patch_bin";
  m.sh_probe_vpath = base + "/" + track + "_ribbon" + num + ".sh";
  m.crowd_vpath = rib_dir + "/" + track + "_track_" + num + (is_rev ? "_r" : "") + ".crowd";
  m.mlp_stem = stem;
  if (tod_index > 0u) {
    m.track_settings_vpath = rib_dir + "/tracksettings" + std::to_string(tod_index) + ".xml";
    m.cubemap_vpath = base + "/staticcarcubemap" + std::to_string(tod_index) + ".xpr";
  } else {
    m.track_settings_vpath = rib_dir + "/tracksettings.xml";
    m.cubemap_vpath = base + "/staticcarcubemap.xpr";
  }
  m.is_showroom = (track.find("homespace") != std::string::npos || track.find("uitrack") != std::string::npos ||
                   track.find("topgearstudio") != std::string::npos);
  return m;
}

void resolve_circuit_track_settings_and_cubemap(const shift::vfs::VirtualFileSystem& vfs, WorldManifest& manifest,
                                                CircuitTrackLighting& out_lighting) {
  const std::string base = "media/tracks/" + manifest.world_name;
  const std::string rib_dir = manifest.ribbon_name.empty() ? std::string{} : (base + "/" + manifest.ribbon_name);
  const std::string tod_sfx = (manifest.tod_index > 0u) ? std::to_string(manifest.tod_index) : std::string{};

  std::vector<std::string> ts_candidates;
  if (!manifest.track_settings_vpath.empty()) ts_candidates.push_back(manifest.track_settings_vpath);
  if (!rib_dir.empty()) {
    if (!tod_sfx.empty()) ts_candidates.push_back(rib_dir + "/tracksettings" + tod_sfx + ".xml");
    ts_candidates.push_back(rib_dir + "/tracksettings.xml");
  }
  if (!tod_sfx.empty()) ts_candidates.push_back(base + "/tracksettings" + tod_sfx + ".xml");
  ts_candidates.push_back(base + "/tracksettings.xml");
  ts_candidates.push_back("media/tracks/tracksettings.xml");

  for (const auto& cand : ts_candidates) {
    std::vector<uint8_t> ts_bytes;
    if (vfs.read_file(cand, ts_bytes, nullptr)) {
      manifest.track_settings_vpath = cand;
      const std::string_view ts_sv(reinterpret_cast<const char*>(ts_bytes.data()), ts_bytes.size());
      parse_track_settings_xml(ts_sv, out_lighting);
      parse_fm4_ibl_tag(ts_sv, out_lighting);
      break;
    }
  }

  std::vector<std::string> cube_candidates;
  if (!manifest.cubemap_vpath.empty()) cube_candidates.push_back(manifest.cubemap_vpath);
  if (!rib_dir.empty()) {
    if (!tod_sfx.empty()) cube_candidates.push_back(rib_dir + "/staticcarcubemap" + tod_sfx + ".xpr");
    cube_candidates.push_back(rib_dir + "/staticcarcubemap.xpr");
  }
  if (!tod_sfx.empty()) cube_candidates.push_back(base + "/staticcarcubemap" + tod_sfx + ".xpr");
  cube_candidates.push_back(base + "/staticcarcubemap.xpr");
  cube_candidates.push_back("media/tracks/staticcarcubemap.xpr");

  for (const auto& cand : cube_candidates) {
    if (vfs.exists(cand)) {
      manifest.cubemap_vpath = cand;
      break;
    }
  }
}

bool apply_fm4_pvs_patch_if_present(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                                    ft360::PvsObjectTable& pvs_table) {
  std::string patch_path = manifest.pvs_patch_vpath;
  if (patch_path.empty() && !manifest.pvs_vpath.empty()) patch_path = manifest.pvs_vpath + "patch";
  if (patch_path.empty() || !vfs.exists(patch_path)) return false;
  std::vector<uint8_t> patch_bytes;
  if (!vfs.read_file(patch_path, patch_bytes, nullptr)) return false;
  fh1::PvsPatch patch;
  if (!fh1::parse_pvs_patch(patch_bytes, patch, nullptr)) return false;
  return fh1::apply_pvs_patch(pvs_table, patch, nullptr);
}

std::vector<std::string> collect_circuit_rmb_members(const shift::vfs::VirtualFileSystem& vfs,
                                                     const shift::vfs::StreamingZipArchive* bin_zip,
                                                     const WorldManifest& manifest,
                                                     const std::vector<std::string>& loose_rmb_list,
                                                     std::unordered_map<std::string, std::string>& loose_basename_map,
                                                     std::unordered_map<uint32_t, std::string>& zip_tex_map) {
  std::vector<std::string> out =
      (bin_zip && bin_zip->is_open()) ? bin_zip->list_members_with_suffix(".rmb.bin") : loose_rmb_list;
  if (manifest.patch_bin_prefix.empty()) return out;

  const auto patch_files = vfs.list_files(manifest.patch_bin_prefix);
  if (patch_files.empty()) return out;

  std::set<std::string> existing_basenames;
  for (const auto& m : out) existing_basenames.insert(basename_lower(m));

  for (const auto& vp : patch_files) {
    const std::string base = basename_lower(vp);
    if (iends_with_ascii(base, ".rmb.bin")) {
      loose_basename_map[base] = vp;
      if (existing_basenames.insert(base).second) out.push_back(vp);
    } else if (iends_with_ascii(base, ".bix") || iends_with_ascii(base, ".bin")) {
      if (!iends_with_ascii(base, "_b.bix") && !iends_with_ascii(base, ".stx.bin")) {
        uint32_t tex_id = 0u;
        if (parse_hex_tex_id_from_name(base, tex_id)) {
          // Keep patch_bin textures under kPvsPatchTexIdBit so they never clobber base bin.zip textures.
          zip_tex_map[tex_id | fh1::kPvsPatchTexIdBit] = vp;
          if (zip_tex_map.find(tex_id) == zip_tex_map.end()) zip_tex_map[tex_id] = vp;
        }
      }
    }
  }
  return out;
}

bool read_circuit_rmb_with_patch_override(const shift::vfs::VirtualFileSystem& vfs,
                                          const shift::vfs::StreamingZipArchive* bin_zip, const WorldManifest& manifest,
                                          const std::unordered_map<std::string, std::string>& loose_basename_map,
                                          const std::string& member, std::vector<uint8_t>& out_bytes) {
  if (!manifest.patch_bin_prefix.empty()) {
    const std::string base = basename_lower(member);
    if (auto it = loose_basename_map.find(base); it != loose_basename_map.end()) {
      if (vfs.read_file(it->second, out_bytes, nullptr)) return true;
    }
    const std::string direct_patch = manifest.patch_bin_prefix + "/" + base;
    if (vfs.exists(direct_patch) && vfs.read_file(direct_patch, out_bytes, nullptr)) return true;
  }
  if (vfs.exists(member) && vfs.read_file(member, out_bytes, nullptr)) return true;
  if (bin_zip && bin_zip->is_open()) return bin_zip->read_member(member, out_bytes, nullptr);
  return false;
}

void filter_fm4_active_skybox_batches(std::vector<WorldVisualBatch>& batches, const CircuitTrackLighting& lighting) {
  std::vector<size_t> sky_dome_indices;
  for (size_t i = 0; i < batches.size(); ++i) {
    const auto& b = batches[i];
    if ((b.material_flags & kMatSky) == 0u) continue;
    const std::string eff = shift::core::upper_ascii(b.effect_name);
    if (eff == "SKY_DIFF_1" || eff == "UI_SKY_DIFF_1") sky_dome_indices.push_back(i);
  }
  if (sky_dome_indices.size() <= 1u) return;
  const size_t keep_ord = (lighting.skybox_index >= 1u && lighting.skybox_index <= sky_dome_indices.size())
                              ? size_t(lighting.skybox_index - 1u)
                              : 0u;
  const size_t keep_idx = sky_dome_indices[keep_ord];
  size_t write = 0u;
  for (size_t i = 0; i < batches.size(); ++i) {
    const bool is_sky_dome = std::binary_search(sky_dome_indices.begin(), sky_dome_indices.end(), i);
    if (is_sky_dome && i != keep_idx) continue;
    if (write != i) batches[write] = std::move(batches[i]);
    ++write;
  }
  batches.resize(write);
}

}  // namespace world
