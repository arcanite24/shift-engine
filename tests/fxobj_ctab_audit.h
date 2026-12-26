// Retail Xbox 360 .fxobj FXLite + Xenos ShaderContainer CTAB parser for
// Zero-False-Pass Static Parity v2 audits (sampler slots s0..s7, VS TEXCOORD
// channels, and multi-technique effect contracts).
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "fh1data/rmb.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace shift::parity_audit {

struct FxobjSampler {
  uint16_t slot = 0;
  std::string name;
};

struct FxobjContract {
  std::string effect_key;
  bool parsed = false;
  uint8_t vs_texcoord_count = 0;
  std::vector<FxobjSampler> ps_material_samplers;
  std::vector<std::string> techniques;
};

using FxobjContractMap = std::unordered_map<std::string, FxobjContract>;

namespace detail {

inline uint32_t read_be32(std::span<const uint8_t> d, size_t off) {
  return (uint32_t(d[off]) << 24) | (uint32_t(d[off + 1]) << 16) | (uint32_t(d[off + 2]) << 8) | uint32_t(d[off + 3]);
}

inline uint16_t read_be16(std::span<const uint8_t> d, size_t off) {
  return uint16_t((uint16_t(d[off]) << 8) | uint16_t(d[off + 1]));
}

inline std::string read_cstr(std::span<const uint8_t> d, size_t off) {
  if (off >= d.size()) return {};
  size_t end = off;
  while (end < d.size() && d[end] != 0u && (end - off) < 256u) ++end;
  return std::string(reinterpret_cast<const char*>(d.data() + off), end - off);
}

inline bool is_global_engine_sampler_name(std::string_view name) {
  const std::string lo = shift::core::lower_ascii(name);
  return lo.find("shadow") != std::string::npos || lo.find("skylut") != std::string::npos ||
         lo.find("depth") != std::string::npos || lo.find("irradiance") != std::string::npos ||
         lo.find("screen") != std::string::npos || lo.find("cloudshadow") != std::string::npos ||
         lo.find("envmap") != std::string::npos || lo.find("dynamicenv") != std::string::npos ||
         lo.find("reflectionmap") != std::string::npos || lo.find("foglut") != std::string::npos ||
         lo.find("headlight") != std::string::npos;
}

inline void parse_ctab_samplers(std::span<const uint8_t> d, size_t ctab_base, std::vector<FxobjSampler>& out) {
  if (ctab_base + 20u > d.size()) return;
  const uint32_t count = read_be32(d, ctab_base + 12u);
  const uint32_t info_off = read_be32(d, ctab_base + 16u);
  if (count > 512u || ctab_base + info_off + size_t(count) * 20u > d.size()) return;
  for (uint32_t i = 0; i < count; ++i) {
    const size_t e = ctab_base + info_off + size_t(i) * 20u;
    const uint32_t name_off = read_be32(d, e);
    const uint16_t reg_set = read_be16(d, e + 4u);
    const uint16_t reg_idx = read_be16(d, e + 6u);
    if (reg_set != 3u || reg_idx > 7u) continue;
    const std::string sname = read_cstr(d, ctab_base + name_off);
    if (sname.empty() || is_global_engine_sampler_name(sname)) continue;
    const bool dup = std::any_of(out.begin(), out.end(), [&](const FxobjSampler& s) { return s.slot == reg_idx; });
    if (!dup) out.push_back({reg_idx, sname});
  }
  std::sort(out.begin(), out.end(), [](const FxobjSampler& a, const FxobjSampler& b) { return a.slot < b.slot; });
}

inline void parse_fxlite_techniques(std::span<const uint8_t> d, std::vector<std::string>& out) {
  static constexpr uint8_t kMagic[4] = {0xA3, 0xD7, 0x01, 0x41};
  size_t magic_pos = std::string::npos;
  for (size_t i = 0; i + 4u <= d.size(); ++i) {
    if (d[i] == kMagic[0] && d[i + 1] == kMagic[1] && d[i + 2] == kMagic[2] && d[i + 3] == kMagic[3]) {
      magic_pos = i;
      break;
    }
  }
  if (magic_pos == std::string::npos) return;
  const size_t base = magic_pos + 0x0Cu;
  if (base + 0x224u > d.size()) return;
  const uint32_t tech_ptr_off = read_be32(d, base + 0x200u);
  const uint32_t num_tech = read_be32(d, base + 0x20Cu);
  if (num_tech == 0u || num_tech > 4096u || base + tech_ptr_off + size_t(num_tech) * 4u > d.size()) return;
  for (uint32_t ti = 0; ti < num_tech; ++ti) {
    const uint32_t toff = read_be32(d, base + tech_ptr_off + size_t(ti) * 4u);
    if (base + toff + 20u > d.size()) break;
    const uint32_t tname_off = read_be32(d, base + toff);
    std::string tname = read_cstr(d, base + tname_off);
    if (!tname.empty()) out.push_back(std::move(tname));
  }
}

}  // namespace detail

