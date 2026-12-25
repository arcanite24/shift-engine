#include "pgeo_vegetation_collector.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fh1data/vegetation_pgeo.h"

namespace world {
namespace {

std::string format_veg_tex_hint(const fh1::PvsTexture& pt) {
  char buf[40];
  if (pt.type == fh1::kPvsTextureBix) {
    std::snprintf(buf, sizeof(buf), "_0x%08X.bix", pt.id);
    return buf;
  }
  if (pt.type == fh1::kPvsTextureCaff) {
    std::snprintf(buf, sizeof(buf), "_0x%08X.bin", pt.id);
    return buf;
  }
  return {};
}

uint32_t pack_ao_rgba(float ao) {
  const uint32_t v = static_cast<uint32_t>(std::clamp(ao * 255.0f + 0.5f, 0.0f, 255.0f));
  return v | (v << 8u) | (v << 16u) | 0xFF000000u;
}

}  // namespace

void append_pgeo_vegetation_tile(const fh1::PgeoTile& tile, const fh1::PvsObjectTable& pvs_table, double focus_x,
                                 double focus_z, std::vector<WorldVisualBatch>& out_batches) {
  if (!tile.vegetation || pvs_table.textures.empty()) return;
  const fh1::PgeoVegTile& veg = *tile.vegetation;
  if (veg.batches.empty()) return;

  const double min_x = std::min(double(veg.box_min[0]), double(veg.box_max[0]));
  const double max_x = std::max(double(veg.box_min[0]), double(veg.box_max[0]));
  const double min_z = std::min(double(veg.box_min[2]), double(veg.box_max[2]));
  const double max_z = std::max(double(veg.box_min[2]), double(veg.box_max[2]));
  const double dx = std::max({0.0, min_x - focus_x, focus_x - max_x});
  const double dz = std::max({0.0, min_z - focus_z, focus_z - max_z});
  const double dist = std::sqrt(dx * dx + dz * dz);

  // Keep a generous recenter margin so moving between streaming snaps never exposes missing tiles.
#ifdef __ANDROID__
  constexpr double kRecenterMarginM = 60.0;
#else
  constexpr double kRecenterMarginM = 120.0;
#endif
  const float fade_band = (std::isfinite(veg.fade_band) && veg.fade_band > 0.5f) ? veg.fade_band : 20.0f;

  for (const auto& vb : veg.batches) {
    if (vb.veg_type != 0u || vb.tex_ref_idx >= tile.references.size()) continue;
    const uint32_t tex_idx = tile.references[vb.tex_ref_idx].first;
    if (tex_idx >= pvs_table.textures.size()) continue;
    const auto& ptex = pvs_table.textures[tex_idx];
    if (ptex.id == 0u || (ptex.type != fh1::kPvsTextureBix && ptex.type != fh1::kPvsTextureCaff)) continue;

    for (size_t lod = 0; lod < 3u; ++lod) {
      const auto& quads = vb.lods[lod].quads;
      if (quads.empty()) continue;
      float fade_end = (std::isfinite(veg.lod_dists[lod]) && veg.lod_dists[lod] > 1.0f) ? veg.lod_dists[lod] : 150.0f;
#ifdef __ANDROID__
      fade_end = std::min(fade_end, 55.0f);
#endif
      if (dist > double(fade_end) + kRecenterMarginM) continue;
      const float fade_start = std::max(0.0f, fade_end - fade_band);

      WorldVisualBatch b{};
      b.tex_record_id = ptex.id;
      b.tex_member_hint = format_veg_tex_hint(ptex);
      b.effect_name = "PROC_VEGETATION";
      b.material_flags = kMatTextured | kMatCutout | kMatFoliage;
      b.blend_mode = 1u;  // kCoverage (hardware A2C, two-sided)
      b.layers = 4u;      // kBillboard -> kFlagBillboard | kFlagGrass = PROC_VEGETATION
      b.is_grass = true;
      b.tiling[0] = 1.0f;
      b.tiling[1] = 1.0f;
      b.tiling[2] = fade_start;
      b.tiling[3] = fade_end;
      b.aabb_min = {1e30f, 1e30f, 1e30f};
      b.aabb_max = {-1e30f, -1e30f, -1e30f};
      b.vertices.reserve(quads.size() * 4u);
      b.indices.reserve(quads.size() * 6u);

      for (const auto& q : quads) {
        if (!std::isfinite(q.pos[0]) || !std::isfinite(q.pos[1]) || !std::isfinite(q.pos[2])) continue;
        if (!std::isfinite(q.half_width) || !std::isfinite(q.height) || q.half_width <= 0.01f || q.height <= 0.01f) {
          continue;
        }
        const uint32_t col = pack_ao_rgba(q.ao);
        const float v_top = std::min(q.v0, q.v1);
        const float v_bot = std::max(q.v0, q.v1);
        const std::array<std::array<float, 2>, 4> off{{
            {-q.half_width, 0.0f},
            {q.half_width, 0.0f},
            {q.half_width, q.height},
            {-q.half_width, q.height},
        }};
        const std::array<std::array<float, 2>, 4> uv{{
            {q.u0, v_bot},
            {q.u1, v_bot},
            {q.u1, v_top},
            {q.u0, v_top},
        }};
        const uint32_t vbase = static_cast<uint32_t>(b.vertices.size());
        for (size_t c = 0; c < 4u; ++c) {
          WorldVisualVertex v{};
          v.pos = q.pos;
          v.normal = q.normal;
          v.uv0 = uv[c];
          v.uv1 = off[c];
          v.rgba = col;
          b.vertices.push_back(v);
        }
        b.indices.insert(b.indices.end(), {vbase, vbase + 1u, vbase + 2u, vbase, vbase + 2u, vbase + 3u});
        b.aabb_min[0] = std::min(b.aabb_min[0], q.pos[0] - q.half_width);
        b.aabb_min[1] = std::min(b.aabb_min[1], q.pos[1]);
        b.aabb_min[2] = std::min(b.aabb_min[2], q.pos[2] - q.half_width);
        b.aabb_max[0] = std::max(b.aabb_max[0], q.pos[0] + q.half_width);
        b.aabb_max[1] = std::max(b.aabb_max[1], q.pos[1] + q.height);
        b.aabb_max[2] = std::max(b.aabb_max[2], q.pos[2] + q.half_width);
      }
      if (!b.indices.empty()) out_batches.push_back(std::move(b));
    }
  }
}

}  // namespace world
