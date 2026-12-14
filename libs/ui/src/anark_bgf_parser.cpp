#include "shift/ui/anark_scene_v4.h"

#include <cstring>

namespace shift::ui::v4 {
namespace {

struct BgfReader {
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

  bool u16(uint16_t& out) {
    if (!have(2u)) return false;
    const uint8_t* p = data + pos;
    pos += 2u;
    out = big_endian ? static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]))
                     : static_cast<uint16_t>(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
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

  bool begin_section(size_t& out_end) {
    uint32_t bytes = 0;
    if (!u32(bytes) || !have(bytes)) return false;
    out_end = pos + bytes;
    return true;
  }
};

bool fail(std::string* error, const char* msg) {
  if (error) *error = msg;
  return false;
}

PropertyValue decode_property(uint32_t raw_tag, uint32_t raw_val, const std::vector<std::string>& strings) {
  PropertyValue pv{};
  pv.attr_hash = raw_tag & 0x07FFFFFFu;
  pv.type = static_cast<ValueType>((raw_tag >> 27) & 0x7u);
  pv.is_custom = (raw_tag >> 31) != 0u;
  pv.raw_u32 = raw_val;
  if (pv.type == ValueType::kString && raw_val < strings.size()) {
    pv.str_value = strings[raw_val];
  }
  return pv;
}

bool read_strings_section(BgfReader& r, uint32_t count, std::vector<std::string>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated string section header");
  out.resize(count);
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t len = 0;
    if (!r.u32(len) || r.pos + len > end) return fail(error, "BGF truncated string entry");
    out[i].assign(reinterpret_cast<const char*>(r.data + r.pos), len);
    r.pos += len;
  }
  if (r.pos != end) return fail(error, "BGF string section size mismatch");
  return true;
}

bool read_elements_section(BgfReader& r, uint32_t total_items, const std::vector<std::string>& strings,
                           std::vector<BgfElement>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated elements section header");
  out.resize(total_items);
  for (uint32_t i = 0; i < total_items; ++i) {
    BgfElement& el = out[i];
    if (!r.u32(el.name_hash) || !r.s32(el.parent_index) || !r.u32(el.native_id) || !r.u8(el.kind) || !r.u8(el.flags)) {
      return fail(error, "BGF truncated element header");
    }
    el.initially_active = (el.flags & 0x01u) != 0u;
    el.is_wrapper = (el.flags & 0x04u) != 0u;
    if (el.is_wrapper) {
      if (!r.u8(el.wrapper_reserved) || !r.u32(el.component_duration_ms)) {
        return fail(error, "BGF truncated wrapper payload");
      }
    }
    uint32_t prop_count = 0;
    if (!r.u32(prop_count) || r.pos + uint64_t(prop_count) * 8u > end) {
      return fail(error, "BGF truncated element properties");
    }
    el.properties.reserve(prop_count);
    for (uint32_t p = 0; p < prop_count; ++p) {
      uint32_t raw_tag = 0;
      uint32_t raw_val = 0;
      if (!r.u32(raw_tag) || !r.u32(raw_val)) return fail(error, "BGF truncated property pair");
      el.properties.push_back(decode_property(raw_tag, raw_val, strings));
    }
  }
  if (r.pos != end) return fail(error, "BGF elements section size mismatch");
  return true;
}

bool read_contracts_section(BgfReader& r, uint32_t owner_count, const std::vector<std::string>& strings,
                            std::vector<BgfContract>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated contracts section");
  out.resize(owner_count);
  for (uint32_t i = 0; i < owner_count; ++i) {
    uint32_t entry_count = 0;
    if (!r.u32(out[i].element_index) || !r.u32(entry_count) || r.pos + uint64_t(entry_count) * 4u > end) {
      return fail(error, "BGF truncated contract owner");
    }
    out[i].entries.reserve(entry_count);
    for (uint32_t e = 0; e < entry_count; ++e) {
      uint32_t str_idx = 0;
      if (!r.u32(str_idx)) return fail(error, "BGF truncated contract string index");
      out[i].entries.push_back(str_idx < strings.size() ? strings[str_idx] : std::string{});
    }
  }
  if (r.pos != end) return fail(error, "BGF contracts section size mismatch");
  return true;
}