inline std::string normalize_fxobj_key(std::string_view raw) {
  size_t slash = raw.find_last_of("/\\");
  std::string_view stem = (slash == std::string_view::npos) ? raw : raw.substr(slash + 1u);
  if (shift::core::iends_with_ascii(stem, ".fxobj"))
    stem.remove_suffix(6u);
  else if (shift::core::iends_with_ascii(stem, ".fx"))
    stem.remove_suffix(3u);
  return shift::core::upper_ascii(stem);
}

inline bool parse_fxobj_contract(std::span<const uint8_t> data, std::string_view effect_name, FxobjContract& out) {
  out = FxobjContract{};
  out.effect_key = normalize_fxobj_key(effect_name);
  size_t at = 0u;
  bool found_shader = false;
  while (at + 36u <= data.size()) {
    const uint32_t fl = detail::read_be32(data, at);
    if ((fl & 0xFFFFFF00u) != 0x102A1100u) {
      at += 4u;
      continue;
    }
    const uint32_t vsz = detail::read_be32(data, at + 4u);
    const uint32_t psz = detail::read_be32(data, at + 8u);
    const uint32_t cto = detail::read_be32(data, at + 16u);
    const uint32_t so = detail::read_be32(data, at + 24u);
    const uint32_t f1c = detail::read_be32(data, at + 28u);
    const uint32_t f20 = detail::read_be32(data, at + 32u);
    const size_t total = size_t(vsz) + size_t(psz);
    if (total < 36u || total > data.size() - at || f1c != 0u || f20 != 0u || so + 24u > vsz) {
      at += 4u;
      continue;
    }
    const uint32_t po = detail::read_be32(data, at + so);
    const uint32_t ss = detail::read_be32(data, at + so + 4u);
    if (ss == 0u || (ss % 12u) != 0u || po > psz || ss > psz - po) {
      at += 4u;
      continue;
    }
    found_shader = true;
    const bool is_vs = (fl & 1u) != 0u;
    if (is_vs && at + so + 36u <= at + total) {
      const uint32_t v6 = detail::read_be32(data, at + so + 24u);
      const uint32_t v7 = detail::read_be32(data, at + so + 28u);
      const size_t n_words = size_t(v6) + size_t(v7);
      if (n_words < 256u && at + so + 36u + n_words * 4u <= at + total) {
        for (uint32_t wi = v6; wi < n_words; ++wi) {
          const uint32_t x = detail::read_be32(data, at + so + 36u + size_t(wi) * 4u);
          const uint32_t usage = (x >> 12) & 0xFu;
          const uint32_t usage_idx = (x >> 16) & 0xFu;
          if (usage == 5u && usage_idx + 1u > out.vs_texcoord_count) {
            out.vs_texcoord_count = uint8_t(usage_idx + 1u);
          }
        }
      }
    } else if (!is_vs && cto > 0u && at + cto + 24u <= at + total) {
      detail::parse_ctab_samplers(data, at + cto + 4u, out.ps_material_samplers);
    }
    at += total;
  }
  detail::parse_fxlite_techniques(data, out.techniques);
  out.parsed = found_shader;
  return found_shader;
}

inline size_t load_fxobj_contracts_from_zip(shift::vfs::StreamingZipArchive& zip, FxobjContractMap& out) {
  size_t loaded = 0u;
  for (const auto& m : zip.list_members()) {
    if (!shift::core::iends_with_ascii(m, ".fxobj")) continue;
    std::vector<uint8_t> raw;
    if (!zip.read_member(m, raw, nullptr) || raw.empty()) continue;
    FxobjContract c{};
    if (parse_fxobj_contract(raw, m, c)) {
      out[c.effect_key] = std::move(c);
      ++loaded;
    }
  }
  return loaded;
}

inline size_t load_fxobj_contracts_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view dir_prefix,
                                            FxobjContractMap& out) {
  size_t loaded = 0u;
  for (const auto& vp : vfs.list_files(dir_prefix)) {
    if (!shift::core::iends_with_ascii(vp, ".fxobj")) continue;
    std::vector<uint8_t> raw;
    if (!vfs.read_file(vp, raw, nullptr) || raw.empty()) continue;
    FxobjContract c{};
    if (parse_fxobj_contract(raw, vp, c)) {
      out[c.effect_key] = std::move(c);
      ++loaded;
    }
  }
  return loaded;
}

