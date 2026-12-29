// 100% VFS-backed SpectatorCatalog & AnimatedWorldSystem loader (FH1, FH2, FM3).
#include "world/world_anim_vfs_loader.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "crowd_anim_decoder.h"
#include "fh1data/xds.h"
#include "pgeo_anim_bridge.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/world_anim.h"

namespace world {

struct AnimatedWorldVfsAccess {
  static auto& state(AnimatedWorldSystem& anim) { return *anim.state_; }
  static void populate_colorado(AnimatedWorldSystem& anim) { anim.populate_pgeo_placements(); }
};

namespace {

uint8_t clamp_u8(float v) {
  return uint8_t(std::clamp(int(std::lround(v)), 0, 255));
}

uint8_t lin_to_srgb_u8(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
  return clamp_u8(s * 255.0f);
}

uint16_t read_be16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8u) | uint16_t(p[1]));
}

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
}

float read_bef32(const uint8_t* p) {
  const uint32_t bits = read_be32(p);
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(f));
  return f;
}

constexpr std::array<SpectatorStandBone, SpectatorCatalog::kStandBoneCount> kDefaultStandBones{{
    {-1, {+0.0001f, +0.9085f, -0.0015f}}, {0, {+0.0001f, +0.9085f, -0.0015f}},  {1, {+0.0878f, +0.9090f, +0.0057f}},
    {2, {+0.1258f, +0.5122f, +0.0471f}},  {3, {+0.1302f, +0.0938f, -0.0385f}},  {1, {-0.0876f, +0.9081f, -0.0086f}},
    {5, {-0.1354f, +0.5122f, +0.0320f}},  {6, {-0.1313f, +0.0957f, -0.0621f}},  {1, {+0.0000f, +0.9935f, -0.0061f}},
    {8, {+0.0005f, +1.5133f, +0.0153f}},  {9, {+0.0312f, +1.4542f, +0.0157f}},  {10, {+0.1604f, +1.4119f, +0.0335f}},
    {11, {+0.1952f, +1.1621f, +0.0037f}}, {12, {+0.2301f, +0.8789f, +0.0668f}}, {9, {-0.0302f, +1.4545f, +0.0103f}},
    {14, {-0.1653f, +1.4312f, +0.0111f}}, {15, {-0.2024f, +1.1823f, -0.0234f}}, {16, {-0.2233f, +0.8978f, +0.0399f}},
    {9, {+0.0089f, +1.5787f, +0.0174f}},
}};

constexpr std::array<SpectatorStandBone, SpectatorCatalog::kSitBoneCount> kDefaultSitBones{{
    {-1, {+0.0000f, +0.4861f, -0.4334f}},
    {0, {+0.0000f, +0.5374f, -0.4334f}},
    {1, {+0.0000f, +0.5374f, -0.4334f}},
    {2, {+0.0000f, +0.5374f, -0.4334f}},
    {3, {+0.0016f, +0.5312f, -0.0354f}},
    {4, {+0.0001f, +0.1116f, -0.0766f}},
    {2, {-0.0024f, +0.6191f, -0.4577f}},
    {6, {-0.0266f, +1.1070f, -0.2787f}},
    {7, {+0.0069f, +1.0530f, -0.2984f}},
    {8, {+0.1344f, +1.0028f, -0.2914f}},
    {9, {+0.2024f, +0.7583f, -0.2802f}},
    {7, {-0.0546f, +1.0503f, -0.2994f}},
    {11, {-0.1833f, +1.0050f, -0.2863f}},
    {12, {-0.2471f, +0.7596f, -0.2712f}},
    {7, {-0.0282f, +1.1728f, -0.2737f}},
}};

