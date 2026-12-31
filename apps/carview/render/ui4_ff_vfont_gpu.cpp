// GPU Loop-Blinn Vector Font & CJK Bitmap mesh builder for ShiftFixedFuncUiExecutor (Wave P2-1).
#include "render/ui4_ff_vfont_gpu.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_set>

#include "render/ui4_ff_math.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

std::mutex g_prewarm_vfonts_mu;
std::unordered_map<std::string, Ui4VectorFont> g_prewarm_vfonts;

bool lookup_prewarmed_vfont(const std::string& key, Ui4VectorFont& out) {
  std::lock_guard<std::mutex> lk(g_prewarm_vfonts_mu);
  auto it = g_prewarm_vfonts.find(key);
  if (it == g_prewarm_vfonts.end()) return false;
  out = it->second;
  return true;
}

std::array<float, 4> decode_text_argb(uint32_t argb, bool gamma2_encode, bool use_xenos_pwl = true) {
  auto c = ui4_unpack_argb(argb);
  if (gamma2_encode) {
    auto fn = use_xenos_pwl ? ui4_xenos_pwl_to_linear : ui4_srgb_to_linear;
    c[0] = fn(c[0]);
    c[1] = fn(c[1]);
    c[2] = fn(c[2]);
  }
  return c;
}

std::vector<uint32_t> decode_utf16_codepoints(std::span<const uint16_t> utf16) {
  std::vector<uint32_t> cps;
  cps.reserve(utf16.size());
  for (size_t i = 0; i < utf16.size(); ++i) {
    const uint16_t w = utf16[i];
    if (w == 0u) break;
    if (w >= 0xD800u && w <= 0xDBFFu && i + 1u < utf16.size()) {
      const uint16_t lo = utf16[i + 1u];
      if (lo >= 0xDC00u && lo <= 0xDFFFu) {
        cps.push_back(0x10000u + ((uint32_t(w - 0xD800u) << 10u) | uint32_t(lo - 0xDC00u)));
        ++i;
        continue;
      }
    }
    cps.push_back(uint32_t(w));
  }
  return cps;
}

struct StyledCp {
  uint32_t cp = 0u;
  const Ui4VectorFont* font = nullptr;
  bool has_color = false;
  std::array<float, 4> rgba{};
};

bool parse_colour_tag(std::string_view val, bool gamma2_encode, float base_alpha, std::array<float, 4>& out_rgba) {
  while (!val.empty() && (val.front() == '\'' || val.front() == '"' || val.front() == ' ')) val.remove_prefix(1);
  while (!val.empty() && (val.back() == '\'' || val.back() == '"' || val.back() == ' ')) val.remove_suffix(1);
  float comps[4] = {255.0f, 255.0f, 255.0f, base_alpha * 255.0f};
  int idx = 0;
  size_t pos = 0u;
  while (pos < val.size() && idx < 4) {
    size_t comma = val.find(',', pos);
    std::string_view tok = (comma == std::string_view::npos) ? val.substr(pos) : val.substr(pos, comma - pos);
    while (!tok.empty() && tok.front() == ' ') tok.remove_prefix(1);
    while (!tok.empty() && tok.back() == ' ') tok.remove_suffix(1);
    if (tok.empty()) return false;
    float v = 0.0f;
    bool got = false;
    int frac_div = 0;
    for (char ch : tok) {
      if (ch >= '0' && ch <= '9') {
        got = true;
        if (frac_div == 0)
          v = v * 10.0f + float(ch - '0');
        else {
          frac_div *= 10;
          v += float(ch - '0') / float(frac_div);
        }
      } else if (ch == '.' && frac_div == 0) {
        frac_div = 1;
      }
    }
    if (!got) return false;
    comps[idx++] = v;
    if (comma == std::string_view::npos) break;
    pos = comma + 1u;
  }
  if (idx < 3) return false;
  for (int k = 0; k < 3; ++k) {
    const float c = std::clamp(comps[k] / 255.0f, 0.0f, 1.0f);
    out_rgba[size_t(k)] = gamma2_encode ? ui4_xenos_pwl_to_linear(c) : c;
  }
  out_rgba[3] = (idx == 4) ? std::clamp((comps[3] / 255.0f) * base_alpha, 0.0f, 1.0f) : base_alpha;
  return true;
}

