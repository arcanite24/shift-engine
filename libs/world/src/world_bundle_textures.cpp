#include "world_bundle_textures.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>

#include "drive/vehicle.h"
#include "fh1data/worker_pool.h"
#include "fm3_stx_bundle.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

namespace world::world_bundle {
namespace {

struct StoredBundleTex {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t levels = 0;
  uint32_t format_word = 0;
  std::vector<uint8_t> payload;
};

using BundleMap = std::unordered_map<uint32_t, StoredBundleTex>;

struct BundleCache {
  std::mutex mu;
  std::unordered_map<const shift::vfs::StreamingZipArchive*, std::shared_ptr<const BundleMap>> by_zip;
};

BundleCache& cache() {
  static BundleCache c;
  return c;
}

std::shared_ptr<const BundleMap> get_or_load(const shift::vfs::StreamingZipArchive& zip) {
  {
    std::lock_guard<std::mutex> lk(cache().mu);
    if (auto it = cache().by_zip.find(&zip); it != cache().by_zip.end()) return it->second;
  }

  const auto names = zip.list_members_with_suffix(".bundle");
  auto out = std::make_shared<BundleMap>();
  if (!names.empty()) {
    std::mutex map_mu;
    fh1::parallel_for(names.size(), [&](size_t i) {
      thread_local std::vector<uint8_t> bytes;
      thread_local std::vector<fh1::BundleEntry> entries;
      if (!zip.read_member(names[i], bytes, nullptr)) return;
      entries.clear();
      if (!fh1::parse_bundle(bytes, entries, nullptr)) return;
      std::lock_guard<std::mutex> lk(map_mu);
      for (const auto& e : entries) {
        if (out->find(e.record) != out->end()) continue;
        StoredBundleTex st{};
        st.width = e.width;
        st.height = e.height;
        st.levels = e.levels;
        st.format_word = e.format_word;
        st.payload.assign(e.payload.begin(), e.payload.end());
        out->emplace(e.record, std::move(st));
      }
    });
  }
  const auto stx_names = zip.list_members_with_suffix(".stx.bin");
  for (const auto& sname : stx_names) {
    std::vector<uint8_t> bytes;
    std::vector<StxBundleEntry> stx_entries;
    if (!zip.read_member(sname, bytes, nullptr) || !parse_fm3_stx_bundle(bytes, stx_entries)) continue;
    for (auto& e : stx_entries) {
      if (out->find(e.record_index) != out->end()) continue;
      StoredBundleTex st{};
      st.width = e.width;
      st.height = e.height;
      st.levels = e.levels;
      st.format_word = e.format_word;
      st.payload = std::move(e.payload);
      out->emplace(e.record_index, std::move(st));
    }
  }

  std::lock_guard<std::mutex> lk(cache().mu);
  auto [it, inserted] = cache().by_zip.emplace(&zip, out);
  return it->second;
}

bool is_blended_effect_name(std::string_view eff) {
  if (eff.empty()) return false;
  const std::string e = shift::core::upper_ascii(eff);
  auto starts = [&](std::string_view p) { return e.size() >= p.size() && e.compare(0, p.size(), p) == 0; };
  auto has = [&](std::string_view t) { return e.find(t) != std::string::npos; };
  if (starts("ADD_")) return true;
  if (starts("H_VBLND_DECAL")) return true;
  if (starts("H_VBLND") && has("_OPAC")) return true;
  if (starts("H_ROAD") && (has("_BLEND") || has("_ALPHA"))) return true;
  return has("WATER") || has("LAKE") || has("RIVER") || has("SEA_ANIM") || has("ALPHABLEND");
}

float posix_lcg_u(uint32_t& s) {
  s = s * 1103515245u + 12345u;
  return float((s >> 16u) & 0x7FFFu) / 32767.0f;
}

uint8_t clamp_u8(float v) {
  return static_cast<uint8_t>(std::clamp(int(std::lround(v)), 0, 255));
}

}  // namespace

bool parse_hex_texture_basename(std::string_view leaf, uint32_t& out_id, bool& out_is_bix, bool& out_is_base) {
  out_id = 0;
  out_is_bix = false;
  out_is_base = false;
  if (leaf.size() < 15 || leaf.compare(0, 3, "_0x") != 0) return false;
  size_t hex_end = 3;
  while (hex_end < leaf.size() && std::isxdigit(static_cast<unsigned char>(leaf[hex_end]))) ++hex_end;
  if (hex_end <= 3 || hex_end - 3 > 8) return false;
  const std::string_view suffix = leaf.substr(hex_end);
  if (suffix == ".bix") {
    out_is_bix = true;
  } else if (suffix == "_b.bix") {
    out_is_bix = true;
    out_is_base = true;
  } else if (suffix == ".bin") {
    out_is_bix = false;
  } else {
    return false;
  }
  const std::string hex_str(leaf.substr(3, hex_end - 3));
  char* endp = nullptr;
  const unsigned long val = std::strtoul(hex_str.c_str(), &endp, 16);
  if (endp == hex_str.c_str()) return false;
  out_id = static_cast<uint32_t>(val);
  return out_id != 0u;
}

void index_zip_textures(const shift::vfs::StreamingZipArchive& zip,
                        std::unordered_map<uint32_t, std::string>& tex_map) {
  tex_map.clear();
  for (const auto& m : zip.list_members()) {
    const size_t slash = m.rfind('/');
    const std::string_view leaf =
        (slash == std::string::npos) ? std::string_view(m) : std::string_view(m).substr(slash + 1);
    uint32_t id = 0;
    bool is_bix = false;
    bool is_base = false;
    if (!parse_hex_texture_basename(leaf, id, is_bix, is_base) || is_base) continue;
    auto it = tex_map.find(id);
    if (it == tex_map.end() || is_bix) tex_map[id] = m;
  }
}

void release_bundle_index(const shift::vfs::StreamingZipArchive* zip) {
  if (!zip) return;
  std::lock_guard<std::mutex> lk(cache().mu);
  cache().by_zip.erase(zip);
}

bool has_bundle_record(const shift::vfs::StreamingZipArchive& zip, uint32_t pvs_record, bool& out_is_real_tex) {
  out_is_real_tex = false;
  const auto map = get_or_load(zip);
  if (!map) return false;
  const auto it = map->find(pvs_record);
  if (it == map->end()) return false;
  // Retail type-1/type-3 .bundle entries (including 4x4 DXT1/DXN solid textures) are valid GPU bindings across all 8 slots.
  out_is_real_tex = (it->second.width > 0u && it->second.height > 0u);
  return true;
}

std::string make_bundle_hint(uint32_t pvs_record) {
  return "__bundle:" + std::to_string(pvs_record);
}

bool try_decode_bundle_hint(const shift::vfs::StreamingZipArchive& zip, std::string_view hint, fh1::WorldTexture& out,
                            std::string* error) {
  constexpr std::string_view kPrefix = "__bundle:";
  if (hint.size() <= kPrefix.size() || hint.substr(0, kPrefix.size()) != kPrefix) return false;
  char* endp = nullptr;
  const std::string num(hint.substr(kPrefix.size()));
  const unsigned long rec = std::strtoul(num.c_str(), &endp, 10);
  if (endp == num.c_str()) return false;
  const auto map = get_or_load(zip);
  if (!map) return false;
  const auto it = map->find(static_cast<uint32_t>(rec));
  if (it == map->end()) return false;
  const auto& st = it->second;
  return fh1::decode_bundle_entry(
      {static_cast<uint32_t>(rec), st.width, st.height, st.levels, st.format_word, st.payload}, out, error);
}

std::vector<size_t> compute_rmb_uv_draw_index(const fh1::RenderModel& rmb) {
  std::vector<size_t> out;
  if (rmb.uv_offset_scale.empty()) return out;
  size_t total_subs = 0;
  for (const auto& obj : rmb.objects) total_subs += obj.submeshes.size();
  out.resize(total_subs, 0);
  size_t cursor = 0;
  for (int pass = 0; pass < 2; ++pass) {
    size_t g = 0;
    for (const auto& obj : rmb.objects) {
      for (const auto& sub : obj.submeshes) {
        bool is_blended = false;
        if (sub.material_index < rmb.materials.size()) {
          const auto& mat_ref = rmb.materials[sub.material_index];
          if (mat_ref.effect < rmb.effects.size()) {
            is_blended = is_blended_effect_name(rmb.effects[mat_ref.effect]);
          }
        }
        if ((pass == 1) == is_blended) out[g] = cursor++;
        ++g;
      }
    }
  }
  return out;
}

namespace {

void emit_grass_tuft(WorldVisualBatch& batch, float ox, float gy, float oz, float hw, float gh,
                     const std::array<float, 3>& nrm, uint32_t& seed, bool dry_verge = false) {
  constexpr float kPi = 3.14159265f;
  const float yaw = posix_lcg_u(seed) * kPi;
  const float dry = posix_lcg_u(seed);
  const uint32_t qi = (seed >> 8u) & 3u;
  const float u0 = (qi & 1u) ? 0.508f : 0.008f;
  const float u1 = (qi & 1u) ? 0.992f : 0.492f;
  const float v_top = (qi & 2u) ? 0.508f : 0.008f;
  const float v_bot = (qi & 2u) ? 0.992f : 0.492f;

  const uint8_t tr = dry_verge ? clamp_u8(242.0f + dry * 13.0f) : clamp_u8(236.0f + dry * 19.0f);
  const uint8_t tg = dry_verge ? clamp_u8(204.0f + (1.0f - dry) * 20.0f) : clamp_u8(232.0f + (1.0f - dry) * 20.0f);
  const uint8_t tb = dry_verge ? clamp_u8(138.0f + dry * 24.0f) : clamp_u8(196.0f + dry * 28.0f);
  const uint32_t rgba_top = uint32_t(tr) | (uint32_t(tg) << 8u) | (uint32_t(tb) << 16u) | 0xFF000000u;
  const uint32_t rgba_bot = uint32_t(clamp_u8(tr * 0.78f)) | (uint32_t(clamp_u8(tg * 0.78f)) << 8u) |
                            (uint32_t(clamp_u8(tb * 0.76f)) << 16u) | 0xFF000000u;

  for (int q = 0; q < 2; ++q) {
    const float a = yaw + float(q) * (kPi * 0.5f);
    const float bx = std::cos(a) * hw;
    const float bz = std::sin(a) * hw;
    const float lean_x = -bz * 0.12f;
    const float lean_z = bx * 0.12f;
    const uint32_t base = static_cast<uint32_t>(batch.vertices.size());

    WorldVisualVertex v0{}, v1{}, v2{}, v3{};
    v0.pos = {ox - bx, gy, oz - bz};
    v1.pos = {ox + bx, gy, oz + bz};
    v2.pos = {ox + bx + lean_x, gy + gh, oz + bz + lean_z};
    v3.pos = {ox - bx + lean_x, gy + gh, oz - bz + lean_z};
    v0.normal = v1.normal = v2.normal = v3.normal = nrm;
    v0.uv0 = {u0, v_bot};
    v1.uv0 = {u1, v_bot};
    v2.uv0 = {u1, v_top};
    v3.uv0 = {u0, v_top};
    v0.rgba = v1.rgba = rgba_bot;
    v2.rgba = v3.rgba = rgba_top;
    batch.vertices.push_back(v0);
    batch.vertices.push_back(v1);
    batch.vertices.push_back(v2);
    batch.vertices.push_back(v3);
    batch.indices.insert(batch.indices.end(), {base, base + 1u, base + 2u, base, base + 2u, base + 3u});
  }
  batch.aabb_min[0] = std::min(batch.aabb_min[0], ox - hw);
  batch.aabb_min[1] = std::min(batch.aabb_min[1], gy);
  batch.aabb_min[2] = std::min(batch.aabb_min[2], oz - hw);
  batch.aabb_max[0] = std::max(batch.aabb_max[0], ox + hw);
  batch.aabb_max[1] = std::max(batch.aabb_max[1], gy + gh);
  batch.aabb_max[2] = std::max(batch.aabb_max[2], oz + hw);
}

void scatter_grass_ring(const drive::Ground* ground, double focus_x, double focus_y, double focus_z, float r_min,
                        float r_max, float cell_size, float width_scale, float keep_prob, size_t max_tufts,
                        WorldVisualBatch& batch, size_t& tufts) {
  const int cx0 = int(std::floor((focus_x - r_max) / cell_size));
  const int cx1 = int(std::floor((focus_x + r_max) / cell_size));
  const int cz0 = int(std::floor((focus_z - r_max) / cell_size));
  const int cz1 = int(std::floor((focus_z + r_max) / cell_size));
  const float rmin2 = r_min * r_min;
  const float rmax2 = r_max * r_max;
  const double start_y = focus_y + 64.0;
  for (int gx = cx0; gx <= cx1 && tufts < max_tufts; ++gx) {
    for (int gz = cz0; gz <= cz1 && tufts < max_tufts; ++gz) {
      uint32_t seed = uint32_t(gx) * 73856093u ^ uint32_t(gz) * 19349663u ^ 0x5EED2026u;
      if (posix_lcg_u(seed) > keep_prob) continue;
      const float ox = (float(gx) + 0.10f + 0.80f * posix_lcg_u(seed)) * cell_size;
      const float oz = (float(gz) + 0.10f + 0.80f * posix_lcg_u(seed)) * cell_size;
      const float dx = ox - float(focus_x);
      const float dz = oz - float(focus_z);
      const float d2 = dx * dx + dz * dz;
      if (d2 < rmin2 || d2 > rmax2) continue;

      drive::Hit h{};
      if (!ground->raycast({double(ox), start_y, double(oz)}, {0.0, -1.0, 0.0}, 148.0, h)) continue;
      if (h.normal.y < 0.72) continue;
      const bool is_lush = (h.surface == 2 || h.surface == 13 || h.surface == 25 || h.surface == 68);
      const bool is_dry_verge = (h.surface == 1 || h.surface == 24);
      if (!is_lush && !is_dry_verge) continue;
      if (is_dry_verge && posix_lcg_u(seed) > 0.45f) continue;

      const float gy = float(start_y - h.distance) - 0.03f;
      const float hw = (0.24f + 0.18f * posix_lcg_u(seed)) * width_scale * (is_dry_verge ? 0.88f : 1.0f);
      const float gh = (0.24f + 0.20f * posix_lcg_u(seed)) * (is_dry_verge ? 0.85f : 1.0f);
      const std::array<float, 3> nrm{float(h.normal.x), float(h.normal.y), float(h.normal.z)};
      emit_grass_tuft(batch, ox, gy, oz, hw, gh, nrm, seed, is_dry_verge);
      ++tufts;
    }
  }
}

}  // namespace

void append_textured_grass_batch(const drive::Ground* ground, double focus_x, double focus_y, double focus_z,
                                 const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                 std::vector<WorldVisualBatch>& out_batches, WorldBounds& out_bounds) {
  for (const auto& existing : out_batches) {
    if (existing.is_grass && existing.layers == 4u && !existing.indices.empty()) return;
  }
  if (!ground) return;
  const auto tex_it = zip_tex_map.find(kGrassTextureId);
  if (tex_it == zip_tex_map.end()) return;

  // Two-ring 360-degree scatter extending to 160 m so grass stays well ahead of visual_recenter_m
  // (64..96 m) in every direction without hitting the tuft cap on one half of the circle.
  constexpr size_t kInnerMaxTufts = 13500u;
  constexpr size_t kTotalMaxTufts = 19500u;

  WorldVisualBatch batch{};
  batch.tex_record_id = kGrassTextureId;
  batch.tex_member_hint = tex_it->second;
  batch.effect_name = "H_GRASS_TUFT";
  batch.material_flags = kMatTextured | kMatCutout;
  batch.blend_mode = 1u;  // kCoverage (alpha-to-coverage)
  batch.is_grass = true;
  batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  batch.aabb_min = {1e30f, 1e30f, 1e30f};
  batch.aabb_max = {-1e30f, -1e30f, -1e30f};
  batch.vertices.reserve(kTotalMaxTufts * 8u);
  batch.indices.reserve(kTotalMaxTufts * 12u);

  size_t tufts = 0;
  scatter_grass_ring(ground, focus_x, focus_y, focus_z, 0.0f, 84.0f, 0.96f, 1.05f, 0.84f, kInnerMaxTufts, batch, tufts);
  scatter_grass_ring(ground, focus_x, focus_y, focus_z, 84.0f, 160.0f, 1.85f, 1.25f, 0.72f, kTotalMaxTufts, batch,
                     tufts);

  if (batch.indices.size() >= 3u) {
    if (!out_bounds.valid) {
      out_bounds.min_pt = batch.aabb_min;
      out_bounds.max_pt = batch.aabb_max;
      out_bounds.valid = true;
    } else {
      for (int k = 0; k < 3; ++k) {
        out_bounds.min_pt[size_t(k)] = std::min(out_bounds.min_pt[size_t(k)], batch.aabb_min[size_t(k)]);
        out_bounds.max_pt[size_t(k)] = std::max(out_bounds.max_pt[size_t(k)], batch.aabb_max[size_t(k)]);
      }
    }
    out_batches.push_back(std::move(batch));
  }
}

}  // namespace world::world_bundle
