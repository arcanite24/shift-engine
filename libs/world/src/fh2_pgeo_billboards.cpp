#include "fh2_pgeo_billboards.h"
#include "pgeo_vegetation_collector.h"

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

std::array<float, 3> safe_unit(const std::array<float, 3>& v, const std::array<float, 3>& fb) {
  const double l2 = double(v[0]) * v[0] + double(v[1]) * v[1] + double(v[2]) * v[2];
  if (!std::isfinite(l2) || l2 < 1e-4) return fb;
  const double inv = 1.0 / std::sqrt(l2);
  return {float(v[0] * inv), float(v[1] * inv), float(v[2] * inv)};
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

void emit_tree_quad(WorldVisualBatch& batch, const std::array<float, 3>& base, const std::array<float, 3>& up,
                    const std::array<float, 3>& light_norm, float hw, float h, float u0, float v0, float u1, float v1,
                    float near_m, float far_m, uint32_t col, uint32_t mode) {
  expand_aabb(batch, base, hw, h);
  const std::array<std::array<float, 2>, 4> off{{{-hw, 0.0f}, {hw, 0.0f}, {hw, h}, {-hw, h}}};
  const std::array<std::array<float, 2>, 4> uv{{{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}}};
  // Encode per-billboard [near, far] in uv2 (packed as IEEE float16 on WorldVertex) and
  // lighting normal (or NONFACING axis2) in tangent; mode in uv2[0] sign-free via mode offset on c==1.
  const float enc_near = std::clamp(std::isfinite(near_m) ? std::max(near_m, 0.0f) : 0.0f, 0.0f, 60000.0f);
  const float enc_far = std::clamp((std::isfinite(far_m) && far_m > 1.0f) ? far_m : 60000.0f, 1.0f, 60000.0f);
  const uint32_t vbase = static_cast<uint32_t>(batch.vertices.size());
  for (size_t c = 0; c < 4u; ++c) {
    WorldVisualVertex v{};
    v.pos = base;
    v.normal = up;
    v.tangent = light_norm;
    v.uv0 = uv[c];
    v.uv1 = off[c];
    // Vertex 0 carries (near, far); vertex 1 carries (float(mode), 0.0f) for GPU extraction.
    v.uv2[0] = (c == 1u) ? float(mode & 3u) : enc_near;
    v.uv2[1] = (c == 1u) ? 0.0f : enc_far;
    v.rgba = col;
    batch.vertices.push_back(v);
  }
  batch.indices.push_back(vbase + 0u);
  batch.indices.push_back(vbase + 1u);
  batch.indices.push_back(vbase + 2u);
  batch.indices.push_back(vbase + 0u);
  batch.indices.push_back(vbase + 2u);
  batch.indices.push_back(vbase + 3u);
}

}  // namespace