float measure_line_width(std::span<const StyledCp> line, const Ui4VectorFont* def_vf, float eff_scale, float tracking) {
  float w = 0.0f;
  for (size_t i = 0; i < line.size(); ++i) {
    const uint32_t cp = line[i].cp;
    const Ui4VectorFont* vf = line[i].font ? line[i].font : def_vf;
    const float space_w = (vf ? vf->space_width : 0.25f) * eff_scale;
    if (cp == ' ' || cp == '\t') {
      w += (cp == '\t') ? (space_w * 4.0f) : space_w;
    } else if (vf && vf->find(cp)) {
      w += vf->find(cp)->advance * eff_scale;
    } else {
      w += 0.75f * eff_scale;
    }
    // Retail CR1Font GetCharMetrics adds tracking to every character on the line (including the last).
    w += tracking;
  }
  return w;
}

std::vector<std::vector<StyledCp>> layout_lines(const std::vector<StyledCp>& cps, const Ui4VectorFont* def_vf,
                                                float eff_scale, float tracking, float wrap_w, bool wordwrap) {
  std::vector<std::vector<StyledCp>> lines;
  std::vector<StyledCp> cur;
  for (const auto& sc : cps) {
    if (sc.cp == '\r') continue;
    if (sc.cp == '\n') {
      lines.push_back(std::move(cur));
      cur.clear();
      continue;
    }
    cur.push_back(sc);
    if (wordwrap && wrap_w > 1.0f && cur.size() > 1u && measure_line_width(cur, def_vf, eff_scale, tracking) > wrap_w) {
      size_t split = cur.size() - 1u;
      for (size_t k = cur.size() - 1u; k > 0u; --k) {
        if (cur[k].cp == ' ') {
          split = k;
          break;
        }
      }
      std::vector<StyledCp> head(cur.begin(), cur.begin() + ptrdiff_t(split));
      const size_t tail_start = (cur[split].cp == ' ') ? (split + 1u) : split;
      std::vector<StyledCp> tail(cur.begin() + ptrdiff_t(tail_start), cur.end());
      lines.push_back(std::move(head));
      cur = std::move(tail);
    }
  }
  lines.push_back(std::move(cur));
  return lines;
}

std::vector<StyledCp> parse_cr1_markup(const std::vector<uint32_t>& raw_cps, const Ui4VectorFont* base_vf,
                                       bool gamma2_encode, float base_alpha, Ui4VFontGpuCache& cache) {
  std::vector<StyledCp> out;
  out.reserve(raw_cps.size());
  const Ui4VectorFont* cur_font = base_vf;
  std::vector<const Ui4VectorFont*> font_stack;
  bool has_col = false;
  std::array<float, 4> cur_col{};

  for (size_t i = 0; i < raw_cps.size(); ++i) {
    if (raw_cps[i] == '{') {
      size_t close = i + 1u;
      while (close < raw_cps.size() && raw_cps[close] != '}' && raw_cps[close] != '\n') ++close;
      if (close < raw_cps.size() && raw_cps[close] == '}') {
        std::string tag;
        tag.reserve(close - i - 1u);
        for (size_t k = i + 1u; k < close; ++k) {
          tag.push_back(raw_cps[k] < 128u ? static_cast<char>(raw_cps[k]) : '?');
        }
        const std::string lo = shift::core::lower_ascii(tag);
        if (lo.rfind("colour=", 0) == 0 || lo.rfind("color=", 0) == 0) {
          const size_t eq = tag.find('=');
          std::array<float, 4> parsed{};
          if (parse_colour_tag(std::string_view(tag).substr(eq + 1u), gamma2_encode, base_alpha, parsed)) {
            cur_col = parsed;
            has_col = true;
          }
        } else if (lo.rfind("font=", 0) == 0) {
          std::string_view fv = std::string_view(tag).substr(5u);
          while (!fv.empty() && (fv.front() == '\'' || fv.front() == '"' || fv.front() == ' ')) fv.remove_prefix(1);
          while (!fv.empty() && (fv.back() == '\'' || fv.back() == '"' || fv.back() == ' ')) fv.remove_suffix(1);
          font_stack.push_back(cur_font);
          if (const Ui4VectorFont* nf = cache.resolve_vfont(fv)) cur_font = nf;
        } else if (lo == "font_pop" && !font_stack.empty()) {
          cur_font = font_stack.back();
          font_stack.pop_back();
        }
        // Retail CR1Font consumes all {...} spans (including unregistered {0} format placeholders) without glyphs.
        i = close;
        continue;
      }
    }
    out.push_back({raw_cps[i], cur_font, has_col, cur_col});
  }
  return out;
}