bool read_curves_section(BgfReader& r, uint32_t curve_count, std::vector<BgfCurve>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated curves section");
  out.resize(curve_count);
  for (uint32_t i = 0; i < curve_count; ++i) {
    BgfCurve& c = out[i];
    uint8_t flag1 = 0;
    uint8_t flag2 = 0;
    uint16_t key_count = 0;
    if (!r.u32(c.element_index) || !r.u32(c.attr_hash) || !r.u8(flag1) || !r.u8(flag2) || !r.u16(key_count)) {
      return fail(error, "BGF truncated curve header");
    }
    c.enabled = (flag1 != 0u);
    c.dynamic_start = (flag2 != 0u);
    if (r.pos + uint64_t(key_count) * 24u > end) return fail(error, "BGF truncated curve keyframes");
    c.keys.resize(key_count);
    for (uint16_t k = 0; k < key_count; ++k) {
      BgfKeyframe& kf = c.keys[k];
      if (!r.u32(kf.time_ms) || !r.f32(kf.value) || !r.u32(kf.c1_time_ms) || !r.f32(kf.c1_value) ||
          !r.u32(kf.c2_time_ms) || !r.f32(kf.c2_value)) {
        return fail(error, "BGF truncated keyframe");
      }
    }
  }
  if (r.pos != end) return fail(error, "BGF curves section size mismatch");
  return true;
}

bool read_logic_section(BgfReader& r, uint32_t owner_count, const std::vector<std::string>& strings,
                        std::vector<BgfLogicOwner>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated logic section");
  out.resize(owner_count);
  for (uint32_t i = 0; i < owner_count; ++i) {
    uint32_t event_count = 0;
    if (!r.u32(out[i].owner_elem_idx) || !r.u32(event_count)) return fail(error, "BGF truncated logic owner");
    out[i].events.resize(event_count);
    for (uint32_t e = 0; e < event_count; ++e) {
      uint32_t action_count = 0;
      if (!r.u32(out[i].events[e].event_hash) || !r.u32(action_count) || r.pos + uint64_t(action_count) * 20u > end) {
        return fail(error, "BGF truncated event handler");
      }
      auto& actions = out[i].events[e].actions;
      actions.resize(action_count);
      for (uint32_t a = 0; a < action_count; ++a) {
        BgfAction& act = actions[a];
        if (!r.u32(act.target_elem_idx) || !r.u32(act.secondary_elem_idx) || !r.u32(act.command_hash) ||
            !r.u32(act.arg1) || !r.u32(act.arg2)) {
          return fail(error, "BGF truncated logic action");
        }
        if (act.command_hash == cmd_hash::kSetProperty && ((act.arg1 >> 27) & 0x7u) == 5u &&
            act.arg2 < strings.size()) {
          act.arg2_str = strings[act.arg2];
        }
      }
    }
  }
  if (r.pos != end) return fail(error, "BGF logic section size mismatch");
  return true;
}

bool read_parameters_section(BgfReader& r, uint32_t param_count, const std::vector<std::string>& strings,
                             std::vector<BgfParameter>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated parameters section");
  if (r.pos + uint64_t(param_count) * 8u > end) return fail(error, "BGF parameters count exceeds section");
  constexpr uint32_t kStringKeyHash = hash32("string");
  out.resize(param_count);
  for (uint32_t i = 0; i < param_count; ++i) {
    if (!r.u32(out[i].key_hash) || !r.u32(out[i].raw_value)) return fail(error, "BGF truncated parameter");
    if (out[i].key_hash == kStringKeyHash && out[i].raw_value < strings.size()) {
      out[i].str_value = strings[out[i].raw_value];
    }
  }
  r.pos = end;
  return true;
}

