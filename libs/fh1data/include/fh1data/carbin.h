// FH1 `.carbin` car models (FORMAT-CARS, docs/formats/CARS.md in horizon1-recomp).
//
// Big-endian; after the first variable-length name nothing is aligned.
//
//   header (variable) | u32 part count | parts | footer (24 bytes)
//
// The header ends in the draw-list block (4, 4, n, n transparent lists, n
// opaque lists, 1), which sorts every sub-section into a transparent and an
// opaque list per LOD; the part count follows it. The block is found by the
// spec's scan over the whole file. Each part has a box (offset,
// half-extents), a name, a LOD vertex pool (LOD1-5), sub-sections (one per
// material and LOD, each an index buffer with a UV transform), a LOD0 vertex
// pool and a damage tail. Fields whose meaning is not known are kept as
// bytes, so `encode_carbin` writes an unchanged model back byte for byte.
// `stripped_*` twins are not read.
// Spec: FORMAT-CARS (.carbin: header, draw-list block, parts, pool, vertex,
// sub-sections, damage tail).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace fh1 {

// The 28-byte vertex: position as a unit direction (xyz / 32767) and a
// length (w / 32767, a fraction of |half-extent|), UV0 and UV1 (/ 65535,
// before the sub-section's transform), a unit quaternion tangent frame
// (/ 32767, turns +X to the normal, +Y to the tangent along U, -Z to the
// tangent along V), four bytes of baked lighting (the first behaves as
// ambient occlusion, about 100 when open to the sky).
struct CarbinVertex {
  std::array<int16_t, 4> position;
  std::array<uint16_t, 2> uv0;
  std::array<uint16_t, 2> uv1;
  std::array<int16_t, 4> frame;
  std::array<uint8_t, 4> lighting;
  // FM4 32-byte vertices carry 4x BE int16_t SHORT4N L1 PRT SH in bytes [24..31].
  std::array<int16_t, 4> prt_sh{};
};

struct CarbinPool {
  int32_t count = 0;          // signed: a few pools store a negative count (no vertices)
  uint32_t stride = 0;        // 28 (FH1/FH2) or 32 (FM4) for every pool with vertices
  uint32_t buffer_flag = 0;   // 0 no buffer, 1 a buffer with its data, 3 a stripped twin's
  std::optional<uint32_t> buffer_id;   // present when buffer_flag != 0
  std::vector<CarbinVertex> vertices;  // decoded when stride == 28 or 32
  std::vector<uint8_t> raw;            // the vertex bytes when stride != 28/32
  size_t raw_bytes = 0;                // count x stride
  bool has_prt_sh = false;             // true when FM4 32-byte SHORT4N PRT SH was decoded
  size_t vertex_count() const { return count > 0 ? size_t(count) : 0; }
};

enum class CarbinIndexType : uint32_t { kTriangleList = 4, kTriangleStrip = 6 };

struct CarbinSubsection {
  std::array<uint8_t, 5> head{};       // not decoded
  // (U offset, U scale, V offset, V scale) for UV0, then the same for UV1.
  std::array<float, 8> uv_transform{};
  std::array<uint8_t, 36> unknown1{};  // not decoded
  std::string material;       // the car shader technique, e.g. "body", "window"
  int32_t lod = 0;            // 0 indexes the LOD0 pool, 1-5 the LOD pool
  uint32_t index_type = 0;    // CarbinIndexType
  std::array<uint8_t, 56> unknown2{};  // not decoded
  std::array<uint32_t, 2> version_words{};
  uint32_t index_size = 2;    // 2 or 4 bytes
  std::vector<uint32_t> indices;
  std::array<uint8_t, 4> end{};        // not decoded
};

struct CarbinDamageBlock {
  uint32_t kind = 0, count = 0, stride = 0, extra = 0;
  std::vector<uint8_t> table;  // count x stride bytes (file order includes leading buffer_id when extra > 0)
  std::vector<uint8_t> words;  // extra x 4 bytes (trailing slice of the combined buffer_id + payload bytes)
};

// Decoded 28-byte part metadata block (CarbinPart::unknown1, SPEC-VEHICLE-DAMAGE section 3.2).
struct CarbinPartDamageMeta {
  float mass_kg = 0.0f;
  std::array<float, 3> center_of_mass{};
  float detach_damage_threshold = 0.0f;
  std::array<uint32_t, 2> flags{};
};

