#include "world/world.h"
#include "world/world_pvs.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <mutex>
#include <set>
#include <sstream>
#include <string_view>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "fh1data/archive.h"
#include "fh1data/members.h"
#include "fh1data/placements.h"
#include "fh1data/props.h"
#include "fh1data/rmb.h"
#include "fh1data/worker_pool.h"

namespace fs = std::filesystem;

namespace world {

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

// "name_LOD01_x" -> ("name_LOD**_x", 1); no LOD number -> (name, -1).
// Match the last "lodNN" (not preceded by "uber", e.g. "UberLOD23_LOD00" -> lod 0, not 23!).
std::string lod_family(const std::string& name, int& lod) {
  std::string n = lower(name);
  size_t best_at = std::string::npos;
  int best_lod = -1;
  for (size_t at = n.find("lod"); at != std::string::npos; at = n.find("lod", at + 1)) {
    if (at >= 4 && n.compare(at - 4, 4, "uber") == 0) continue;
    if (at + 4 < n.size() && std::isdigit(static_cast<unsigned char>(n[at + 3])) &&
        std::isdigit(static_cast<unsigned char>(n[at + 4]))) {
      best_lod = (n[at + 3] - '0') * 10 + (n[at + 4] - '0');
      best_at = at;
    }
  }
  if (best_at != std::string::npos) {
    lod = best_lod;
    n[best_at + 3] = n[best_at + 4] = '*';
    return n;
  }
  lod = -1;
  return n;
}

void object_bounds(const fh1::RmbObject& o, const fh1::RenderModel& model,
                   std::array<float, 3>& bmin, std::array<float, 3>& bmax) {
  const bool valid_he = std::isfinite(o.centre[0]) && std::isfinite(o.centre[1]) && std::isfinite(o.centre[2]) &&
                        std::isfinite(o.half_extent[0]) && std::isfinite(o.half_extent[1]) &&
                        std::isfinite(o.half_extent[2]) &&
                        (std::fabs(o.half_extent[0]) + std::fabs(o.half_extent[1]) + std::fabs(o.half_extent[2])) > 1e-4f;
  if (valid_he) {
    for (int i = 0; i < 3; ++i) {
      const float he = std::fabs(o.half_extent[size_t(i)]);
      bmin[size_t(i)] = o.centre[size_t(i)] - he;
      bmax[size_t(i)] = o.centre[size_t(i)] + he;
    }
  } else {
    bmin = model.box_min;
    bmax = model.box_max;
  }
}

float box_max_extent(const std::array<float, 3>& bmin, const std::array<float, 3>& bmax) {
  return std::max({0.0f, bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]});
}

// Bumped whenever what the index records changes (3: the far flag leaves
// out the CAGE, TERR_CUBE and occluder objects; 4: it also marks objects
// drawn only with the UberLOD effect; 6: TERRCUBE, shadow_caster and
// shadow_lod excluded from far_level), so an older index is rebuilt rather
// than reused.
constexpr const char* kCacheMagic = "shift-world-index 6";
// WORLD-MATERIALS, Placeholder models: the art tools' missing-material and
// occluder/shadow-proxy textures (0x2CA5..0x2CA7, 0x2CA9) are never drawn.
constexpr uint32_t kPlaceholderTextureId = 0x00002CA9u;
constexpr uint32_t kGrassTextureId = 0x00005007u;
bool is_placeholder_texture_id(uint32_t id) {
  return id == kPlaceholderTextureId || id == 0x00002CA5u || id == 0x00002CA6u || id == 0x00002CA7u;
}

bool parse_finite_float(std::string_view sv, float& out) {
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
  if (sv.empty()) return false;
  std::string tmp(sv);
  char* end = nullptr;
  const float v = std::strtof(tmp.c_str(), &end);
  if (end == tmp.c_str() || !std::isfinite(v) || std::fabs(v) > 1e5f) return false;
  out = v;
  return true;
}

// Extracts a named attribute from an XML opening tag slice (case-insensitive).
bool xml_attr_float(std::string_view tag_body, std::string_view attr_name, float& out) {
  const std::string low_body = lower(std::string(tag_body));
  const std::string low_attr = lower(std::string(attr_name));
  size_t pos = 0;
  while ((pos = low_body.find(low_attr, pos)) != std::string::npos) {
    const bool start_ok = (pos == 0) || std::isspace(static_cast<unsigned char>(low_body[pos - 1]));
    size_t after = pos + low_attr.size();
    while (after < low_body.size() && std::isspace(static_cast<unsigned char>(low_body[after]))) ++after;
    if (start_ok && after < low_body.size() && low_body[after] == '=') {
      ++after;
      while (after < low_body.size() && std::isspace(static_cast<unsigned char>(low_body[after]))) ++after;
      if (after < tag_body.size() && (tag_body[after] == '"' || tag_body[after] == '\'')) {
        const char q = tag_body[after++];
        const size_t end_q = tag_body.find(q, after);
        if (end_q != std::string_view::npos) {
          return parse_finite_float(tag_body.substr(after, end_q - after), out);
        }
      }
    }
    pos += low_attr.size();
  }
  return false;
}

// Finds the opening tag body and optional inner content for the first matching XML element (case-insensitive).
bool find_xml_element(std::string_view xml, std::string_view elem_name,
                      std::string_view& out_tag_body, std::string_view& out_inner) {
  const std::string low_xml = lower(std::string(xml));
  const std::string needle = "<" + lower(std::string(elem_name));
  size_t pos = 0;
  while ((pos = low_xml.find(needle, pos)) != std::string::npos) {
    const size_t after = pos + needle.size();
    if (after < low_xml.size() &&
        (std::isspace(static_cast<unsigned char>(low_xml[after])) ||
         low_xml[after] == '>' || low_xml[after] == '/')) {
      const size_t gt = low_xml.find('>', after);
      if (gt == std::string::npos) return false;
      const bool self_closing = (gt > pos && low_xml[gt - 1] == '/');
      const size_t body_end = self_closing ? (gt - 1) : gt;
      out_tag_body = xml.substr(after, body_end - after);
      out_inner = {};
      if (!self_closing) {
        const std::string close_tag = "</" + lower(std::string(elem_name)) + ">";
        const size_t close_pos = low_xml.find(close_tag, gt + 1);
        if (close_pos != std::string::npos) {
          out_inner = xml.substr(gt + 1, close_pos - (gt + 1));
        }
      }
      return true;
    }
    pos = after;
  }
  return false;
}

}  // namespace

void WorldLodFilter::add(const std::string& family, int lod, const std::array<float, 3>& box_min,
                         const std::array<float, 3>& box_max) {
  if (lod < 0) return;
  by_family_[family].push_back({lod, box_min, box_max});
}

bool WorldLodFilter::suppressed(const std::string& family, int lod, const std::array<float, 3>& box_min,
                                const std::array<float, 3>& box_max, float max_gap) const {
  if (lod < 0) return false;
  const auto it = by_family_.find(family);
  if (it == by_family_.end()) return false;
  const float gap2 = max_gap * max_gap;
  for (const auto& e : it->second) {
    if (e.lod >= lod) continue;
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
      const float g = std::max({0.0f, box_min[size_t(i)] - e.box_max[size_t(i)],
                                e.box_min[size_t(i)] - box_max[size_t(i)]});
      d2 += g * g;
    }
    if (d2 <= gap2) return true;
  }
  return false;
}

bool prop_lod_degraded(const std::array<float, 3>& near_min, const std::array<float, 3>& near_max,
                       size_t near_objects, const std::array<float, 3>& cand_min,
                       const std::array<float, 3>& cand_max, size_t cand_objects) {
  if (cand_objects < near_objects) return true;
  const float near_ext = box_max_extent(near_min, near_max);
  const float cand_ext = box_max_extent(cand_min, cand_max);
  return (near_ext - cand_ext) > 2.0f && cand_ext < near_ext * 0.85f;
}

bool TrackMaterialSettings::load_xml(const std::string& xml_text) {
  if (xml_text.empty()) return false;
  // Strip XML comments so commented-out tags are never parsed.
  std::string clean;
  clean.reserve(xml_text.size());
  for (size_t i = 0; i < xml_text.size();) {
    if (i + 3 < xml_text.size() && xml_text.compare(i, 4, "<!--") == 0) {
      const size_t end = xml_text.find("-->", i + 4);
      if (end == std::string::npos) break;
      i = end + 3;
    } else {
      clean.push_back(xml_text[i++]);
    }
  }

  auto try_any_attr = [](std::string_view tag_body, std::initializer_list<const char*> names, float& dst) -> bool {
    for (const char* n : names) {
      if (xml_attr_float(tag_body, n, dst)) return true;
    }
    return false;
  };
  auto try_child_value = [](std::string_view inner, std::initializer_list<const char*> names, float& dst) -> bool {
    if (inner.empty()) return false;
    for (const char* n : names) {
      std::string_view cb, ci;
      if (find_xml_element(inner, n, cb, ci)) {
        if (xml_attr_float(cb, "value", dst) || xml_attr_float(cb, "val", dst) || parse_finite_float(ci, dst))
          return true;
      }
    }
    return false;
  };

  bool matched_any = false;
  std::string_view tag_body, inner;
  if (find_xml_element(clean, "RoadSpecular", tag_body, inner)) {
    matched_any = true;
    float v = 0.0f;
    if (try_any_attr(tag_body, {"RoadSpec", "RoadSpecular", "Specular", "Intensity", "Scale", "value"}, v) ||
        try_child_value(inner, {"RoadSpec", "RoadSpecular", "Specular", "Intensity", "Scale"}, v)) {
      road_specular_scale = std::clamp(v, 0.0f, 4.0f);
    }
    if (try_any_attr(tag_body, {"RoadGlossiness", "Glossiness", "Power", "Exponent"}, v) ||
        try_child_value(inner, {"RoadGlossiness", "Glossiness", "Power", "Exponent"}, v)) {
      road_glossiness = std::clamp(v, 4.0f, 256.0f);
    }
    if (try_any_attr(tag_body, {"RoadFresnel", "Fresnel"}, v) ||
        try_child_value(inner, {"RoadFresnel", "Fresnel"}, v)) {
      road_fresnel = std::clamp(v, 0.0f, 1.0f);
    }
    if (try_any_attr(tag_body, {"RoadSkid", "Skid"}, v) ||
        try_child_value(inner, {"RoadSkid", "Skid"}, v)) {
      road_skid_strength = std::clamp(v, 0.0f, 4.0f);
    }
    if (try_any_attr(tag_body, {"RoadSkid2", "Skid2"}, v) ||
        try_child_value(inner, {"RoadSkid2", "Skid2"}, v)) {
      road_skid2_strength = std::clamp(v, 0.0f, 4.0f);
    }
  }
  if (find_xml_element(clean, "RoadGlossiness", tag_body, inner)) {
    matched_any = true;
    float v = 0.0f;
    if (xml_attr_float(tag_body, "value", v) || parse_finite_float(inner, v)) {
      road_glossiness = std::clamp(v, 4.0f, 256.0f);
    }
  }
  if (find_xml_element(clean, "TrackLightMapParams", tag_body, inner)) {
    matched_any = true;
    float v = 0.0f;
    if (try_any_attr(tag_body, {"Scale", "Intensity", "Gain", "Multiplier", "NightScale", "LightMapScale", "value"}, v) ||
        try_child_value(inner, {"Scale", "Intensity", "Gain", "Multiplier", "NightScale", "LightMapScale"}, v)) {
      lightmap_scale = std::clamp(v, 0.0f, 6.0f);
    }
    if (try_any_attr(tag_body, {"Bias", "Offset", "Ambient"}, v) ||
        try_child_value(inner, {"Bias", "Offset", "Ambient"}, v)) {
      lightmap_bias = std::clamp(v, 0.0f, 0.5f);
    }
    if (try_any_attr(tag_body, {"AOFloor", "MinAO", "Min", "DarkFloor"}, v) ||
        try_child_value(inner, {"AOFloor", "MinAO", "Min", "DarkFloor"}, v)) {
      lightmap_ao_floor = std::clamp(v, 0.0f, 0.5f);
    }
  }
  loaded = matched_any;
  return matched_any;
}

bool TrackMaterialSettings::load_file(const fs::path& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  return load_xml(ss.str());
}