enum class NativeBatchSlot : uint8_t {
  kAlbedo = 0,
  kLayerB = 1,
  kLayerC = 2,
  kSplat = 3,
  kNormal = 4,
  kSpec = 5,
  kAo = 6,
  kLightMap = 7,
  kCubemap = 8,
  kAnyBound = 9,
};

inline NativeBatchSlot map_ctab_sampler_to_slot(uint16_t slot, std::string_view sampler_name,
                                                std::string_view effect_key) {
  const std::string lo = shift::core::lower_ascii(sampler_name);
  if (lo.find("cube") != std::string::npos || lo.find("refl") != std::string::npos) return NativeBatchSlot::kCubemap;
  if (lo.find("light_map") != std::string::npos || lo.find("lightmap") != std::string::npos || slot == 7u) {
    return NativeBatchSlot::kLightMap;
  }
  if (lo.find("ao_") != std::string::npos || lo.find("ambient") != std::string::npos) return NativeBatchSlot::kAo;
  if (lo.find("splat") != std::string::npos || lo.find("noise") != std::string::npos ||
      lo.find("blend_value") != std::string::npos || lo.find("bumpblend") != std::string::npos ||
      lo.find("crosswalk") != std::string::npos) {
    return NativeBatchSlot::kSplat;
  }
  if (lo.find("paint_mask") != std::string::npos || lo.find("skid") != std::string::npos ||
      lo.find("spec") != std::string::npos || lo.find("modulate") != std::string::npos) {
    return NativeBatchSlot::kSpec;
  }
  if (lo.find("normal") != std::string::npos || lo.find("bump") != std::string::npos) {
    if ((effect_key.rfind("ANIM_FLAG", 0) == 0 || effect_key.rfind("ANIM_WINDSOCK", 0) == 0) && slot == 2u)
      return NativeBatchSlot::kSpec;
    return NativeBatchSlot::kNormal;
  }
  if (lo.find("blend_c") != std::string::npos || lo.find("layer_c") != std::string::npos) {
    return NativeBatchSlot::kLayerC;
  }
  if (lo.find("blend_b") != std::string::npos || lo.find("layer_b") != std::string::npos ||
      lo.find("detail") != std::string::npos || lo.find("overlay") != std::string::npos) {
    return NativeBatchSlot::kLayerB;
  }
  if (lo.find("mask") != std::string::npos || lo.find("alpha") != std::string::npos) return NativeBatchSlot::kAnyBound;
  if (slot == 0u || lo.find("diff") != std::string::npos || lo.find("blend_a") != std::string::npos ||
      lo.find("albedo") != std::string::npos || lo.find("color") != std::string::npos) {
    return NativeBatchSlot::kAlbedo;
  }
  return NativeBatchSlot::kAnyBound;
}

inline bool is_known_native_world_effect(std::string_view raw_effect) {
  const std::string key = normalize_fxobj_key(raw_effect);
  if (key.empty()) return false;
  if (key == "PROC_VEGETATION" || key == "TREE_BILLBOARD") return true;
  for (uint32_t st : {12u, 16u, 20u, 24u, 28u, 32u, 36u, 40u, 44u, 48u}) {
    if (fh1::rmb_vertex_layout(key, st).known) return true;
  }
  static constexpr const char* kExplicitPrefixes[] = {
      "H_ROAD",   "H_DIFF",    "H_BLND",  "H_VBLND", "H_INT",   "H_GLASS", "H_WATER", "H_SKY", "H_CLOUD", "ROAD_",
      "UI_ROAD_", "RDEDG_",    "RDLINE_", "SHLDR_",  "TERR_",   "BARR_",   "DIFF_",   "SPEC_", "TREE_",   "BUSH_",
      "GRASS_",   "ANIM_FLAG", "LAKE_",   "WATER_",  "SKY_",    "CLOUD_",  "VBLND_",  "BLND_", "CLR_",    "VERT_",
      "UI_VERT_", "REFLECT",   "GLASS_",  "DECAL_",  "SHADOW_", "HS_",     "PROJ_",
  };
  for (const char* pfx : kExplicitPrefixes) {
    if (key.rfind(pfx, 0) == 0) return true;
  }
  return key == "REFERENCE";
}

}  // namespace shift::parity_audit
