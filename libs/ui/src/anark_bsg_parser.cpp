#include "shift/ui/anark_scene_v4.h"

#include <cstring>

namespace shift::ui::v4 {
namespace {

struct BsgReader {
  const uint8_t* data = nullptr;
  size_t size = 0;
  size_t pos = 0;
  bool big_endian = true;

  bool have(size_t n) const { return n <= size && pos <= size - n; }

  bool u8(uint8_t& out) {
    if (!have(1u)) return false;
    out = data[pos++];
    return true;
  }

  bool u32(uint32_t& out) {
    if (!have(4u)) return false;
    const uint8_t* p = data + pos;
    pos += 4u;
    if (big_endian) {
      out = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
    } else {
      out = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    }
    return true;
  }

  bool s32(int32_t& out) {
    uint32_t raw = 0;
    if (!u32(raw)) return false;
    out = static_cast<int32_t>(raw);
    return true;
  }

  bool f32(float& out) {
    uint32_t raw = 0;
    if (!u32(raw)) return false;
    std::memcpy(&out, &raw, sizeof(out));
    return true;
  }

  bool vec3(std::array<float, 3>& out) { return f32(out[0]) && f32(out[1]) && f32(out[2]); }

  bool skip(size_t n) {
    if (!have(n)) return false;
    pos += n;
    return true;
  }
};

bool fail(std::string* error, const char* msg) {
  if (error) *error = msg;
  return false;
}

}  // namespace

bool parse_bsg_v4(std::span<const uint8_t> data, BsgDocument& out, std::string* error) {
  out = BsgDocument{};
  if (data.size() < 44u) return fail(error, "BSG buffer too small for header");

  BsgReader r{data.data(), data.size(), 0u, true};
  uint8_t endian_byte = 1u;
  if (!r.u8(endian_byte)) return fail(error, "BSG missing endian byte");
  r.big_endian = (endian_byte != 0u);
  if (!r.skip(3u)) return fail(error, "BSG truncated reserved header bytes");

  uint32_t hdr_body_size = 0;
  if (!r.u32(hdr_body_size) || hdr_body_size < 24u || !r.have(hdr_body_size)) {
    return fail(error, "BSG invalid header body size");
  }
  const size_t after_hdr = r.pos + hdr_body_size;

  const bool magic_be = std::memcmp(r.data + r.pos, "FGBkranA", 8u) == 0;
  const bool magic_le = std::memcmp(r.data + r.pos, "AnarkBGF", 8u) == 0;
  if (!magic_be && !magic_le) return fail(error, "BSG invalid magic");
  r.pos += 8u;

  if (!r.u32(out.major) || !r.u32(out.minor)) return fail(error, "BSG missing version");
  r.pos = after_hdr;

  // Memory section
  uint32_t mem_bytes = 0;
  uint32_t node_count = 0;
  uint32_t asset_count = 0;
  if (!r.u32(mem_bytes) || mem_bytes < 8u || !r.have(mem_bytes)) return fail(error, "BSG invalid memory section");
  const size_t after_mem = r.pos + mem_bytes;
  if (!r.u32(node_count) || !r.u32(asset_count)) return fail(error, "BSG missing memory counts");
  r.pos = after_mem;

  // Nodes section (96 bytes per node)
  uint32_t node_section_bytes = 0;
  if (!r.u32(node_section_bytes) || !r.have(node_section_bytes)) {
    return fail(error, "BSG invalid node section");
  }
  if (uint64_t(node_count) * 96u > node_section_bytes) {
    return fail(error, "BSG node section smaller than node_count * 96");
  }
  const size_t after_nodes = r.pos + node_section_bytes;
  out.nodes.resize(node_count);
  for (uint32_t i = 0; i < node_count; ++i) {
    BsgNode& n = out.nodes[i];
    uint8_t active_byte = 0;
    if (!r.s32(n.parent_index) || !r.u32(n.object_id) || !r.u8(n.render_element_type) || !r.skip(3u) ||
        !r.vec3(n.pos) || !r.vec3(n.rot) || !r.vec3(n.scale) || !r.vec3(n.pivot) || !r.vec3(n.bbox_min) ||
        !r.vec3(n.bbox_max) || !r.f32(n.opacity) || !r.u8(n.layer_index) || !r.u8(n.rotation_order) ||
        !r.u8(n.rotation_handedness) || !r.u32(n.custom_type_hash) || !r.u8(active_byte)) {
      return fail(error, "BSG truncated node record");
    }
    n.active_drawable = (active_byte & 1u) != 0u;
  }
  r.pos = after_nodes;

  // Asset pool section (5 bytes per entry)
  uint32_t pool_section_bytes = 0;
  if (!r.u32(pool_section_bytes) || !r.have(pool_section_bytes)) {
    return fail(error, "BSG invalid asset pool section");
  }
  if (uint64_t(asset_count) * 5u > pool_section_bytes) {
    return fail(error, "BSG asset pool smaller than asset_count * 5");
  }
  const size_t after_pool = r.pos + pool_section_bytes;
  out.assets.resize(asset_count);
  for (uint32_t i = 0; i < asset_count; ++i) {
    if (!r.u32(out.assets[i].object_id) || !r.u8(out.assets[i].render_element_type)) {
      return fail(error, "BSG truncated asset pool record");
    }
  }
  r.pos = after_pool;

  if (r.pos != r.size) return fail(error, "BSG unexpected trailing bytes");
  return true;
}

}  // namespace shift::ui::v4
