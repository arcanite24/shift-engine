// GPU Loop-Blinn Vector Font & CJK Bitmap mesh builder for ShiftFixedFuncUiExecutor (Wave P2-1).
// Title-agnostic shared engine module: decodes Fonts.zip CAFF .dt & CJK glyphs via injected codecs.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/forzatech_ui4_stream_wire.h"

namespace shift::vfs {
class StreamingZipArchive;
class VirtualFileSystem;
}  // namespace shift::vfs

namespace carview {

struct Ui4VectorVertex {
  float x = 0.0f;
  float y = 0.0f;
  float u = 0.0f;
  float v = 0.0f;
  float sign = 1.0f;  // +1 inside curve, -1 outer skirt, 0 solid interior
};

struct Ui4VectorGlyph {
  uint32_t code_point = 0u;
  float advance = 0.0f;
  std::vector<Ui4VectorVertex> vertices;
  std::vector<uint16_t> indices;
};

struct Ui4VectorFont {
  float space_width = 0.25f;
  float design_size = 14.0f;     // CAFF m+24 design size (CR1Font scale = eff_scale / design_size)
  float ascent_em = 0.85f;       // CAFF m+56 / em_size
  float line_height_em = 1.18f;  // (CAFF m+56 - m+60) / em_size
  std::unordered_map<uint32_t, Ui4VectorGlyph> glyphs;
  const Ui4VectorGlyph* find(uint32_t cp) const {
    const auto it = glyphs.find(cp);
    return (it != glyphs.end()) ? &it->second : nullptr;
  }
};

struct Ui4CjkGlyphImage {
  int width = 0;
  int height = 0;
  float advance_em = 0.75f;
  float ea_scale = 0.65f;
  std::vector<uint8_t> coverage_r8;
};

struct Ui4XdsBlockLevel {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> blocks;
};

struct Ui4XdsBlocks {
  uint32_t bc_format = 0;  // 0=rgba8, 1=bc1, 2=bc2, 3=bc3, 4=bc4, 5=bc5
  uint32_t block_bytes = 0;
  uint32_t block_texels = 0;
  std::array<uint8_t, 4> swizzle{0, 1, 2, 3};  // 0..3=R,G,B,A, 4=ZERO, 5=ONE
  bool is_srgb = false;
  std::vector<Ui4XdsBlockLevel> levels;
};

struct Ui4AssetCodecs {
  std::function<bool(std::span<const uint8_t> raw, uint32_t& out_w, uint32_t& out_h, std::vector<uint8_t>& out_rgba)>
      decode_xds;
  std::function<bool(std::span<const uint8_t> raw, Ui4XdsBlocks& out_blocks)> decode_xds_blocks;
  std::function<bool(std::span<const uint8_t> raw)> is_xds_srgb;
  std::function<bool(std::span<const uint8_t> raw, Ui4VectorFont& out_font)> decode_vfont;
  std::function<bool(uint32_t code_point, Ui4CjkGlyphImage& out_glyph)> decode_cjk_glyph;
};

struct Ui4VFontGpuVertex {
  float pos[3];
  float uv[2];
  float sign;      // +1 inside curve, -1 outer skirt, 0 solid interior, +2 CJK bitmap quad
  float color[4];  // RGBA (linearized when gamma2_encode is true)
};

struct Ui4VFontMeshBuild {
  std::vector<Ui4VFontGpuVertex> vertices;
  std::vector<uint32_t> indices;
  uint32_t missing_glyphs = 0;
  bool used_cjk_atlas = false;
};

class Ui4VFontGpuCache {
 public:
  Ui4VFontGpuCache();
  ~Ui4VFontGpuCache();
  Ui4VFontGpuCache(const Ui4VFontGpuCache&) = delete;
  Ui4VFontGpuCache& operator=(const Ui4VFontGpuCache&) = delete;

  void set_vfs(const shift::vfs::VirtualFileSystem* vfs);
  void set_codecs(Ui4AssetCodecs codecs) { codecs_ = std::move(codecs), ++font_gen_; }

  // Parses retail FontMap.xml (<mapping fontname="..." target="..."/>) for 1-letter / style-key font resolution.
  void load_fontmap_xml(std::string_view xml);
  std::string map_font_key(std::string_view font_name) const;

  void register_vfont(std::string_view font_name, Ui4VectorFont font);
  void register_cjk_glyph(uint32_t code_point, Ui4CjkGlyphImage glyph);

  const Ui4VectorFont* resolve_vfont(std::string_view font_name);

  bool build_text_mesh(const ShiftUi4CmdDrawText& cmd, std::string_view font_name, std::span<const uint16_t> utf16,
                       bool gamma2_encode, Ui4VFontMeshBuild& out, bool y_up = false, bool fm3_text_origin = false);

  uint32_t cjk_atlas_dim() const { return kCjkAtlasDim; }
  const std::vector<uint8_t>& cjk_atlas_r8() const { return cjk_atlas_; }
  bool cjk_atlas_dirty() const { return cjk_atlas_dirty_; }
  void clear_cjk_atlas_dirty() { cjk_atlas_dirty_ = false; }

  uint32_t unresolved_font_count() const { return unresolved_fonts_; }
  uint64_t font_generation() const { return font_gen_; }
  void clear();

 private:
  static constexpr uint32_t kCjkAtlasDim = 512u;

  struct CjkSlot {
    float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
    float advance_em = 0.75f;
    float ea_scale = 0.65f;
  };

  void ensure_fonts_zip_loaded();
  bool try_load_vfont_from_zip(std::string_view stem, Ui4VectorFont& out_font) const;
  bool try_load_vfont_from_vfs(std::string_view stem, Ui4VectorFont& out_font) const;
  const CjkSlot* ensure_cjk_glyph(uint32_t cp);

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  Ui4AssetCodecs codecs_{};
  std::unique_ptr<shift::vfs::StreamingZipArchive> fonts_zip_;
  bool fonts_zip_checked_ = false;
  std::unordered_map<std::string, std::string> fontmap_;
  std::unordered_map<std::string, Ui4VectorFont> vfonts_;
  std::unordered_map<std::string, bool> missing_vfonts_;
  std::unordered_map<uint32_t, Ui4CjkGlyphImage> registered_cjk_;
  std::unordered_map<uint32_t, CjkSlot> cjk_slots_;
  std::vector<uint8_t> cjk_atlas_;
  uint32_t cjk_pen_x_ = 1u;
  uint32_t cjk_pen_y_ = 1u;
  uint32_t cjk_row_h_ = 0u;
  bool cjk_atlas_dirty_ = false;
  uint32_t unresolved_fonts_ = 0u;
  uint64_t font_gen_ = 1u;
};

// Pre-decodes all retail .dt vector fonts from media/ui/fonts.zip off the render thread
// (during Phase-2 background prewarm) so opening HUD/Pause/World Map never stalls on Loop-Blinn decode.
void prewarm_ui4_vfonts_from_vfs(const shift::vfs::VirtualFileSystem* vfs, const Ui4AssetCodecs& codecs);

}  // namespace carview