void emit_vfont_glyph_pass(const Ui4VectorGlyph& g, float pen_x, float baseline_y, float size_px, float ox, float oy,
                           bool y_up, const std::array<float, 4>& rgba, Ui4VFontMeshBuild& out) {
  const uint32_t base = static_cast<uint32_t>(out.vertices.size());
  out.vertices.reserve(out.vertices.size() + g.vertices.size());
  const float y_sign = y_up ? 1.0f : -1.0f;
  const float oy_signed = y_up ? -oy : oy;
  for (const auto& v : g.vertices) {
    Ui4VFontGpuVertex gv{};
    gv.pos[0] = pen_x + v.x * size_px + ox;
    gv.pos[1] = baseline_y + y_sign * v.y * size_px + oy_signed;
    gv.pos[2] = 0.0f;
    gv.uv[0] = v.u;
    gv.uv[1] = v.v;
    gv.sign = v.sign;
    std::memcpy(gv.color, rgba.data(), sizeof(gv.color));
    out.vertices.push_back(gv);
  }
  out.indices.reserve(out.indices.size() + g.indices.size());
  for (uint16_t idx : g.indices) out.indices.push_back(base + uint32_t(idx));
}

void emit_cjk_quad_pass(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                        const std::array<float, 4>& rgba, Ui4VFontMeshBuild& out) {
  const uint32_t base = static_cast<uint32_t>(out.vertices.size());
  const float xs[4] = {x0, x1, x1, x0};
  const float ys[4] = {y0, y0, y1, y1};
  const float us[4] = {u0, u1, u1, u0};
  const float vs[4] = {v0, v0, v1, v1};
  for (int k = 0; k < 4; ++k) {
    Ui4VFontGpuVertex gv{};
    gv.pos[0] = xs[k];
    gv.pos[1] = ys[k];
    gv.pos[2] = 0.0f;
    gv.uv[0] = us[k];
    gv.uv[1] = vs[k];
    gv.sign = 2.0f;
    std::memcpy(gv.color, rgba.data(), sizeof(gv.color));
    out.vertices.push_back(gv);
  }
  const uint32_t quad_idx[6] = {0u, 1u, 2u, 0u, 2u, 3u};
  for (uint32_t i : quad_idx) out.indices.push_back(base + i);
}

struct TextPassDesc {
  float ox = 0.0f;
  float oy = 0.0f;
  std::array<float, 4> rgba{};
};

std::vector<TextPassDesc> build_text_effect_passes(const ShiftUi4CmdDrawText& cmd, bool gamma2_encode,
                                                   float shadow_scale) {
  // Main text uses Xenos 4-segment PWL; drop-shadow & outline keep IEC 61966-2-1 (#518).
  const auto fill_rgba = decode_text_argb(cmd.color_argb, gamma2_encode, true);
  const auto shadow_rgba = decode_text_argb(cmd.effects.shadow_argb, gamma2_encode, false);
  const auto outline_rgba = decode_text_argb(cmd.effects.outline_argb, gamma2_encode, false);
  std::vector<TextPassDesc> passes;
  if (cmd.effects.shadow_enabled != 0u) {
    passes.push_back(
        {cmd.effects.shadow_offset[0] * shadow_scale, cmd.effects.shadow_offset[1] * shadow_scale, shadow_rgba});
  }
  if (cmd.effects.outline_enabled != 0u && cmd.effects.outline_thickness > 0.05f) {
    const float r = cmd.effects.outline_thickness;
    const float d = r * 0.70710678f;
    const float dirs[8][2] = {{-r, 0}, {r, 0}, {0, -r}, {0, r}, {-d, -d}, {d, -d}, {-d, d}, {d, d}};
    for (const auto& dir : dirs) passes.push_back({dir[0], dir[1], outline_rgba});
  }
  if (cmd.effects.bevel_enabled != 0u && cmd.effects.bevel_strength > 0.01f) {
    std::array<float, 4> bev = fill_rgba;
    const float s = std::clamp(cmd.effects.bevel_strength, 0.0f, 1.0f);
    for (int k = 0; k < 3; ++k) bev[size_t(k)] = std::clamp(bev[size_t(k)] * (1.0f + 0.5f * s), 0.0f, 1.0f);
    bev[3] *= s;
    passes.push_back({cmd.effects.bevel_offset[0], cmd.effects.bevel_offset[1], bev});
  }
  passes.push_back({0.0f, 0.0f, fill_rgba});
  return passes;
}