void PgeoBillboardCollector::append_tile(const fh1::PgeoTile& tile, const fh1::PvsObjectTable& pvs_table,
                                         double focus_x, double focus_z, double max_radius_m) {
  if (tile.kind == 2u) {
    append_pgeo_vegetation_tile(tile, pvs_table, focus_x, focus_z, batches);
    return;
  }
  if ((tile.kind != 7u && tile.kind != 0u) || tile.groups.empty() || pvs_table.textures.empty()) return;
  const double max_r2 = max_radius_m * max_radius_m;

  auto get_batch = [&](uint32_t group_idx) -> WorldVisualBatch* {
    if (group_idx >= tile.groups.size()) return nullptr;
    const uint32_t ref_idx = tile.groups[group_idx].key;
    if (ref_idx >= tile.references.size()) return nullptr;
    const uint32_t tex_idx = tile.references[ref_idx].first;
    if (tex_idx >= pvs_table.textures.size()) return nullptr;
    const auto& ptex = pvs_table.textures[tex_idx];
    if (ptex.id == 0u || (ptex.type != fh1::kPvsTextureBix && ptex.type != fh1::kPvsTextureCaff)) return nullptr;
    if (const auto it = batch_by_tex.find(ptex.id); it != batch_by_tex.end()) return &batches[it->second];
    const size_t bi = batches.size();
    batch_by_tex.emplace(ptex.id, bi);
    WorldVisualBatch b{};
    b.tex_record_id = ptex.id;
    b.tex_member_hint = format_pvs_tex_hint(ptex);
    b.effect_name = "TREE_BILLBOARD";
    b.material_flags = kMatTextured | kMatCutout | kMatFoliage;
    b.blend_mode = 1;  // coverage / alpha-test
    b.layers = 4;      // Layers::kBillboard
    b.lod_tier = 2;
    batches.push_back(std::move(b));
    return &batches[bi];
  };

  for (const auto& bb : tile.billboards) {
    if (bb.group >= tile.groups.size()) continue;
    if (!std::isfinite(bb.half_width) || !std::isfinite(bb.height) || bb.half_width <= 0.05f || bb.height <= 0.05f ||
        bb.half_width > 80.0f || bb.height > 120.0f) {
      continue;
    }
    if (std::isnan(bb.near) || std::isnan(bb.far) || bb.far < 0.0f ||
        (std::isfinite(bb.far) && bb.far > 1.0f && bb.near > bb.far * 1.05f)) {
      continue;
    }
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

    WorldVisualBatch* batch = get_batch(bb.group);
    if (!batch) continue;
    const uint32_t mode = tile.groups[bb.group].mode;
    const auto up = safe_unit(bb.axis, {0.0f, 1.0f, 0.0f});
    const auto ln = (mode != 0u) ? safe_unit(bb.axis2, safe_unit(bb.normal, {0.0f, 1.0f, 0.0f}))
                                 : safe_unit(bb.normal, {0.0f, 1.0f, 0.0f});
    emit_tree_quad(*batch, base, up, ln, bb.half_width, bb.height, bb.u0, bb.v0, bb.u1, bb.v1, bb.near, bb.far,
                   pack_rgba(bb.tint), mode);
    ++emitted_sprites;
  }

  // Emit distant runtime-generated billboards only for kind-7 tiles without pre-baked
  // tile.billboards, starting past the 3D prop stream handoff so billboards never overlap 3D trees.
  if (!tile.billboards.empty()) return;
  for (uint32_t gi = 0; gi < tile.groups.size(); ++gi) {
    const auto& grp = tile.groups[gi];
    if (grp.instances.empty()) continue;
    if (grp.mode == 0x3F800000u) continue;
    const float sw_w = grp.sprite_size[0];
    const float sw_h = grp.sprite_size[1];
    const float near_d = grp.distances[0];
    const float raw_far_d = grp.distances[1];
    if (!std::isfinite(sw_w) || !std::isfinite(sw_h) || sw_w <= 0.1f || sw_h <= 0.1f || sw_w > 120.0f ||
        sw_h > 120.0f || !std::isfinite(near_d) || near_d <= 1.0f || !std::isfinite(raw_far_d) ||
        raw_far_d <= near_d + 10.0f) {
      continue;
    }
    const float u0 = grp.atlas_rect[0], u1 = grp.atlas_rect[1], v1 = grp.atlas_rect[2], v0 = grp.atlas_rect[3];
    if (!std::isfinite(u0) || !std::isfinite(u1) || !std::isfinite(v0) || !std::isfinite(v1) ||
        std::fabs(u1 - u0) < 1e-4f || std::fabs(v1 - v0) < 1e-4f) {
      continue;
    }
    const float handoff_near = std::max(near_d, 380.0f);
    if (raw_far_d <= handoff_near + 10.0f) continue;
    const float far_d = std::min(raw_far_d, float(max_radius_m));
    WorldVisualBatch* batch = get_batch(gi);
    if (!batch) continue;
    for (const auto& inst : grp.instances) {
      const auto& base = inst.translation;
      if (!std::isfinite(base[0]) || !std::isfinite(base[1]) || !std::isfinite(base[2])) continue;
      const double dx = double(base[0]) - focus_x;
      const double dz = double(base[2]) - focus_z;
      const double d2 = dx * dx + dz * dz;
      if (d2 > max_r2) continue;
      const float sx = std::sqrt(inst.rows[0][0] * inst.rows[0][0] + inst.rows[0][1] * inst.rows[0][1] +
                                 inst.rows[0][2] * inst.rows[0][2]);
      const float sy = std::sqrt(inst.rows[1][0] * inst.rows[1][0] + inst.rows[1][1] * inst.rows[1][1] +
                                 inst.rows[1][2] * inst.rows[1][2]);
      const float hw = 0.5f * sw_w * ((std::isfinite(sx) && sx > 0.1f && sx < 8.0f) ? sx : 1.0f);
      const float hh = sw_h * ((std::isfinite(sy) && sy > 0.1f && sy < 8.0f) ? sy : 1.0f);
      const auto up = safe_unit(inst.rows[1], {0.0f, 1.0f, 0.0f});
      const auto ln = safe_unit(inst.normal, {0.0f, 1.0f, 0.0f});
      auto to_u8 = [](float v) -> uint8_t {
        return uint8_t(std::clamp(int(std::lround((std::isfinite(v) ? v : 1.0f) * 127.5f)), 0, 255));
      };
      const std::array<uint8_t, 4> tint{to_u8(inst.colour[0]), to_u8(inst.colour[1]), to_u8(inst.colour[2]), 255u};
      emit_tree_quad(*batch, base, up, ln, hw, hh, u0, v0, u1, v1, handoff_near, far_d, pack_rgba(tint), grp.mode);
      ++emitted_sprites;
    }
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