ResolvedMaterialSlots resolve_effect_material(
    const std::string& effect,
    const std::array<uint32_t, 8>& slot_records,
    const std::array<uint32_t, 8>& file_slot_records,
    const std::vector<std::array<float, 4>>& pixel_constants,
    const TrackMaterialSettings& track_settings,
    uint32_t albedo_tex_id) {
  ResolvedMaterialSlots out;
  MeshMaterial& mm = out.material;
  mm.effect = effect;
  mm.blend = effect_blend(effect);
  mm.albedo = slot_records[0];

  auto constant = [&](size_t i) -> std::array<float, 4> {
    return i < pixel_constants.size() ? pixel_constants[i] : std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
  };
  auto starts = [&](const char* prefix) { return mm.effect.rfind(prefix, 0) == 0; };
  auto has_tok = [&](const char* tok) { return mm.effect.find(tok) != std::string::npos; };

  if (is_water_effect(mm.effect)) {
    mm.albedo = kNoTexture;  // slot 0 on LAKE_* is a cube map, not a 2D diffuse
    mm.is_water = 1;
    mm.normal_map = file_slot_records[1];  // NormalMap A (only when file-backed)
    mm.layer_b = file_slot_records[2];     // NormalMap B / foam map (only when file-backed)
  } else if (starts("ADD_")) {
    // Waterfall / foam additive ribbons (e.g. ADD_DIFF_OPAC_RGBA): tag kVertexBlend (and bind
    // optional opacity map from slot 1) to distinguish animated foam from static DIFF_GLOW_* cards.
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = file_slot_records[1];
  }
  if ((has_tok("ANIM_FLAG") || has_tok("FLAG") || has_tok("BUNTING")) && !has_tok("FLAGPOLE")) {
    mm.anim_flag = kAnimFlagCloth;
  } else if ((starts("TREE_") || starts("DIFF_TREEBEND")) && !has_tok("NOANIM")) {
    mm.anim_flag = kAnimTreeSway;
  }
  if (has_tok("COUNTDOWN")) {
    // Overhead race gantry 8-row LED countdown display (0:05..0:01, GO, Horizon Festival TV).
    mm.anim_flag = kAnimCountdownLed;
    mm.blend = Blend::kOpaque;
    mm.layer_b = file_slot_records[1];
    const float mask_rep = (pixel_constants.size() > 1 && std::isfinite(pixel_constants[1][0]) &&
                            pixel_constants[1][0] > 1.0f)
                               ? std::clamp(pixel_constants[1][0], 4.0f, 128.0f)
                               : 24.0f;
    mm.tiling = {1.0f, 1.0f, mask_rep, 1.0f};
  } else if (has_tok("FLIPBOOK")) {
    // 8x2 animated LED billboard / festival TV flipbook display.
    mm.anim_flag = kAnimFlipbookLed;
    mm.blend = Blend::kOpaque;
    mm.layer_b = file_slot_records[1];
    const float mask_rep = (pixel_constants.size() > 1 && std::isfinite(pixel_constants[1][0]) &&
                            pixel_constants[1][0] > 1.0f)
                               ? std::clamp(pixel_constants[1][0], 4.0f, 128.0f)
                               : 20.0f;
    mm.tiling = {1.0f, 1.0f, mask_rep, 2.0f};
  }
  if ((mm.albedo != kNoTexture && albedo_tex_id == kGrassTextureId) || has_tok("GRASS")) {
    mm.is_grass = 1;
  }

  const bool vblend = starts("H_VBLND");
  const bool vblend_opac = vblend && has_tok("_OPAC");
  const bool decal = starts("H_VBLND_DECAL") || vblend_opac;
  const bool blnd3 = starts("H_BLND3");
  const bool splat = starts("H_BLND2") || blnd3;
  const bool road = starts("H_ROAD");
  const bool prop_diff = starts("H_DIFF");
  const bool has_norm = has_tok("_NORM");
  const bool has_ao = has_tok("_AO");
  const bool has_lm = mm.effect.ends_with("_LM");
  const bool has_emis = has_tok("EMIS");
  const bool has_spec = has_tok("_SPEC");
  const bool has_noise = has_tok("_NOISE");
  const bool has_modulate = has_tok("_MODULATE");
  const bool has_mask = has_tok("_MASK");
  const bool has_refl = has_tok("_REFL");

  out.vblend_opac = vblend_opac;
  // Only pre-crush 2-layer FH1 vblend weights; skip H_VBLND3_*_SUMO and zero/missing c4.x.
  if (vblend && !starts("H_VBLND3") && !has_mask && !has_noise && !vblend_opac && pixel_constants.size() > 4 &&
      std::isfinite(constant(4)[0]) && constant(4)[0] > 1e-4f) {
    out.weight_gain = constant(4)[0];
  } else if (vblend_opac && !has_mask) {
    out.weight_gain = (pixel_constants.size() > 4 && std::isfinite(constant(4)[0])) ? constant(4)[0] : 1.0f;
  }
  if ((vblend && !decal) || splat || starts("H_BLND1")) mm.tiling = constant(0);

  if (road) {
    mm.is_road = kRoadSurface;
    if (!pixel_constants.empty()) {
      auto c0 = constant(0);
      for (float& v : c0)
        if (std::fabs(v) < 1e-4f || !std::isfinite(v)) v = 1.0f;
      mm.tiling = c0;
    }
    const bool road_diff3 = has_tok("DIFF3");
    const bool road_diff2 = has_tok("DIFF2");
    if (road_diff2 || road_diff3) {
      const uint32_t lb = file_slot_records[1];
      if (lb != kNoTexture) {
        mm.layers = Layers::kVertexBlend;
        mm.layer_b = lb;
        if (road_diff3) {
          const uint32_t lc = file_slot_records[5];
          if (lc != kNoTexture) {
            mm.layer_c = lc;
            const auto c1 = constant(1);
            const float cx = (std::fabs(c1[0]) > 1e-4f && std::isfinite(c1[0])) ? c1[0] : mm.tiling[2];
            const float cy = (std::fabs(c1[1]) > 1e-4f && std::isfinite(c1[1])) ? c1[1] : mm.tiling[3];
            mm.tiling_c = {cx, cy};
          }
        }
      }
    }
    // H_ROAD Noise (slot 2) provides organic blend breakup & specular variation (sampled in
    // world_frag at macro UV0 scale, never scaling Modulate's UV1 channel).
    if (has_noise) {
      const uint32_t noise_tex = file_slot_records[2];
      if (noise_tex != kNoTexture) {
        mm.splat = noise_tex;
        mm.is_road |= kRoadNoise;
      }
    }
    // H_ROAD Modulate (slot 6) provides macro wear / lane / shoulder albedo & gloss modulation
    // on unscaled authored UV1 (never multiplied by Noise c1.zw!).
    if (has_modulate) {
      const uint32_t mod_tex = file_slot_records[6];
      if (mod_tex != kNoTexture) {
        mm.spec_map = mod_tex;
        mm.is_road |= kRoadModulate;
        out.splat_uv = 1;
        out.splat_tiling = {1.0f, 1.0f};
      }
    }
    // Pass TrackSettings.xml RoadSpecular scale & RoadGlossiness into the road shader.
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  }

  if (decal) {
    mm.layers = Layers::kVertexFade;
    out.decal_fade = true;
    // H_VBLND_DECAL*_NOISE*: Noise_Sampler in slot 2, tiled by c1.zw, modulated by c4.xy.
    if (has_noise) {
      mm.splat = file_slot_records[2];
      const auto c1 = constant(1);
      const float nx = (std::fabs(c1[2]) > 1e-4f && std::isfinite(c1[2])) ? c1[2] : 1.0f;
      const float ny = (std::fabs(c1[3]) > 1e-4f && std::isfinite(c1[3])) ? c1[3] : 1.0f;
      mm.tiling = {1.0f, 1.0f, nx, ny};
      if (pixel_constants.size() > 4) {
        const auto c4 = constant(4);
        mm.decal_noise_c4 = {c4[0], std::max(std::fabs(c4[1]), 0.01f)};
      }
    } else if (has_mask) {
      // H_VBLND_DECAL*_MASK*: decal alpha mask texture (slot 2, fallback slot 1),
      // signaled to world_frag.glsl via negative decal_noise_c4.y.
      uint32_t mask_tex = file_slot_records[2];
      if (mask_tex == kNoTexture) mask_tex = file_slot_records[1];
      if (mask_tex != kNoTexture) {
        mm.splat = mask_tex;
        mm.material_flags |= kMatFlagDecalMask;
        const auto c0 = constant(0);
        const auto c1 = constant(1);
        const float ax = (!pixel_constants.empty() && std::fabs(c0[0]) > 1e-4f && std::isfinite(c0[0])) ? c0[0] : 1.0f;
        const float ay = (!pixel_constants.empty() && std::fabs(c0[1]) > 1e-4f && std::isfinite(c0[1])) ? c0[1] : 1.0f;
        const float mx = (pixel_constants.size() > 1 && std::fabs(c1[2]) > 1e-4f && std::isfinite(c1[2])) ? c1[2] : 1.0f;
        const float my = (pixel_constants.size() > 1 && std::fabs(c1[3]) > 1e-4f && std::isfinite(c1[3])) ? c1[3] : 1.0f;
        mm.tiling = {ax, ay, mx, my};
        if (pixel_constants.size() > 4) {
          const auto c4 = constant(4);
          if (std::isfinite(c4[0]) && std::isfinite(c4[1]) && std::fabs(c4[1]) > 0.01f) {
            mm.decal_noise_c4 = {c4[0], std::fabs(c4[1])};
          } else {
            mm.decal_noise_c4 = {1.0f, -1.0f};
          }
        } else {
          mm.decal_noise_c4 = {1.0f, -1.0f};
        }
      }
    }
  }

  if (vblend && !decal && has_tok("_OVLY")) {
    // H_VBLND_NORM*_OVLY_MASK (Horizon Outpost & mountain apron roads): 3-layer road blend
    // with Noise (slot 2), Blend_C (slot 5), and UV1 Modulate (slot 6).
    mm.is_road = kRoadSurface;
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = file_slot_records[1] != kNoTexture ? file_slot_records[1] : slot_records[1];
    if (file_slot_records[5] != kNoTexture) {
      mm.layer_c = file_slot_records[5];
      const auto c1 = constant(1);
      const float cx = (std::fabs(c1[0]) > 1e-4f && std::isfinite(c1[0])) ? c1[0] : mm.tiling[2];
      const float cy = (std::fabs(c1[1]) > 1e-4f && std::isfinite(c1[1])) ? c1[1] : mm.tiling[3];
      mm.tiling_c = {cx, cy};
    }
    if (file_slot_records[2] != kNoTexture) {
      mm.splat = file_slot_records[2];
      mm.is_road |= kRoadNoise;
    }
    if (file_slot_records[6] != kNoTexture) {
      mm.spec_map = file_slot_records[6];
      mm.is_road |= kRoadModulate;
      out.splat_uv = 1;
      out.splat_tiling = {1.0f, 1.0f};
    }
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  } else if (vblend && !decal) {
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = slot_records[1];
  } else if (splat) {
    mm.layers = Layers::kSplat;
    mm.layer_b = slot_records[1];
    mm.splat = slot_records[2];
    out.splat_uv = 1;
    out.splat_tiling = {constant(1)[2], constant(1)[3]};
    if (blnd3) {
      mm.layer_c = file_slot_records[5];
      mm.tiling_c = {constant(1)[0], constant(1)[1]};
    }
  }

  if (has_norm && !mm.is_water) {
    mm.normal_map = (prop_diff || starts("ANIM_FLAG_")) ? file_slot_records[1] : file_slot_records[3];
  }

  // Restore authored AO on all _AO effects including H_VBLND_*_AO* (file_slot_records already
  // filters out type-1 all-white MIDDIST stubs so hills remain un-darkened while near terrain &
  // architecture receive full authored AO).
  if (has_ao) {
    if (road && has_tok("DIFF3") && has_modulate) {
      mm.ao_map = file_slot_records[4];
    } else if (blnd3 || (road && has_tok("DIFF3"))) {
      // H_BLND3* and H_ROAD_DIFF3* (without MODULATE) put Blend_C in slot 5 and AO in slot 6.
      mm.ao_map = file_slot_records[6];
    } else {
      mm.ao_map = file_slot_records[5];
    }
  }

  if (has_lm) {
    mm.light_map = file_slot_records[7];
    if (pixel_constants.size() > 3) mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
    // Always preserve TrackLightMapParams in dedicated fields so combined _LM + _REFL or
    // H_ROAD_DIFF3*_LM materials never lose lightmap_scale or ao_floor.
    mm.lightmap_scale = track_settings.lightmap_scale;
    mm.lightmap_ao_floor = track_settings.lightmap_ao_floor;
    mm.material_flags |= kMatFlagHasLmParams;
    if (!road && !decal && mm.layer_c == kNoTexture) {
      mm.decal_noise_c4 = {track_settings.lightmap_scale, track_settings.lightmap_ao_floor};
    }
  }
  // Reflective world/prop effects (H_DIFF_SPEC_REFL_*, e.g. Horizon Festival hub arches):
  // store authored cubemap reflection strength explicitly in refl_strength + kMatFlagRefl
  // (and keep legacy negative decal_noise_c4[1] for existing shader/test paths).
  if (has_refl && !mm.is_water && !starts("H_INT_")) {
    const float raw_refl = (pixel_constants.size() > 2 && std::isfinite(pixel_constants[2][0]) &&
                            pixel_constants[2][0] > 0.01f)
                               ? pixel_constants[2][0]
                               : 1.0f;
    mm.refl_strength = std::clamp(raw_refl, 0.15f, 4.0f);
    mm.material_flags |= kMatFlagRefl;
    if (!road && !decal && mm.layer_c == kNoTexture) {
      mm.decal_noise_c4 = {track_settings.lightmap_scale, -mm.refl_strength};
    }
  }
  // The hub rooms' interior effects (H_INT_*, uiautoshow / uiworkshop /
  // uipaintshop; Q222, decoded from their pixel shaders): c0.xy tiles the
  // diffuse, c0.z scales it and c2.x the cube reflection; NormalMap is
  // slot 1. H_INT_ROAD_DIFF2 (the paint shop's floor) blends Blend_A and
  // Blend_B by vertex colour, tiled by c0. world_frag.glsl's interior
  // branch reads (c0.z, c2.x) from decal_noise_c4.
  if (starts("H_INT_")) {
    mm.material_flags |= kMatFlagInterior;
    const auto c0 = constant(0);
    auto tile = [](float v) { return (std::isfinite(v) && std::fabs(v) > 1e-4f) ? v : 1.0f; };
    if (has_tok("_ROAD_")) {
      mm.tiling = {tile(c0[0]), tile(c0[1]), tile(c0[2]), tile(c0[3])};
      if (has_tok("DIFF2") && file_slot_records[1] != kNoTexture) {
        mm.layers = Layers::kVertexBlend;
        mm.layer_b = file_slot_records[1];
      }
      mm.decal_noise_c4 = {1.0f, 0.0f};
    } else {
      mm.tiling = {tile(c0[0]), tile(c0[1]), 1.0f, 1.0f};
      const float diffuse = std::isfinite(c0[2]) ? std::max(c0[2], 0.0f) : 1.0f;
      const float reflect = std::isfinite(constant(2)[0]) ? std::max(constant(2)[0], 0.0f) : 0.0f;
      mm.decal_noise_c4 = {diffuse, has_lm ? reflect : 0.0f};
      if (has_norm) mm.normal_map = file_slot_records[1];
      // A Light_Map that is a stub record (no file; the paint booth's door
      // glass, whose c0.z of 0 leaves it black anyway) takes the AO map,
      // so the draw keeps the interior light (ours).
      if (has_lm && mm.light_map == kNoTexture && mm.ao_map != kNoTexture) mm.light_map = mm.ao_map;
    }
  }
  if (has_emis) {
    // Staggered dusk/dawn EmissiveMapSampler (slot 3 on prop emissive shaders, SKY_AND_TOD §6.2).
    // Preserve BOTH Light_Map (slot 7 -> light_map) and EmissiveMapSampler (slot 3 -> layer_c)
    // on dual _EMIS + _LM building props so night light spill and staggered lit windows both render.
    const uint32_t em = file_slot_records[3];
    if (em != kNoTexture) {
      if (mm.light_map == kNoTexture) {
        mm.light_map = em;
        mm.is_emissive_map = kEmissiveOnly;
      } else if (mm.layer_c == kNoTexture) {
        mm.layer_c = em;
        mm.is_emissive_map = kEmissiveDualLm;
      }
      if (pixel_constants.size() > 3) mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
    }
  }

  // Bind SpecularMap across both prop (H_DIFF_*_SPEC*) and non-prop world materials
  // (H_VBLND*_SPEC*, H_BLND*_SPEC*, H_ROAD*_SPEC*), never overwriting H_ROAD Modulate or AO.
  const bool slot4_is_ao = (road && has_tok("DIFF3") && has_modulate);
  if (has_spec && mm.spec_map == kNoTexture && !mm.is_water) {
    uint32_t sp = slot4_is_ao ? kNoTexture : file_slot_records[4];
    if (sp == kNoTexture && starts("H_BLND1") && !has_norm && !has_tok("_REFL")) {
      const uint32_t cand = file_slot_records[1];
      if (cand != kNoTexture && cand != mm.ao_map && cand != mm.normal_map) sp = cand;
    }
    mm.spec_map = sp;
  } else if (has_tok("_NORM2") && !has_spec && !slot4_is_ao && mm.spec_map == kNoTexture && !mm.is_water &&
             mm.layer_b != kNoTexture) {
    // Multi-layer _NORM2 road/terrain effects (H_ROAD_DIFF2/3_NORM2*, H_BLND2/3_NORM2*, H_VBLND_NORM2*)
    // store Layer B's DXN/BC5 normal map in RMB slot 4; carry it in spec_map for Layer B normal blending.
    const uint32_t nb = file_slot_records[4];
    if (nb != kNoTexture && nb != mm.ao_map && nb != mm.normal_map) {
      mm.spec_map = nb;
      mm.material_flags |= kMatFlagSpecIsNormB;
    }
  }

  return out;
}

const char* surface_name(Surface s) {
  switch (s) {
    case Surface::kRoad: return "road";
    case Surface::kTerrain: return "terrain";
    case Surface::kWater: return "water";
    case Surface::kOther: return "other";
    case Surface::kProp: return "prop";
  }
  return "?";
}

bool skipped_object(const std::string& object) {
  const std::string o = lower(object);
  return has(o, "terr_cube") || has(o, "terrcube") || has(o, "uberlod") || has(o, "middist") ||
         has(o, "occluder") || has(o, "underground") || has(o, "_cage") || has(o, "shadowmountain") ||
         has(o, "shadowproxy") || has(o, "shadowcaster") || has(o, "shadow_caster") || has(o, "shadow_lod") ||
         has(o, "shdw_") || has(o, "terrainshadow") || has(o, "shadow_terrain") || has(o, "shadowbox") ||
         has(o, "foothills_grass");
}

