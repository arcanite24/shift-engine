// 100% VFS-backed particle library loader & multi-format image decoder (XDS / DDS / TGA).
#include "world/vfx_vfs_loader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "crowd_anim_decoder.h"
#include "fh1data/archive.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/vfx.h"
#include "world/vfx_composites.h"

namespace world {

struct ParticleLibraryVfsAccess {
  static void reset(ParticleLibrary& lib, bool rally_world) {
    lib.effects_.clear();
    lib.bump_generation();
    lib.xds_members_.clear();
    lib.smashable_effects_.clear();
    lib.world_emitters_.clear();
    lib.backfire_config_ = BackfireTimerConfig{};
    lib.effects_zip_.reset();
    lib.rally_world_ = rally_world;
  }
  static auto& effects(ParticleLibrary& lib) { return lib.effects_; }
  static auto& xds_members(ParticleLibrary& lib) { return lib.xds_members_; }
  static auto& smashable_effects(ParticleLibrary& lib) { return lib.smashable_effects_; }
  static auto& world_emitters(ParticleLibrary& lib) { return lib.world_emitters_; }
  static auto& backfire_config(ParticleLibrary& lib) { return lib.backfire_config_; }
  static void set_rally_world(ParticleLibrary& lib, bool rally_world) { lib.rally_world_ = rally_world; }
  static void bump_generation(ParticleLibrary& lib) { lib.bump_generation(); }
};

namespace {

struct VfsParticleTexEntry {
  bool from_zip = false;
  std::string path;  // zip member name or loose VFS path
  int priority = 0;  // 1 = .tga, 2 = .dds, 3 = .xds
};

struct VfsParticleSource {
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::shared_ptr<shift::vfs::StreamingZipArchive> effects_zip;
  std::unordered_map<std::string, VfsParticleTexEntry> textures;
};

std::mutex g_vfs_particle_mu;
std::unordered_map<const ParticleLibrary*, VfsParticleSource> g_vfs_particle_sources;

uint16_t read_le16(const uint8_t* p) {
  return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8u));
}

uint32_t read_le32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8u) | (uint32_t(p[2]) << 16u) | (uint32_t(p[3]) << 24u);
}

std::string normalize_particle_tex_key(std::string_view raw) {
  std::string s = shift::core::lower_ascii(raw);
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
  if (s.empty()) return {};
  if (const size_t sl = s.find_last_of("/\\"); sl != std::string::npos) s = s.substr(sl + 1u);
  for (std::string_view ext : {".xds", ".tga", ".dds", ".png", ".bmp"}) {
    if (s.size() > ext.size() && s.compare(s.size() - ext.size(), ext.size(), ext) == 0) {
      s.resize(s.size() - ext.size());
      break;
    }
  }
  return s.empty() ? std::string{} : (s + ".xds");
}

void unpack_rgb565(uint16_t c, uint8_t out[3]) {
  out[0] = uint8_t((((c >> 11u) & 31u) * 255u + 15u) / 31u);
  out[1] = uint8_t((((c >> 5u) & 63u) * 255u + 31u) / 63u);
  out[2] = uint8_t(((c & 31u) * 255u + 15u) / 31u);
}

void decode_bc1_block(const uint8_t* src, uint8_t* dst, uint32_t w, uint32_t h, uint32_t bx, uint32_t by,
                      bool has_1bit_alpha) {
  const uint16_t c0 = read_le16(src);
  const uint16_t c1 = read_le16(src + 2);
  uint8_t col[4][4]{};
  unpack_rgb565(c0, col[0]);
  unpack_rgb565(c1, col[1]);
  col[0][3] = col[1][3] = 255u;
  if (!has_1bit_alpha || c0 > c1) {
    for (int i = 0; i < 3; ++i) {
      col[2][i] = uint8_t((2u * col[0][i] + col[1][i] + 1u) / 3u);
      col[3][i] = uint8_t((col[0][i] + 2u * col[1][i] + 1u) / 3u);
    }
    col[2][3] = col[3][3] = 255u;
  } else {
    for (int i = 0; i < 3; ++i) {
      col[2][i] = uint8_t((col[0][i] + col[1][i]) / 2u);
      col[3][i] = 0u;
    }
    col[2][3] = 255u;
    col[3][3] = 0u;
  }
  const uint32_t bits = read_le32(src + 4);
  for (uint32_t py = 0; py < 4u && (by * 4u + py) < h; ++py) {
    for (uint32_t px = 0; px < 4u && (bx * 4u + px) < w; ++px) {
      const uint32_t ci = (bits >> (2u * (py * 4u + px))) & 3u;
      uint8_t* o = dst + (size_t(by * 4u + py) * w + (bx * 4u + px)) * 4u;
      std::memcpy(o, col[ci], 4u);
    }
  }
}

