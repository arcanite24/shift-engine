#include "fh2_pgeo_billboards.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace world {
namespace {

std::string format_pvs_tex_hint(const fh1::PvsTexture& pt) {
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

uint32_t pack_rgba(const std::array<uint8_t, 4>& c) {
  return uint32_t(c[0]) | (uint32_t(c[1]) << 8u) | (uint32_t(c[2]) << 16u) | (uint32_t(c[3]) << 24u);
}

void expand_aabb(WorldVisualBatch& b, const std::array<float, 3>& p, float hw, float h) {
  if (b.vertices.empty()) {
    b.aabb_min = {p[0] - hw, p[1], p[2] - hw};
    b.aabb_max = {p[0] + hw, p[1] + h, p[2] + hw};
    return;
  }
  b.aabb_min[0] = std::min(b.aabb_min[0], p[0] - hw);
  b.aabb_min[1] = std::min(b.aabb_min[1], p[1]);
  b.aabb_min[2] = std::min(b.aabb_min[2], p[2] - hw);
  b.aabb_max[0] = std::max(b.aabb_max[0], p[0] + hw);
  b.aabb_max[1] = std::max(b.aabb_max[1], p[1] + h);
  b.aabb_max[2] = std::max(b.aabb_max[2], p[2] + hw);
}

}  // namespace

void PgeoBillboardCollector::append_tile(const fh1::PgeoTile& tile, const fh1::PvsObjectTable& pvs_table,
                                         double focus_x, double focus_z, double max_radius_m) {
  if (tile.billboards.empty() || tile.groups.empty() || pvs_table.textures.empty()) return;
  const double max_r2 = max_radius_m * max_radius_m;

  for (const auto& bb : tile.billboards) {
    if (bb.group >= tile.groups.size()) continue;
    if (!std::isfinite(bb.half_width) || !std::isfinite(bb.height) || bb.half_width <= 0.05f || bb.height <= 0.05f ||
        bb.half_width > 80.0f || bb.height > 120.0f) {
      continue;
    }
    // FH1 Colorado uses negative bb.near (e.g. -1000 m) for always-visible forest billboards and
    // large/infinite bb.far; reject NaN, negative far, or inverted near > far ranges.
    if (std::isnan(bb.near) || std::isnan(bb.far) || bb.far < 0.0f ||
        (std::isfinite(bb.far) && bb.far > 1.0f && bb.near > bb.far * 1.05f)) {
      continue;
    }

    // PGEO tile bounds and billboard offsets share world placement coordinates (consistent with props.cpp).
    const std::array<float, 3> base{
        tile.box_min[0] + bb.base[0],
        tile.box_min[1] + bb.base[1],
        tile.box_min[2] + bb.base[2],
    };
    if (!std::isfinite(base[0]) || !std::isfinite(base[1]) || !std::isfinite(base[2])) continue;
    const double dx = double(base[0]) - focus_x;
    const double dz = double(base[2]) - focus_z;
    const double d2 = dx * dx + dz * dz;
    if (d2 > max_r2) continue;
    const double d = std::sqrt(d2);
    if (std::isfinite(bb.far) && bb.far > 1.0f && d > double(bb.far) * 1.15) continue;

    const uint32_t ref_idx = tile.groups[bb.group].key;
    if (ref_idx >= tile.references.size()) continue;
    const uint32_t tex_idx = tile.references[ref_idx].first;
    if (tex_idx >= pvs_table.textures.size()) continue;
    const auto& ptex = pvs_table.textures[tex_idx];
    if (ptex.id == 0u || (ptex.type != fh1::kPvsTextureBix && ptex.type != fh1::kPvsTextureCaff)) continue;

    size_t bi = 0;
    if (const auto it = batch_by_tex.find(ptex.id); it != batch_by_tex.end()) {
      bi = it->second;
    } else {
      bi = batches.size();
      batch_by_tex.emplace(ptex.id, bi);
      WorldVisualBatch b{};
      b.tex_record_id = ptex.id;
      b.tex_member_hint = format_pvs_tex_hint(ptex);
      b.effect_name = "TREE_BILLBOARD";
      b.material_flags = kMatTextured | kMatCutout | kMatFoliage;
      b.blend_mode = 1;  // coverage / alpha-test
      b.layers = 4;      // Layers::kBillboard -> kWfBillboard in multi_game_gpu
      b.lod_tier = 2;    // distant proxy billboard -> fade = 2 (kFlagLodFar)
      batches.push_back(std::move(b));
    }

    WorldVisualBatch& batch = batches[bi];
    expand_aabb(batch, base, bb.half_width, bb.height);
    const double ax = double(bb.axis[0]);
    const double ay = double(bb.axis[1]);
    const double az = double(bb.axis[2]);
    const double alen = std::sqrt(ax * ax + ay * ay + az * az);
    const std::array<float, 3> up = (std::isfinite(alen) && alen > 0.25)
                                        ? std::array<float, 3>{float(ax / alen), float(ay / alen), float(az / alen)}
                                        : std::array<float, 3>{0.0f, 1.0f, 0.0f};
    const uint32_t col = pack_rgba(bb.tint);
    const std::array<std::array<float, 2>, 4> off{{
        {-bb.half_width, 0.0f},
        {bb.half_width, 0.0f},
        {bb.half_width, bb.height},
        {-bb.half_width, bb.height},
    }};
    const std::array<std::array<float, 2>, 4> uv{{
        {bb.u0, bb.v1},
        {bb.u1, bb.v1},
        {bb.u1, bb.v0},
        {bb.u0, bb.v0},
    }};
    const uint32_t vbase = static_cast<uint32_t>(batch.vertices.size());
    for (size_t c = 0; c < 4u; ++c) {
      WorldVisualVertex v{};
      v.pos = base;
      v.normal = up;
      v.uv0 = uv[c];
      v.uv1 = off[c];
      v.rgba = col;
      batch.vertices.push_back(v);
    }
    batch.indices.push_back(vbase + 0u);
    batch.indices.push_back(vbase + 1u);
    batch.indices.push_back(vbase + 2u);
    batch.indices.push_back(vbase + 0u);
    batch.indices.push_back(vbase + 2u);
    batch.indices.push_back(vbase + 3u);
    ++emitted_sprites;
  }
}

void PgeoBillboardCollector::flush_into(std::vector<WorldVisualBatch>& out_batches) {
  for (auto& b : batches) {
    if (!b.vertices.empty() && !b.indices.empty()) {
      out_batches.push_back(std::move(b));
    }
  }
  batches.clear();
  batch_by_tex.clear();
}

}  // namespace world