std::string extract_xml_attr_ci(std::string_view tag_lo, std::string_view tag_raw, std::string_view attr_lo) {
  size_t pos = tag_lo.find(attr_lo);
  while (pos != std::string_view::npos) {
    const bool boundary = (pos == 0u || tag_lo[pos - 1u] == ' ' || tag_lo[pos - 1u] == '\t' ||
                           tag_lo[pos - 1u] == '\r' || tag_lo[pos - 1u] == '\n');
    size_t i = pos + attr_lo.size();
    while (i < tag_lo.size() && (tag_lo[i] == ' ' || tag_lo[i] == '\t')) ++i;
    if (boundary && i < tag_lo.size() && tag_lo[i] == '=') {
      ++i;
      while (i < tag_lo.size() && (tag_lo[i] == ' ' || tag_lo[i] == '\t')) ++i;
      if (i < tag_raw.size() && (tag_raw[i] == '"' || tag_raw[i] == '\'')) {
        const char q = tag_raw[i++];
        const size_t end = tag_raw.find(q, i);
        if (end != std::string_view::npos) return std::string(tag_raw.substr(i, end - i));
      }
    }
    pos = tag_lo.find(attr_lo, pos + attr_lo.size());
  }
  return {};
}

}  // namespace

Ui4VFontGpuCache::Ui4VFontGpuCache() = default;
Ui4VFontGpuCache::~Ui4VFontGpuCache() = default;

void Ui4VFontGpuCache::set_vfs(const shift::vfs::VirtualFileSystem* vfs) {
  if (vfs_ == vfs) return;
  vfs_ = vfs;
  fonts_zip_.reset();
  fonts_zip_checked_ = false;
  missing_vfonts_.clear();
  ++font_gen_;
}

void Ui4VFontGpuCache::load_fontmap_xml(std::string_view xml) {
  const std::string lo = shift::core::lower_ascii(xml);
  size_t pos = 0u;
  while ((pos = lo.find("<mapping", pos)) != std::string::npos) {
    const size_t end = lo.find('>', pos);
    if (end == std::string::npos) break;
    const std::string_view tag_lo(lo.data() + pos, end - pos + 1u);
    const std::string_view tag_raw(xml.data() + pos, end - pos + 1u);
    const std::string fname = shift::core::lower_ascii(extract_xml_attr_ci(tag_lo, tag_raw, "fontname"));
    const std::string target = shift::core::lower_ascii(extract_xml_attr_ci(tag_lo, tag_raw, "target"));
    if (!fname.empty() && !target.empty()) fontmap_[fname] = target;
    pos = end + 1u;
  }
  missing_vfonts_.clear();
  ++font_gen_;
}

std::string Ui4VFontGpuCache::map_font_key(std::string_view font_name) const {
  const std::string key = shift::core::lower_ascii(font_name);
  if (auto it = fontmap_.find(key); it != fontmap_.end() && !it->second.empty()) return it->second;
  return key;
}