bool decode_dds_rgba(std::span<const uint8_t> data, fh1::RgbaImage& out) {
  if (data.size() < 128u || std::memcmp(data.data(), "DDS ", 4) != 0) return false;
  const uint32_t h = read_le32(data.data() + 12u);
  const uint32_t w = read_le32(data.data() + 16u);
  if (w == 0u || h == 0u || w > 4096u || h > 4096u) return false;
  const uint32_t pf_flags = read_le32(data.data() + 80u);
  const uint8_t* fourcc = data.data() + 84u;
  if ((pf_flags & 0x4u) != 0u) {
    if (std::memcmp(fourcc, "DXT5", 4) == 0) {
      out.width = w;
      out.height = h;
      return decode_dds_dxt5_rgba(data, out.width, out.height, out.rgba);
    }
    const bool is_dxt1 = (std::memcmp(fourcc, "DXT1", 4) == 0);
    const bool is_dxt3 = (std::memcmp(fourcc, "DXT3", 4) == 0);
    if (!is_dxt1 && !is_dxt3) return false;
    const uint32_t bw = (w + 3u) / 4u, bh = (h + 3u) / 4u;
    const size_t bsz = is_dxt1 ? 8u : 16u;
    if (128u + size_t(bw) * bh * bsz > data.size()) return false;
    out.width = w;
    out.height = h;
    out.rgba.assign(size_t(w) * h * 4u, 255u);
    const uint8_t* p = data.data() + 128u;
    for (uint32_t by = 0; by < bh; ++by) {
      for (uint32_t bx = 0; bx < bw; ++bx, p += bsz) {
        decode_bc1_block(is_dxt1 ? p : (p + 8u), out.rgba.data(), w, h, bx, by, is_dxt1);
        if (!is_dxt3) continue;
        for (uint32_t py = 0; py < 4u && (by * 4u + py) < h; ++py) {
          const uint16_t arow = read_le16(p + py * 2u);
          for (uint32_t px = 0; px < 4u && (bx * 4u + px) < w; ++px) {
            const uint8_t a4 = uint8_t((arow >> (px * 4u)) & 0xFu);
            out.rgba[(size_t(by * 4u + py) * w + (bx * 4u + px)) * 4u + 3u] = uint8_t(a4 * 17u);
          }
        }
      }
    }
    return true;
  }
  const uint32_t bpp = read_le32(data.data() + 88u);
  const uint32_t rmask = read_le32(data.data() + 92u);
  if ((bpp != 24u && bpp != 32u && bpp != 8u) || 128u + size_t(w) * h * (bpp / 8u) > data.size()) return false;
  out.width = w;
  out.height = h;
  out.rgba.resize(size_t(w) * h * 4u);
  const uint8_t* p = data.data() + 128u;
  const bool is_rgba_order = (rmask == 0x000000FFu);
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    uint8_t* o = out.rgba.data() + i * 4u;
    if (bpp == 8u) {
      o[0] = o[1] = o[2] = p[i];
      o[3] = 255u;
    } else {
      const uint8_t* s = p + i * (bpp / 8u);
      o[0] = is_rgba_order ? s[0] : s[2];
      o[1] = s[1];
      o[2] = is_rgba_order ? s[2] : s[0];
      o[3] = (bpp == 32u) ? s[3] : 255u;
    }
  }
  return true;
}