template <size_t N>
bool parse_skeleton_from_anim_bin(std::span<const uint8_t> data, std::array<SpectatorStandBone, N>& out) {
  constexpr size_t kBase = 0x190u;
  if (data.size() < kBase + 0x40u || std::memcmp(data.data(), "CAFF", 4) != 0) return false;
  const uint8_t* p = data.data() + kBase;
  const uint16_t nbones = read_be16(p + 0x20u);
  const uint32_t bone_off = read_be32(p + 0x2Cu);
  if (nbones != N || kBase + size_t(bone_off) + N * 0x34u > data.size()) return false;
  std::array<SpectatorStandBone, N> parsed{};
  for (size_t b = 0; b < N; ++b) {
    const uint8_t* bp = p + bone_off + b * 0x34u;
    const float wx = read_bef32(bp + 12u), wy = read_bef32(bp + 16u), wz = read_bef32(bp + 20u);
    const int16_t parent = int16_t(read_be16(bp + 40u));
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz)) return false;
    if (parent >= int16_t(b) || parent < -1 || std::fabs(wx) > 2.0f || wy < -0.5f || wy > 2.5f ||
        std::fabs(wz) > 2.0f) {
      return false;
    }
    parsed[b] = {parent, {wx, wy, wz}};
  }
  out = parsed;
  return true;
}

void blit_atlas_cell(const fh1::RgbaImage& src, uint8_t* dst_atlas, uint32_t atlas_size, uint32_t cx, uint32_t cy,
                     uint32_t cell_size) {
  if (src.width == 0u || src.height == 0u || src.rgba.size() < size_t(src.width) * src.height * 4u) return;
  if (src.width == cell_size && src.height == cell_size) {
    for (uint32_t y = 0; y < cell_size; ++y) {
      std::memcpy(dst_atlas + (size_t(cy * cell_size + y) * atlas_size + cx * cell_size) * 4u,
                  src.rgba.data() + size_t(y) * cell_size * 4u, size_t(cell_size) * 4u);
    }
    return;
  }
  for (uint32_t y = 0; y < cell_size; ++y) {
    const uint32_t sy = std::min(src.height - 1u, (y * src.height) / cell_size);
    for (uint32_t x = 0; x < cell_size; ++x) {
      const uint32_t sx = std::min(src.width - 1u, (x * src.width) / cell_size);
      std::memcpy(dst_atlas + (size_t(cy * cell_size + y) * atlas_size + (cx * cell_size + x)) * 4u,
                  src.rgba.data() + (size_t(sy) * src.width + sx) * 4u, 4u);
    }
  }
}

void fill_atlas_irradiance(uint8_t* atlas, uint32_t atlas_size, uint32_t slot, uint32_t grid, uint32_t cell_size,
                           std::array<float, 3> top_lin, std::array<float, 3> bot_lin) {
  const uint32_t dx0 = (slot % grid) * cell_size;
  const uint32_t dy0 = (slot / grid) * cell_size;
  for (uint32_t y = 0; y < cell_size; ++y) {
    const float t = float(y) / float(std::max(1u, cell_size - 1u));
    const uint8_t r = lin_to_srgb_u8(top_lin[0] * (1.0f - t) + bot_lin[0] * t);
    const uint8_t g = lin_to_srgb_u8(top_lin[1] * (1.0f - t) + bot_lin[1] * t);
    const uint8_t b = lin_to_srgb_u8(top_lin[2] * (1.0f - t) + bot_lin[2] * t);
    uint8_t* drow = atlas + (size_t(dy0 + y) * atlas_size + dx0) * 4u;
    for (uint32_t x = 0; x < cell_size; ++x) {
      drow[size_t(x) * 4u + 0u] = r;
      drow[size_t(x) * 4u + 1u] = g;
      drow[size_t(x) * 4u + 2u] = b;
      drow[size_t(x) * 4u + 3u] = SpectatorCatalog::kNightIrradianceModulatedAlpha;
    }
  }
}