// The far ring's level of an object: 1 MIDDIST, 2 UberLOD, 0 neither.
// TERR_CUBE / TERRCUBE objects are not scenery (ours: road and diffuse effects
// over the terrain's footprint, by their name the cube maps' stand-ins).
uint8_t far_level(const std::string& object, const std::vector<std::string>& effects) {
  const std::string o = lower(object);
  if (has(o, "terr_cube") || has(o, "terrcube") || has(o, "occluder") || has(o, "cage") ||
      has(o, "underground") || has(o, "shadowmountain") || has(o, "shadowproxy") || has(o, "shadowcaster") ||
      has(o, "shadow_caster") || has(o, "shadow_lod") || has(o, "shdw_") || has(o, "terrainshadow") ||
      has(o, "shadow_terrain") || has(o, "shadowbox"))
    return 0;
  if (has(o, "uberlod")) return 2;
  if (!effects.empty()) {
    // Do not misclassify explicit near cliff/rock/canyon/road/wall meshes as UberLOD.
    const bool near_feature =
        !has(o, "middist") &&
        (has(o, "cliff") || has(o, "rock") || has(o, "canyon") || has(o, "road") || has(o, "wall"));
    if (!near_feature) {
      bool all_blnd1_spec = true;
      for (const auto& e : effects) {
        if (e != "H_BLND1_SPEC") {
          all_blnd1_spec = false;
          break;
        }
      }
      if (all_blnd1_spec) return 2;
    }
  }
  if (has(o, "middist")) return 1;
  return 0;
}

GroundCover::GroundCover(double x, double z, double half_width, double cell)
    : x0_(x - half_width), z0_(z - half_width), cell_(cell > 0 ? cell : 1),
      side_(std::max(1, int(std::ceil(2 * half_width / (cell > 0 ? cell : 1))))) {
  const size_t n = size_t(side_) * size_t(side_);
  covered_.assign(n, 0);
  max_y_.assign(n, -1e30f);
}

long GroundCover::cell_of(double x, double z) const {
  const double i = std::floor((x - x0_) / cell_), j = std::floor((z - z0_) / cell_);
  if (i < 0 || j < 0 || i >= side_ || j >= side_) return -1;
  return long(j) * side_ + long(i);
}

bool GroundCover::covered(double x, double z) const {
  const long c = cell_of(x, z);
  return c < 0 || covered_[size_t(c)] != 0;
}

bool GroundCover::covered_road(double x, double z) const {
  const long c = cell_of(x, z);
  return c >= 0 && covered_[size_t(c)] >= 2;
}

bool GroundCover::covered_at(double x, double y, double z, double margin) const {
  const long c = cell_of(x, z);
  if (c < 0) return true;
  if (covered_[size_t(c)] == 0) return false;
  // Road cells unconditionally block far-terrain hole filling at any height so
  // coarse MIDDIST/UberLOD slabs never float above roads across open sky.
  if (covered_[size_t(c)] >= 2) return true;
  return y <= double(max_y_[size_t(c)]) + margin;
}

bool GroundCover::covered_at_neighborhood(double x, double y, double z, double margin) const {
  const long c = cell_of(x, z);
  if (c < 0) return true;
  if (covered_[size_t(c)] == 0) return false;
  if (covered_[size_t(c)] >= 2) return true;
  const int ci = int(c % side_);
  const int cj = int(c / side_);
  float best_y = max_y_[size_t(c)];
  for (int dj = -1; dj <= 1; ++dj) {
    const int nj = cj + dj;
    if (nj < 0 || nj >= side_) continue;
    for (int di = -1; di <= 1; ++di) {
      const int ni = ci + di;
      if (ni < 0 || ni >= side_) continue;
      const size_t nidx = size_t(nj) * size_t(side_) + size_t(ni);
      if (covered_[nidx] != 0 && max_y_[nidx] > best_y) best_y = max_y_[nidx];
    }
  }
  return y <= double(best_y) + margin;
}

void GroundCover::add(const std::array<float, 3>& a, const std::array<float, 3>& b, const std::array<float, 3>& c,
                      bool road) {
  const double d = (double(b[2]) - c[2]) * (double(a[0]) - c[0]) + (double(c[0]) - b[0]) * (double(a[2]) - c[2]);
  if (std::fabs(d) < 1e-9) return;  // edge-on (armco, poles): no footprint
  const uint8_t mark = road ? 2u : 1u;
  auto stamp = [&](double px, float py, double pz) {
    const long cc = cell_of(px, pz);
    if (cc < 0) return;
    const size_t idx = size_t(cc);
    if (mark > covered_[idx]) covered_[idx] = mark;
    if (py > max_y_[idx]) max_y_[idx] = py;
  };
  const double x_lo = std::min({a[0], b[0], c[0]}), x_hi = std::max({a[0], b[0], c[0]});
  const double z_lo = std::min({a[2], b[2], c[2]}), z_hi = std::max({a[2], b[2], c[2]});
  const int i0 = std::max(0, int(std::ceil((x_lo - x0_) / cell_ - 0.5)));
  const int i1 = std::min(side_ - 1, int(std::floor((x_hi - x0_) / cell_ - 0.5)));
  const int j0 = std::max(0, int(std::ceil((z_lo - z0_) / cell_ - 0.5)));
  const int j1 = std::min(side_ - 1, int(std::floor((z_hi - z0_) / cell_ - 0.5)));
  bool any = false;
  for (int j = j0; j <= j1; ++j)
    for (int i = i0; i <= i1; ++i) {
      const double px = x0_ + (i + 0.5) * cell_, pz = z0_ + (j + 0.5) * cell_;
      const double l1 = ((double(b[2]) - c[2]) * (px - c[0]) + (double(c[0]) - b[0]) * (pz - c[2])) / d;
      const double l2 = ((double(c[2]) - a[2]) * (px - c[0]) + (double(a[0]) - c[0]) * (pz - c[2])) / d;
      const double l3 = 1.0 - l1 - l2;
      if (l1 < 0 || l2 < 0 || l3 < 0) continue;
      const size_t idx = size_t(j) * size_t(side_) + size_t(i);
      const float py = float(l1 * a[1] + l2 * b[1] + l3 * c[1]);
      if (mark > covered_[idx]) covered_[idx] = mark;
      if (py > max_y_[idx]) max_y_[idx] = py;
      any = true;
    }
  // Stamp vertices and edge midpoints pulled slightly (1%) toward the centroid so steep
  // near-vertical cliff triangles record their true upper elevation in their own cell
  // without ever spilling across an exact cell boundary into an adjacent uncovered cell.
  const double cx = (double(a[0]) + b[0] + c[0]) / 3.0;
  const double cz = (double(a[2]) + b[2] + c[2]) / 3.0;
  auto stamp_inward = [&](double px, float py, double pz) {
    stamp(px + (cx - px) * 0.01, py, pz + (cz - pz) * 0.01);
  };
  stamp_inward(a[0], a[1], a[2]);
  stamp_inward(b[0], b[1], b[2]);
  stamp_inward(c[0], c[1], c[2]);
  stamp_inward(0.5 * (double(a[0]) + b[0]), 0.5f * (a[1] + b[1]), 0.5 * (double(a[2]) + b[2]));
  stamp_inward(0.5 * (double(b[0]) + c[0]), 0.5f * (b[1] + c[1]), 0.5 * (double(b[2]) + c[2]));
  stamp_inward(0.5 * (double(c[0]) + a[0]), 0.5f * (c[1] + a[1]), 0.5 * (double(c[2]) + a[2]));
  if (!any) {
    stamp(cx, std::max({a[1], b[1], c[1]}), cz);
  }
}

std::array<std::array<double, 2>, 7> footprint_samples(const std::array<float, 3>& a, const std::array<float, 3>& b,
                                                       const std::array<float, 3>& c) {
  auto mid = [](const std::array<float, 3>& p, const std::array<float, 3>& q) {
    return std::array<double, 2>{(double(p[0]) + q[0]) / 2, (double(p[2]) + q[2]) / 2};
  };
  return {{{a[0], a[2]},
           {b[0], b[2]},
           {c[0], c[2]},
           mid(a, b),
           mid(b, c),
           mid(c, a),
           {(double(a[0]) + b[0] + c[0]) / 3, (double(a[2]) + b[2] + c[2]) / 3}}};
}

std::array<std::array<double, 3>, 7> footprint_samples_3d(const std::array<float, 3>& a, const std::array<float, 3>& b,
                                                          const std::array<float, 3>& c) {
  auto mid = [](const std::array<float, 3>& p, const std::array<float, 3>& q) {
    return std::array<double, 3>{(double(p[0]) + q[0]) / 2, (double(p[1]) + q[1]) / 2, (double(p[2]) + q[2]) / 2};
  };
  return {{{a[0], a[1], a[2]},
           {b[0], b[1], b[2]},
           {c[0], c[1], c[2]},
           mid(a, b),
           mid(b, c),
           mid(c, a),
           {(double(a[0]) + b[0] + c[0]) / 3, (double(a[1]) + b[1] + c[1]) / 3, (double(a[2]) + b[2] + c[2]) / 3}}};
}

namespace {

// An object's effect per submesh (upper case); empty without the model's
// materials (parse_render_materials) or with a submesh that has none.
std::vector<std::string> object_effects(const fh1::RenderModel& model, const fh1::RmbObject& o) {
  std::vector<std::string> effects;
  for (const auto& s : o.submeshes) {
    if (s.material_index >= model.materials.size()) return {};
    const uint32_t e = model.materials[s.material_index].effect;
    if (e >= model.effects.size()) return {};
    effects.push_back(model.effects[e]);
  }
  return effects;
}

}  // namespace

bool skipped_material(const std::string& material) {
  const std::string m = lower(material);
  return m == "occluder" || m == "underground" || m == "crowdterr";
}

bool ground_object(const std::string& object) {
  const std::string o = lower(object);
  for (const char* part : {"armco", "barrier", "railing", "cable", "tether", "gate", "fence", "wall", "truck",
                           "flag", "banner", "sign", "pole"})
    if (has(o, part)) return false;
  return true;
}

namespace {

bool is_foliage_material_name(const std::string& material) {
  const std::string m = lower(material);
  return has(m, "grass_tuft") || has(m, "grasstuft") || has(m, "foliage") ||
         has(m, "bush") || has(m, "shrub") || has(m, "weed");
}

}  // namespace

Surface classify(const std::string& object, const std::string& material) {
  const std::string o = lower(object);
  if (has(o, "river") || has(o, "water") || has(o, "lake")) return Surface::kWater;
  if (has(o, "_road") || has(o, "road_")) return Surface::kRoad;
  if (has(o, "terr") || has(o, "rocks") || has(o, "patch")) return Surface::kTerrain;
  const std::string m = lower(material);
  if (has(m, "water") || has(m, "river") || has(m, "lake")) return Surface::kWater;
  if (has(m, "road") || has(m, "asphalt") || has(m, "tarmac") || has(m, "concrete") || has(m, "junction") ||
      has(m, "carpark") || has(m, "car_park") || has(m, "parking"))
    return Surface::kRoad;
  if (has(m, "terrain") || has(m, "grass") || has(m, "dirt") || has(m, "gravel") || has(m, "ground") ||
      has(m, "rock") || has(m, "sand") || has(m, "mud") || has(m, "verge"))
    return Surface::kTerrain;
  return Surface::kOther;
}