bool decode_tga_rgba(std::span<const uint8_t> data, fh1::RgbaImage& out) {
  if (data.size() < 18u) return false;
  const uint8_t id_len = data[0];
  const uint8_t cmap_type = data[1];
  const uint8_t img_type = data[2];
  const uint16_t w = read_le16(data.data() + 12u);
  const uint16_t h = read_le16(data.data() + 14u);
  const uint8_t bpp = data[16];
  const uint8_t desc = data[17];
  if (cmap_type != 0u || w == 0u || h == 0u || w > 4096u || h > 4096u) return false;
  const bool rle = (img_type == 10u || img_type == 11u);
  const bool raw = (img_type == 2u || img_type == 3u);
  if ((!rle && !raw) || (bpp != 8u && bpp != 24u && bpp != 32u)) return false;
  const size_t bpp_bytes = size_t(bpp / 8u);
  size_t pos = 18u + size_t(id_len);
  if (pos >= data.size()) return false;

  const size_t npix = size_t(w) * h;
  std::vector<uint8_t> tmp(npix * 4u, 255u);
  auto write_pix = [&](size_t idx, const uint8_t* s) {
    uint8_t* o = tmp.data() + idx * 4u;
    if (bpp_bytes == 1u) {
      o[0] = o[1] = o[2] = o[3] = s[0];
    } else {
      o[0] = s[2];
      o[1] = s[1];
      o[2] = s[0];
      o[3] = (bpp_bytes == 4u) ? s[3] : 255u;
    }
  };
  if (raw) {
    if (pos + npix * bpp_bytes > data.size()) return false;
    for (size_t i = 0; i < npix; ++i, pos += bpp_bytes) write_pix(i, data.data() + pos);
  } else {
    size_t i = 0;
    while (i < npix && pos < data.size()) {
      const uint8_t hdr = data[pos++];
      const size_t cnt = size_t(hdr & 0x7Fu) + 1u;
      if ((hdr & 0x80u) != 0u) {
        if (pos + bpp_bytes > data.size()) return false;
        const uint8_t* s = data.data() + pos;
        pos += bpp_bytes;
        for (size_t k = 0; k < cnt && i < npix; ++k, ++i) write_pix(i, s);
      } else {
        if (pos + cnt * bpp_bytes > data.size()) return false;
        for (size_t k = 0; k < cnt && i < npix; ++k, ++i, pos += bpp_bytes) write_pix(i, data.data() + pos);
      }
    }
    if (i < npix) return false;
  }

  out.width = w;
  out.height = h;
  out.rgba.resize(npix * 4u);
  const bool top_origin = (desc & 0x20u) != 0u;
  for (uint32_t y = 0; y < h; ++y) {
    const uint32_t sy = top_origin ? y : (h - 1u - y);
    std::memcpy(out.rgba.data() + size_t(y) * w * 4u, tmp.data() + size_t(sy) * w * 4u, size_t(w) * 4u);
  }
  return true;
}

void register_vfs_tex(ParticleLibrary& lib, VfsParticleSource& src, std::string_view raw_name, bool from_zip,
                      std::string path, int priority) {
  const std::string key = normalize_particle_tex_key(raw_name);
  if (key.empty()) return;
  auto& map = src.textures;
  auto it = map.find(key);
  if (it == map.end() || priority >= it->second.priority) {
    map[key] = VfsParticleTexEntry{from_zip, path, priority};
  }
  ParticleLibraryVfsAccess::xds_members(lib)[key] = std::move(path);
}