void fill_atlas_solid(uint8_t* atlas, uint32_t atlas_size, uint32_t slot, uint32_t grid, uint32_t cell_size, uint8_t r,
                      uint8_t g, uint8_t b, uint8_t a) {
  const uint32_t dx0 = (slot % grid) * cell_size;
  const uint32_t dy0 = (slot / grid) * cell_size;
  for (uint32_t y = 0; y < cell_size; ++y) {
    uint8_t* drow = atlas + (size_t(dy0 + y) * atlas_size + dx0) * 4u;
    for (uint32_t x = 0; x < cell_size; ++x) {
      drow[size_t(x) * 4u + 0u] = r;
      drow[size_t(x) * 4u + 1u] = g;
      drow[size_t(x) * 4u + 2u] = b;
      drow[size_t(x) * 4u + 3u] = a;
    }
  }
}

std::string resolve_spectator_tex_member(const std::unordered_map<std::string, std::string>& by_low,
                                         const std::string& tex_base) {
  // Handle FM3 `<texture name="Adam_01.dds.xds"/>` (already suffixed) AND FH1/FH2 `<texture name="Male01"/>`.
  const std::array<std::string, 4> cands = {
      "textures/" + tex_base,
      tex_base,
      "textures/" + tex_base + ".dds.xds",
      "textures/" + tex_base + ".xds",
  };
  for (const auto& c : cands) {
    if (const auto it = by_low.find(c); it != by_low.end()) return it->second;
  }
  return {};
}

void decode_spectator_models_from_zip(SpectatorCatalog& cat, shift::vfs::StreamingZipArchive& szip,
                                      const std::unordered_map<std::string, std::string>& by_low,
                                      std::vector<uint8_t>& tmp_atlas) {
  std::vector<uint8_t> buf;
  std::unordered_map<std::string, uint32_t> tex_slot_map;
  uint32_t next_slot = 0u;
  for (size_t mi = 0; mi < cat.models.size() && cat.assets.size() < SpectatorCatalog::kMaxDiffuseSlots; ++mi) {
    const auto& mdl = cat.models[mi];
    const std::string low_name = shift::core::lower_ascii(mdl.name);
    const auto skin_it = by_low.find("models/" + low_name + "_stand.skinbin");
    if (skin_it == by_low.end()) continue;
    const std::string tex_base = mdl.texture.empty() ? low_name : shift::core::lower_ascii(mdl.texture);
    const std::string tex_member = resolve_spectator_tex_member(by_low, tex_base);
    if (tex_member.empty()) continue;

    uint32_t slot = 0u;
    if (const auto sit = tex_slot_map.find(tex_member); sit != tex_slot_map.end()) {
      slot = sit->second;
    } else {
      if (next_slot >= SpectatorCatalog::kMaxDiffuseSlots) continue;
      if (!szip.read_member(tex_member, buf, nullptr) || buf.empty()) continue;
      const auto dec = fh1::decode_xds(buf, false);
      if (dec.levels.empty()) continue;
      slot = next_slot++;
      blit_atlas_cell(dec.levels[0], tmp_atlas.data(), SpectatorCatalog::kAtlasSize,
                      slot % SpectatorCatalog::kAtlasGrid, slot / SpectatorCatalog::kAtlasGrid,
                      SpectatorCatalog::kAtlasCell);
      tex_slot_map[tex_member] = slot;
    }

    if (szip.read_member(skin_it->second, buf, nullptr) && !buf.empty()) {
      SpectatorAsset asset;
      asset.name = mdl.name;
      asset.atlas_slot = slot;
      asset.xml_model_index = uint32_t(mi);
      asset.is_male = (tex_base.rfind("female", 0) != 0);
      asset.is_sitting = false;
      if (parse_skinbin(buf, asset.mesh, 0)) cat.assets.push_back(std::move(asset));
    }
    const auto sit_it = by_low.find("models/" + low_name + "_sit.skinbin");
    if (sit_it == by_low.end() || !szip.read_member(sit_it->second, buf, nullptr) || buf.empty()) continue;
    SpectatorAsset sit_asset;
    sit_asset.name = mdl.name;
    sit_asset.atlas_slot = slot;
    sit_asset.xml_model_index = uint32_t(mi);
    sit_asset.is_male = (tex_base.rfind("female", 0) != 0);
    sit_asset.is_sitting = true;
    if (parse_skinbin(buf, sit_asset.mesh, 0)) cat.sit_assets.push_back(std::move(sit_asset));
  }
}