std::shared_ptr<const SharedBundleMap> shared_bundle_textures(fh1::MemberSource& source) {
  static std::mutex cache_mu;
  static std::unordered_map<std::string, std::weak_ptr<const SharedBundleMap>> cache;

  std::error_code ec;
  const fs::path norm = fs::weakly_canonical(source.path(), ec);
  const std::string key = lower((ec ? source.path() : norm).string());

  {
    std::lock_guard<std::mutex> lk(cache_mu);
    if (auto it = cache.find(key); it != cache.end()) {
      if (auto sp = it->second.lock()) return sp;
    }
  }

  const auto start = std::chrono::steady_clock::now();
  const auto names = source.with_suffix(".bundle");
  auto out = std::make_shared<SharedBundleMap>();
  std::mutex map_mu;
  auto process_one = [&](size_t i) {
    thread_local std::vector<uint8_t> data;
    thread_local std::vector<fh1::BundleEntry> entries;
    if (!source.read(names[i], data, nullptr) || !fh1::parse_bundle(data, entries, nullptr)) return;
    std::lock_guard<std::mutex> lk(map_mu);
    for (const auto& e : entries) {
      if (!out->count(e.record)) {
        (*out)[e.record] = {e.width, e.height, e.levels, e.format_word, {e.payload.begin(), e.payload.end()}};
      }
    }
  };
  fh1::parallel_for(names.size(), process_one);
  if (std::getenv("SHIFT_WORLD_DEBUG")) {
    std::fprintf(stderr, "world: %zu bundle textures in %.0f ms\n", out->size(),
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }

  std::lock_guard<std::mutex> lk(cache_mu);
  if (auto it = cache.find(key); it != cache.end()) {
    if (auto sp = it->second.lock()) return sp;
  }
  cache[key] = out;
  return out;
}

struct SpatialGrid2D {
  static constexpr double kCell = 128.0;
  std::unordered_map<int64_t, std::vector<uint32_t>> cells;

  static int64_t key(int32_t cx, int32_t cz) {
    return (int64_t(cx) << 32) ^ uint32_t(cz);
  }
  static int32_t coord(double v) { return int32_t(std::floor(v / kCell)); }

  void clear() { cells.clear(); }
  void insert(double x, double z, uint32_t idx) { cells[key(coord(x), coord(z))].push_back(idx); }

  template <typename Fn>
  void for_each_in_radius(double x, double z, double r, Fn&& fn) const {
    const int32_t x0 = coord(x - r);
    const int32_t x1 = coord(x + r);
    const int32_t z0 = coord(z - r);
    const int32_t z1 = coord(z + r);
    for (int32_t cz = z0; cz <= z1; ++cz) {
      for (int32_t cx = x0; cx <= x1; ++cx) {
        const auto it = cells.find(key(cx, cz));
        if (it == cells.end()) continue;
        for (uint32_t idx : it->second) fn(idx);
      }
    }
  }
};

struct World::Impl {
  fh1::MemberSource source;
  // Shared `.bundle` entries by texture record (WORLD-MATERIALS, Small textures),
  // loaded once on the first bundle-only record and shared with SmashableWorld.
  std::mutex small_mutex;
  std::shared_ptr<const SharedBundleMap> small;
  void read_small() {
    if (small) return;
    small = shared_bundle_textures(source);
  }
  fh1::PvsObjectTable table;
  fh1::PropWorld props;
  std::unique_ptr<fh1::PropModels> prop_models;
  TrackMaterialSettings track_settings;
  bool have_props = false;
  // Per-model PVS main-view visibility state for world-space models:
  //   0 = excluded (unreferenced by .pvsz or only shadow/cubemap-only)
  //   1 = visible on all routes (unrestricted main-view .pvsz reference, or outside table)
  //   2 = route-gated (visible only when route < 0 or matching pvsz_model_routes[idx])
  // Excludes unreferenced authoring/duplicate terrain sheets (e.g. Foothills_Grass_Area*,
  // Foothills_New_1, CrowdTERR, Object176..223), TERRCUBE/shadow-only objects, and
  // route-gated stage barriers from unrelated routes.
  std::vector<uint8_t> pvsz_visible;
  std::unordered_map<uint32_t, std::vector<uint32_t>> pvsz_model_routes;
  bool have_pvsz_visibility = false;

  bool world_model_visible(uint32_t idx, int route) const {
    if (!have_pvsz_visibility || idx >= pvsz_visible.size()) return true;
    const uint8_t vis = pvsz_visible[idx];
    if (vis == 0u) return false;
    if (vis == 1u || route < 0) return true;
    const auto it = pvsz_model_routes.find(idx);
    if (it == pvsz_model_routes.end()) return false;
    for (uint32_t rl : it->second) {
      if (props.shown_on_route(rl, route)) return true;
    }
    return false;
  }
  // Prebuilt lookup from model member number (e.g. coloradoout.01234.rmb.bin -> 1234)
  // to index in World::models_, eliminating per-gather std::map<string, uint32_t> rebuilds.
  std::unordered_map<uint32_t, uint32_t> model_index_by_member;
  // 2D spatial grids (128 m cells) over props.placements (file XZ) and props.trees (game XZ)
  // so World::gather() visits only nearby cells instead of scanning 300k+ records twice.
  SpatialGrid2D prop_grid;
  SpatialGrid2D tree_grid;
};

World::World() : impl_(std::make_unique<Impl>()) {}
World::~World() = default;

size_t World::placement_count() const { return impl_->have_props ? impl_->props.placements.size() : 0; }

const std::vector<fh1::PvsTexture>& World::textures() const { return impl_->table.textures; }

const TrackMaterialSettings& World::track_settings() const { return impl_->track_settings; }

bool World::read_texture(uint32_t record, fh1::WorldTexture& out, std::string* error) {
  if (record >= impl_->table.textures.size()) {
    if (error) *error = "no texture record " + std::to_string(record);
    return false;
  }
  const fh1::PvsTexture& t = impl_->table.textures[record];
  char name[32];
  std::vector<uint8_t> a, b;
  bool exact = false, ok = false;
  if (t.type == fh1::kPvsTextureBix) {
    std::snprintf(name, sizeof name, "_0x%08x.bix", t.id);
    std::string base = name;
    base.insert(base.size() - 4, "_b");
    ok = impl_->source.read(name, a, error) && impl_->source.read(base, b, error) &&
         fh1::decode_bix(a, b, out, error, &exact);
  } else if (t.type == fh1::kPvsTextureCaff) {
    std::snprintf(name, sizeof name, "_0x%08x.bin", t.id);
    ok = impl_->source.read(name, a, error) && fh1::decode_caff(a, out, error, &exact);
  } else {
    // Types 1 and 3: the bundle entry is the only copy.
    std::shared_ptr<const SharedBundleMap> small;
    {
      std::lock_guard<std::mutex> lock(impl_->small_mutex);
      impl_->read_small();
      small = impl_->small;
    }
    const auto it = small->find(record);
    if (it == small->end()) {
      if (error) *error = "texture record " + std::to_string(record) + " is in no bundle";
      return false;
    }
    const auto& s = it->second;
    return fh1::decode_bundle_entry({record, s.width, s.height, s.levels, s.format_word, s.payload}, out, error);
  }
  if (ok && !exact) {
    if (error) *error = std::string(name) + ": sizes do not fit the layout";
    return false;
  }
  return ok;
}

bool is_water_effect(std::string_view effect) {
  if (effect.empty()) return false;
  std::string up;
  up.reserve(effect.size());
  for (char c : effect) up.push_back(char(std::toupper(static_cast<unsigned char>(c))));
  if (up.rfind("LAKE", 0) == 0 || up.find("_LAKE") != std::string::npos) return true;
  if (up.find("RIVER") != std::string::npos || up.find("POND") != std::string::npos) return true;
  if (up.find("WATER") != std::string::npos && up.find("WATERMARK") == std::string::npos) return true;
  return false;
}

bool decal_effect(const std::string& e) {
  if (e.find("DECAL") != std::string::npos || e.find("_BIAS") != std::string::npos) return true;
  return effect_blend(e) == Blend::kAlpha && !is_water_effect(e);
}

Blend effect_blend(const std::string& e) {
  auto starts = [&](const char* prefix) { return e.rfind(prefix, 0) == 0; };
  if (starts("DIFF_GLOW") || starts("ADD_") || starts("LIGHT_POLLUTION")) return Blend::kAdditive;
  if ((starts("H_ROAD") && (e.find("_BLEND") != std::string::npos || e.find("_ALPHA") != std::string::npos)) ||
      starts("H_VBLND_DECAL") || starts("H_DIFF_FADE") || (starts("H_VBLND") && e.find("_OPAC") != std::string::npos) ||
      is_water_effect(e))
    return Blend::kAlpha;
  // Props, trees, curved cloth flags (excluding flagpoles), bunting, and _OPAC cut-outs use alpha-to-coverage.
  if (starts("H_DIFF") || starts("TREE_") || (starts("ANIM_FLAG_") && !starts("ANIM_FLAGPOLE")) ||
      starts("BUNTING_") || e.find("_OPAC") != std::string::npos)
    return Blend::kCoverage;
  return Blend::kOpaque;
}

fs::path ribbon_file(const fs::path& world, const std::string& suffix) {
  auto lower = [](std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  const fs::path ribbon = world / "Ribbon_00";
  const std::string name = (world.has_filename() ? world : world.parent_path()).filename().string();
  const std::string want = lower(name + suffix);
  std::error_code ec;
  for (const auto& f : fs::directory_iterator(ribbon, ec))
    if (lower(f.path().filename().string()) == want) return f.path();
  return ribbon / (name + suffix);
}

std::string model_prefix(const fs::path& world) {
  std::string s = (world.has_filename() ? world : world.parent_path()).filename().string();
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s + "out";
}

bool World::open(const fs::path& colorado, const fs::path& cache, std::string* error) {
  name_ = (colorado.has_filename() ? colorado : colorado.parent_path()).filename().string();
  std::error_code ec;
  fs::path zip = colorado / "bin.zip";
  fs::path dlc_zips;
  if (!fs::exists(zip, ec)) {
    // Horizon Rally DLC package layout:
    // <pkg>/Media/DLCZips/ColoradoDirt_pri_65.zip alongside 1600_pri_65/Media/Tracks/ColoradoDirt.
    const fs::path alt1 = colorado / "ColoradoDirt_pri_65.zip";
    const fs::path parent_zips = colorado.parent_path().parent_path().parent_path().parent_path();
    const fs::path alt2 = parent_zips / "ColoradoDirt_pri_65.zip";
    if (fs::exists(alt1, ec)) {
      zip = alt1;
      dlc_zips = colorado;
    } else if (fs::exists(alt2, ec)) {
      zip = alt2;
      dlc_zips = parent_zips;
    }
  }
  if (!impl_->source.open(zip, error)) return false;
  const auto zip_size = fs::file_size(zip, ec);
  uint64_t zip_fingerprint = uint64_t(zip_size) ^ 0x9E3779B97F4A7C15ull;
  {
    std::error_code mtime_ec;
    const auto mtime = fs::last_write_time(zip, mtime_ec);
    if (!mtime_ec) {
      const uint64_t ticks = static_cast<uint64_t>(mtime.time_since_epoch().count());
      zip_fingerprint ^= ticks + 0x9E3779B97F4A7C15ull + (zip_fingerprint << 6) + (zip_fingerprint >> 2);
    }
    // Mix finalizer so fingerprint is always non-zero when mtime/size are available.
    zip_fingerprint ^= zip_fingerprint >> 30;
    zip_fingerprint *= 0xBF58476D1CE4E5B9ull;
    zip_fingerprint ^= zip_fingerprint >> 27;
    zip_fingerprint *= 0x94D049BB133111EBull;
    zip_fingerprint ^= zip_fingerprint >> 31;
    if (zip_fingerprint == 0) zip_fingerprint = 1;
  }

  // The model index: binary cache (single bulk read), else text cache, else parallel scan.
  models_.clear();
  bool cached = false;
  const fs::path bin_cache = cache.empty() ? fs::path{} : fs::path(cache.string() + ".bin");
  auto load_bin_index = [&](const fs::path& p) -> bool {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff fsz = in.tellg();
    if (fsz < 20) return false;
    std::vector<uint8_t> buf(static_cast<size_t>(fsz));
    in.seekg(0, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(buf.data()), fsz)) return false;
    size_t pos = 0;
    auto rd = [&](void* dst, size_t n) -> bool {
      if (n > buf.size() - pos) return false;
      std::memcpy(dst, buf.data() + pos, n);
      pos += n;
      return true;
    };
    char magic[8]{};
    uint64_t csz = 0;
    uint32_t count = 0;
    if (!rd(magic, 8) || std::memcmp(magic, "SHWI0005", 8) != 0) return false;
    if (!rd(&csz, 8) || csz != zip_size) return false;
    if (!rd(&count, 4) || count == 0 || count > 2000000u) return false;
    std::vector<ModelInfo> tmp;
    tmp.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      uint16_t nlen = 0;
      uint8_t flags = 0;
      auto& m = tmp[i];
      if (!rd(&nlen, 2) || !rd(&flags, 1) || !rd(m.box_min.data(), 12) || !rd(m.box_max.data(), 12))
        return false;
      if (nlen > 1024u) return false;
      m.name.resize(nlen);
      if (nlen > 0 && !rd(m.name.data(), nlen)) return false;
      m.world_space = (flags & 1u) != 0;
      m.ok = (flags & 2u) != 0;
      m.far = (flags & 4u) != 0;
    }
    models_ = std::move(tmp);
    return !models_.empty();
  };
  auto save_bin_index = [&](const fs::path& p) {
    if (p.empty() || models_.empty()) return;
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp_p = p.string() + ".tmp";
    std::ofstream out(tmp_p, std::ios::binary | std::ios::trunc);
    if (!out) return;
    std::vector<uint8_t> buf;
    buf.reserve(20 + models_.size() * 64);
    auto wr = [&](const void* src, size_t n) {
      const auto* b = static_cast<const uint8_t*>(src);
      buf.insert(buf.end(), b, b + n);
    };
    const uint64_t zsz = uint64_t(zip_size);
    const uint32_t count = uint32_t(models_.size());
    wr("SHWI0005", 8);
    wr(&zsz, 8);
    wr(&count, 4);
    for (const auto& m : models_) {
      const uint16_t nlen = uint16_t(m.name.size());
      const uint8_t flags = uint8_t((m.world_space ? 1u : 0u) | (m.ok ? 2u : 0u) | (m.far ? 4u : 0u));
      wr(&nlen, 2);
      wr(&flags, 1);
      wr(m.box_min.data(), 12);
      wr(m.box_max.data(), 12);
      if (nlen > 0) wr(m.name.data(), nlen);
    }
    out.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(buf.size()));
    out.flush();
    if (!out) return;
    out.close();
    fs::rename(tmp_p, p, ec);
    if (ec) {
      fs::remove(p, ec);
      ec.clear();
      fs::rename(tmp_p, p, ec);
    }
  };
  if (!bin_cache.empty()) {
    cached = load_bin_index(bin_cache);
  }
  if (!cached && !cache.empty()) {
    std::ifstream in(cache);
    std::string magic;
    unsigned long long size = 0;
    if (std::getline(in, magic) && magic == kCacheMagic && (in >> size) && size == zip_size) {
      ModelInfo m;
      int ws = 0, ok = 0, far = 0;
      while (in >> m.name >> m.box_min[0] >> m.box_min[1] >> m.box_min[2] >> m.box_max[0] >> m.box_max[1] >>
             m.box_max[2] >> ws >> ok >> far) {
        m.world_space = ws != 0;
        m.ok = ok != 0;
        m.far = far != 0;
        models_.push_back(m);
      }
      cached = !models_.empty();
      if (cached) save_bin_index(bin_cache);
    }
  }
  if (!cached) {
    const auto rmb_names = impl_->source.with_suffix(".rmb.bin");
    models_.resize(rmb_names.size());
    fh1::parallel_for(rmb_names.size(), [&](size_t i) {
      thread_local std::vector<uint8_t> bytes;
      ModelInfo& m = models_[i];
      m.name = rmb_names[i];
      fh1::RenderModel model;
      std::string e;
      if (impl_->source.read(m.name, bytes, &e) && fh1::parse_render_model(bytes, model, &e)) {
        m.ok = true;
        m.box_min = model.box_min;
        m.box_max = model.box_max;
        m.world_space = fh1::rmb_is_world_space(model);
        std::string ignored;
        fh1::parse_render_materials(bytes, model, &ignored);  // the effects, for far_level
        for (const auto& o : model.objects) m.far = m.far || far_level(o.name, object_effects(model, o)) != 0;
      }
    });
    if (!cache.empty()) {
      save_bin_index(bin_cache);
      fs::create_directories(cache.parent_path(), ec);
      std::ofstream out(cache, std::ios::binary);
      out << kCacheMagic << "\n" << zip_size << "\n";
      char line[256];
      for (const auto& m : models_) {
        std::snprintf(line, sizeof line, "%s %.9g %.9g %.9g %.9g %.9g %.9g %d %d %d\n", m.name.c_str(),
                      m.box_min[0], m.box_min[1], m.box_min[2], m.box_max[0], m.box_max[1], m.box_max[2],
                      int(m.world_space), int(m.ok), int(m.far));
        out << line;
      }
    }
  }
  // Prebuild numeric member -> models_ index map once on open (eliminates rebuilding a 40k-node
  // std::map<std::string, uint32_t> on every gather()).
  impl_->model_index_by_member.clear();
  impl_->model_index_by_member.reserve(models_.size());
  for (uint32_t i = 0; i < models_.size(); ++i) {
    const std::string& name = models_[i].name;
    const size_t dot = name.find('.');
    if (dot != std::string::npos) {
      const unsigned long mem = std::strtoul(name.c_str() + dot + 1, nullptr, 10);
      if (mem > 0) impl_->model_index_by_member.emplace(uint32_t(mem), i);
    }
  }

  // Props: the object table and every placement.
  const fs::path pvs = ribbon_file(colorado, "_00.pvs");
  std::vector<uint8_t> pvs_bytes;
  if (std::ifstream f(pvs, std::ios::binary | std::ios::ate); f) {
    const std::streamoff sz = f.tellg();
    if (sz > 0) {
      pvs_bytes.resize(size_t(sz));
      f.seekg(0, std::ios::beg);
      if (!f.read(reinterpret_cast<char*>(pvs_bytes.data()), sz)) pvs_bytes.clear();
    }
  } else if (!dlc_zips.empty()) {
    std::string zwhy;
    if (auto pkg_zip = fh1::Archive::open_shared(dlc_zips / "1600_pri_65.zip", &zwhy)) {
      auto r = pkg_zip->read("media/Tracks/ColoradoDirt/Ribbon_00/ColoradoDirt_00.pvs");
      if (r.ok()) pvs_bytes = std::move(r.data);
    }
  }
  impl_->prop_grid.clear();
  impl_->tree_grid.clear();
  impl_->have_pvsz_visibility = false;
  impl_->pvsz_visible.clear();
  impl_->pvsz_model_routes.clear();
  if (!pvs_bytes.empty()) {
    fh1::PropLoadOptions options;
    options.census_first_rule = false;
    std::string e;
    const fs::path props_cache = cache.empty() ? fs::path{} : fs::path(cache.string() + ".props.bin");
    if (fh1::parse_object_table(pvs_bytes, impl_->table, &e)) {
      bool props_ok = !props_cache.empty() &&
                      fh1::load_props_cache(props_cache, zip_size, impl_->props, zip_fingerprint);
      if (!props_ok) {
        props_ok = fh1::load_props(impl_->source, impl_->props, &e, options);
        if (props_ok && !props_cache.empty()) {
          fh1::save_props_cache(props_cache, zip_size, impl_->props, zip_fingerprint);
        }
      }
      if (props_ok) {
        impl_->prop_models = std::make_unique<fh1::PropModels>(impl_->source, model_prefix(colorado));
        impl_->have_props = true;
        struct MemberPvszVis {
          bool unrestricted = false;
          std::vector<uint32_t> route_lists;
        };
        std::unordered_map<uint32_t, MemberPvszVis> pvsz_members;
        pvsz_members.reserve(impl_->table.objects.size() / 4u + 1u);
        for (uint32_t pi = 0; pi < impl_->props.placements.size(); ++pi) {
          const auto& pl = impl_->props.placements[pi];
          const bool valid_obj = pl.has_object && pl.object_id < impl_->table.objects.size();
          const bool non_main =
              valid_obj && (pvs_object_flags(impl_->table.objects[pl.object_id]) & pvs_flags::kNonMainMask) != 0u;
          if (pl.store == fh1::PropStore::kPvsz && valid_obj && !non_main) {
            const uint32_t mem = impl_->table.objects[pl.object_id].member;
            auto& vis = pvsz_members[mem];
            const bool is_unrestricted =
                (pl.route_list == 0u || pl.route_list >= impl_->props.route_lists.size() ||
                 impl_->props.route_lists[pl.route_list].empty());
            if (is_unrestricted) {
              vis.unrestricted = true;
              vis.route_lists.clear();
            } else if (!vis.unrestricted) {
              if (std::find(vis.route_lists.begin(), vis.route_lists.end(), pl.route_list) == vis.route_lists.end()) {
                vis.route_lists.push_back(pl.route_list);
              }
            }
          }
          if (non_main) continue;
          const auto& t = pl.placement.offset;
          if (std::fabs(t[0]) < 1e-3 && std::fabs(t[1]) < 1e-3 && std::fabs(t[2]) < 1e-3) continue;
          impl_->prop_grid.insert(t[0], t[2], pi);
        }
        if (!pvsz_members.empty()) {
          impl_->have_pvsz_visibility = true;
          impl_->pvsz_visible.assign(models_.size(), 1u);
          for (const auto& [mem, idx] : impl_->model_index_by_member) {
            if (idx >= impl_->pvsz_visible.size() || mem > impl_->table.model_textures.size()) continue;
            const auto it = pvsz_members.find(mem);
            if (it == pvsz_members.end()) {
              impl_->pvsz_visible[idx] = 0u;
            } else if (!it->second.unrestricted) {
              impl_->pvsz_visible[idx] = 2u;
              impl_->pvsz_model_routes.emplace(idx, it->second.route_lists);
            }
          }
        }
        for (uint32_t ti = 0; ti < impl_->props.trees.size(); ++ti) {
          const auto& tr = impl_->props.trees[ti];
          impl_->tree_grid.insert(tr.base[0], -double(tr.base[2]), ti);
        }
      } else if (error) {
        *error = "props: " + e;  // not fatal: the caller may go on without props
      }
    } else if (error) {
      *error = "props: " + e;  // not fatal: the caller may go on without props
    }
  }
  // Track-wide material settings (RoadSpecular / TrackLightMapParams from TrackSettings.xml).
  impl_->track_settings = {};
  if (!impl_->track_settings.load_file(colorado / "TrackSettings.xml") && !dlc_zips.empty()) {
    std::string zwhy;
    if (auto pkg_zip = fh1::Archive::open(dlc_zips / "1600_pri_65.zip", &zwhy)) {
      auto r = pkg_zip->read("media/Tracks/ColoradoDirt/TrackSettings.xml");
      if (r.ok()) {
        std::string xml(reinterpret_cast<const char*>(r.data.data()), r.data.size());
        impl_->track_settings.load_xml(xml);
      }
    }
  }
  return true;
}