void Ui4VFontGpuCache::ensure_fonts_zip_loaded() {
  if (fonts_zip_checked_ || !vfs_) return;
  fonts_zip_checked_ = true;
  auto zip = std::make_unique<shift::vfs::StreamingZipArchive>();
  const std::array<const char*, 2> zip_paths = {"media/ui/fonts.zip", "media/ui/fonts/fonts.zip"};
  for (const char* zp : zip_paths) {
    if (zip->open(*vfs_, zp, nullptr) && zip->is_open()) {
      fonts_zip_ = std::move(zip);
      break;
    }
  }
  std::vector<uint8_t> fm_bytes;
  if (fonts_zip_ && fonts_zip_->read_member("fontmap.xml", fm_bytes) && !fm_bytes.empty()) {
    load_fontmap_xml(std::string_view(reinterpret_cast<const char*>(fm_bytes.data()), fm_bytes.size()));
    return;
  }
  const std::array<const char*, 2> loose_maps = {"media/ui/fonts/fontmap.xml", "media/ui/fontmap.xml"};
  for (const char* mp : loose_maps) {
    if (vfs_->read_file(mp, fm_bytes, nullptr) && !fm_bytes.empty()) {
      load_fontmap_xml(std::string_view(reinterpret_cast<const char*>(fm_bytes.data()), fm_bytes.size()));
      return;
    }
  }
}

bool Ui4VFontGpuCache::try_load_vfont_from_zip(std::string_view stem, Ui4VectorFont& out_font) const {
  if (!fonts_zip_ || !fonts_zip_->is_open() || !codecs_.decode_vfont || stem.empty()) return false;
  const std::string s(stem);
  const std::array<std::string, 3> members = {
      s + "ru_vector_aa.dt",
      s + "_vector_aa.dt",
      s + ".dt",
  };
  std::vector<uint8_t> bytes;
  for (const auto& name : members) {
    std::string resolved = name;
    if (!fonts_zip_->has_member(resolved) && !fonts_zip_->find_by_basename(name, resolved)) continue;
    bytes.clear();
    if (fonts_zip_->read_member(resolved, bytes) && !bytes.empty() && codecs_.decode_vfont(bytes, out_font) &&
        !out_font.glyphs.empty()) {
      return true;
    }
  }
  return false;
}

bool Ui4VFontGpuCache::try_load_vfont_from_vfs(std::string_view stem, Ui4VectorFont& out_font) const {
  if (!vfs_ || !codecs_.decode_vfont || stem.empty()) return false;
  const std::string s(stem);
  const std::array<std::string, 6> candidates = {
      "media/ui/fonts/" + s + "ru_vector_aa.dt",
      "media/ui/fonts/" + s + "_vector_aa.dt",
      "media/ui/fonts/" + s + ".dt",
      "media/ui/" + s + "_vector_aa.dt",
      s + "_vector_aa.dt",
      s,
  };
  std::vector<uint8_t> bytes;
  for (const auto& vp : candidates) {
    bytes.clear();
    if (vfs_->read_file(vp, bytes, nullptr) && !bytes.empty() && codecs_.decode_vfont(bytes, out_font) &&
        !out_font.glyphs.empty()) {
      return true;
    }
  }
  return false;
}

void Ui4VFontGpuCache::register_vfont(std::string_view font_name, Ui4VectorFont font) {
  const std::string key = shift::core::lower_ascii(font_name);
  missing_vfonts_.erase(key);
  vfonts_[key] = std::move(font);
  ++font_gen_;
}

void Ui4VFontGpuCache::register_cjk_glyph(uint32_t code_point, Ui4CjkGlyphImage glyph) {
  registered_cjk_[code_point] = std::move(glyph);
  cjk_slots_.erase(code_point);
  ++font_gen_;
}

const Ui4VectorFont* Ui4VFontGpuCache::resolve_vfont(std::string_view font_name) {
  const std::string key = shift::core::lower_ascii(font_name);
  if (auto it = vfonts_.find(key); it != vfonts_.end()) return &it->second;
  ensure_fonts_zip_loaded();
  const std::string mapped = map_font_key(key);
  if (auto it = vfonts_.find(mapped); it != vfonts_.end()) return &it->second;
  if (missing_vfonts_.count(key) != 0u) {
    ++unresolved_fonts_;
    return nullptr;
  }
  if (!vfs_ || !codecs_.decode_vfont) {
    ++unresolved_fonts_;
    missing_vfonts_[key] = true;
    return nullptr;
  }

  Ui4VectorFont parsed;
  const bool loaded =
      lookup_prewarmed_vfont(mapped, parsed) || (mapped != key && lookup_prewarmed_vfont(key, parsed)) ||
      try_load_vfont_from_zip(mapped, parsed) || (mapped != key && try_load_vfont_from_zip(key, parsed)) ||
      try_load_vfont_from_vfs(mapped, parsed) || (mapped != key && try_load_vfont_from_vfs(key, parsed));
  if (loaded) {
    auto [it, ok] = vfonts_.emplace(mapped, std::move(parsed));
    return &it->second;
  }
  ++unresolved_fonts_;
  missing_vfonts_[key] = true;
  return nullptr;
}