bool load_spectators_zip_from_vfs(SpectatorCatalog& cat, const shift::vfs::VirtualFileSystem& vfs, std::string* error) {
  shift::vfs::StreamingZipArchive szip;
  if (!szip.open(vfs, "media/spectators.zip", error)) return false;

  std::unordered_map<std::string, std::string> by_low;
  std::vector<uint8_t> buf;
  bool loaded_xml = false;
  for (const auto& m : szip.list_members()) {
    std::string low = shift::core::lower_ascii(m);
    for (char& c : low) {
      if (c == '\\') c = '/';
    }
    by_low[low] = m;
    if (shift::core::iends_with_ascii(low, ".anim.bin")) {
      ++cat.spectators_anim_bins;
      if (szip.read_member(m, buf, nullptr) && !buf.empty()) {
        const size_t sl = low.find_last_of('/');
        std::string stem = (sl == std::string::npos) ? low : low.substr(sl + 1u);
        if (stem.size() > 9u) stem.resize(stem.size() - 9u);
        SpectatorAnimClip clip;
        if (parse_spectator_anim_clip(buf, stem, clip)) cat.anim_clips[stem] = std::move(clip);
      }
    } else if (shift::core::iends_with_ascii(low, ".skinbin")) {
      ++cat.spectators_skinbins;
    } else if (shift::core::iends_with_ascii(low, ".xds")) {
      ++cat.spectators_xds;
    }
    if (low == "spectators.xml" || shift::core::iends_with_ascii(low, "/spectators.xml")) {
      if (szip.read_member(m, buf, nullptr) && !buf.empty()) {
        loaded_xml = cat.load_spectators_xml(std::string(buf.begin(), buf.end())) || loaded_xml;
      }
    }
  }

  cat.stand_skeleton = kDefaultStandBones;
  cat.has_stand_skeleton_data = true;
  if (const auto it = by_low.find("anims/stand_idle_01.anim.bin");
      it != by_low.end() && szip.read_member(it->second, buf, nullptr)) {
    parse_skeleton_from_anim_bin(buf, cat.stand_skeleton);
  }
  cat.sit_skeleton = kDefaultSitBones;
  cat.has_sit_skeleton_data = true;
  if (const auto it = by_low.find("anims/sit_idle_01.anim.bin");
      it != by_low.end() && szip.read_member(it->second, buf, nullptr)) {
    parse_skeleton_from_anim_bin(buf, cat.sit_skeleton);
  }

  std::vector<uint8_t> tmp_atlas(size_t(SpectatorCatalog::kAtlasSize) * SpectatorCatalog::kAtlasSize * 4u, 0u);
  for (size_t i = 3u; i < tmp_atlas.size(); i += 4u) tmp_atlas[i] = 255u;
  decode_spectator_models_from_zip(cat, szip, by_low, tmp_atlas);

  if (const auto sp_it = by_low.find("sprites.xds");
      sp_it != by_low.end() && szip.read_member(sp_it->second, buf, nullptr) && !buf.empty()) {
    const auto dec = fh1::decode_xds(buf, false);
    if (!dec.levels.empty() && dec.levels[0].width >= 64u && dec.levels[0].height >= 32u) {
      cat.sprites_w = dec.levels[0].width;
      cat.sprites_h = dec.levels[0].height;
      cat.sprites_rgba = dec.levels[0].rgba;
      cat.has_impostor_sprites = true;
    }
  }
  if (const auto sh_it = by_low.find("shadow.dds");
      sh_it != by_low.end() && szip.read_member(sh_it->second, buf, nullptr) && !buf.empty()) {
    uint32_t sw = 0u, sh = 0u;
    std::vector<uint8_t> sh_rgba;
    if (decode_dds_dxt5_rgba(buf, sw, sh, sh_rgba)) {
      fh1::RgbaImage img{sw, sh, std::move(sh_rgba)};
      blit_atlas_cell(img, tmp_atlas.data(), SpectatorCatalog::kAtlasSize,
                      SpectatorCatalog::kShadowSlot % SpectatorCatalog::kAtlasGrid,
                      SpectatorCatalog::kShadowSlot / SpectatorCatalog::kAtlasGrid, SpectatorCatalog::kAtlasCell);
      cat.has_shadow_tex = true;
    }
  }
  fill_atlas_irradiance(tmp_atlas.data(), SpectatorCatalog::kAtlasSize, SpectatorCatalog::kNightLitSlot,
                        SpectatorCatalog::kAtlasGrid, SpectatorCatalog::kAtlasCell, {0.58f, 0.49f, 0.40f},
                        {0.24f, 0.21f, 0.18f});
  fill_atlas_irradiance(tmp_atlas.data(), SpectatorCatalog::kAtlasSize, SpectatorCatalog::kNightDimSlot,
                        SpectatorCatalog::kAtlasGrid, SpectatorCatalog::kAtlasCell, {0.15f, 0.16f, 0.20f},
                        {0.07f, 0.08f, 0.10f});
  fill_atlas_solid(tmp_atlas.data(), SpectatorCatalog::kAtlasSize, SpectatorCatalog::kBlackSlot,
                   SpectatorCatalog::kAtlasGrid, SpectatorCatalog::kAtlasCell, 0u, 0u, 0u,
                   SpectatorCatalog::kNightIrradianceModulatedAlpha);
  if (!cat.assets.empty()) {
    cat.atlas_rgba = std::move(tmp_atlas);
    cat.atlas_loaded = true;
  }
  return loaded_xml;
}