bool World::gather(double x, double z, const GatherOptions& options, Mesh& out, GatherStats* stats,
                   std::string* error) {
  GatherStats local;
  GatherStats& st = stats ? *stats : local;
  out = {};

  std::map<decltype(MeshMaterial{}.key()), uint32_t> material_index;
  // The far ring's hole filling (ours): within its inner cut a far triangle
  // is drawn only over a hole in the near ground (a footprint cell no near
  // triangle but water covers), by the finest far object there (the least
  // mean triangle area), so the far terrain still floors what the near
  // models leave open (the gorge below the Finley Dam road, which only
  // the UberLOD-effect sheet covers) without lying over the near terrain
  // it copies. Built before the far pass: cover, and per hole cell its
  // filler (mean area, object key).
  std::unique_ptr<GroundCover> cover;
  struct HoleFillEntry {
    uint8_t valid = 0;
    uint8_t level = 255;
    double area = 0.0;
    uint64_t key = 0;
  };
  std::vector<HoleFillEntry> hole_fill;
  auto object_key = [](uint32_t model_index, const fh1::RenderModel& model, const fh1::RmbObject& o) {
    return (uint64_t(model_index) << 20) | uint64_t(&o - model.objects.data());
  };
  constexpr double kHoleFillHeightMargin = 6.0;
  auto sample_covered = [&](uint8_t level, const std::array<double, 3>& s) -> bool {
    if (!cover) return true;
    // Never let coarse UberLOD (H_BLND1_SPEC macro atlas) hole-fill over cells
    // already covered by near terrain/cliffs; only fill genuine uncovered gaps.
    if (level >= 2) return cover->covered(s[0], s[2]);
    return cover->covered_at_neighborhood(s[0], s[1], s[2], kHoleFillHeightMargin);
  };
  auto is_steep_hillside = [](const std::array<float, 3>& a, const std::array<float, 3>& b,
                              const std::array<float, 3>& c) {
    const double e1x = double(b[0]) - a[0], e1y = double(b[1]) - a[1], e1z = double(b[2]) - a[2];
    const double e2x = double(c[0]) - a[0], e2y = double(c[1]) - a[1], e2z = double(c[2]) - a[2];
    const double nx = e1y * e2z - e1z * e2y;
    const double ny = e1z * e2x - e1x * e2z;
    const double nz = e1x * e2y - e1y * e2x;
    const double nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
    // Preserve any hillside/slope steeper than ~22 deg (|ny|/nlen < 0.92) or with >= 4 m vertical rise
    // so rolling Colorado hills adjacent to roads never lose faces when a bottom corner grazes a road cell.
    const double y_span = std::max({a[1], b[1], c[1]}) - std::min({a[1], b[1], c[1]});
    return (nlen > 1e-6 && std::fabs(ny) / nlen < 0.92) || y_span >= 4.0;
  };
  auto overlaps_road_slab = [&](const std::array<float, 3>& a, const std::array<float, 3>& b,
                                const std::array<float, 3>& c,
                                const std::array<std::array<double, 3>, 7>& samples) {
    if (!cover) return false;
    // Reject if the triangle's centroid sits directly over a loaded near road cell and is not a hillside rising far above it.
    if (cover->covered_road(samples[6][0], samples[6][2]) && !is_steep_hillside(a, b, c)) return true;
    // Steep/rolling hillsides whose bottom edge merely grazes a roadside curb cell must NOT be deleted;
    // only flat low-slope far slabs are clipped by corner/edge road overlap so they never float across asphalt.
    if (is_steep_hillside(a, b, c)) return false;
    int road_hits = 0;
    for (size_t si = 0; si < 6; ++si) {
      if (cover->covered_road(samples[si][0], samples[si][2])) ++road_hits;
    }
    return road_hits >= 2;
  };
  auto fills_hole = [&](uint8_t level, uint32_t model_index, const fh1::RmbObject& o, const fh1::RenderModel& model,
                        const std::array<float, 3>& a, const std::array<float, 3>& b, const std::array<float, 3>& c,
                        const std::array<std::array<double, 3>, 7>& samples) {
    if (!cover) return false;
    // Never hole-fill a flat far slab over a near road cell.
    if (overlaps_road_slab(a, b, c, samples)) return false;
    const uint64_t key = object_key(model_index, model, o);
    for (const auto& s : samples) {
      if (sample_covered(level, s)) continue;
      const long cell = cover->cell_of(s[0], s[2]);
      if (cell >= 0 && size_t(cell) < hole_fill.size() &&
          hole_fill[size_t(cell)].valid && hole_fill[size_t(cell)].key == key)
        return true;
    }
    return false;
  };
  // Coarse 16 m footprint of near + MIDDIST (far == 1) terrain used to suppress
  // redundant UberLOD (far == 2) triangles that overlap MIDDIST on background hills.
  std::unique_ptr<GroundCover> far1_cover;
  // far_pass: the far ring's objects only (the near pass skips them).
  // target_far_level: 0 = all far levels, 1 = MIDDIST only, 2 = UberLOD only.
  auto add_triangles = [&](const fh1::RenderModel& model, uint32_t model_index, const fh1::Placement* placement,
                           const WorldLodFilter* lowest, bool far_pass = false, uint8_t fade = 0,
                           uint8_t target_far_level = 0) {
    // The model's texture list (WORLD-MATERIALS): list j for member j + 1.
    const std::vector<uint32_t>* texture_list = nullptr;
    if (model_index < models_.size()) {
      const std::string& name = models_[model_index].name;
      const size_t dot = name.find('.');  // <prefix>.NNNNN.rmb.bin
      const unsigned long member = dot != std::string::npos ? std::strtoul(name.c_str() + dot + 1, nullptr, 10) : 0;
      if (member >= 1 && member - 1 < impl_->table.model_textures.size())
        texture_list = &impl_->table.model_textures[member - 1];
      if (options.render_data && model.uv_offset_scale.empty()) st.default_uv_models.insert(name);
    }
    size_t submesh_number = 0;  // in file order, for uvOffsetScale
    // FH1 RMB command buffers emit uvOffsetScale (c0) draws grouped by render bucket:
    // opaque/cutout submeshes first, then alpha/additive-blended submeshes second.
    // On multi-object models whose objects have distinct UV scales (e.g. road tiles
    // mixing H_ROAD_* opaque and H_ROAD_*_BLEND_* submeshes), file-order indexing
    // assigns the wrong object's uvOffsetScale and tiles AO/Light_Map across the mesh.
    std::vector<size_t> uv_draw_index;
    if (options.render_data && !model.uv_offset_scale.empty()) {
      size_t total_subs = 0;
      for (const auto& obj : model.objects) total_subs += obj.submeshes.size();
      uv_draw_index.resize(total_subs, 0);
      size_t cursor = 0;
      for (int pass = 0; pass < 2; ++pass) {
        size_t g = 0;
        for (const auto& obj : model.objects) {
          for (const auto& sub : obj.submeshes) {
            bool is_blended = false;
            if (sub.material_index < model.materials.size()) {
              const auto& mat_ref = model.materials[sub.material_index];
              if (mat_ref.effect < model.effects.size()) {
                const Blend b = effect_blend(model.effects[mat_ref.effect]);
                is_blended = (b == Blend::kAlpha || b == Blend::kAdditive);
              }
            }
            if ((pass == 1) == is_blended) uv_draw_index[g] = cursor++;
            ++g;
          }
        }
      }
    }
    std::array<float, 3> instance{0, 0, 0};
    if (placement) {
      const auto q = placement->apply({0, 0, 0});
      instance = {float(q[0]), float(q[1]), float(-q[2])};
    }
    for (const auto& o : model.objects) {
      const size_t first_submesh = submesh_number;
      submesh_number += o.submeshes.size();
      // World-space objects: the far ring's by name or by effect, which the
      // near pass leaves out with the other skipped objects.
      const uint8_t level = placement ? 0 : far_level(o.name, object_effects(model, o));
      const uint8_t far = far_pass ? level : 0;
      if (far_pass ? (far == 0 || (target_far_level != 0 && far != target_far_level))
                   : !placement && (skipped_object(o.name) || level != 0)) {
        if (!far_pass) ++st.skipped_far;
        continue;
      }
      // The far ring leaves out triangles wholly near the point, and enforces
      // MIDDIST's far_radius independently from UberLOD's wider uberlod_radius.
      const double inner = far == 2 ? options.far_inner_uberlod : options.far_inner;
      if (far_pass) {
        const double outer = (far == 2 && options.uberlod_radius > 0.0) ? options.uberlod_radius : options.far_radius;
        if (outer > 0.0) {
          std::array<float, 3> obmin, obmax;
          object_bounds(o, model, obmin, obmax);
          const double odx = std::max({0.0, double(obmin[0]) - x, x - double(obmax[0])});
          const double odz = std::max({0.0, double(obmin[2]) - z, z - double(obmax[2])});
          if (odx * odx + odz * odz > outer * outer) continue;
        }
      }
      if (lowest) {
        int lod;
        const std::string family = lod_family(o.name, lod);
        if (lod >= 0) {
          std::array<float, 3> bmin, bmax;
          object_bounds(o, model, bmin, bmax);
          if (lowest->suppressed(family, lod, bmin, bmax)) {
            ++st.skipped_lod;
            continue;
          }
        }
      }
      ++st.objects;
      // File frame to the game frame: z negated.
      auto position = [&](uint32_t i) {
        const auto p = o.position(i);
        if (!placement) return std::array<float, 3>{p[0], p[1], -p[2]};
        const auto q = placement->apply(p);
        return std::array<float, 3>{float(q[0]), float(q[1]), float(-q[2])};
      };
      for (size_t si = 0; si < o.submeshes.size(); ++si) {
        const auto& s = o.submeshes[si];
        if (skipped_material(s.material)) continue;
        uint8_t solid = !placement && !far && ground_object(o.name) && !is_foliage_material_name(s.material);
        Surface surface = placement ? Surface::kProp : far ? Surface::kTerrain : classify(o.name, s.material);
        const auto tri = fh1::rmb_triangle_list(s);
        // The render data: the material, the vertex layout and the UV scale.
        uint32_t mat = kNoTexture;
        fh1::RmbVertexLayout layout;
        std::array<float, 4> uv{0, 0, 1, 1};
        int lightmap = -1;
        int splat_uv = -1;          // kSplat / H_ROAD Noise+Modulate: TEXCOORD1, times splat_tiling
        std::array<float, 2> splat_tiling{1, 1};
        float weight_gain = -1;     // H_VBLND: c4.x of the vertex-colour weight
        bool decal_fade = false;    // H_VBLND_DECAL: the weight is the fade, from COLOR.w
        bool is_vblend_opac = false;
        bool is_road_mat = false;
        bool has_splat_tex = false;
        bool has_ao_or_lm = false;
        if (options.render_data) {
          if (s.material_index < model.materials.size()) {
            const fh1::RmbMaterial& m = model.materials[s.material_index];
            const std::string& eff = model.effects[m.effect];
            if (eff == "UNDERGROUND") continue;
            // A slot's texture record: a file (types 4 and 0) or a bundle
            // entry (types 1 and 3; WORLD-MATERIALS, Small textures).
            auto slot_record = [&](size_t slot) {
              const int32_t v = slot < m.slots.size() ? m.slots[slot] : -2;
              if (v < 0 || !texture_list || size_t(v) >= texture_list->size()) return kNoTexture;
              const uint32_t record = (*texture_list)[size_t(v)];
              return record < impl_->table.textures.size() ? record : kNoTexture;
            };
            // Helper: file-backed texture record only (skips all-black Light_Map / all-white AO type-1 stubs).
            auto file_slot = [&](size_t slot) -> uint32_t {
              const uint32_t rec = slot_record(slot);
              if (rec == kNoTexture) return kNoTexture;
              const uint8_t ty = impl_->table.textures[rec].type;
              return (ty == fh1::kPvsTextureBix || ty == fh1::kPvsTextureCaff) ? rec : kNoTexture;
            };
            std::array<uint32_t, 8> raw_slots{};
            std::array<uint32_t, 8> file_slots{};
            for (size_t k = 0; k < 8; ++k) {
              raw_slots[k] = slot_record(k);
              file_slots[k] = file_slot(k);
            }
            // WORLD-MATERIALS, Placeholder models: slot 0 on the art tools'
            // missing-material marker (_0x00002CA9) is never drawn, in any
            // pass (shadow stand-ins too, interim).
            if (raw_slots[0] != kNoTexture && is_placeholder_texture_id(impl_->table.textures[raw_slots[0]].id))
              continue;
            const uint32_t albedo_id = raw_slots[0] != kNoTexture ? impl_->table.textures[raw_slots[0]].id : 0u;
            ResolvedMaterialSlots resolved = resolve_effect_material(
                eff, raw_slots, file_slots, m.pixel_constants, impl_->track_settings, albedo_id);
            MeshMaterial& mm = resolved.material;
            mm.far = far;
            mm.fade = fade;
            if (!placement && !far && mm.is_road != 0u &&
                (surface == Surface::kOther || surface == Surface::kTerrain)) {
              surface = Surface::kRoad;
            }
            if (mm.is_grass != 0u || mm.blend != Blend::kOpaque) {
              solid = 0u;
            }
            for (size_t k = 0; k < 3; ++k) {
              const int32_t v = k < m.slots.size() ? m.slots[k] : -2;
              mm.slot_values[k] = v;
              if (v >= 0 && texture_list && size_t(v) < texture_list->size() &&
                  (*texture_list)[size_t(v)] < impl_->table.textures.size())
                mm.slot_types[k] = int32_t(impl_->table.textures[(*texture_list)[size_t(v)]].type);
            }
            splat_uv = resolved.splat_uv;
            splat_tiling = resolved.splat_tiling;
            weight_gain = resolved.weight_gain;
            decal_fade = resolved.decal_fade;
            is_vblend_opac = resolved.vblend_opac;
            is_road_mat = (mm.is_road != 0u);
            has_splat_tex = (mm.splat != kNoTexture);
            has_ao_or_lm = (mm.ao_map != kNoTexture || mm.light_map != kNoTexture);
            auto [it, fresh] = material_index.emplace(mm.key(), uint32_t(out.materials.size()));
            if (fresh) out.materials.push_back(mm);
            mat = it->second;
            layout = fh1::rmb_vertex_layout(mm.effect, o.stride);
            if (mm.effect.ends_with("_LM") || mm.effect.find("_AO") != std::string::npos)
              lightmap = layout.last_texcoord();
            const size_t uv_idx = (first_submesh + si < uv_draw_index.size())
                                      ? uv_draw_index[first_submesh + si]
                                      : (first_submesh + si);
            if (uv_idx < model.uv_offset_scale.size()) uv = model.uv_offset_scale[uv_idx];
          } else {
            ++st.no_material;
            MeshMaterial none;
            none.far = far;
            none.fade = fade;
            auto [it, fresh] = material_index.emplace(none.key(), uint32_t(out.materials.size()));
            if (fresh) out.materials.push_back(none);
            mat = it->second;
          }
        } else if (s.material_index < model.materials.size()) {
          const fh1::RmbMaterial& m = model.materials[s.material_index];
          if (m.effect < model.effects.size()) {
            const std::string& eff = model.effects[m.effect];
            if (eff == "UNDERGROUND" || effect_blend(eff) != Blend::kOpaque ||
                eff.find("GRASS") != std::string::npos) {
              solid = 0u;
            }
            if (solid && texture_list && !m.slots.empty() && m.slots[0] >= 0 &&
                size_t(m.slots[0]) < texture_list->size()) {
              const uint32_t rec = (*texture_list)[size_t(m.slots[0])];
              if (rec < impl_->table.textures.size() && impl_->table.textures[rec].id == kGrassTextureId) {
                solid = 0u;
              }
            }
            const bool eff_is_road =
                eff.rfind("H_ROAD", 0) == 0 ||
                (eff.rfind("H_VBLND", 0) == 0 && eff.rfind("H_VBLND_DECAL", 0) != 0 &&
                 eff.find("_OPAC") == std::string::npos && eff.find("_OVLY") != std::string::npos);
            if (!placement && !far && eff_is_road &&
                (surface == Surface::kOther || surface == Surface::kTerrain)) {
              surface = Surface::kRoad;
            }
          }
        }
        auto corner = [&](uint32_t i) {
          out.positions.push_back(position(i));
          if (!options.render_data) return;
          const uint8_t* v = &o.vertices[size_t(i) * o.stride];
          std::array<float, 3> n{0, 0, 0};
          if (layout.normal >= 0) {
            const auto f = fh1::rmb_normal(v + layout.normal);
            std::array<double, 3> g{f[0], f[1], f[2]};
            if (placement) {
              const auto& l = placement->linear;
              for (int r = 0; r < 3; ++r) g[size_t(r)] = l[size_t(r)][0] * f[0] + l[size_t(r)][1] * f[1] + l[size_t(r)][2] * f[2];
            }
            const double len = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
            if (len > 0) n = {float(g[0] / len), float(g[1] / len), float(-g[2] / len)};
          }
          out.normals.push_back(n);
          auto texcoord = [&](int k) {
            if (k < 0 || layout.texcoord[size_t(k)] < 0) return std::array<float, 2>{0, 0};
            const auto t = fh1::rmb_texcoord(v + layout.texcoord[size_t(k)]);
            return std::array<float, 2>{uv[0] + uv[2] * t[0], uv[1] + uv[3] * t[1]};
          };
          out.uv0.push_back(texcoord(0));
          const auto lm_uv = texcoord(lightmap);
          if (splat_uv >= 0) {
            const int tc_idx = (splat_uv == 1 && layout.texcoord[1] >= 0 && (!is_road_mat || lightmap != 1)) ? 1 : 0;
            const auto s = texcoord(tc_idx);
            out.uv1.push_back({s[0] * splat_tiling[0], s[1] * splat_tiling[1]});
          } else {
            out.uv1.push_back(lm_uv);
          }
          auto uv2_out = lm_uv;
          if (has_ao_or_lm) {
            // Half-texel clamp (0.5 / 64 = 0.0078125) prevents bilinear wrap across pitch-black
            // 64x64 AO/lightmap atlas borders even on the GPU-driven shared REPEAT sampler.
            uv2_out[0] = std::clamp(uv2_out[0], 0.008f, 0.992f);
            uv2_out[1] = std::clamp(uv2_out[1], 0.008f, 0.992f);
          }
          out.uv2.push_back(uv2_out);
          auto c = layout.colour >= 0 ? fh1::rmb_colour(v + layout.colour)
                                      : std::array<uint8_t, 4>{255, 255, 255, 255};
          if (is_vblend_opac) {
            if (has_splat_tex) {
              // Masked H_VBLND_*_MASK_OPAC*: retail fades by 1.0 - COLOR.r; route into A for world_frag.
              c[3] = uint8_t(255u - c[0]);
            } else {
              const double g = weight_gain >= 0.0f ? double(weight_gain) : 1.0;
              const double w = 1.0 - std::clamp((c[0] / 255.0 - 0.5) * g + 0.5, 0.0, 1.0);
              c[0] = uint8_t(std::lround(w * 255.0));
            }
          } else if (weight_gain >= 0 && !(decal_fade && has_splat_tex)) {
            // WORLD-MATERIALS, Colour byte order: the layer weight is
            // COLOR.x, the second stored byte (rmb_colour's R); the decal
            // fade is COLOR.w, the first (rmb_colour's A). Skip pre-crush when
            // H_VBLND_DECAL*_NOISE*/_MASK* evaluates its own mask/noise blend in world_frag.
            const uint8_t byte = decal_fade ? c[3] : c[0];
            const double w = std::clamp((byte / 255.0 - 0.5) * weight_gain + 0.5, 0.0, 1.0);
            c[0] = uint8_t(std::lround(w * 255));
          }
          out.colours.push_back(c);
        };
        bool flip_winding = false;
        if (placement) {
          const auto& L = placement->linear;
          const double det = L[0][0] * (L[1][1] * L[2][2] - L[1][2] * L[2][1]) -
                             L[0][1] * (L[1][0] * L[2][2] - L[1][2] * L[2][0]) +
                             L[0][2] * (L[1][0] * L[2][1] - L[1][1] * L[2][0]);
          flip_winding = det < 0.0;
        }
        size_t added = 0;
        for (size_t t = 0; t + 2 < tri.size(); t += 3) {
          if (far) {
            const auto p0 = position(tri[t]);
            const auto p1 = position(tri[t + 1]);
            const auto p2 = position(tri[t + 2]);
            bool inside = true;
            for (const auto& p : {p0, p1, p2}) {
              if (std::hypot(p[0] - x, p[2] + z) >= inner) {
                inside = false;
                break;
              }
            }
            if (cover) {
              const auto samples = footprint_samples_3d(p0, p1, p2);
              // Reject any flat far-ring slab (even one straddling `inner`) whose
              // footprint overlaps a loaded near-ground road cell so low-poly
              // far terrain never floats like a dark slab above a roadway, while
              // preserving steep canyon cliffs rising beside the curb.
              if (overlaps_road_slab(p0, p1, p2, samples)) continue;
              if (inside) {
                if (!fills_hole(far, model_index, o, model, p0, p1, p2, samples)) continue;
              } else {
                // Beyond `inner` (e.g. MIDDIST in the 280..720 m band where detailed
                // near cliffs are still loaded), suppress coarse far triangles whose
                // entire footprint sits inside the near GroundCover grid and is already
                // covered by near terrain so blurry tan LOD patches never poke through.
                bool all_covered = true;
                for (const auto& sp : samples) {
                  if (cover->cell_of(sp[0], sp[2]) < 0 || !sample_covered(far, sp)) {
                    all_covered = false;
                    break;
                  }
                }
                if (all_covered) continue;
                // Outside `inner`, suppress coarse UberLOD (far == 2) triangles whose
                // entire footprint is already covered by extended near terrain or MIDDIST.
                if (far == 2 && far1_cover) {
                  bool covered_by_mid = true;
                  for (const auto& sp : samples) {
                    if (far1_cover->cell_of(sp[0], sp[2]) < 0 || !far1_cover->covered(sp[0], sp[2])) {
                      covered_by_mid = false;
                      break;
                    }
                  }
                  if (covered_by_mid) continue;
                }
              }
            }
            st.far_fill_triangles += inside;
            ++st.far_triangles;
          }
          corner(tri[t]);
          corner(tri[t + (flip_winding ? 2u : 1u)]);
          corner(tri[t + (flip_winding ? 1u : 2u)]);
          if (options.render_data) out.material.push_back(mat), out.instance.push_back(instance);
          out.surface.push_back(surface);
          out.model.push_back(model_index);
          out.ground.push_back(solid);
          ++added;
        }
        st.materials[s.material] += added;
        if (!placement) st.object_names[o.name] += added;
      }
    }
  };

  // The point in the file frame, where the boxes and placements are.
  z = -z;
  // Helper: read and parse a list of model indices in parallel, preserving exact order.
  auto load_models_parallel = [&](const std::vector<uint32_t>& ids, bool parse_materials,
                                  std::vector<std::pair<uint32_t, fh1::RenderModel>>& dst) -> bool {
    dst.resize(ids.size());
    if (ids.empty()) return true;
    std::vector<std::string> errs(ids.size());
    std::atomic<bool> failed{false};
    fh1::parallel_for(ids.size(), [&](size_t slot) {
      if (failed.load(std::memory_order_relaxed)) return;
      thread_local std::vector<uint8_t> buf;
      const uint32_t idx = ids[slot];
      const ModelInfo& m = models_[idx];
      fh1::RenderModel model;
      std::string e;
      if (!impl_->source.read(m.name, buf, &e) || !fh1::parse_render_model(buf, model, &e)) {
        errs[slot] = m.name + ": " + e;
        failed.store(true, std::memory_order_relaxed);
        return;
      }
      if (parse_materials) {
        std::string ignored;
        fh1::parse_render_materials(buf, model, &ignored);  // without them the model draws flat
      }
      dst[slot] = {idx, std::move(model)};
    });
    if (failed.load(std::memory_order_relaxed)) {
      if (error) {
        for (const auto& e : errs) {
          if (!e.empty()) {
            *error = e;
            break;
          }
        }
      }
      return false;
    }
    return true;
  };

  // World-space models whose header box comes within the radius.
  std::vector<uint32_t> near_ids;
  const double r = options.radius;
  for (uint32_t i = 0; i < models_.size(); ++i) {
    const ModelInfo& m = models_[i];
    if (!m.ok || (!m.world_space && !options.local_models)) continue;
    if (m.world_space && !impl_->world_model_visible(i, options.route)) continue;
    const double dx = std::max({0.0, double(m.box_min[0]) - x, x - double(m.box_max[0])});
    const double dz = std::max({0.0, double(m.box_min[2]) - z, z - double(m.box_max[2])});
    if (dx * dx + dz * dz > r * r) continue;
    near_ids.push_back(i);
  }
  std::vector<std::pair<uint32_t, fh1::RenderModel>> selected;
  // The materials always: the effects tell the far ring's objects apart.
  if (!load_models_parallel(near_ids, true, selected)) return false;
  WorldLodFilter lowest;
  for (const auto& [i, model] : selected)
    for (const auto& o : model.objects) {
      if (skipped_object(o.name) || far_level(o.name, object_effects(model, o)) != 0) continue;
      int lod;
      const std::string family = lod_family(o.name, lod);
      if (lod < 0) continue;
      std::array<float, 3> bmin, bmax;
      object_bounds(o, model, bmin, bmax);
      lowest.add(family, lod, bmin, bmax);
    }
  for (const auto& [i, model] : selected) add_triangles(model, i, nullptr, &lowest);
  st.world_models = selected.size();

  // The far ring: MIDDIST (within far_radius) and UberLOD horizon mountains (within
  // uberlod_radius, defaulting to far_radius), finest LOD present per co-located family.
  if (options.render_data && (options.far_radius > 0 || options.uberlod_radius > 0)) {
    std::vector<uint32_t> far_ids;
    const double fr = options.far_radius;
    const double ur = options.uberlod_radius > 0 ? options.uberlod_radius : fr;
    const double max_fr = std::max(fr, ur);
    for (uint32_t i = 0; i < models_.size(); ++i) {
      const ModelInfo& m = models_[i];
      if (!m.ok || !m.world_space || !m.far) continue;
      if (!impl_->world_model_visible(i, options.route)) continue;
      const double dx = std::max({0.0, double(m.box_min[0]) - x, x - double(m.box_max[0])});
      const double dz = std::max({0.0, double(m.box_min[2]) - z, z - double(m.box_max[2])});
      if (dx * dx + dz * dz > max_fr * max_fr) continue;
      far_ids.push_back(i);
    }
    std::vector<std::pair<uint32_t, fh1::RenderModel>> far_models;
    if (!load_models_parallel(far_ids, true, far_models)) return false;
    auto far_obj_in_range = [&](uint8_t level, const std::array<float, 3>& bmin, const std::array<float, 3>& bmax) {
      const double lim = (level == 2) ? ur : fr;
      if (lim <= 0.0) return false;
      const double dx = std::max({0.0, double(bmin[0]) - x, x - double(bmax[0])});
      const double dz = std::max({0.0, double(bmin[2]) - z, z - double(bmax[2])});
      return dx * dx + dz * dz <= lim * lim;
    };
    WorldLodFilter far_lowest;
    for (const auto& [i, model] : far_models)
      for (const auto& o : model.objects) {
        int lod;
        const std::string family = lod_family(o.name, lod);
        const uint8_t lvl = far_level(o.name, object_effects(model, o));
        if (lod < 0 || lvl == 0) continue;
        std::array<float, 3> bmin, bmax;
        object_bounds(o, model, bmin, bmax);
        if (!far_obj_in_range(lvl, bmin, bmax)) continue;
        far_lowest.add(family, lod, bmin, bmax);
      }
    // The hole filling: the near ground's footprint within the widest
    // inner cut (game frame; z is the file frame's here), then each hole
    // cell's finest far object (MIDDIST preferred over UberLOD, and 4 m
    // height-aware cells so steep MIDDIST hillsides rising above a lower
    // roadside patch are not cut out).
    // Expand GroundCover past options.radius (+350 m overhang) so far MIDDIST/UberLOD
    // triangles are suppressed across the entire loaded near-terrain footprint (not just 650 m).
    const double cover_half = std::max({options.far_inner, options.far_inner_uberlod, options.radius + 350.0});
    cover = std::make_unique<GroundCover>(x, -z, cover_half, 4.0);
    hole_fill.assign(cover->cell_count(), HoleFillEntry{});
    for (size_t t = 0; t < out.triangles(); ++t)
      if (out.surface[t] != Surface::kWater) {
        const bool is_road_tri =
            out.surface[t] == Surface::kRoad ||
            (options.render_data && t < out.material.size() && out.material[t] < out.materials.size() &&
             out.materials[out.material[t]].is_road != 0u);
        cover->add(out.positions[3 * t], out.positions[3 * t + 1], out.positions[3 * t + 2], is_road_tri);
      }
    // A submesh the far pass draws nothing of: the placeholder texture
    // (WORLD-MATERIALS, Placeholder models) or the UNDERGROUND effect.
    auto drawn = [&](uint32_t model_index, const fh1::RenderModel& model, const fh1::RmbSubmesh& s) {
      if (skipped_material(s.material)) return false;
      if (s.material_index >= model.materials.size()) return true;
      const fh1::RmbMaterial& m = model.materials[s.material_index];
      if (m.effect < model.effects.size() && model.effects[m.effect] == "UNDERGROUND") return false;
      const std::string& name = models_[model_index].name;
      const size_t dot = name.find('.');
      const unsigned long member = dot != std::string::npos ? std::strtoul(name.c_str() + dot + 1, nullptr, 10) : 0;
      if (m.slots.empty() || m.slots[0] < 0 || member < 1 || member - 1 >= impl_->table.model_textures.size())
        return true;
      const auto& list = impl_->table.model_textures[member - 1];
      if (size_t(m.slots[0]) >= list.size() || list[size_t(m.slots[0])] >= impl_->table.textures.size()) return true;
      return !is_placeholder_texture_id(impl_->table.textures[list[size_t(m.slots[0])]].id);
    };
    for (const auto& [i, model] : far_models)
      for (const auto& o : model.objects) {
        const uint8_t level = far_level(o.name, object_effects(model, o));
        if (level == 0) continue;
        int lod;
        const std::string family = lod_family(o.name, lod);
        {
          std::array<float, 3> bmin, bmax;
          object_bounds(o, model, bmin, bmax);
          if (!far_obj_in_range(level, bmin, bmax)) continue;
          if (lod >= 0 && far_lowest.suppressed(family, lod, bmin, bmax)) continue;
        }
        const double inner = level == 2 ? options.far_inner_uberlod : options.far_inner;
        double area = 0;
        size_t count = 0;
        std::vector<long> cells;
        for (const auto& s : o.submeshes) {
          if (!drawn(i, model, s)) continue;
          const auto tri = fh1::rmb_triangle_list(s);
          for (size_t t = 0; t + 2 < tri.size(); t += 3) {
            std::array<std::array<float, 3>, 3> p;
            bool inside = true;
            for (int k = 0; k < 3; ++k) {
              const auto q = o.position(tri[t + size_t(k)]);
              p[size_t(k)] = {q[0], q[1], -q[2]};
              inside = inside && std::hypot(p[size_t(k)][0] - x, p[size_t(k)][2] + z) < inner;
            }
            area += std::fabs((double(p[1][0]) - p[0][0]) * (double(p[2][2]) - p[0][2]) -
                              (double(p[2][0]) - p[0][0]) * (double(p[1][2]) - p[0][2])) / 2;
            ++count;
            if (!inside) continue;
            for (const auto& sp : footprint_samples_3d(p[0], p[1], p[2]))
              if (!sample_covered(level, sp))
                cells.push_back(cover->cell_of(sp[0], sp[2]));
          }
        }
        if (cells.empty()) continue;
        const double mean_area = area / double(count);
        const uint64_t okey = object_key(i, model, o);
        for (long c : cells) {
          if (c < 0 || size_t(c) >= hole_fill.size()) continue;
          auto& hf = hole_fill[size_t(c)];
          if (!hf.valid || level < hf.level ||
              (level == hf.level && (mean_area < hf.area || (mean_area == hf.area && okey < hf.key)))) {
            hf = {1u, level, mean_area, okey};
          }
        }
      }
    // Pass 1: emit MIDDIST (far == 1) triangles first.
    for (const auto& [i, model] : far_models) add_triangles(model, i, nullptr, &far_lowest, true, 0, 1);
    // Stamp extended near terrain + emitted MIDDIST triangles into a coarse 16 m grid
    // so Pass 2 UberLOD (far == 2) never overlaps MIDDIST on background hills.
    const double far1_half = std::max(options.far_radius, options.radius) + 400.0;
    far1_cover = std::make_unique<GroundCover>(x, -z, far1_half, 16.0);
    for (size_t t = 0; t < out.triangles(); ++t) {
      if (out.surface[t] != Surface::kWater) {
        far1_cover->add(out.positions[3 * t], out.positions[3 * t + 1], out.positions[3 * t + 2], false);
      }
    }
    // Pass 2: emit UberLOD (far == 2) triangles outside the near + MIDDIST footprint.
    for (const auto& [i, model] : far_models) add_triangles(model, i, nullptr, &far_lowest, true, 0, 2);
    far1_cover.reset();
    cover.reset();
    hole_fill.clear();
    st.far_models = far_models.size();
  }

  // Tree sprites near the point (WORLD-MATERIALS, Tree billboards): the
  // file records only; the generated records of placed instances are not
  // made (ours, for now). Two triangles per sprite, corners 0 1 2 and 0 2 3.
  if (options.render_data && options.tree_radius > 0 && impl_->have_props) {
    std::map<uint32_t, uint32_t> material_of;  // atlas record -> material
    impl_->tree_grid.for_each_in_radius(x, z, options.tree_radius, [&](uint32_t ti) {
      const auto& t = impl_->props.trees[ti];
      const double dx = t.base[0] - x, dz = t.base[2] + z, d = std::sqrt(dx * dx + dz * dz);  // z: file frame here
      if (d > options.tree_radius || d > t.far) return;
      if (options.route >= 0 && !impl_->props.shown_on_route(t.route_list, options.route)) {
        ++st.trees_off_route;
        return;
      }
      auto mit = material_of.find(t.atlas);
      if (mit == material_of.end()) {
        MeshMaterial mm;
        mm.effect = "TREE_BILLBOARD";  // ours: the sprite shader's name is not in the files
        mm.blend = Blend::kCoverage;
        mm.layers = Layers::kBillboard;
        if (t.atlas < impl_->table.textures.size()) mm.albedo = t.atlas;  // a file or a bundle entry
        auto [it, fresh] = material_index.emplace(mm.key(), uint32_t(out.materials.size()));
        if (fresh) out.materials.push_back(mm);
        mit = material_of.emplace(t.atlas, it->second).first;
      }
      if (out.materials[mit->second].albedo == kNoTexture) {
        ++st.trees_untextured;
        return;
      }
      double len = std::sqrt(double(t.axis[0]) * t.axis[0] + double(t.axis[1]) * t.axis[1] + double(t.axis[2]) * t.axis[2]);
      const std::array<float, 3> up = len > 0.5 ? std::array<float, 3>{float(t.axis[0] / len), float(t.axis[1] / len),
                                                                       float(t.axis[2] / len)}
                                                : std::array<float, 3>{0, 1, 0};
      const std::array<std::array<float, 2>, 4> offset{{{-t.half_width, 0}, {t.half_width, 0},
                                                        {t.half_width, t.height}, {-t.half_width, t.height}}};
      const std::array<std::array<float, 2>, 4> uv{{{t.u0, t.v1}, {t.u1, t.v1}, {t.u1, t.v0}, {t.u0, t.v0}}};
      for (int c : {0, 1, 2, 0, 2, 3}) {
        out.positions.push_back(t.base);
        out.normals.push_back(up);
        out.uv0.push_back(uv[size_t(c)]);
        out.uv1.push_back(offset[size_t(c)]);
        out.uv2.push_back({0.0f, 0.0f});
        out.colours.push_back(t.tint);
      }
      for (int k = 0; k < 2; ++k) {
        out.surface.push_back(Surface::kProp);
        out.model.push_back(0);
        out.ground.push_back(0);
        out.material.push_back(mit->second);
        out.instance.push_back(t.base);
      }
      ++st.trees;
    });
  }

  // Props near the point, one per model and spot (a zone lists one object
  // per LOD level at the same spot). Placed 3D trees beyond prop_radius and
  // within tree_radius receive runtime camera-facing distant billboards.
  if (options.props && impl_->have_props) {
    std::set<std::tuple<int64_t, long long, long long, long long>> once;
    const double prop_r2 = options.prop_radius * options.prop_radius;
    const double max_prop_r = (options.render_data && options.tree_radius > options.prop_radius)
                                  ? options.tree_radius
                                  : options.prop_radius;
    const double tree_r2 = max_prop_r * max_prop_r;
    // Collect candidate placement indices once from the 2D spatial grid instead of
    // linearly scanning all 300k+ placements twice per gather.
    std::vector<uint32_t> cand_placements;
    cand_placements.reserve(2048);
    impl_->prop_grid.for_each_in_radius(x, z, max_prop_r, [&](uint32_t pi) {
      const auto& t = impl_->props.placements[pi].placement.offset;
      const double dx = t[0] - x, dz = t[2] - z;
      if (dx * dx + dz * dz <= tree_r2) cand_placements.push_back(pi);
    });
    // Sort by original placement index so deduplication order matches a linear scan exactly.
    std::sort(cand_placements.begin(), cand_placements.end());
    // Pre-decode unique prop models in parallel before the sequential assembly loop so
    // PropModels::model() hits cache. In the outer [prop_radius, tree_radius] band, ONLY
    // preload lod_member(m, 2) for tree props (skipping 4-LOD decompression of non-tree props).
    {
      std::vector<uint32_t> preload_members;
      preload_members.reserve(cand_placements.size() * 2);
      std::string fam_tmp;
      for (uint32_t pi : cand_placements) {
        const auto& p = impl_->props.placements[pi];
        if (!p.has_object || p.object_id >= impl_->table.objects.size()) continue;
        if ((pvs_object_flags(impl_->table.objects[p.object_id]) & pvs_flags::kNonMainMask) != 0u) continue;
        if (options.route >= 0 && !impl_->props.shown_on_route(p.route_list, options.route)) continue;
        const auto& t = p.placement.offset;
        const double dx = t[0] - x, dz = t[2] - z;
        const uint32_t m = impl_->table.objects[p.object_id].member;
        if (dx * dx + dz * dz > prop_r2) {
          int lod = -1;
          if (!impl_->prop_models->first_name(m, fam_tmp, lod)) continue;
          for (char& ch : fam_tmp) ch = char(std::tolower(static_cast<unsigned char>(ch)));
          const bool is_tree = fam_tmp.find("tree") != std::string::npos ||
                               fam_tmp.find("pine") != std::string::npos ||
                               fam_tmp.find("aspen") != std::string::npos ||
                               fam_tmp.find("spruce") != std::string::npos ||
                               fam_tmp.find("birch") != std::string::npos ||
                               fam_tmp.find("cedar") != std::string::npos ||
                               fam_tmp.find("fir_") != std::string::npos;
          if (!is_tree) continue;
          const int64_t far_m = impl_->prop_models->lod_member(m, 2);
          if (far_m >= 0) preload_members.push_back(uint32_t(far_m));
          continue;
        }
        preload_members.push_back(m);
        if (m > 0) preload_members.push_back(m - 1);
        preload_members.push_back(m + 1);
        preload_members.push_back(m + 2);
      }
      impl_->prop_models->preload(preload_members);
    }
    std::map<uint32_t, uint32_t> distant_tree_mat;
    std::set<std::tuple<int64_t, long long, long long, long long>> proxy_once;
    // Start emitting distant proxy tree billboards near the outer edge of prop_radius so they
    // cross-fade cleanly across [world_fade.z, world_fade.w] without duplicating nearby 3D trees.
    const double proxy_overlap_r = std::max(0.0, options.prop_radius - 260.0);
    const double proxy_overlap_r2 = proxy_overlap_r * proxy_overlap_r;
    for (uint32_t pi : cand_placements) {
      const auto& p = impl_->props.placements[pi];
      if (p.has_object && p.object_id < impl_->table.objects.size() &&
          (pvs_object_flags(impl_->table.objects[p.object_id]) & pvs_flags::kNonMainMask) != 0u) {
        continue;
      }
      const auto& t = p.placement.offset;
      const double dx = t[0] - x, dz = t[2] - z, d2 = dx * dx + dz * dz;
      const bool distant_tree_band = d2 > prop_r2;
      if (options.route >= 0 && !impl_->props.shown_on_route(p.route_list, options.route)) {
        ++st.props_off_route;
        continue;
      }
      if (options.hidden && !p.name.empty() && options.hidden->count(p.name)) {
        ++st.props_hidden;
        continue;
      }
      if (options.hidden_positions && !options.hidden_positions->empty()) {
        const float gx = float(t[0]), gy = float(t[1]), gz = float(-t[2]);
        bool smashed = false;
        for (const auto& hs : *options.hidden_positions) {
          if (hs.radius <= 0.0f) continue;
          // Normal smashables snap to the exact .pvsz placement origin (< 0.05 m), so clamp
          // their gather match radius tightly to avoid hiding adjacent intact props when
          // hs.radius is large; persistent discount signs keep a wider trigger tolerance.
          const float hr = hs.persistent ? std::min(hs.radius, 3.5f)
                                         : std::min(hs.radius, std::clamp(hs.radius * 0.65f, 0.95f, 1.85f));
          const float hdx = gx - hs.pos[0], hdy = gy - hs.pos[1], hdz = gz - hs.pos[2];
          if (hdx * hdx + hdz * hdz <= hr * hr && std::fabs(hdy) <= hr + 1.5f) {
            smashed = true;
            break;
          }
        }
        if (smashed) {
          ++st.props_hidden;
          continue;
        }
      }
      if (!p.has_object || p.object_id >= impl_->table.objects.size()) {
        ++st.prop_unresolved;
        continue;
      }
      const uint32_t m = impl_->table.objects[p.object_id].member;
      // The placeholder marker of activity nodes is never drawn (WORLD-
      // GEOMETRY: a guess from the one marker in view).
      std::string prop_family_low;
      {
        std::string family;
        int lod = -1;
        if (impl_->prop_models->first_name(m, family, lod)) {
          for (char& ch : family) ch = char(std::tolower(static_cast<unsigned char>(ch)));
          prop_family_low = family;
          if (family.rfind("temp_arrow_pointer", 0) == 0) {
            ++st.props_markers;
            continue;
          }
        }
      }
      const bool is_tree_prop = prop_family_low.find("tree") != std::string::npos ||
                                prop_family_low.find("pine") != std::string::npos ||
                                prop_family_low.find("aspen") != std::string::npos ||
                                prop_family_low.find("spruce") != std::string::npos ||
                                prop_family_low.find("birch") != std::string::npos ||
                                prop_family_low.find("cedar") != std::string::npos ||
                                prop_family_low.find("fir_") != std::string::npos;
      auto emit_tree_proxy = [&]() {
        // Prefer genuine kind-7 .pgeo billboard records whenever one already exists at this tree's
        // world position (they carry authored atlas UVs, lighting normals, and 2x vertex tint).
        if (!impl_->props.trees.empty()) {
          bool has_kind7_billboard = false;
          impl_->tree_grid.for_each_in_radius(t[0], -t[2], 2.5, [&](uint32_t ti) {
            if (has_kind7_billboard) return;
            const auto& ts = impl_->props.trees[ti];
            const double bdx = double(ts.base[0]) - t[0];
            const double bdz = double(ts.base[2]) - (-t[2]);
            if (bdx * bdx + bdz * bdz <= 2.5 * 2.5) has_kind7_billboard = true;
          });
          if (has_kind7_billboard) return;
        }
        const int64_t far_member = impl_->prop_models->lod_member(m, 2);
        if (far_member < 0) return;
        if (!proxy_once
                 .insert({far_member, std::llround(t[0] * 100), std::llround(t[1] * 100), std::llround(t[2] * 100)})
                 .second) {
          return;
        }
        const fh1::RenderModel* tm = impl_->prop_models->model(uint32_t(far_member));
        if (!tm) return;
        const std::string& mname = impl_->prop_models->name_of(uint32_t(far_member));
        const size_t dot = mname.find('.');
        const unsigned long member_id =
            dot != std::string::npos ? std::strtoul(mname.c_str() + dot + 1, nullptr, 10) : 0;
        uint32_t tex_rec = kNoTexture;
        if (member_id >= 1 && member_id - 1 < impl_->table.model_textures.size()) {
          const auto& tex_list = impl_->table.model_textures[member_id - 1];
          auto valid_tex_rec = [&](uint32_t rec) -> bool {
            if (rec >= impl_->table.textures.size()) return false;
            const auto& tr = impl_->table.textures[rec];
            return tr.id != kPlaceholderTextureId &&
                   (tr.type == fh1::kPvsTextureBix || tr.type == fh1::kPvsTextureCaff);
          };
          // First pass: prefer slot-0 texture from an alpha-cutout / foliage / billboard material
          // on the LOD2 model rather than blindly grabbing slot 0 of the model's texture list
          // (which often picks bark and drops foliage silhouette).
          for (const auto& mat_entry : tm->materials) {
            if (mat_entry.slots.empty() || mat_entry.slots[0] < 0) continue;
            const size_t slot0 = size_t(mat_entry.slots[0]);
            if (slot0 >= tex_list.size()) continue;
            const uint32_t rec = tex_list[slot0];
            if (!valid_tex_rec(rec)) continue;
            const std::string eff =
                (mat_entry.effect < tm->effects.size()) ? tm->effects[mat_entry.effect] : std::string{};
            const bool is_foliage_eff =
                effect_blend(eff) == Blend::kCoverage || eff.find("TREE") != std::string::npos ||
                eff.find("LEAF") != std::string::npos || eff.find("FOLIAGE") != std::string::npos ||
                eff.find("BILLBOARD") != std::string::npos || eff.find("_OPAC") != std::string::npos;
            if (is_foliage_eff) {
              tex_rec = rec;
              break;
            }
          }
          // Fallback: first non-placeholder file-backed texture if no cutout foliage effect was parsed.
          if (tex_rec == kNoTexture) {
            for (uint32_t rec : tex_list) {
              if (valid_tex_rec(rec)) {
                tex_rec = rec;
                break;
              }
            }
          }
        }
        if (tex_rec == kNoTexture) return;
        auto mit = distant_tree_mat.find(tex_rec);
        if (mit == distant_tree_mat.end()) {
          MeshMaterial mm;
          mm.effect = "TREE_BILLBOARD";
          mm.blend = Blend::kCoverage;
          mm.layers = Layers::kBillboard;
          mm.fade = 2;  // Tag distant 3D-tree proxy billboards (kFlagBillboard | kFlagLodFar)
          mm.albedo = tex_rec;
          auto [it, fresh] = material_index.emplace(mm.key(), uint32_t(out.materials.size()));
          if (fresh) out.materials.push_back(mm);
          mit = distant_tree_mat.emplace(tex_rec, it->second).first;
        }
        const float half_w = std::clamp(0.5f * std::max(tm->box_max[0] - tm->box_min[0],
                                                        tm->box_max[2] - tm->box_min[2]),
                                        1.5f, 12.0f);
        const float height = std::clamp(tm->box_max[1] - tm->box_min[1], 3.0f, 26.0f);
        const auto gp = p.placement.apply({0.0f, tm->box_min[1], 0.0f});
        const std::array<float, 3> base{float(gp[0]), float(gp[1]), float(-gp[2])};
        // Preserve rotated trunk lighting axis from placement transform (game frame: z negated).
        const auto& L = p.placement.linear;
        const double ux = L[0][1], uy = L[1][1], uz = -L[2][1];
        const double ulen = std::sqrt(ux * ux + uy * uy + uz * uz);
        const std::array<float, 3> up =
            ulen > 1e-4 ? std::array<float, 3>{float(ux / ulen), float(uy / ulen), float(uz / ulen)}
                        : std::array<float, 3>{0.0f, 1.0f, 0.0f};
        const std::array<std::array<float, 2>, 4> offset{{{-half_w, 0.0f}, {half_w, 0.0f},
                                                          {half_w, height}, {-half_w, height}}};
        const std::array<std::array<float, 2>, 4> uv{{{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}}};
        const std::array<uint8_t, 4> tint{128, 128, 128, 255};  // 2.0 * v_colour.rgb neutral white
        for (int c : {0, 1, 2, 0, 2, 3}) {
          out.positions.push_back(base);
          out.normals.push_back(up);
          out.uv0.push_back(uv[size_t(c)]);
          out.uv1.push_back(offset[size_t(c)]);
          out.uv2.push_back({0.0f, 0.0f});
          out.colours.push_back(tint);
        }
        for (int k = 0; k < 2; ++k) {
          out.surface.push_back(Surface::kProp);
          out.model.push_back(0);
          out.ground.push_back(0);
          out.material.push_back(mit->second);
          out.instance.push_back(base);
        }
        ++st.trees;
      };
      if (distant_tree_band) {
        if (is_tree_prop) emit_tree_proxy();
        continue;
      }
      if (options.render_data && options.tree_radius > 0 && is_tree_prop && d2 > proxy_overlap_r2) {
        emit_tree_proxy();
      }
      const bool fading = options.render_data && options.prop_near_radius > 0;
      const bool resolvable = impl_->prop_models->model(m) != nullptr;
      if (!resolvable) {
        const bool no_tex_list =
            (m < 1 || m - 1 >= impl_->table.model_textures.size() || impl_->table.model_textures[m - 1].empty());
        if (no_tex_list && impl_->source.contains(std::to_string(m) + ".fiz")) {
          ++st.props_physics_only;
          continue;
        }
      }
      // The levels drawn here, with their fade classes.
      // Large buildings/landmarks (>= 25 m extent) use fade = 0 so they never
      // split across 64 m LOD cells, drop sub-objects on stripped LOD02 at
      // 80-120 m, or fade out at 310-350 m beside 900 m world-space wings.
      // Smaller 3+ LOD props fall back from LOD02 to LOD01 when LOD02 loses
      // sub-objects or shrinks significantly compared to LOD00.
      struct Level {
        int64_t member = -1;
        uint8_t fade = 0;
      } levels[2];
      if (resolvable) {
        const int64_t near_member = impl_->prop_models->lod_member(m, 0);
        const int64_t mid_member = impl_->prop_models->lod_member(m, 1);
        int64_t far_member = impl_->prop_models->lod_member(m, 2);
        const fh1::RenderModel* r0 = near_member >= 0 ? impl_->prop_models->model(uint32_t(near_member)) : nullptr;
        const float max_extent = r0 ? box_max_extent(r0->box_min, r0->box_max) : 0.0f;
        const bool has_distinct_mid =
            mid_member >= 0 && mid_member != near_member && mid_member != far_member;
        if (r0 && has_distinct_mid && far_member >= 0) {
          const fh1::RenderModel* r2 = impl_->prop_models->model(uint32_t(far_member));
          if (r2 && prop_lod_degraded(r0->box_min, r0->box_max, r0->objects.size(),
                                      r2->box_min, r2->box_max, r2->objects.size())) {
            far_member = mid_member;
          }
        }
        const bool large_structure = max_extent >= kLargeBuildingExtent;
        if (options.force_max_lod) {
          levels[0] = {near_member, uint8_t(0)};
        } else if (fading) {
          if (large_structure) {
            int64_t chosen = near_member;
            if (d2 >= options.prop_near_radius * options.prop_near_radius && has_distinct_mid) {
              const fh1::RenderModel* r1 = impl_->prop_models->model(uint32_t(mid_member));
              if (r0 && r1 && !prop_lod_degraded(r0->box_min, r0->box_max, r0->objects.size(),
                                                 r1->box_min, r1->box_max, r1->objects.size())) {
                chosen = mid_member;
              }
            }
            levels[0] = {chosen, uint8_t(0)};
          } else if (near_member == far_member) {
            levels[0] = {far_member, uint8_t(3)};
          } else {
            levels[0] = {far_member, uint8_t(2)};
            if (d2 < options.prop_near_radius * options.prop_near_radius) levels[1] = {near_member, uint8_t(1)};
          }
        } else {
          if (large_structure) {
            levels[0] = {near_member, uint8_t(0)};
          } else {
            levels[0] = {d2 < options.prop_lod0 * options.prop_lod0 ? near_member : far_member, uint8_t(0)};
          }
        }
      }
      // The gameplay beacon column (WORLD-MATERIALS item 7: coloradoout.06509,
      // the only DIFF_GLOW_1 model, 105 placements) never drew in the frames
      // checked, day or night: interim rule, not drawn.
      if (impl_->prop_models->name_of(m) == "coloradoout.06509.rmb.bin") {
        ++st.props_beacons;
        continue;
      }
      bool drawn = false, beacon = false;
      for (const auto& [member, fade] : levels) {
        const fh1::RenderModel* model = member >= 0 ? impl_->prop_models->model(uint32_t(member)) : nullptr;
        if (!model) continue;
        if (!once.insert({member, std::llround(t[0] * 100), std::llround(t[1] * 100), std::llround(t[2] * 100)})
                 .second) {
          drawn = true;  // the same spot's other LOD object
          continue;
        }
        if (impl_->prop_models->name_of(uint32_t(member)) == "coloradoout.06509.rmb.bin") {
          beacon = true;
          continue;
        }
        const auto it = impl_->model_index_by_member.find(uint32_t(member));
        add_triangles(*model, it != impl_->model_index_by_member.end() ? it->second : 0, &p.placement, nullptr, false, fade);
        // Emit night streetlamp / floodlight fixture glow sprites once per prop instance.
        // Match only actual light fixture props (never water towers, brick walls, signs,
        // tents, gantries, or booths).
        if (options.render_data && fade != 1 && !prop_family_low.empty()) {
          const bool is_streetlamp = prop_family_low.find("lamppost") != std::string::npos ||
                                     prop_family_low.find("streetlight") != std::string::npos ||
                                     prop_family_low.find("carpark_lights") != std::string::npos ||
                                     prop_family_low.find("lightcasings") != std::string::npos;
          const bool is_floodlight = prop_family_low.find("floodlight") != std::string::npos ||
                                     prop_family_low.find("spotlight") != std::string::npos ||
                                     prop_family_low.rfind("lights_lod", 0) == 0;
          if (is_streetlamp || is_floodlight) {
            const float local_top = std::max(model->box_max[1] * 0.94f, 0.35f);
            const auto gp = p.placement.apply({0.0f, local_top, 0.0f});
            WorldGlow wg;
            wg.position = {float(gp[0]), float(gp[1]), float(-gp[2])};
            if (is_floodlight) {
              // Outpost / festival stadium floodlight tower: crisp warm-white metal-halide glow.
              wg.color = {1.0f, 0.96f, 0.88f};
              wg.radius = (model->box_max[1] > 10.0f) ? 1.85f : 0.85f;
            } else {
              // Streetlamp / lamppost warm sodium-amber glow.
              wg.color = {1.0f, 0.78f, 0.42f};
              wg.radius = 1.25f;
            }
            // Deterministic per-instance threshold in [0.05, 0.90] for staggered dusk switch-on.
            const uint32_t h = uint32_t(std::llround(t[0] * 7.0)) * 2654435761u ^
                               uint32_t(std::llround(t[2] * 7.0)) * 2246822519u;
            wg.threshold = 0.05f + 0.85f * float(h & 0xFFFFu) / 65535.0f;
            out.world_glows.push_back(wg);
          }
        }
        drawn = true;
        if (fade != 1) ++st.props;
        else ++st.props_near_lod;
      }
      if (beacon) ++st.props_beacons;
      else if (!drawn) ++st.prop_unresolved;
    }
#ifdef __ANDROID__
    // Bound CPU-side parsed prop RenderModel cache on mobile so long drives
    // across Colorado do not accumulate hundreds of MiB of old RMB meshes.
    impl_->prop_models->trim(512);
#else
    impl_->prop_models->trim(2048);
#endif
  }
  return true;
}