const Ui4VFontGpuCache::CjkSlot* Ui4VFontGpuCache::ensure_cjk_glyph(uint32_t cp) {
  if (auto it = cjk_slots_.find(cp); it != cjk_slots_.end()) return &it->second;
  Ui4CjkGlyphImage img{};
  bool got = false;
  if (auto it = registered_cjk_.find(cp); it != registered_cjk_.end()) {
    img = it->second;
    got = true;
  } else if (codecs_.decode_cjk_glyph) {
    got = codecs_.decode_cjk_glyph(cp, img);
  }
  if (!got || img.width <= 0 || img.height <= 0 || img.coverage_r8.size() < size_t(img.width) * size_t(img.height)) {
    return nullptr;
  }
  if (cjk_atlas_.size() != size_t(kCjkAtlasDim) * kCjkAtlasDim) {
    cjk_atlas_.assign(size_t(kCjkAtlasDim) * kCjkAtlasDim, 0u);
  }
  if (cjk_pen_x_ + uint32_t(img.width) + 1u >= kCjkAtlasDim) {
    cjk_pen_x_ = 1u;
    cjk_pen_y_ += cjk_row_h_ + 1u;
    cjk_row_h_ = 0u;
  }
  if (cjk_pen_y_ + uint32_t(img.height) + 1u >= kCjkAtlasDim) return nullptr;

  for (int y = 0; y < img.height; ++y) {
    std::memcpy(cjk_atlas_.data() + size_t(cjk_pen_y_ + uint32_t(y)) * kCjkAtlasDim + cjk_pen_x_,
                img.coverage_r8.data() + size_t(y) * size_t(img.width), size_t(img.width));
  }
  CjkSlot slot{};
  slot.u0 = float(cjk_pen_x_) / float(kCjkAtlasDim);
  slot.v0 = float(cjk_pen_y_) / float(kCjkAtlasDim);
  slot.u1 = float(cjk_pen_x_ + uint32_t(img.width)) / float(kCjkAtlasDim);
  slot.v1 = float(cjk_pen_y_ + uint32_t(img.height)) / float(kCjkAtlasDim);
  slot.advance_em = img.advance_em;
  slot.ea_scale = img.ea_scale;
  cjk_pen_x_ += uint32_t(img.width) + 1u;
  cjk_row_h_ = std::max(cjk_row_h_, uint32_t(img.height));
  cjk_atlas_dirty_ = true;
  auto [it, ok] = cjk_slots_.emplace(cp, slot);
  return &it->second;
}

namespace {
float compute_vfont_start_y(const ShiftUi4CmdDrawText& cmd, const Ui4VectorFont* vf, float size_px, float ascent_px,
                            float line_h, float box_h, size_t line_count, bool y_up, bool fm3_text_origin) {
  if (!y_up) {
    float y = float(cmd.xy_offset[1]) - cmd.scroll_v + size_px;
    if (box_h > 1.0f) {
      const float total_h = float(line_count) * line_h;
      if (cmd.vert_align == 1u)
        y += 0.5f * (box_h - total_h);
      else if (cmd.vert_align == 2u)
        y += (box_h - total_h);
    }
    return y;
  }
  float out_y = 0.0f;
  const float base_h = fm3_text_origin ? ((vf ? vf->line_height_em : 1.18f) * cmd.explicit_h) : cmd.explicit_h;
  if (cmd.vert_align == 1u) {
    out_y = 0.5f * ((fm3_text_origin && cmd.xy_offset[1] > 0) ? std::min(base_h, float(cmd.xy_offset[1])) : base_h);
  } else if (cmd.vert_align == 2u) {
    out_y = base_h;
  } else if (cmd.vert_align == 3u) {
    out_y = 0.75f * base_h;
  } else if (cmd.vert_align == 4u) {
    out_y = 0.25f * base_h;
  }
  return out_y + cmd.scroll_v - ascent_px;
}
}  // namespace