void load_animatedobjects_zip_from_vfs(SpectatorCatalog& cat, const shift::vfs::VirtualFileSystem& vfs) {
  shift::vfs::StreamingZipArchive szip;
  if (!szip.open(vfs, "media/animatedobjects.zip", nullptr)) return;
  constexpr size_t kMaxDecodedGeomPgeos = 1024u;
  size_t geom_budget = 0u;
  std::vector<uint8_t> buf;
  for (const auto& m : szip.list_members()) {
    const std::string low = shift::core::lower_ascii(m);
    if (shift::core::iends_with_ascii(low, ".pgeo")) {
      ++cat.animated_pgeos;
      const bool want_geom = (geom_budget < kMaxDecodedGeomPgeos);
      if (want_geom) ++geom_budget;
      if (!szip.read_member(m, buf, nullptr) || buf.empty()) continue;
      AnimatedPgeoObject obj;
      if (parse_animated_pgeo(buf, obj, want_geom)) {
        if (obj.file_stem.empty()) {
          std::string stem = m;
          if (const size_t sl = stem.find_last_of("/\\"); sl != std::string::npos) stem = stem.substr(sl + 1u);
          if (stem.size() > 5u) stem.resize(stem.size() - 5u);
          obj.file_stem = std::move(stem);
        }
        cat.pgeo_objects.push_back(std::move(obj));
      }
    } else if (shift::core::iends_with_ascii(low, ".xds")) {
      ++cat.animated_xds;
    }
  }
}

struct VfsKind4Entry {
  std::string stem;
  std::string key_name;
  AnimatedPgeoObject obj;
};

struct VfsKind4AsyncState {
  std::mutex mtx;
  std::atomic<bool> stop{false};
  std::atomic<bool> done{false};
  std::string key;
  std::thread worker;
  std::vector<VfsKind4Entry> found;
  bool in_flight = false;
  bool merged = false;
  ~VfsKind4AsyncState() {
    stop.store(true, std::memory_order_release);
    if (worker.joinable()) worker.detach();
  }
};

VfsKind4AsyncState& vfs_kind4_state() {
  static VfsKind4AsyncState s;
  return s;
}