// Decoded pre-fractured glass shatter shard mesh from CarbinPart::records + shorts
// (SPEC-VEHICLE-DAMAGE section 3.3).
struct CarbinGlassShardMesh {
  std::vector<std::array<float, 3>> vertices;  // car-space shard vertices
  std::vector<uint16_t> indices;               // triangle-list indices
};

struct CarbinPart {
  uint32_t part_marker = 5;            // 5 = FH1/FH2 (0x11/0x10), 2 = FM3 (0x0D/0x0B)
  // Offset (x, y, z), then the half-extents as minimum and maximum.
  std::array<float, 9> bounds{};
  std::array<uint8_t, 28> unknown1{};  // mass, centre of mass, detach_damage_threshold, flags
  std::vector<uint8_t> records;        // u32 count + count x 16 bytes (glass shard float4 vertices)
  std::array<uint8_t, 4> unknown2{};
  std::vector<uint8_t> shorts;         // u32 count + count x 2 bytes (glass shard u16 indices)
  std::array<uint8_t, 12> unknown3{};
  std::string name;
  uint32_t version = 0;                // 3 (FH1/FH2) or 2 (FM3)
  CarbinPool lod_pool;
  std::array<uint8_t, 4> unknown4{};
  std::vector<CarbinSubsection> subsections;
  std::array<uint8_t, 4> unknown5{};
  CarbinPool lod0_pool;
  uint32_t tail_word = 0;              // 1 (FH1/FH2)
  uint8_t damage_flag = 0;             // 1 when the part deforms (FH1/FH2)
  std::vector<CarbinDamageBlock> damage;  // LOD, then LOD0
  bool empty_box() const;  // bounds of +/-FLT_MAX: a part with no geometry
};

// Kind-5 exterior `.carbin` header lamp point (32 bytes each, at offset 340;
// CAR_LAMPS.md §4.1). Position is in body frame (+Z forward).
struct CarbinLampPoint {
  std::array<float, 3> position{};     // metres, body frame (+X right, +Y up, +Z forward)
  std::array<float, 3> direction{};    // unit emission axis
  uint8_t sub_group = 0;
  uint8_t lamp_kind = 0;               // headlamps: 1 halogen, 2 xenon, 3 HID, 4 alt
  uint8_t side_flags = 0;              // 0x01 left, 0x02 right, 0x08 extra, 0x80 force-on
  uint8_t channel_mask = 0;            // 0x01 head, 0x02 tail, 0x04 brake, 0x08 ind, 0x10 rev
  std::array<uint8_t, 3> rgb{};        // 0,0,0 -> channel preset default
  uint8_t size_raw = 0;                // radius = size_raw / 128.0 m (0 -> preset)
  uint8_t texture_index = 0;           // 1..7 -> headlight_glow_<N>.xds (0 -> preset)
  std::array<int8_t, 3> crush_offset{};
  uint8_t inner_cone_deg = 255;        // 255 -> preset (30 deg)
  uint8_t outer_cone_deg = 255;        // 255 -> preset (65 deg)
};

// Parses the kind-5 header lamp-point array (fast header-only scan) or FM4 kind-2
// sub-material lamp centroids derived directly from retail carbin geometry.
std::vector<CarbinLampPoint> parse_carbin_lamp_points(std::span<const uint8_t> data);

// FM4 kind==2 carbin header anchor metadata (offset 352 anchor_count, draw-list offset).
struct CarbinFm4HeaderInfo {
  uint32_t kind = 0;
  uint32_t anchor_count = 0;
  size_t draw_list_offset = 0;
  bool valid = false;
};

CarbinFm4HeaderInfo parse_fm4_carbin_header_info(std::span<const uint8_t> data);

struct Carbin;
// Derives geometry-exact CarbinLampPoint entries from FM4 kind==2 lamp sub-materials
// (head_light, tail_light, reverse_light, lights_*, detail_glass_*, reflector).
std::vector<CarbinLampPoint> extract_fm4_submaterial_lamp_points(const Carbin& carbin);

