// Clean-room 32-bit big-endian Granny2 v7 parser for uncompressed Kind-4 `.pgeo` animations.
#include "world/gr2_parser.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace world {
namespace {

constexpr std::array<uint8_t, 16> kGr2BeMagic = {
    0xB5, 0x95, 0x11, 0x0E, 0x4B, 0xB5, 0xA5, 0x6A, 0x50, 0x28, 0x28, 0xEB, 0x04, 0xB3, 0x78, 0x25,
};

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

float read_bef32(const uint8_t* p) {
  const uint32_t u = read_be32(p);
  float f = 0.0f;
  std::memcpy(&f, &u, sizeof(f));
  return f;
}

struct Gr2Section {
  uint32_t compression = 0;
  uint32_t data_off = 0;
  uint32_t data_sz = 0;
  uint32_t expanded_sz = 0;
  uint32_t reloc_off = 0;
  uint32_t reloc_cnt = 0;
};

struct RelocTarget {
  uint32_t sec = 0;
  uint32_t off = 0;
};

std::string read_cstr(const std::vector<Gr2Section>& secs, std::span<const uint8_t> data, const RelocTarget& target) {
  if (target.sec >= secs.size()) return {};
  const auto& s = secs[target.sec];
  if (s.compression != 0u || target.off >= s.data_sz) return {};
  const size_t base = size_t(s.data_off) + size_t(target.off);
  const size_t lim = std::min(data.size(), size_t(s.data_off) + size_t(s.data_sz));
  if (base >= lim) return {};
  std::string out;
  for (size_t i = base; i < lim && out.size() < 128u; ++i) {
    if (data[i] == 0u) break;
    out.push_back(char(data[i]));
  }
  return out;
}

bool resolve_reloc(const std::unordered_map<uint32_t, RelocTarget>& relocs, uint32_t src_off, RelocTarget& out) {
  const auto it = relocs.find(src_off);
  if (it == relocs.end()) return false;
  out = it->second;
  return true;
}

uint8_t read_curve_format(const std::vector<Gr2Section>& secs, std::span<const uint8_t> data,
                          const std::unordered_map<uint32_t, RelocTarget>& relocs, uint32_t variant_off) {
  // variant_ref { type_ptr (+0), data_ptr (+4) }; curve header starts with byte format at data[0].
  RelocTarget data_t{};
  if (!resolve_reloc(relocs, variant_off + 4u, data_t) || data_t.sec >= secs.size()) return 0u;
  const auto& s = secs[data_t.sec];
  if (s.compression != 0u || data_t.off >= s.data_sz) return 0u;
  const size_t pos = size_t(s.data_off) + size_t(data_t.off);
  return (pos < data.size()) ? data[pos] : 0u;
}

void parse_track_groups(const std::vector<Gr2Section>& secs, std::span<const uint8_t> data,
                        const std::unordered_map<uint32_t, RelocTarget>& relocs, uint32_t root_off,
                        Gr2AnimationSummary& out) {
  const auto& s0 = secs[0];
  if (root_off + 0x54u > s0.data_sz) return;
  const uint8_t* d0 = data.data() + s0.data_off;
  const uint32_t tg_cnt = std::min(read_be32(d0 + root_off + 0x44u), 64u);
  out.track_group_count = tg_cnt;
  RelocTarget tg_arr{};
  if (tg_cnt == 0u || !resolve_reloc(relocs, root_off + 0x48u, tg_arr) || tg_arr.sec != 0u) return;
  for (uint32_t gi = 0u; gi < tg_cnt; ++gi) {
    RelocTarget tg_ptr{};
    if (!resolve_reloc(relocs, tg_arr.off + gi * 4u, tg_ptr) || tg_ptr.sec != 0u) continue;
    if (tg_ptr.off + 20u > s0.data_sz) continue;
    const uint32_t tr_cnt = std::min(read_be32(d0 + tg_ptr.off + 12u), 256u);
    RelocTarget tr_arr{};
    if (tr_cnt == 0u || !resolve_reloc(relocs, tg_ptr.off + 16u, tr_arr) || tr_arr.sec != 0u) continue;
    for (uint32_t ti = 0u; ti < tr_cnt && out.transform_tracks.size() < 256u; ++ti) {
      const uint32_t tr_off = tr_arr.off + ti * 32u;
      if (tr_off + 32u > s0.data_sz) break;
      Gr2TransformTrackInfo info{};
      RelocTarget name_t{};
      if (resolve_reloc(relocs, tr_off + 0u, name_t)) info.bone_name = read_cstr(secs, data, name_t);
      info.flags = read_be32(d0 + tr_off + 4u);
      info.orientation_format = read_curve_format(secs, data, relocs, tr_off + 8u);
      info.position_format = read_curve_format(secs, data, relocs, tr_off + 16u);
      info.scale_format = read_curve_format(secs, data, relocs, tr_off + 24u);
      out.transform_tracks.push_back(std::move(info));
    }
  }
}

}  // namespace