std::vector<VfsKind4Entry> scan_bin_zip_kind4_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view bin_vpath,
                                                  const std::atomic<bool>* stop_flag) {
  std::vector<VfsKind4Entry> out;
  shift::vfs::StreamingZipArchive szip;
  if (!szip.open(vfs, bin_vpath, nullptr)) return out;
  std::unordered_set<std::string> seen_names;
  std::vector<uint8_t> buf;
  size_t seen = 0u;
  for (const auto& m : szip.list_members()) {
    if (stop_flag && stop_flag->load(std::memory_order_acquire)) break;
    const std::string low = shift::core::lower_ascii(m);
    if (!shift::core::iends_with_ascii(low, ".pgeo")) continue;
    if ((++seen & 63u) == 0u) std::this_thread::yield();
    if (!szip.read_member(m, buf, nullptr) || buf.size() < 0x60u || std::memcmp(buf.data(), "OEGP", 4) != 0) {
      continue;
    }
    if (read_be32(buf.data() + 0x30u) != 4u) continue;
    AnimatedPgeoObject obj{};
    if (!parse_animated_pgeo(buf, obj, true) || obj.submeshes.empty()) continue;
    std::string kname = shift::core::lower_ascii(obj.name);
    if (!seen_names.insert(kname).second) continue;
    std::string stem = m;
    if (const size_t sl = stem.find_last_of("/\\"); sl != std::string::npos) stem = stem.substr(sl + 1u);
    if (stem.size() > 5u) stem.resize(stem.size() - 5u);
    obj.file_stem = stem;
    out.push_back({std::move(stem), std::move(kname), std::move(obj)});
  }
  return out;
}

size_t merge_vfs_kind4(std::vector<VfsKind4Entry>& found, SpectatorCatalog& catalog) {
  std::unordered_map<std::string, size_t> by_name;
  by_name.reserve(catalog.pgeo_objects.size() + found.size());
  for (size_t i = 0; i < catalog.pgeo_objects.size(); ++i) {
    by_name.emplace(shift::core::lower_ascii(catalog.pgeo_objects[i].name), i);
  }
  size_t added = 0u;
  for (auto& e : found) {
    if (const auto it = by_name.find(e.key_name); it != by_name.end()) {
      if (catalog.pgeo_objects[it->second].file_stem.empty()) catalog.pgeo_objects[it->second].file_stem = e.stem;
      continue;
    }
    by_name.emplace(e.key_name, catalog.pgeo_objects.size());
    catalog.pgeo_objects.push_back(std::move(e.obj));
    ++added;
  }
  return added;
}

}  // namespace

bool load_spectator_catalog_from_vfs(SpectatorCatalog& cat, const shift::vfs::VirtualFileSystem& vfs,
                                     std::string* error) {
  cat.spectators_anim_bins = 0u;
  cat.spectators_skinbins = 0u;
  cat.spectators_xds = 0u;
  cat.animated_pgeos = 0u;
  cat.animated_xds = 0u;
  cat.assets.clear();
  cat.sit_assets.clear();
  cat.atlas_rgba.clear();
  cat.sprites_rgba.clear();
  cat.atlas_loaded = false;
  cat.has_impostor_sprites = false;
  cat.has_shadow_tex = false;
  cat.anim_clips.clear();
  cat.pgeo_objects.clear();

  const bool loaded_specs = load_spectators_zip_from_vfs(cat, vfs, error);
  load_animatedobjects_zip_from_vfs(cat, vfs);
  return loaded_specs || !cat.pgeo_objects.empty();
}

