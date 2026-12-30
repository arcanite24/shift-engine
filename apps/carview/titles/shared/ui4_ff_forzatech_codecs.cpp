// ForzaTech XDS / CAFF vfont / CJK bitmap codec adapter injected into ShiftFixedFuncUiExecutor (Q015-clean).
#include "titles/shared/ui4_ff_forzatech_codecs.h"

#include "fh1data/vfont.h"
#include "fh1data/xds.h"

namespace carview {

Ui4AssetCodecs make_forzatech_ui4_asset_codecs() {
  Ui4AssetCodecs codecs{};
  codecs.decode_xds = [](std::span<const uint8_t> raw, uint32_t& out_w, uint32_t& out_h,
                         std::vector<uint8_t>& out_rgba) -> bool {
    fh1::XdsResult decoded = fh1::decode_xds(raw, /*all_levels=*/false);
    const bool ok = (decoded.status == fh1::XdsStatus::kOk || decoded.status == fh1::XdsStatus::kBaseOnly);
    if (!ok || decoded.levels.empty() || decoded.levels[0].rgba.empty()) return false;
    out_w = decoded.levels[0].width;
    out_h = decoded.levels[0].height;
    out_rgba = std::move(decoded.levels[0].rgba);
    return true;
  };
  codecs.decode_xds_blocks = [](std::span<const uint8_t> raw, Ui4XdsBlocks& out_blocks) -> bool {
    fh1::XdsBlocks parsed{};
    if (!fh1::extract_xds_blocks(raw, parsed, nullptr) || parsed.levels.empty()) return false;
    out_blocks = {};
    out_blocks.bc_format = static_cast<uint32_t>(parsed.format);
    out_blocks.block_bytes = parsed.block_bytes;
    out_blocks.block_texels = parsed.block_texels;
    out_blocks.swizzle = parsed.swizzle;
    out_blocks.is_srgb = parsed.header.gamma;
    out_blocks.levels.reserve(parsed.levels.size());
    for (auto& lv : parsed.levels) {
      out_blocks.levels.push_back({lv.width, lv.height, std::move(lv.blocks)});
    }
    return true;
  };
  codecs.is_xds_srgb = [](std::span<const uint8_t> raw) -> bool {
    fh1::XdsHeader h{};
    return fh1::parse_xds_header(raw, h, nullptr) && h.gamma;
  };
  codecs.decode_vfont = [](std::span<const uint8_t> raw, Ui4VectorFont& out_font) -> bool {
    fh1::VFont parsed;
    if (!fh1::parse_vfont(raw, parsed, nullptr) || parsed.glyphs.empty()) return false;
    out_font = {};
    out_font.space_width = parsed.space_width;
    if (parsed.design_size > 0.0f) out_font.design_size = parsed.design_size;
    if (parsed.em_size > 0u && parsed.line_top > parsed.line_bottom) {
      out_font.ascent_em = float(parsed.line_top) / float(parsed.em_size);
      out_font.line_height_em = float(parsed.line_top - parsed.line_bottom) / float(parsed.em_size);
    }
    for (const auto& [cp, g] : parsed.glyphs) {
      Ui4VectorGlyph dst{};
      dst.code_point = g.code_point;
      dst.advance = g.advance;
      dst.vertices.reserve(g.vertices.size());
      for (const auto& v : g.vertices) dst.vertices.push_back({v.x, v.y, v.u, v.v, v.sign});
      dst.indices = g.indices;
      out_font.glyphs.emplace(cp, std::move(dst));
    }
    return true;
  };
  return codecs;
}

}  // namespace carview