bool read_slides_section(BgfReader& r, uint32_t slide_count, const std::vector<std::string>& strings,
                         std::vector<BgfSlide>& out, std::string* error) {
  size_t end = 0;
  if (!r.begin_section(end)) return fail(error, "BGF truncated slides section");
  out.resize(slide_count);
  for (uint32_t i = 0; i < slide_count; ++i) {
    BgfSlide& sl = out[i];
    if (r.pos + 16u > end) return fail(error, "BGF truncated slide header name");
    std::memcpy(sl.guid.data(), r.data + r.pos, 16u);
    const char* raw_name = reinterpret_cast<const char*>(r.data + r.pos);
    sl.name.assign(raw_name, strnlen(raw_name, 16u));
    r.pos += 16u;

    uint32_t track_count = 0;
    if (!r.u32(sl.owner_elem_idx) || !r.u8(sl.flags) || !r.u32(sl.start_ms) || !r.u32(sl.duration_ms) ||
        !r.u32(track_count)) {
      return fail(error, "BGF truncated slide metadata");
    }
    sl.tracks.resize(track_count);
    for (uint32_t t = 0; t < track_count; ++t) {
      BgfSlideTrack& tr = sl.tracks[t];
      uint8_t active_byte = 0;
      uint32_t override_count = 0;
      if (!r.u32(tr.target_elem_idx) || !r.u8(active_byte) || !r.u32(override_count) ||
          r.pos + uint64_t(override_count) * 8u > end) {
        return fail(error, "BGF truncated slide track overrides");
      }
      tr.active = (active_byte != 0u);
      tr.overrides.reserve(override_count);
      for (uint32_t v = 0; v < override_count; ++v) {
        uint32_t raw_tag = 0;
        uint32_t raw_val = 0;
        if (!r.u32(raw_tag) || !r.u32(raw_val)) return fail(error, "BGF truncated slide override pair");
        tr.overrides.push_back(decode_property(raw_tag, raw_val, strings));
      }
      uint32_t ref_count = 0;
      if (!r.u32(ref_count) || r.pos + uint64_t(ref_count) * 4u > end) {
        return fail(error, "BGF truncated slide track refs");
      }
      tr.refs.resize(ref_count);
      for (uint32_t k = 0; k < ref_count; ++k) {
        uint8_t enabled_byte = 0;
        uint16_t raw_idx = 0;
        if (!r.u8(tr.refs[k].ref_type) || !r.u8(enabled_byte) || !r.u16(raw_idx)) {
          return fail(error, "BGF truncated slide ref");
        }
        tr.refs[k].enabled = (enabled_byte != 0u);
        tr.refs[k].ref_index = static_cast<uint16_t>(raw_idx & 0x3FFFu);
      }
    }
  }
  if (r.pos != end) return fail(error, "BGF slides section size mismatch");
  return true;
}

}  // namespace

int BgfDocument::find_element_by_native_id(uint32_t native_id) const {
  for (size_t i = 0; i < elements.size(); ++i) {
    if (elements[i].native_id == native_id) return static_cast<int>(i);
  }
  return -1;
}

std::vector<int> BgfDocument::slides_of(uint32_t owner_elem_idx) const {
  std::vector<int> result;
  for (size_t i = 0; i < slides.size(); ++i) {
    if (slides[i].owner_elem_idx == owner_elem_idx) result.push_back(static_cast<int>(i));
  }
  return result;
}

int BgfDocument::find_slide(uint32_t owner_elem_idx, std::string_view slide_name) const {
  for (size_t i = 0; i < slides.size(); ++i) {
    if (slides[i].owner_elem_idx == owner_elem_idx && slides[i].name == slide_name) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool parse_bgf_v4(std::span<const uint8_t> data, BgfDocument& out, std::string* error) {
  out = BgfDocument{};
  if (data.size() < 0x88u) return fail(error, "BGF buffer too small");

  BgfReader r{data.data(), data.size(), 0u, true};
  uint8_t endian_byte = 1u;
  uint8_t reserved0 = 0;
  if (!r.u8(endian_byte) || !r.u8(reserved0)) return fail(error, "BGF missing endian header");
  r.big_endian = (endian_byte != 0u);

  size_t after_hdr = 0;
  if (!r.begin_section(after_hdr) || after_hdr < 32u) return fail(error, "BGF invalid header size");
  if (std::memcmp(r.data + r.pos, "AnarkBGF", 8u) != 0) return fail(error, "BGF invalid magic");
  r.pos += 8u;
  uint8_t trailing = 0;
  if (!r.u32(out.major) || !r.u32(out.minor) || !r.u16(out.width) || !r.u16(out.height) || !r.u8(out.pres_flag) ||
      !r.u32(out.scene_uid) || !r.u8(trailing)) {
    return fail(error, "BGF truncated header body");
  }
  r.pos = after_hdr;

  // Memory / counts section (25 * u32 = 100B)
  size_t after_mem = 0;
  if (!r.begin_section(after_mem) || after_mem - r.pos < 100u) return fail(error, "BGF invalid memory section");
  std::array<uint32_t, 25> counts{};
  for (uint32_t& c : counts) {
    if (!r.u32(c)) return fail(error, "BGF truncated memory counts");
  }
  r.pos = after_mem;

  if (!read_strings_section(r, counts[6], out.strings, error)) return false;
  if (!read_elements_section(r, counts[0] + counts[1], out.strings, out.elements, error)) return false;
  if (!read_contracts_section(r, counts[3], out.strings, out.contracts, error)) return false;
  if (!read_curves_section(r, counts[8], out.curves, error)) return false;
  if (!read_logic_section(r, counts[10], out.strings, out.logic, error)) return false;
  if (!read_parameters_section(r, counts[13], out.strings, out.parameters, error)) return false;
  if (!read_slides_section(r, counts[14], out.strings, out.slides, error)) return false;

  if (r.pos != r.size) return fail(error, "BGF unexpected trailing bytes");
  return true;
}

}  // namespace shift::ui::v4