std::string read_vfs_text(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath) {
  std::vector<uint8_t> bytes;
  if (!vfs.read_file(vpath, bytes, nullptr) || bytes.empty()) return {};
  return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

void parse_vfs_effect_xml(ParticleLibrary& lib, const std::string& stem, std::string_view view) {
  if (stem == "particles") {
    (void)parse_fm3_classic_particles_xml(view, lib);
    return;
  }
  ParticleEffectDef def;
  if (parse_particle_effect_xml(view, stem, def)) {
    ParticleLibraryVfsAccess::effects(lib)[stem] = std::move(def);
  } else {
    (void)register_composite_effect_xml(&lib, stem, view);
  }
}

bool read_xml_val_f(std::string_view blk, std::string_view tag, float& out) {
  const std::string low = shift::core::lower_ascii(blk);
  const std::string needle = "<" + shift::core::lower_ascii(tag);
  const size_t p = low.find(needle);
  if (p == std::string::npos) return false;
  const size_t gt = blk.find('>', p);
  if (gt == std::string::npos) return false;
  const std::string_view slice = blk.substr(p, gt - p + 1u);
  const std::string slow = shift::core::lower_ascii(slice);
  size_t vp = slow.find("value");
  if (vp == std::string::npos) return false;
  vp = slice.find('=', vp + 5u);
  if (vp == std::string::npos) return false;
  ++vp;
  while (vp < slice.size() && (slice[vp] == ' ' || slice[vp] == '\t')) ++vp;
  if (vp >= slice.size() || (slice[vp] != '"' && slice[vp] != '\'')) return false;
  const char q = slice[vp++];
  const size_t end = slice.find(q, vp);
  if (end == std::string::npos) return false;
  char* ep = nullptr;
  const std::string num(slice.substr(vp, end - vp));
  const float v = std::strtof(num.c_str(), &ep);
  if (ep == num.c_str() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

std::string_view extract_xml_block(std::string_view xml, std::string_view tag) {
  const std::string low = shift::core::lower_ascii(xml);
  const std::string open = "<" + shift::core::lower_ascii(tag) + ">";
  const std::string close = "</" + shift::core::lower_ascii(tag) + ">";
  const size_t a = low.find(open);
  if (a == std::string::npos) return {};
  const size_t b = low.find(close, a + open.size());
  if (b == std::string::npos) return {};
  return xml.substr(a + open.size(), b - (a + open.size()));
}

void read_fm3_color_block(std::string_view blk, std::string_view tag, std::array<float, 4>& out) {
  const std::string_view cb = extract_xml_block(blk, tag);
  if (cb.empty()) return;
  float r = 255.0f, g = 255.0f, b = 255.0f, a = 255.0f;
  (void)read_xml_val_f(cb, "red", r);
  (void)read_xml_val_f(cb, "green", g);
  (void)read_xml_val_f(cb, "blue", b);
  (void)read_xml_val_f(cb, "alpha", a);
  out = {std::clamp(r / 255.0f, 0.0f, 1.0f), std::clamp(g / 255.0f, 0.0f, 1.0f), std::clamp(b / 255.0f, 0.0f, 1.0f),
         std::clamp(a / 255.0f, 0.0f, 1.0f)};
}

void ingest_effects_zip_from_vfs(ParticleLibrary& lib, const shift::vfs::VirtualFileSystem& vfs, VfsParticleSource& src,
                                 std::string* error) {
  if (!vfs.exists("media/effects.zip")) return;
  auto szip = std::make_shared<shift::vfs::StreamingZipArchive>();
  if (!szip->open(vfs, "media/effects.zip", error)) return;
  std::vector<uint8_t> buf;
  for (const auto& m : szip->list_members()) {
    const std::string low = shift::core::lower_ascii(m);
    const size_t sl = low.find_last_of("/\\");
    const std::string base = (sl == std::string::npos) ? low : low.substr(sl + 1u);
    if (shift::core::iends_with_ascii(base, ".xds")) {
      register_vfs_tex(lib, src, base, true, m, 3);
      continue;
    }
    if (!shift::core::iends_with_ascii(base, ".xml") || base.size() <= 4u) continue;
    if (!szip->read_member(m, buf, nullptr) || buf.empty()) continue;
    const std::string_view view(reinterpret_cast<const char*>(buf.data()), buf.size());
    parse_vfs_effect_xml(lib, base.substr(0, base.size() - 4u), view);
  }
  src.effects_zip = std::move(szip);
}

}  // namespace

bool parse_fm3_classic_particles_xml(std::string_view xml, ParticleLibrary& lib) {
  const std::string_view root = extract_xml_block(xml, "particles");
  if (root.empty()) return false;
  auto& effects = ParticleLibraryVfsAccess::effects(lib);
  bool any = false;
  if (const std::string_view smoke_blk = extract_xml_block(root, "smoke"); !smoke_blk.empty()) {
    constexpr std::string_view kKinds[] = {"engine_smoke", "tire_smoke", "tire_dust", "tire_grass", "tire_dirt"};
    for (std::string_view k : kKinds) {
      const std::string_view sb = extract_xml_block(smoke_blk, k);
      if (sb.empty()) continue;
      ParticleEffectDef d{};
      d.name = "fm3_" + std::string(k);
      d.shader_kind = ParticleShaderKind::kDefault;
      d.texture_name = "smoke.xds";
      d.additive = false;
      d.velocity_quad = false;
      d.dynamic_lighting = false;
      d.light_influence = {0.0f, 0.0f, 0.0f, 0.0f};
      d.max_screen_size = 1.0f;
      d.ext.is_fm3_classic = true;
      d.ext.has_custom_uv_rect = true;
      float us = 0.0f, uw = 0.5f, vs = 0.0f, vw = 0.5f, max_a = 200.0f;
      (void)read_xml_val_f(sb, "textureustart", us);
      (void)read_xml_val_f(sb, "textureuwidth", uw);
      (void)read_xml_val_f(sb, "texturevstart", vs);
      (void)read_xml_val_f(sb, "texturevwidth", vw);
      (void)read_xml_val_f(sb, "maxalpha", max_a);
      d.ext.custom_uv_rect[0] = us;
      d.ext.custom_uv_rect[1] = vs;
      d.ext.custom_uv_rect[2] = uw;
      d.ext.custom_uv_rect[3] = vw;
      d.rgb_start = {1.0f, 1.0f, 1.0f, std::clamp(max_a / 255.0f, 0.0f, 1.0f)};
      read_fm3_color_block(sb, "color1", d.rgb_start);
      d.rgb_start[3] = std::clamp(max_a / 255.0f, 0.0f, 1.0f);
      d.rgb_end = d.rgb_start;
      read_fm3_color_block(sb, "color2", d.rgb_end);
      d.rgb_end[3] = 0.0f;
      for (int c = 0; c < 4; ++c) d.rgb_mid[c] = 0.5f * (d.rgb_start[c] + d.rgb_end[c]);
      d.fade_in_to = 0.5f;
      d.fade_out_from = 0.5f;
      effects[d.name] = std::move(d);
      any = true;
    }
  }
  if (const std::string_view spark_blk = extract_xml_block(root, "spark"); !spark_blk.empty()) {
    if (const std::string_view col_blk = extract_xml_block(spark_blk, "collision"); !col_blk.empty()) {
      ParticleEffectDef d{};
      d.name = "fm3_sparks";
      d.shader_kind = ParticleShaderKind::kDefault;
      d.additive = true;
      d.velocity_quad = true;
      d.dynamic_lighting = false;
      d.light_influence = {0.0f, 0.0f, 0.0f, 0.0f};
      d.max_screen_size = 1.0f;
      d.rgb_start = {1.0f, 0.72f, 0.25f, 1.0f};
      d.rgb_mid = {1.0f, 0.55f, 0.15f, 0.5f};
      d.rgb_end = {1.0f, 0.35f, 0.05f, 0.0f};
      d.fade_in_to = 0.5f;
      d.fade_out_from = 0.5f;
      d.ext.is_line_particle = true;
      d.ext.is_fm3_classic = true;
      d.ext.line_max_length = 0.20f;
      (void)read_xml_val_f(col_blk, "maxlength", d.ext.line_max_length);
      effects[d.name] = std::move(d);
      any = true;
    }
  }
  if (const std::string_view glass_blk = extract_xml_block(root, "glass"); !glass_blk.empty()) {
    if (const std::string_view sg = extract_xml_block(glass_blk, "shatter_glass"); !sg.empty()) {
      ParticleEffectDef d{};
      d.name = "fm3_glass";
      d.shader_kind = ParticleShaderKind::kDefault;
      d.texture_name = "glass.xds";
      d.additive = false;
      d.velocity_quad = false;
      d.dynamic_lighting = false;
      d.light_influence = {0.2f, 0.8f, 1.0f, 1.0f};
      d.max_screen_size = 0.25f;
      float alpha_max = 0.75f, spec_s = 2.0f;
      (void)read_xml_val_f(sg, "alphamax", alpha_max);
      (void)read_xml_val_f(sg, "specularscale", spec_s);
      d.rgb_start = {0.85f, 0.90f, 0.95f, std::clamp(alpha_max, 0.0f, 1.0f)};
      d.rgb_mid = {0.85f, 0.90f, 0.95f, std::clamp(alpha_max * 0.5f, 0.0f, 1.0f)};
      d.rgb_end = {0.85f, 0.90f, 0.95f, 0.0f};
      d.fade_in_to = 0.5f;
      d.fade_out_from = 0.5f;
      d.ext.specular_light_influence = spec_s;
      d.ext.spec_light_power = 8.0f;
      d.ext.spec_light_min_dif = 0.35f;
      d.ext.is_fm3_classic = true;
      effects[d.name] = std::move(d);
      any = true;
    }
  }
  return any;
}

bool decode_image_bytes_to_rgba(std::span<const uint8_t> bytes, std::string_view hint_name, fh1::RgbaImage& out) {
  if (bytes.size() < 16u) return false;
  if (std::memcmp(bytes.data(), "DDS ", 4) == 0) return decode_dds_rgba(bytes, out);
  if (std::memcmp(bytes.data(), "DXS", 3) == 0 || shift::core::iends_with_ascii(hint_name, ".xds")) {
    const auto dec = fh1::decode_xds(bytes, false);
    if ((dec.status == fh1::XdsStatus::kOk || dec.status == fh1::XdsStatus::kBaseOnly) && !dec.levels.empty() &&
        dec.levels[0].width > 0u && dec.levels[0].height > 0u) {
      out = dec.levels[0];
      return true;
    }
    return false;
  }
  if (shift::core::iends_with_ascii(hint_name, ".dds")) return decode_dds_rgba(bytes, out);
  if (shift::core::iends_with_ascii(hint_name, ".tga")) return decode_tga_rgba(bytes, out);
  const auto dec = fh1::decode_xds(bytes, false);
  if ((dec.status == fh1::XdsStatus::kOk || dec.status == fh1::XdsStatus::kBaseOnly) && !dec.levels.empty()) {
    out = dec.levels[0];
    return true;
  }
  return decode_tga_rgba(bytes, out);
}

bool try_decode_vfs_particle_texture(const ParticleLibrary* lib, std::string_view key, fh1::RgbaImage& out) {
  const std::string norm = normalize_particle_tex_key(key);
  if (norm.empty()) return false;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::shared_ptr<shift::vfs::StreamingZipArchive> zip;
  VfsParticleTexEntry entry{};
  {
    std::lock_guard<std::mutex> lk(g_vfs_particle_mu);
    const auto it = g_vfs_particle_sources.find(lib);
    if (it == g_vfs_particle_sources.end()) return false;
    const auto tit = it->second.textures.find(norm);
    if (tit == it->second.textures.end()) return false;
    vfs = it->second.vfs;
    zip = it->second.effects_zip;
    entry = tit->second;
  }
  std::vector<uint8_t> raw;
  if (entry.from_zip) {
    if (!zip || !zip->read_member(entry.path, raw, nullptr) || raw.empty()) return false;
  } else {
    if (!vfs || !vfs->read_file(entry.path, raw, nullptr) || raw.empty()) return false;
  }
  return decode_image_bytes_to_rgba(raw, entry.path, out);
}

void clear_vfs_particle_source(const ParticleLibrary* lib) {
  std::lock_guard<std::mutex> lk(g_vfs_particle_mu);
  g_vfs_particle_sources.erase(lib);
}

bool load_particle_library_from_vfs(ParticleLibrary& lib, const shift::vfs::VirtualFileSystem& vfs,
                                    std::string_view world_name, std::string_view default_world, std::string* error) {
  const std::string w_low = shift::core::lower_ascii(world_name);
  const std::string fb_low =
      shift::core::lower_ascii(default_world.empty() ? std::string_view("colorado") : default_world);
  const bool is_rally =
      (w_low.find("coloradodirt") != std::string::npos || w_low.find("1600_pri_65") != std::string::npos);
  clear_vfs_particle_source(&lib);
  ParticleLibraryVfsAccess::reset(lib, is_rally);

  VfsParticleSource src;
  src.vfs = &vfs;
  auto& effects = ParticleLibraryVfsAccess::effects(lib);

  // 1. Load packed media/effects.zip when present (FH1 & FH2).
  ingest_effects_zip_from_vfs(lib, vfs, src, error);

  // 2. Overlay loose VFS media/effects/* files (TU4 media.zip overlays & FM3 loose XML/TGA/DDS).
  for (const auto& vp : vfs.list_files("media/effects")) {
    const std::string low = shift::core::lower_ascii(vp);
    const size_t sl = low.find_last_of('/');
    const std::string base = (sl == std::string::npos) ? low : low.substr(sl + 1u);
    if (shift::core::iends_with_ascii(base, ".xml") && base.size() > 4u) {
      const std::string xml = read_vfs_text(vfs, vp);
      if (!xml.empty()) parse_vfs_effect_xml(lib, base.substr(0, base.size() - 4u), xml);
    } else if (shift::core::iends_with_ascii(base, ".xds")) {
      register_vfs_tex(lib, src, base, false, vp, 4);
    } else if (shift::core::iends_with_ascii(base, ".dds")) {
      register_vfs_tex(lib, src, base, false, vp, 2);
    } else if (shift::core::iends_with_ascii(base, ".tga")) {
      register_vfs_tex(lib, src, base, false, vp, 1);
    }
  }

  // 3. Ribbon_00 SmashableEffects.xml & ParticleEmitters.xml + audio/BackfireTimerConfig.xml.
  refresh_particle_library_world_from_vfs(lib, vfs, world_name, default_world);
  if (const std::string bf = read_vfs_text(vfs, "media/audio/backfiretimerconfig.xml"); !bf.empty()) {
    parse_backfire_timer_config_xml(bf, ParticleLibraryVfsAccess::backfire_config(lib));
  }

  if (!src.textures.empty()) {
    std::lock_guard<std::mutex> lk(g_vfs_particle_mu);
    g_vfs_particle_sources[&lib] = std::move(src);
  }
  ParticleLibraryVfsAccess::bump_generation(lib);
  return !effects.empty();
}

void refresh_particle_library_world_from_vfs(ParticleLibrary& lib, const shift::vfs::VirtualFileSystem& vfs,
                                             std::string_view world_name, std::string_view default_world) {
  const std::string w_low = shift::core::lower_ascii(world_name);
  const std::string fb_low =
      shift::core::lower_ascii(default_world.empty() ? std::string_view("colorado") : default_world);
  const bool is_rally =
      (w_low.find("coloradodirt") != std::string::npos || w_low.find("1600_pri_65") != std::string::npos);
  ParticleLibraryVfsAccess::set_rally_world(lib, is_rally);
  auto& smash = ParticleLibraryVfsAccess::smashable_effects(lib);
  auto& emitters = ParticleLibraryVfsAccess::world_emitters(lib);
  smash.clear();
  emitters.clear();
  auto read_ribbon = [&](std::string_view fname) -> std::string {
    for (const std::string& w : {w_low, fb_low}) {
      if (w.empty()) continue;
      std::string txt = read_vfs_text(vfs, "media/tracks/" + w + "/ribbon_00/" + std::string(fname));
      if (!txt.empty()) return txt;
    }
    return {};
  };
  if (const std::string se = read_ribbon("smashableeffects.xml"); !se.empty()) {
    parse_smashable_effects_xml(se, smash);
  }
  if (const std::string pe = read_ribbon("particleemitters.xml"); !pe.empty()) {
    parse_particle_emitters_xml(pe, emitters);
  }
  ParticleLibraryVfsAccess::bump_generation(lib);
}

}  // namespace world