bool init_animated_world_from_vfs(AnimatedWorldSystem& anim, const shift::vfs::VirtualFileSystem& vfs,
                                  const TrackPostConfig& post_cfg, std::string_view world_name, std::string* error) {
  auto& st = AnimatedWorldVfsAccess::state(anim);
  const bool loaded = load_spectator_catalog_from_vfs(st.catalog, vfs, error);
  st.post_cfg = post_cfg;
  const std::string w_low = shift::core::lower_ascii(world_name);
  st.rally_world = (w_low.find("coloradodirt") != std::string::npos || w_low.find("1600_pri_65") != std::string::npos);
  st.balloons.clear();
  st.windmills.clear();
  st.flags.clear();
  st.ferris_wheels.clear();
  st.stage_lights.clear();
  st.aircraft_banners.clear();
  st.traffic_lights.clear();
  st.crowds.clear();
  st.pgeo_placements.clear();
  {
    std::lock_guard<std::mutex> lk(st.cache_mutex);
    st.crowd_ground_cache.clear();
    st.cached_ground_ptr = nullptr;
    st.grass_ground_cache.clear();
    st.prop_ground_cache.clear();
    st.cached_grass_ground_ptr = nullptr;
    st.pools_ready = false;
  }
  anim.reset_frame_cache();
  reset_streamed_pgeo_sync_state(&st);
  if (w_low == "colorado") AnimatedWorldVfsAccess::populate_colorado(anim);
  return loaded;
}

size_t load_world_kind4_pgeos_from_vfs_sync(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                            SpectatorCatalog& catalog) {
  if (world_name.empty()) return 0u;
  const std::string bin_vpath = "media/tracks/" + shift::core::lower_ascii(world_name) + "/bin.zip";
  if (!vfs.exists(bin_vpath)) return 0u;
  auto found = scan_bin_zip_kind4_vfs(vfs, bin_vpath, nullptr);
  return found.empty() ? 0u : merge_vfs_kind4(found, catalog);
}

void stop_world_kind4_pgeo_vfs_scan() {
  auto& st = vfs_kind4_state();
  std::thread to_join;
  {
    std::lock_guard<std::mutex> lk(st.mtx);
    st.stop.store(true, std::memory_order_release);
    to_join = std::move(st.worker);
    st.in_flight = false;
    st.key.clear();
    st.found.clear();
    st.done.store(false, std::memory_order_release);
    st.merged = false;
  }
  if (to_join.joinable()) to_join.join();
}

size_t load_world_kind4_pgeos_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                       SpectatorCatalog& catalog) {
  if (world_name.empty()) return 0u;
  const std::string bin_vpath = "media/tracks/" + shift::core::lower_ascii(world_name) + "/bin.zip";
  if (!vfs.exists(bin_vpath)) return 0u;
  const std::string key = std::to_string(reinterpret_cast<uintptr_t>(&vfs)) + ":" + bin_vpath;
  auto& st = vfs_kind4_state();
  std::thread old_worker;
  std::vector<VfsKind4Entry> ready;
  bool launch = false;
  {
    std::lock_guard<std::mutex> lk(st.mtx);
    if (st.key != key) {
      st.stop.store(true, std::memory_order_release);
      old_worker = std::move(st.worker);
      st.key = key;
      st.found.clear();
      st.merged = false;
      st.done.store(false, std::memory_order_release);
      st.in_flight = true;
      launch = true;
    } else if (!st.merged && st.done.load(std::memory_order_acquire)) {
      old_worker = std::move(st.worker);
      ready.swap(st.found);
      st.merged = true;
    } else {
      return 0u;
    }
  }
  if (old_worker.joinable()) old_worker.join();
  if (!ready.empty()) return merge_vfs_kind4(ready, catalog);
  if (!launch) return 0u;
  std::lock_guard<std::mutex> lk(st.mtx);
  if (st.in_flight && !st.worker.joinable() && st.key == key) {
    st.stop.store(false, std::memory_order_release);
    st.worker = std::thread([&vfs, bin_vpath, &st]() {
      auto found = scan_bin_zip_kind4_vfs(vfs, bin_vpath, &st.stop);
      std::lock_guard<std::mutex> g(st.mtx);
      if (!st.stop.load(std::memory_order_acquire)) st.found = std::move(found);
      st.in_flight = false;
      st.done.store(true, std::memory_order_release);
    });
  }
  return 0u;
}

}  // namespace world
