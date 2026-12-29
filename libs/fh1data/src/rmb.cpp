#include "fh1data/rmb.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "fh1data/bytes.h"

namespace fh1 {
namespace {

constexpr uint32_t kModelKind = 6;
constexpr uint32_t kModelKindFm3 = 4;
constexpr size_t kMaximumName = 4096;
constexpr uint32_t kMaximumObjects = 4096;
constexpr uint32_t kMaximumSubmeshes = 65536;

std::string read_name(BeReader& r, const char* what) {
  const uint32_t size = r.u32();
  if (size > kMaximumName) throw FormatError(std::string(what) + " of " + std::to_string(size) + " bytes");
  const auto bytes = r.raw(size);
  std::string name(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  while (!name.empty() && name.back() == '\0') name.pop_back();
  return name;
}

void expect(BeReader& r, uint32_t value, const char* what) {
  const size_t at = r.at();
  const uint32_t got = r.u32();
  if (got != value) {
    throw FormatError(std::string(what) + " is " + std::to_string(got) + ", expected " +
                      std::to_string(value) + " (at " + std::to_string(at) + ")");
  }
}

std::array<float, 3> vec3_pad(BeReader& r) {
  std::array<float, 3> v{r.f32(), r.f32(), r.f32()};
  r.skip(4);
  return v;
}

void parse_submesh(BeReader& r, const RmbObject& object, uint32_t model_kind, RmbSubmesh& s) {
  expect(r, 1, "submesh tag");
  expect(r, 2, "submesh tag word 2");
  s.material = read_name(r, "material name");
  expect(r, 0, "submesh header word 0");
  s.primitive = r.u32();
  if (s.primitive != uint32_t(RmbPrimitive::kTriangleList) &&
      s.primitive != uint32_t(RmbPrimitive::kTriangleStrip))
    throw FormatError("primitive type " + std::to_string(s.primitive) + " in " + s.material);
  s.material_index = r.u32();
  expect(r, 1, "submesh header word 3");
  r.skip(16);  // reserved, zero
  for (float& c : s.colour) c = r.f32();
  for (float& c : s.sphere) c = r.f32();
  const uint32_t sub_ver = r.u32();  // version word (4 in FH1/FH2, 3 in FM3/FM4)
  if (model_kind == kModelKind && sub_ver >= 4u) r.skip(4);  // FH1/FH2 zero word before index count
  const uint32_t count = r.u32();
  s.index_size = r.u32();
  if (s.index_size != 2 && s.index_size != 4)
    throw FormatError("index size " + std::to_string(s.index_size) + " in " + s.material);
  if (count > r.remaining() / s.index_size)
    throw FormatError(std::to_string(count) + " indices run past the end in " + s.material);
  const auto bytes = r.raw(size_t(count) * s.index_size);
  s.indices.resize(count);
  const uint32_t restart = s.index_size == 2 ? 0xFFFFu : 0xFFFFFFFFu;
  const bool strip = s.primitive == uint32_t(RmbPrimitive::kTriangleStrip);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t v =
        s.index_size == 2 ? load_be16(&bytes[size_t(i) * 2]) : load_be32(&bytes[size_t(i) * 4]);
    if (v >= object.vertex_count && !(strip && v == restart)) {
      throw FormatError("index " + std::to_string(v) + " of " + std::to_string(object.vertex_count) +
                        " vertices in " + s.material);
    }
    s.indices[i] = v;
  }
  s.trailer = r.u32();
}

void parse_object(BeReader& r, uint32_t model_kind, RmbObject& o) {
  expect(r, 1, "object tag");
  o.centre = vec3_pad(r);
  vec3_pad(r);  // minus the half extent
  o.half_extent = vec3_pad(r);
  expect(r, 1, "object count word");
  o.name = read_name(r, "object name");
  o.vertex_format = r.u32();
  o.vertex_count = r.u32();
  o.stride = r.u32();
  if (o.stride < 12 || o.stride > 256)
    throw FormatError("vertex stride " + std::to_string(o.stride) + " in " + o.name);
  if (model_kind == kModelKind) {
    // FH1/FH2 insert a 0 word after stride; FM4 (kind == 6) omits it when vertex data immediately follows.
    const size_t after_stride = r.at();
    const size_t vbytes = size_t(o.vertex_count) * o.stride;
    bool has_zero_pad = false;
    if (r.remaining() >= 4u + vbytes + 4u) {
      const uint32_t maybe_zero = r.u32();
      if (maybe_zero == 0u) {
        r.skip(vbytes);
        const uint32_t maybe_one = r.u32();
        if (maybe_one == 1u) has_zero_pad = true;
      }
      r.seek(after_stride);
    }
    if (has_zero_pad) expect(r, 0, "word after the stride");
  }
  if (o.vertex_count > r.remaining() / o.stride)
    throw FormatError(std::to_string(o.vertex_count) + " vertices run past the end in " + o.name);
  const auto bytes = r.raw(size_t(o.vertex_count) * o.stride);
  o.vertices.assign(bytes.begin(), bytes.end());
  expect(r, 1, "word after the vertices");
  const uint32_t submeshes = r.u32();
  if (submeshes > kMaximumSubmeshes)
    throw FormatError(std::to_string(submeshes) + " submeshes in " + o.name);
  o.submeshes.resize(submeshes);
  for (auto& s : o.submeshes) parse_submesh(r, o, model_kind, s);
}

}  // namespace

std::array<float, 3> RmbObject::position(uint32_t i) const {
  const uint8_t* p = &vertices[size_t(i) * stride];
  return {load_bef32(p), load_bef32(p + 4), load_bef32(p + 8)};
}

bool parse_render_model(std::span<const uint8_t> data, RenderModel& out, std::string* error) {
  out = RenderModel{};
  try {
    BeReader r(data);
    out.kind = r.u32();
    if (out.kind < kModelKindFm3 || out.kind > kModelKind) throw FormatError("model kind " + std::to_string(out.kind));
    out.box_min = vec3_pad(r);
    out.box_max = vec3_pad(r);
    for (float& m : out.matrix) m = r.f32();
    for (uint32_t& w : out.header_words) w = r.u32();
    const uint32_t objects = r.u32();
    if (objects > kMaximumObjects) throw FormatError(std::to_string(objects) + " mesh objects");
    out.objects.resize(objects);
    for (auto& o : out.objects) parse_object(r, out.kind, o);
    out.geometry_end = r.at();
  } catch (const FormatError& e) {
    if (error) *error = e.what();
    out = RenderModel{};
    return false;
  }
  return true;
}

bool rmb_is_world_space(const RenderModel& model) {
  for (int axis : {0, 2}) {
    if (std::fabs(model.box_min[axis]) > kRmbLocalRadius ||
        std::fabs(model.box_max[axis]) > kRmbLocalRadius)
      return true;
  }
  return false;
}

std::vector<uint32_t> rmb_triangle_list(const RmbSubmesh& s) {
  std::vector<uint32_t> out;
  const auto& idx = s.indices;
  if (s.primitive != uint32_t(RmbPrimitive::kTriangleStrip)) {
    out.assign(idx.begin(), idx.end() - (idx.size() % 3));
    return out;
  }
  const uint32_t restart = s.index_size == 2 ? 0xFFFFu : 0xFFFFFFFFu;
  out.reserve(idx.size() * 3);
  size_t run = 0;  // first index of the current strip
  for (size_t i = 0; i < idx.size(); ++i) {
    if (idx[i] == restart) {
      run = i + 1;
      continue;
    }
    if (i - run < 2) continue;
    const uint32_t a = idx[i - 2], b = idx[i - 1], c = idx[i];
    if (a == b || b == c || a == c) continue;
    if ((i - run) % 2 == 0) {
      out.insert(out.end(), {a, b, c});
    } else {
      out.insert(out.end(), {b, a, c});
    }
  }
  return out;
}

namespace {

std::vector<std::array<float, 4>> read_constants(BeReader& r, const char* what) {
  expect(r, 1, what);
  const uint32_t n = r.u32();
  if (n > 256) throw FormatError(std::string(what) + ": " + std::to_string(n) + " constants");
  std::vector<std::array<float, 4>> out(n);
  for (auto& c : out)
    for (float& v : c) v = r.f32();
  return out;
}

std::string effect_name(const std::string& path) {
  size_t start = path.find_last_of("\\/");
  start = start == std::string::npos ? 0 : start + 1;
  std::string name = path.substr(start);
  for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
  if (name.size() > 3 && name.ends_with(".FX")) name.resize(name.size() - 3);
  return name;
}

std::array<float, 4> load_uv_offset_scale(const uint8_t* p) {
  std::array<float, 4> uv{load_bef32(p), load_bef32(p + 4), load_bef32(p + 8), load_bef32(p + 12)};
  for (float v : uv) {
    if (!std::isfinite(v)) return {0.0f, 0.0f, 1.0f, 1.0f};
  }
  return uv;
}

bool is_pm4_uv_write_at(std::span<const uint8_t> data, size_t at, uint32_t& out_count) {
  if (at + 36 > data.size()) return false;
  const uint32_t header = load_be32(&data[at]);
  // PM4 Type-0 register write to ALU vertex constant c0 (0x4000), >= 8 dwords.
  if ((header >> 30) != 0u) return false;
  if ((header & 0x7FFFu) != 0x4000u) return false;
  const uint32_t count = ((header >> 16) & 0x3FFFu) + 1u;
  if (count < 8u || at + 4 + size_t(count) * 4 > data.size()) return false;
  for (int k = 0; k < 4; ++k) {
    if (load_bef32(&data[at + 20 + 4 * size_t(k)]) != 1.0f) return false;
  }
  out_count = count;
  return true;
}

void walk_pm4_uv_range(std::span<const uint8_t> data, size_t pm4_begin, size_t pm4_end, size_t submeshes,
                       std::vector<std::array<float, 4>>& out_uv) {
  size_t at = pm4_begin;
  bool clean_walk = true;
  std::vector<std::array<float, 4>> walked;
  while (at + 4 <= pm4_end && walked.size() < submeshes) {
    const uint32_t pkt = load_be32(&data[at]);
    const uint32_t ptype = pkt >> 30;
    if (ptype == 2u) {
      // PM4 Type-2 filler/NOP (1 dword).
      at += 4;
    } else if (ptype == 0u || ptype == 3u) {
      const uint32_t pkt_count = ((pkt >> 16) & 0x3FFFu) + 1u;
      const size_t step = 4 + size_t(pkt_count) * 4;
      if (at + step > pm4_end) {
        clean_walk = false;
        break;
      }
      uint32_t uv_cnt = 0;
      if (ptype == 0u && is_pm4_uv_write_at(data, at, uv_cnt)) {
        walked.push_back(load_uv_offset_scale(&data[at + 4]));
      }
      at += step;
    } else {
      clean_walk = false;
      break;
    }
  }
  if (clean_walk && !walked.empty()) {
    out_uv = std::move(walked);
  }
}

}  // namespace

bool parse_render_materials(std::span<const uint8_t> data, RenderModel& m, std::string* error) {
  m.materials.clear();
  m.effects.clear();
  m.uv_offset_scale.clear();
  try {
    BeReader r(data, m.geometry_end);
    for (int i = 0; i < 4; ++i) expect(r, 1, "material section tag");
    const uint32_t count = r.u32();
    if (count > kMaximumSubmeshes) throw FormatError(std::to_string(count) + " materials");
    m.materials.resize(count);
    for (auto& mat : m.materials) {
      expect(r, 3, "material tag");
      mat.effect = r.u32();
      expect(r, 0, "material word 2");
      mat.vertex_constants = read_constants(r, "vertex constant tag");
      mat.pixel_constants = read_constants(r, "pixel constant tag");
      expect(r, 1, "texture slot tag");
      const uint32_t slots = r.u32();
      if (slots > 32) throw FormatError(std::to_string(slots) + " texture slots");
      mat.slots.resize(slots);
      for (auto& v : mat.slots) v = int32_t(r.u32());
    }
    expect(r, 1, "effect list tag");
    const uint32_t effects = r.u32();
    if (effects > 4096) throw FormatError(std::to_string(effects) + " effects");
    for (uint32_t i = 0; i < effects; ++i) m.effects.push_back(effect_name(read_name(r, "effect path")));
    for (const auto& mat : m.materials)
      if (mat.effect >= m.effects.size())
        throw FormatError("effect " + std::to_string(mat.effect) + " of " + std::to_string(m.effects.size()));
    // The command section: extract uvOffsetScale writes via exact structured PM4 packet walks.
    size_t submeshes = 0;
    for (const auto& o : m.objects) submeshes += o.submeshes.size();
    const size_t start = r.at();
    // Retail FH1 serialized Xbox 360 D3DCommandBuffer header:
    //   w0=1, w1=0, w2=1, w3=cpu_hdr_bytes, w4=gpu_pm4_bytes, w5=trailing_fixup_bytes, ...
    //   Physical PM4 magic (0x11223344, 0x55667789) sits at `data.size() - w5 - w4 - 8`,
    //   followed immediately by `w4` bytes of aligned Xbox 360 PM4 packets.
    const size_t tail_len = (start <= data.size()) ? (data.size() - start) : 0u;
    if (tail_len >= 32u && load_be32(&data[start]) == 1u && load_be32(&data[start + 4]) == 0u &&
        load_be32(&data[start + 8]) == 1u) {
      const uint32_t w4_pm4_bytes = load_be32(&data[start + 16]);
      const uint32_t w5_fixup_bytes = load_be32(&data[start + 20]);
      const size_t need = size_t(w4_pm4_bytes) + size_t(w5_fixup_bytes) + 8u;
      if (w4_pm4_bytes > 0u && need <= tail_len) {
        const size_t pm4_hdr = data.size() - need;
        if (load_be32(&data[pm4_hdr]) == 0x11223344u && load_be32(&data[pm4_hdr + 4]) == 0x55667789u) {
          walk_pm4_uv_range(data, pm4_hdr + 8u, pm4_hdr + 8u + size_t(w4_pm4_bytes), submeshes, m.uv_offset_scale);
        }
      }
    } else if (tail_len >= 4u) {
      // Raw PM4 stream directly at `start` (synthetic tests or non-wrapped buffers).
      walk_pm4_uv_range(data, start, data.size(), submeshes, m.uv_offset_scale);
    }

    if (!m.uv_offset_scale.empty() && m.uv_offset_scale.size() < submeshes) {
      m.uv_offset_scale.resize(submeshes, {0.0f, 0.0f, 1.0f, 1.0f});
    }
  } catch (const FormatError& e) {
    if (error) *error = e.what();
    m.materials.clear();
    m.effects.clear();
    m.uv_offset_scale.clear();
    return false;
  }
  return true;
}

namespace {

bool rmb_effect_starts_with(const std::string& e, std::string_view prefix) {
  if (e.size() >= prefix.size() && e.compare(0, prefix.size(), prefix) == 0) return true;
  return e.size() >= prefix.size() + 3 && e.compare(0, 3, "UI_") == 0 && e.compare(3, prefix.size(), prefix) == 0;
}

RmbVertexLayout rmb_generic_family_layout(const std::string& e, uint32_t stride) {
  RmbVertexLayout l;
  l.known = true;
  auto starts = [&](std::string_view p) { return rmb_effect_starts_with(e, p); };
  const bool known_family =
      starts("H_") || starts("TREE_") || starts("TREECARD_") || starts("BUSH_") || starts("DIFF_") || starts("ANIM_") ||
      starts("BUNTING_") || starts("LAKE_") || starts("SEA_") || starts("OCEAN_") || starts("ADD_") ||
      starts("FLARE_") || starts("ROAD_") || starts("SHLDR_") || starts("RDEDG_") || starts("RDLINE_") ||
      starts("RDDET_") || starts("BARR_") || starts("CHAIN_") || starts("SIGN_") || starts("CLR_") || starts("VERT_") ||
      starts("TERR_") || starts("SHADOW") || starts("SKY") || starts("DECAL") || starts("GLASS") || starts("WATER") ||
      starts("ENV_") || starts("LIGHT") || starts("SOLID") || starts("BASIC") || starts("COLOR") || starts("VERTEX") ||
      starts("ALPHA") || starts("CROWD") || starts("FOLIAGE") || starts("GRASS") || starts("RIVER") ||
      starts("TRACK_") || starts("FESTIVAL") || starts("UNDERGROUND");
  if (!known_family) {
    l.known = false;
  } else if (stride == 16) {
    l.texcoord = {12, -1, -1};
  } else if (stride == 20) {
    l.normal = 12, l.texcoord = {16, -1, -1};
  } else if (stride == 24) {
    l.normal = 12, l.texcoord = {16, 20, -1};
  } else if (stride == 28) {
    l.normal = 12, l.texcoord = {16, 20, -1}, l.colour = 24;
  } else if (stride == 32) {
    l.normal = 12, l.texcoord = {16, 20, 24}, l.colour = 28;
  } else if (stride == 36) {
    l.normal = 12, l.texcoord = {16, 20, 24}, l.tangent = 28, l.colour = 32;
  } else {
    l.known = false;
  }
  return l;
}

bool rmb_fm4_vertex_layout(const std::string& e, uint32_t stride, RmbVertexLayout& l) {
  auto starts = [&](std::string_view p) { return rmb_effect_starts_with(e, p); };
  if (starts("HS_SKY_")) {
    // Retail FM4 HS_SKY_DIFF_HDRI_1 / HS_SKY_DIFF_HDRI_SHAD_1 VS (live Xenos HomeSpace03 Draw #524):
    // 16B stride packs POS@0 (12B) + TC0@12 (4B); 20B+ adds NORM@12, TC0@16.
    if (stride == 16) {
      l.texcoord = {12, -1, -1};
      return true;
    }
    if (stride >= 20) {
      l.normal = 12, l.texcoord = {16, -1, -1};
      return true;
    }
  }
  const bool has_vlit = e.find("_VLIT") != std::string::npos;
  const bool has_nolm = e.find("_NOLM") != std::string::npos;
  if (stride == 32 &&
      ((starts("BARR_") && has_nolm) || (starts("DIFF_") && has_vlit) || e == "DIFF_SPEC_VERT_NOLM_1")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0@16, COLOR0@20, TANGENT@24 (+BINORMAL@28).
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20, l.tangent = 24;
    return true;
  }
  if (stride == 24 && (starts("CHAIN_") && has_nolm)) {
    // Retail FM4 CHAIN_DIFF_SPEC_OPAC_2_2SD_noLM: POS@0, NORM@12, TC0@16, COLOR0@20.
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20;
    return true;
  }
  if (stride == 24 && (e == "ROAD_VCLR_1" || e == "SIGN_DIFF_SPEC_SHAD_VLIT_1")) {
    // Retail FM4 ROAD_VCLR_1 / SIGN_DIFF_SPEC_SHAD_VLIT_1: POS@0, NORM@12, COLOR0@16, TC2@20.
    l.normal = 12, l.colour = 16, l.texcoord = {20, -1, 20};
    return true;
  }
  if (stride == 36 &&
      (e == "DIFF_SPEC_1" || e == "DIFF_SPEC_SHAD_1" || e == "DIFF_SPEC_TINT_1" || e == "DIFF_SPEC_1_HQ" ||
       e == "DIFF_SPEC_NORM_SHAD_3" || e == "DIFF_1_2SD" || e == "DIFF_OPAC_2" || e == "DIFF_OPAC_2_2SD" ||
       e == "BARR_SHAD_DIFF_SPEC_1" || e == "SHLDR_BLND_SPEC_3" || e == "SHLDR_BLND_SPEC_VCLR_DUALMIX_4" ||
       e == "TERR_BLND_SPEC_3" || e == "RDLINE_BLND_SPEC_OPAC_3" || e == "RDLINE_BLND_SPEC_OPAC_3_HQ" ||
       e == "RDLINE_BLND_DIFF_SPEC_OPAC_3")) {
    // Retail FM4 vfetch: POS@0, NORM@12, COLOR0@16, TC0@20, TC2@24, TANGENT@28 (+BINORMAL@32).
    l.normal = 12, l.colour = 16, l.texcoord = {20, -1, 24}, l.tangent = 28;
    return true;
  }
  if (stride == 28 && (e == "DIFF_SPEC_1" || e == "DIFF_SPEC_SHAD_1")) {
    // Retail FM4 non-tangent 28B variant: POS@0, NORM@12, COLOR0@16, TC0@20, TC2@24.
    l.normal = 12, l.colour = 16, l.texcoord = {20, -1, 24};
    return true;
  }
  if (stride == 36 && (e == "RDEDG_BLND_DIFF_SPEC_BUMP_4" || e == "RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0(Shoulder)@16, TC2(Skids/LM)@20, TC1(BumpBlend)@24, TANGENT@28.
    l.normal = 12, l.texcoord = {16, 24, 20}, l.tangent = 28;
    return true;
  }
  if (stride == 36 && e == "SHLDR_4CLR_BLND_MASK_2") {
    // Retail FM4 vfetch: POS@0, NORM@12, TC1(BlendVal)@16, TC2(LM)@20, TC0(PaintMask)@24, TANGENT@28.
    l.normal = 12, l.texcoord = {24, 16, 20}, l.tangent = 28;
    return true;
  }
  if (stride == 24 && (e == "ROAD_BLND_DIFF_SPEC_3" || e == "ROAD_BLND_DIFF_LOCALSPEC_3" ||
                       e == "ROAD_BLND_DIFF_SPEC_TRILIN_3" || e == "ROAD_BLND_DIFF_SPEC_UNLIT_3")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC1(BumpBlend)@16, TC2(Skids/v3lighting)@20.
    l.normal = 12, l.texcoord = {16, 16, 20};
    return true;
  }
  if (stride == 32 && e == "SHLDR_BLND_SPEC_DEPOSIT_5") {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0@16, TC2(BlendVal/LM)@20, TC1(Deposit)@24, COLOR0@28.
    l.normal = 12, l.texcoord = {16, 24, 20}, l.colour = 28;
    return true;
  }
  if (stride == 40 && (e == "SHLDR_DIFF_SPEC_DEPOSIT_UV2_5" || e == "SHLDR_DIFF_SPEC_DECAL_MULT_NORM_5")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0@16, TC1@20, COLOR0@24, TC2(LM)@28, TANGENT@32.
    l.normal = 12, l.texcoord = {16, 20, 28}, l.colour = 24, l.tangent = 32;
    return true;
  }
  if (stride == 32 && (e == "ROAD_BLND_2" || e == "ROAD_BLND_TRILIN_2" || e == "SHLDR_BLND_SPEC_2")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC2(BlendVal/LM)@16, TC0@20, TANGENT@24 (+BINORMAL@28).
    l.normal = 12, l.texcoord = {20, 16, 16}, l.tangent = 24;
    return true;
  }
  if (stride == 32 &&
      (e == "CHAIN_DIFF_SPEC_OPAC_3_2SD" || e == "DIFF_1" || e == "DIFF_CLR_SPEC_2" ||
       e == "DIFF_CLR_SPEC_OPAC_REFL_4" || e == "DIFF_OPAC_2_2SD_NOCUBE" || e == "DIFF_SPEC_1_2SD" ||
       e == "DIFF_SPEC_OPAC_2" || e == "DIFF_SPEC_OPAC_NORM_SHAD_3_2SD" || e == "DIFF_SPEC_OPAC_REFL_NORM_4" ||
       e == "DIFF_SPEC_REFL_NORM_4" || e == "RDLINE_BLND_DIFF_OPAC_2" || e == "RDEDG_BLND_DIFF_SPEC_MIX_4")) {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0@16, TC2@20, TANGENT@24 (+BINORMAL@28).
    l.normal = 12, l.texcoord = {16, 20, 20}, l.tangent = 24;
    return true;
  }
  if (stride == 40 && e == "TERR_2_BLND_SPEC_VCLR_3") {
    // Retail FM4 vfetch: POS@0, NORM@12, TC0@16, COLOR0@20, TC1@24, TC2@28, TANGENT@32.
    l.normal = 12, l.texcoord = {16, 24, 28}, l.colour = 20, l.tangent = 32;
    return true;
  }
  if (stride == 40 && (e == "SHLDR_BLND_SPEC_6" || e == "SHLDR_BLND_3" || e == "TERR_BLND_3" ||
                       e == "TERR_BLND_SPEC_VCLR_MIX_4" || e == "RDEDG_DIFF_OPAC_2")) {
    // Retail FM4 vfetch: POS@0, NORM@12, COLOR0@16, TC0@20, TC1@24, TC2@28, TANGENT@32.
    l.normal = 12, l.colour = 16, l.texcoord = {20, 24, 28}, l.tangent = 32;
    return true;
  }
  if (stride == 32 && e == "TREE_DIFF_OPAC_DIRLIGHT_TRACK_2_2SD") {
    // Retail FM4 vfetch: POS@0, COLOR0@12, TC0@16, NORM@20, TC1@24, TC2@28.
    l.colour = 12, l.texcoord = {16, 24, 28}, l.normal = 20;
    return true;
  }
  if (stride == 28 && (e == "BUSH_DIFF_OPAC_2_2SD" || e == "GRASS_DIFF_OPAC_2_2SD")) {
    // Retail FM4 vfetch: POS@0, TC0@12, TC2@16, NORM@20, COLOR0@24.
    l.texcoord = {12, -1, 16}, l.normal = 20, l.colour = 24;
    return true;
  }
  return false;
}

}  // namespace

RmbVertexLayout rmb_vertex_layout(const std::string& e, uint32_t stride) {
  RmbVertexLayout l;
  l.known = true;
  if (rmb_fm4_vertex_layout(e, stride, l)) return l;
  auto starts = [&](std::string_view prefix) { return rmb_effect_starts_with(e, prefix); };
  const bool has_norm = e.find("_NORM") != std::string::npos || e.find("_NM1") != std::string::npos;
  const bool has_lm_ao = e.find("_LM") != std::string::npos || e.find("_AO") != std::string::npos;
  if (stride == 24 && (e == "ADD_DIFF_OPAC_RGBA" || e == "FLARE_DIFF_OPAC_RGBA")) {
    l.colour = 12, l.texcoord = {16, 20, -1};
  } else if (stride == 24 && starts("BUNTING_")) {
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20;
  } else if (stride == 24 && e == "TREE_DIFF_OPAC_DIRLIGHT_2_2SD") {
    l.texcoord = {12, -1, -1}, l.normal = 16, l.colour = 20;
  } else if (stride == 20 && (starts("TREECARD_") || starts("BUSH_") || starts("GRASS_") || starts("TREE_")) &&
             e.find("_OPAC") != std::string::npos) {
    // Retail FM3 treecard_diff_opac_2_2sd / bush_diff_opac_2_2sd_lod / grass_diff_opac_2_2sd VS:
    // POSITION0@0, TEXCOORD0@12, TEXCOORD2@16 (no NORMAL0; reading offset 12 as normal scrambled diffuse UVs).
    l.normal = -1, l.texcoord = {12, -1, 16};
  } else if (stride == 28 && (starts("TREE_") || starts("BUSH_")) && e.find("_OPAC") != std::string::npos &&
             e.find("_VCLR") != std::string::npos) {
    // Retail FM3 tree_diff_opac_vclr_2_2sd.fxobj VS:
    // POSITION0@0, COLOR0@12, TEXCOORD0@16, TEXCOORD2@20, NORMAL0@24.
    l.colour = 12, l.texcoord = {16, -1, 20}, l.normal = 24;
  } else if (stride == 24 && (starts("TREE_") || starts("BUSH_")) && e.find("_OPAC") != std::string::npos &&
             e.find("_VCLR") != std::string::npos) {
    // Retail FM3 tree_diff_opac_vclr_2_2sd_nofade / bush_diff_opac_2_2sd_vclr VS (no NORMAL0):
    // POSITION0@0, COLOR0@12, TEXCOORD0@16, TEXCOORD2@20.
    l.colour = 12, l.texcoord = {16, -1, 20}, l.normal = -1;
  } else if (stride == 24 && (starts("TREE_") || starts("BUSH_")) && e.find("_OPAC_2_2SD_FADE") != std::string::npos) {
    // Retail FM3 tree_diff_opac_2_2sd_fade / bush_diff_opac_2_2sd_fade VS:
    // POSITION0@0, TEXCOORD0@12, TEXCOORD2@16, NORMAL0@20.
    l.texcoord = {12, -1, 16}, l.normal = 20;
  } else if (stride == 28 && starts("ANIM_FLAG_")) {
    l.texcoord = {12, 24, -1}, l.colour = 16, l.tangent = 20;
  } else if (stride == 32 && starts("ANIM_FLAG_")) {
    l.texcoord = {12, 24, 28}, l.colour = 16, l.tangent = 20;
  } else if (stride == 32 && starts("LAKE_")) {
    l.normal = 12, l.texcoord = {24, -1, 16}, l.colour = 20, l.tangent = 28;
  } else if (stride == 28 && starts("OCEAN_ANIM_NORM_REFL_")) {
    // Retail FM3 OCEAN_ANIM_NORM_REFL_5.fxobj VS: POSITION0@0, TEXCOORD0@12, COLOR0@16, TANGENT0@20, BINORMAL0@24.
    l.normal = -1, l.texcoord = {12, -1, -1}, l.colour = 16, l.tangent = 20;
  } else if (stride == 28 && e == "DIFF_GLOW_1") {
    l.normal = 12, l.texcoord = {16, -1, 20}, l.colour = 24;
  } else if (stride == 24 && (starts("H_DIFF_") || starts("H_INT_")) && e.find("_NORM") != std::string::npos) {
    l.normal = 12, l.texcoord = {16, -1, -1}, l.tangent = 20;
  } else if (stride == 28 && (starts("H_DIFF_") || starts("H_INT_")) && e.find("_NORM") != std::string::npos) {
    l.normal = 12, l.texcoord = {16, 24, -1}, l.tangent = 20;
  } else if (stride == 32 && ((starts("H_BLND") && e.find("_NM1") != std::string::npos) ||
                              (starts("H_ROAD_") && e.find("_NORM") != std::string::npos) ||
                              (starts("H_VBLND_NORM") && e.find("_OVLY") != std::string::npos))) {
    l.normal = 12, l.texcoord = {16, 20, -1}, l.tangent = 24, l.colour = 28;
  } else if (starts("H_VBLND3_222") && (stride == 32 || stride == 36 || stride == 40)) {
    // FH2 H_VBLND3_222_* shaders sample all 3 blend layers from TEXCOORD1 (offset 20),
    // while TEXCOORD0 (offset 16) holds coarse macro tile coords and TEXCOORD2 (offset 24)
    // holds AO/lightmap UVs. Route offset 20 into texcoord[0] so detail tiling resolves cleanly.
    l.normal = 12, l.texcoord = {20, 16, 24};
    if (stride == 32) {
      l.colour = 28;
    } else {
      l.tangent = 28, l.colour = 32;
    }
  } else if (stride == 20 && e.find("_NOLM_VCLR") != std::string::npos) {
    l.normal = -1, l.texcoord = {12, -1, -1}, l.colour = 16;
  } else if (stride == 24 && e.find("_NOLM_VCLR") != std::string::npos) {
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20;
  } else if (stride == 24 && starts("DIFF_") && e.find("_VERT") != std::string::npos) {
    // Retail diff_spec_vert_nolm_1.fxobj VS: POSITION0@0, NORMAL0@12, TEXCOORD0@16, COLOR0@20 (24B).
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20;
  } else if (stride == 28 && starts("DIFF_") && e.find("_VERT") != std::string::npos) {
    l.normal = 12, l.colour = 16, l.texcoord = {20, 24, -1};
  } else if (stride == 28 && starts("DIFF_SPEC_OVLY_2")) {
    // Retail FM3 diff_spec_ovly_2.fxobj VS: POSITION0@0, NORMAL0@12, TEXCOORD1(Diffuse)@16,
    // TEXCOORD0(Overlay)@20, TEXCOORD2(LightMap)@24 (28B).
    l.normal = 12, l.texcoord = {16, 20, 24};
  } else if (stride == 24 && starts("BARR_") && e.find("_NOLM") != std::string::npos) {
    // Retail barr_shad_diff_spec_nolm_1.fxobj VS: POSITION0, NORMAL0, TEXCOORD0, COLOR0 (24B).
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20;
  } else if (stride == 28 && starts("BARR_") && e.find("_OVRLY") != std::string::npos) {
    // Retail barr_shad_diff_spec_ovrly_nolm_1.fxobj VS: POSITION0, NORMAL0, TEXCOORD1(Skid)@16, TEXCOORD0(Diff)@20, COLOR0@24.
    l.normal = 12, l.texcoord = {20, 16, -1}, l.colour = 24;
  } else if (stride == 32 && starts("BARR_") && has_norm && e.find("_NOLM") != std::string::npos) {
    l.normal = 12, l.texcoord = {16, -1, -1}, l.colour = 20, l.tangent = 24;
  } else if (stride == 36 && starts("BARR_") && has_norm && e.find("_NOLM") != std::string::npos) {
    // Retail ui_barr_shad_diff_spec_norm_ovrly_nolm_2.fxobj VS: TEXCOORD1@16, TEXCOORD0@20, COLOR0@24, TANGENT0@28.
    l.normal = 12, l.colour = 24, l.tangent = 28;
    l.texcoord =
        (e.find("_OVRLY") != std::string::npos) ? std::array<int, 3>{20, 16, -1} : std::array<int, 3>{16, 20, -1};
  } else if (stride == 32 && (starts("DIFF_") || starts("BARR_") || starts("RDDET_")) && has_norm) {
    l.normal = 12, l.texcoord = {16, 20, -1}, l.tangent = 24;
  } else if (stride == 32 && starts("ROAD_BLND_DIFF_SPEC_3")) {
    // Retail road_blnd_diff_spec_3.fxobj VS: POSITION0, NORMAL0, TEXCOORD0 (Road), TEXCOORD1 (Skids+LM), TANGENT0, BINORMAL0.
    l.normal = 12, l.texcoord = {16, 20, -1}, l.tangent = 24;
  } else if (stride == 32 && starts("TERR_BLND_SPEC_VCLR_MIX_3")) {
    // Retail terr_blnd_spec_vclr_mix_3.fxobj VS: POSITION0, NORMAL0, COLOR0@16, TEXCOORD0@20, TEXCOORD2(LM)@24, TEXCOORD1(Splat)@28.
    l.normal = 12, l.colour = 16, l.texcoord = {20, 28, 24};
  } else if (stride == 32 && starts("TERR_") && e.find("_VCLR") != std::string::npos) {
    l.normal = 12, l.texcoord = {16, 24, 28}, l.colour = 20;
  } else if (stride == 28 && starts("SHLDR_") && e.find("_VCLR") != std::string::npos) {
    // Retail shldr_blnd_spec_vclr_mix_3.fxobj VS: POSITION0@0, NORMAL0@12, COLOR0@16, TEXCOORD0@20, TEXCOORD2@24.
    l.normal = 12, l.colour = 16, l.texcoord = {20, -1, 24};
  } else if ((stride == 32 || stride == 36) &&
             (starts("ROAD_") || starts("SHLDR_") || starts("RDEDG_") || starts("TERR_")) &&
             e.find("_VCLR") == std::string::npos && e.find("_VERT") == std::string::npos &&
             e.find("_NOLM") == std::string::npos) {
    l.normal = 12, l.texcoord = {16, 20, 24}, l.tangent = 28;
  } else if (stride == 28 && (starts("TERR_") || starts("SHLDR_") || starts("ROAD_") || starts("RDEDG_")) &&
             e.find("_VCLR") == std::string::npos && e.find("_VERT") == std::string::npos &&
             e.find("_NOLM") == std::string::npos) {
    l.normal = 12, l.texcoord = {16, 20, 24};
  } else if (stride == 40 && (has_norm || has_lm_ao)) {
    l.normal = 12, l.texcoord = {16, 20, 24}, l.tangent = 28, l.colour = 32;
  } else {
    return rmb_generic_family_layout(e, stride);
  }
  return l;
}

RmbVertexLayout rmb_vertex_layout_from_decl(std::span<const RmbVertexElement> elements, uint32_t stride) {
  RmbVertexLayout l;
  bool has_pos = false;
  for (const RmbVertexElement& el : elements) {
    if (uint32_t(el.offset) + 4u > stride) continue;
    switch (el.usage) {
      case RmbElementUsage::kPosition:
        if (el.offset == 0 && uint32_t(el.offset) + 12u <= stride) has_pos = true;
        break;
      case RmbElementUsage::kNormal:
        if (el.usage_index == 0) l.normal = int(el.offset);
        break;
      case RmbElementUsage::kTangent:
        if (el.usage_index == 0) l.tangent = int(el.offset);
        break;
      case RmbElementUsage::kColor:
        if (el.usage_index == 0) l.colour = int(el.offset);
        break;
      case RmbElementUsage::kTexcoord:
        if (el.usage_index < 3) l.texcoord[el.usage_index] = int(el.offset);
        break;
    }
  }
  l.known = has_pos && stride >= 12;
  return l;
}

std::array<float, 3> rmb_normal(const uint8_t* p) {
  const uint32_t w = load_be32(p);
  auto component = [&](int shift) {
    int32_t v = int32_t((w >> shift) & 0x3FF);
    if (v & 0x200) v -= 0x400;
    return std::max(float(v) / 511.0f, -1.0f);
  };
  return {component(0), component(10), component(20)};
}

std::array<float, 2> rmb_texcoord(const uint8_t* p) {
  return {float(load_be16(p)) / 65535.0f, float(load_be16(p + 2)) / 65535.0f};
}

std::array<uint8_t, 4> rmb_colour(const uint8_t* p) { return {p[1], p[2], p[3], p[0]}; }

}  // namespace fh1