bool Ui4VFontGpuCache::build_text_mesh(const ShiftUi4CmdDrawText& cmd, std::string_view font_name,
                                       std::span<const uint16_t> utf16, bool gamma2_encode, Ui4VFontMeshBuild& out,
                                       bool y_up, bool fm3_text_origin) {
  out = {};
  const auto raw_cps = decode_utf16_codepoints(utf16);
  if (raw_cps.empty()) return true;

  const Ui4VectorFont* vf = resolve_vfont(font_name);
  if (!vf && registered_cjk_.empty() && !codecs_.decode_cjk_glyph) return false;

  const float base_alpha = float((cmd.color_argb >> 24u) & 0xFFu) / 255.0f;
  const auto styled_cps = parse_cr1_markup(raw_cps, vf, gamma2_encode, base_alpha, *this);
  if (styled_cps.empty()) return true;

  // Retail CR1Font: size_px is in 72 DPI points -> multiply by 4/3 (96/72) in Y-up Anark space (#469).
  const float size_px = (std::isfinite(cmd.size_px) && cmd.size_px > 1.0f) ? cmd.size_px : 24.0f;
  const float eff_scale = y_up ? (size_px * (4.0f / 3.0f)) : size_px;
  const float ascent_px = (vf ? vf->ascent_em : 0.85f) * eff_scale;
  const float line_h = (vf ? vf->line_height_em : 1.18f) * eff_scale + cmd.leading;
  const float box_w = y_up ? ((cmd.box_mode == 0u) ? cmd.explicit_w : float(std::max(0, cmd.box_w)))
                           : ((cmd.explicit_w > 1.0f) ? cmd.explicit_w : float(std::max(0, cmd.box_w)));
  const float box_h = (cmd.explicit_h > 1.0f) ? cmd.explicit_h : float(std::max(0, cmd.box_h));
  const bool wordwrap = y_up ? (cmd.box_mode != 0u && cmd.effects.wordwrap != 0u) : (cmd.effects.wordwrap != 0u);
  const auto lines = layout_lines(styled_cps, vf, eff_scale, cmd.tracking, box_w, wordwrap);

  const float line_step = y_up ? -line_h : line_h;
  const float start_y =
      compute_vfont_start_y(cmd, vf, size_px, ascent_px, line_h, box_h, lines.size(), y_up, fm3_text_origin);

  // Retail CR1Font drop-shadow multiplies shadow_offset by font->scale_x/y = eff_scale / design_size (CAFF m+24).
  const float design_size = (vf && vf->design_size > 0.0f) ? vf->design_size : 14.0f;
  const float shadow_scale = y_up ? (eff_scale / design_size) : 1.0f;
  const auto passes = build_text_effect_passes(cmd, gamma2_encode, shadow_scale);
  for (const auto& pass : passes) {
    const bool is_main_pass = (pass.ox == 0.0f && pass.oy == 0.0f);
    for (size_t li = 0; li < lines.size(); ++li) {
      const auto& line = lines[li];
      const float lw = measure_line_width(line, vf, eff_scale, cmd.tracking);
      float pen_x = 0.0f;
      if (y_up) {
        // TU4 out_x = {0, -0.5*bw, -bw} and +0.5*bw/+bw cancel identically to -scroll_h - {0, 0.5*lw, lw} (#469/#529).
        const float x0 = -cmd.scroll_h;
        if (cmd.horz_align == 1u)
          pen_x = x0 - 0.5f * lw;
        else if (cmd.horz_align == 2u)
          pen_x = x0 - lw;
        else
          pen_x = x0;
      } else {
        pen_x = float(cmd.xy_offset[0]) - cmd.scroll_h;
        if (box_w > 1.0f) {
          if (cmd.horz_align == 1u)
            pen_x += 0.5f * (box_w - lw);
          else if (cmd.horz_align == 2u)
            pen_x += (box_w - lw);
        }
      }
      const float base_y = start_y + float(li) * line_step;
      for (const auto& sc : line) {
        const Ui4VectorFont* cf = sc.font ? sc.font : vf;
        const float space_w = (cf ? cf->space_width : 0.25f) * eff_scale;
        if (sc.cp == ' ' || sc.cp == '\t') {
          pen_x += ((sc.cp == '\t') ? (space_w * 4.0f) : space_w) + cmd.tracking;
          continue;
        }
        const auto& col = (is_main_pass && sc.has_color) ? sc.rgba : pass.rgba;
        if (cf) {
          if (const auto* g = cf->find(sc.cp)) {
            emit_vfont_glyph_pass(*g, pen_x, base_y, eff_scale, pass.ox, pass.oy, y_up, col, out);
            pen_x += g->advance * eff_scale + cmd.tracking;
            continue;
          }
        }
        if (const auto* cs = ensure_cjk_glyph(sc.cp)) {
          const float cell_px = eff_scale * cs->ea_scale;
          const float y0 = y_up ? (base_y + cell_px * 0.85f - pass.oy) : (base_y - cell_px * 0.85f + pass.oy);
          const float y1 = y_up ? (y0 - cell_px) : (y0 + cell_px);
          emit_cjk_quad_pass(pen_x + pass.ox, y0, pen_x + cell_px + pass.ox, y1, cs->u0, cs->v0, cs->u1, cs->v1, col,
                             out);
          out.used_cjk_atlas = true;
          pen_x += cs->advance_em * eff_scale + cmd.tracking;
          continue;
        }
        if (is_main_pass) ++out.missing_glyphs;
        pen_x += space_w + cmd.tracking;
      }
    }
  }
  return true;
}

