#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"

namespace drive {
class Ground;
}

namespace shift::vfs {
class StreamingZipArchive;
class VirtualFileSystem;
}

namespace world {

struct WorldBounds;
struct WorldVisualBatch;

namespace world_bundle {

struct BundleSource {
  const shift::vfs::StreamingZipArchive* zip = nullptr;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::string_view track_dir{};
};

inline constexpr uint32_t kGrassTextureId = 0x00005007u;

// Parses a `_0x<hex>.bix`, `_0x<hex>_b.bix`, or `_0x<hex>.bin` texture filename.
bool parse_hex_texture_basename(std::string_view leaf, uint32_t& out_id, bool& out_is_bix, bool& out_is_base);

// Indexes standalone `.bix` / `.bin` hex-ID texture members from `zip` into `tex_map`.
void index_zip_textures(const shift::vfs::StreamingZipArchive& zip, std::unordered_map<uint32_t, std::string>& tex_map);

// Releases cached bundle texture entries associated with a closing archive pointer.
void release_bundle_index(const shift::vfs::StreamingZipArchive* zip);

// Pre-loads the bundle map once before parallel worker dispatch so worker lookups never contend.
void prewarm_bundle_index(const BundleSource& src);

// Returns true when `pvs_record` (or `.stx.bin` `hex_id`) exists inside any `*.bundle` / `*.stx.bin` member.
bool has_bundle_record(const shift::vfs::StreamingZipArchive& zip, uint32_t pvs_record, bool& out_is_real_tex);
bool has_bundle_record(const BundleSource& src, uint32_t pvs_record, bool& out_is_real_tex);
bool resolve_bundle_slot(const BundleSource& src, uint32_t pvs_record, uint32_t hex_id, std::string& out_hint,
                         bool& out_is_real_tex);

// Encodes a PVS bundle record into a member hint understood by `try_decode_bundle_hint`.
std::string make_bundle_hint(uint32_t pvs_record);

// Decodes a `"__bundle:<record>"` hint from `zip` or loose VFS `track_dir` into `out`.
bool try_decode_bundle_hint(const shift::vfs::StreamingZipArchive& zip, std::string_view hint, fh1::WorldTexture& out,
                            std::string* error);
bool try_decode_bundle_hint(const BundleSource& src, std::string_view hint, fh1::WorldTexture& out, std::string* error);

// Computes FH1 two-pass RMB draw-order `uvOffsetScale` indices: opaque/cutout submeshes first,
// then alpha/additive-blended submeshes second (matching `world.cpp`).
std::vector<size_t> compute_rmb_uv_draw_index(const fh1::RenderModel& rmb);

// Emits GPU-instanced alpha-cutout textured grass clumps (`0x00005007`) on grass/pasture `.fiz`
// surfaces around `(focus_x, focus_z)` when `zip_tex_map` contains the FH1 grass texture.
void append_textured_grass_batch(const drive::Ground* ground, double focus_x, double focus_y, double focus_z,
                                 const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                 std::vector<WorldVisualBatch>& out_batches, WorldBounds& out_bounds);

}  // namespace world_bundle
}  // namespace world