struct Carbin {
  uint32_t kind = 0;            // first word: 5 exterior/LOD0/cockpit (FH1/FH2); 1 rotors/calipers/FM3
  uint32_t format_version = 5;  // 5 = FH1/FH2 (part marker 5), 2 = FM3 (part marker 2)
  std::vector<uint8_t> head;    // every byte before the part count (draw-list block included)
  size_t head_size = 0;       // head.size()
  // The draw-list block: per LOD k (LOD k + 1 in an exterior model with
  // five lists), the sub-sections drawn after the opaque ones and the opaque
  // ones; each entry is part index x 65536 + sub-section index.
  uint32_t draw_list_lods = 0;
  std::vector<std::vector<uint32_t>> transparent_lists, opaque_lists;
  std::vector<CarbinPart> parts;  // empty for a model with no parts
  std::vector<uint8_t> footer;    // 24 bytes: 1, 0, 1, 0, 1, 0
  size_t footer_size = 0;
};

// Offsets of the part count found by the spec's draw-list scan from the
// file's start (every 4-byte offset). A valid model has exactly one.
std::vector<size_t> carbin_scan_part_count(std::span<const uint8_t> data);

// Parses a carbin. Returns false with a reason on any layout mismatch, and
// when the draw-list scan finds no or several positions.
bool parse_carbin(std::span<const uint8_t> data, Carbin& out, std::string* error);

// Writes the model back; an unchanged parse gives the original bytes.
std::vector<uint8_t> encode_carbin(const Carbin& carbin);

// Checks every index of every sub-section against its pool (restart values
// excepted). Returns the number of out-of-range indices.
size_t carbin_bad_indices(const Carbin& carbin);

// Whether the draw lists name every sub-section exactly once, each in the
// list of its own LOD.
bool carbin_draw_lists_cover(const Carbin& carbin);

// Whether a sub-section is in a transparent list (glass, lamp covers).
// Every (part, sub-section) not named by a transparent list is opaque.
std::vector<std::vector<bool>> carbin_transparent_flags(const Carbin& carbin);

// Car-space position of a vertex of `part` (metres; +X right, +Y up,
// +Z rearward).
std::array<float, 3> carbin_position(const CarbinPart& part, const CarbinVertex& v);
// Unit normal from the vertex's tangent frame (the frame's +X axis).
std::array<float, 3> carbin_normal(const CarbinVertex& v);
// Atlas UV of a vertex after the sub-section's transform (set 0 or 1).
std::array<float, 2> carbin_uv(const CarbinSubsection& s, const CarbinVertex& v, int set = 0);
// The sub-section as a triangle list (strips expanded, restarts honoured,
// degenerate triangles dropped). With A, B, C in the returned order,
// (B - A) x (C - A) points out of the surface.
std::vector<uint32_t> carbin_triangle_list(const CarbinSubsection& s);

// Decodes the 28-byte part metadata block (mass, center_of_mass,
// detach_damage_threshold, flags) from `part.unknown1`.
CarbinPartDamageMeta carbin_part_damage_meta(const CarbinPart& part);

// Decodes pre-fractured glass shatter shard geometry from `part.records`
// (float4 vertices) and `part.shorts` (u16 triangle-list indices).
CarbinGlassShardMesh carbin_glass_shard_mesh(const CarbinPart& part);

// Extracts the leading big-endian `buffer_id` word preceding the payload in a
// non-empty damage block (`block.extra >= 1`).
std::optional<uint32_t> carbin_damage_buffer_id(const CarbinDamageBlock& block);

// Extracts the `count` big-endian 32-bit `k_10_11_11` damage words following
// the leading `buffer_id` word from a 4-byte-stride damage block.
std::vector<uint32_t> carbin_damage_words(const CarbinDamageBlock& block);

// Unpacks a 32-bit signed normalized `k_10_11_11` word (11-bit X, 11-bit Y,
// 10-bit Z) into `[-1.0, +1.0]` per component.
std::array<float, 3> decode_k10_11_11_snorm(uint32_t word);

// Unpacks a `.carbin` 4-byte `k_10_11_11` morph word into car-space crush
// displacement in metres (`2.0 * snorm`, range `[-2.0, +2.0] m`).
std::array<float, 3> decode_k10_11_11_morph_meters(uint32_t word);

// Packs normalized `[-1.0, +1.0]` components into a 32-bit signed `k_10_11_11` word.
uint32_t encode_k10_11_11_snorm(float x, float y, float z);

}  // namespace fh1