void Ui4VFontGpuCache::clear() {
  fonts_zip_.reset();
  fonts_zip_checked_ = false;
  fontmap_.clear();
  vfonts_.clear();
  missing_vfonts_.clear();
  registered_cjk_.clear();
  cjk_slots_.clear();
  cjk_atlas_.clear();
  cjk_pen_x_ = 1u;
  cjk_pen_y_ = 1u;
  cjk_row_h_ = 0u;
  cjk_atlas_dirty_ = false;
  unresolved_fonts_ = 0u;
  ++font_gen_;
}

void prewarm_ui4_vfonts_from_vfs(const shift::vfs::VirtualFileSystem* vfs, const Ui4AssetCodecs& codecs) {
  if (!vfs || !codecs.decode_vfont) return;
  auto zip = std::make_unique<shift::vfs::StreamingZipArchive>();
  const std::array<const char*, 2> zip_paths = {"media/ui/fonts.zip", "media/ui/fonts/fonts.zip"};
  bool opened = false;
  for (const char* zp : zip_paths) {
    if (zip->open(*vfs, zp, nullptr) && zip->is_open()) {
      opened = true;
      break;
    }
  }
  if (!opened) return;
  std::unordered_map<std::string, Ui4VectorFont> decoded;
  std::vector<uint8_t> bytes;
  for (const std::string& member : zip->list_members_with_suffix(".dt")) {
    const size_t slash = member.find_last_of("/\\");
    std::string base = shift::core::lower_ascii((slash == std::string::npos) ? member : member.substr(slash + 1u));
    std::string stem = base;
    if (shift::core::iends_with_ascii(stem, "ru_vector_aa.dt"))
      stem.resize(stem.size() - 15u);
    else if (shift::core::iends_with_ascii(stem, "_vector_aa.dt"))
      stem.resize(stem.size() - 13u);
    else if (shift::core::iends_with_ascii(stem, ".dt"))
      stem.resize(stem.size() - 3u);
    if (stem.empty() || decoded.count(stem) != 0u) continue;
    bytes.clear();
    Ui4VectorFont font{};
    if (zip->read_member(member, bytes) && !bytes.empty() && codecs.decode_vfont(bytes, font) && !font.glyphs.empty()) {
      decoded.emplace(std::move(stem), std::move(font));
    }
  }
  if (!decoded.empty()) {
    std::lock_guard<std::mutex> lk(g_prewarm_vfonts_mu);
    for (auto& [k, v] : decoded) g_prewarm_vfonts.try_emplace(k, std::move(v));
  }
}

}  // namespace carview