bool find_spawn(const Mesh& mesh, double x, double z, Spawn& out, const double* prefer_heading) {
  double best = -1;
  for (size_t t = 0; t < mesh.triangles(); ++t) {
    if (mesh.surface[t] != Surface::kRoad) continue;
    const auto& a = mesh.positions[t * 3];
    const auto& b = mesh.positions[t * 3 + 1];
    const auto& c = mesh.positions[t * 3 + 2];
    const double e1[3] = {double(b[0]) - a[0], double(b[1]) - a[1], double(b[2]) - a[2]};
    const double e2[3] = {double(c[0]) - a[0], double(c[1]) - a[1], double(c[2]) - a[2]};
    const double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
    const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(len > 0) || std::fabs(n[1]) / len < 0.95) continue;  // flat enough to stand on
    if (len / 2 < 2.0) continue;                                // at least 2 m^2, a car's footprint shares it
    const double cx = (double(a[0]) + b[0] + c[0]) / 3, cz = (double(a[2]) + b[2] + c[2]) / 3;
    const double d = std::hypot(cx - x, cz - z);
    if (best >= 0 && d >= best) continue;
    best = d;
    out.position = {cx, (double(a[1]) + b[1] + c[1]) / 3, cz};
    out.distance = d;
    // The longest edge.
    const std::array<float, 3>* corners[3] = {&a, &b, &c};
    double longest = -1, hx = 0, hz = 1;
    for (int k = 0; k < 3; ++k) {
      const auto& p = *corners[k];
      const auto& q = *corners[(k + 1) % 3];
      const double ex = double(q[0]) - p[0], ez = double(q[2]) - p[2], l = std::hypot(ex, ez);
      if (l > longest) {
        longest = l;
        hx = ex;
        hz = ez;
      }
    }
    const bool flip = prefer_heading ? hx * std::sin(*prefer_heading) + hz * std::cos(*prefer_heading) < 0
                                     : (hz < 0 || (hz == 0 && hx < 0));
    if (flip) {
      hx = -hx;
      hz = -hz;
    }
    out.heading = std::atan2(hx, hz);
  }
  return best >= 0;
}

}  // namespace world