bool parse_gr2_v7_summary(std::span<const uint8_t> data, Gr2AnimationSummary& out) {
  out = Gr2AnimationSummary{};
  if (data.size() < 0x68u || std::memcmp(data.data(), kGr2BeMagic.data(), 16u) != 0) return false;
  const uint8_t* p = data.data();
  const uint32_t version = read_be32(p + 0x20u);
  const uint32_t sections_rel = read_be32(p + 0x2Cu);
  const uint32_t section_count = read_be32(p + 0x30u);
  const uint32_t root_sec = read_be32(p + 0x3Cu);
  const uint32_t root_off = read_be32(p + 0x40u);
  if (version < 6u || version > 8u || section_count == 0u || section_count > 32u || root_sec >= section_count) {
    return false;
  }
  const size_t sec_table = 0x20u + size_t(sections_rel);
  if (sec_table + size_t(section_count) * 0x2Cu > data.size()) return false;

  std::vector<Gr2Section> secs(section_count);
  for (uint32_t i = 0u; i < section_count; ++i) {
    const uint8_t* sp = p + sec_table + size_t(i) * 0x2Cu;
    secs[i].compression = read_be32(sp + 0u);
    secs[i].data_off = read_be32(sp + 4u);
    secs[i].data_sz = read_be32(sp + 8u);
    secs[i].expanded_sz = read_be32(sp + 12u);
    secs[i].reloc_off = read_be32(sp + 28u);
    secs[i].reloc_cnt = read_be32(sp + 32u);
  }
  const auto& s0 = secs[root_sec];
  if (s0.compression != 0u || size_t(s0.data_off) + size_t(s0.data_sz) > data.size() || root_off + 0x54u > s0.data_sz) {
    return false;
  }

  std::unordered_map<uint32_t, RelocTarget> relocs;
  if (s0.reloc_cnt > 0u && size_t(s0.reloc_off) + size_t(s0.reloc_cnt) * 12u <= data.size()) {
    const uint32_t nrel = std::min(s0.reloc_cnt, 16384u);
    relocs.reserve(nrel);
    for (uint32_t ri = 0u; ri < nrel; ++ri) {
      const uint8_t* rp = p + s0.reloc_off + size_t(ri) * 12u;
      const uint32_t src_off = read_be32(rp + 0u);
      const uint32_t dst_sec = read_be32(rp + 4u);
      const uint32_t dst_off = read_be32(rp + 8u);
      if (dst_sec < section_count) relocs.emplace(src_off, RelocTarget{dst_sec, dst_off});
    }
  }

  out.valid = true;
  out.version = version;
  out.section_count = section_count;
  const uint8_t* d0 = p + s0.data_off;
  const uint32_t anim_cnt = read_be32(d0 + root_off + 0x4Cu);
  RelocTarget anim_arr{};
  if (anim_cnt > 0u && resolve_reloc(relocs, root_off + 0x50u, anim_arr) && anim_arr.sec == root_sec) {
    RelocTarget anim0{};
    if (resolve_reloc(relocs, anim_arr.off, anim0) && anim0.sec == root_sec && anim0.off + 24u <= s0.data_sz) {
      RelocTarget nm_t{};
      if (resolve_reloc(relocs, anim0.off + 0u, nm_t)) out.animation_name = read_cstr(secs, data, nm_t);
      const float dur = read_bef32(d0 + anim0.off + 4u);
      const float ts = read_bef32(d0 + anim0.off + 8u);
      if (std::isfinite(dur) && dur > 0.0f && dur < 3600.0f) out.duration_sec = dur;
      if (std::isfinite(ts) && ts > 0.0f && ts < 10.0f) out.time_step_sec = ts;
    }
  }
  if (root_sec == 0u) parse_track_groups(secs, data, relocs, root_off, out);
  return true;
}

}  // namespace world
