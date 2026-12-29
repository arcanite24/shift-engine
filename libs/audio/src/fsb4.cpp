#include "audio/fsb4.h"
#include "audio/vfs_audio_bridge.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <system_error>

namespace audio {
namespace {

constexpr size_t kFsb4Header = 48, kFsb3Header = 24, kSampleHeader = 80, kAlign = 32, kXmaPacket = 2048;

uint16_t u16(std::span<const uint8_t> b, size_t at) { return uint16_t(b[at] | b[at + 1] << 8); }
uint32_t u32(std::span<const uint8_t> b, size_t at) {
  return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}

uint16_t parse_fsb3_xma_blocks(std::span<const uint8_t> bank, size_t at, size_t avail, size_t* skip_bytes) {
  if (skip_bytes) *skip_bytes = 0;
  if (avail < 16 || u32(bank, at) != 32u) return 1u;
  const uint32_t tail = u32(bank, at + 12);
  if (uint64_t(16) + uint64_t(tail) > avail) return 1u;
  if (skip_bytes) *skip_bytes = size_t(16) + size_t(tail);
  if (tail >= 8u) {
    const uint32_t n = u32(bank, at + 20);
    if (n > 0 && n <= 65535u) return uint16_t(n);
  }
  return 1u;
}

void put16(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back(uint8_t(x)), v.push_back(uint8_t(x >> 8));
}
void put32(std::vector<uint8_t>& v, uint32_t x) {
  for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i)));
}
void tag(std::vector<uint8_t>& v, const char* t) { v.insert(v.end(), t, t + 4); }

}  // namespace

bool read_fsb4(std::span<const uint8_t> bank, std::vector<FsbSample>& out, std::string* error, uint64_t bank_size) {
  auto fail = [&](const char* what) {
    if (error) *error = what;
    return false;
  };
  out.clear();
  if (bank.size() < kFsb3Header) return fail("not an FSB3/FSB4 bank");
  const bool is_fsb4 = std::memcmp(bank.data(), "FSB4", 4) == 0;
  const bool is_fsb3 = !is_fsb4 && std::memcmp(bank.data(), "FSB3", 4) == 0;
  if (!is_fsb4 && !is_fsb3) return fail("not an FSB3/FSB4 bank");
  const size_t bank_hdr = is_fsb4 ? kFsb4Header : kFsb3Header;
  if (bank.size() < bank_hdr) return fail("truncated FSB header");
  const uint32_t count = u32(bank, 4), header_bytes = u32(bank, 8);
  const uint32_t bank_mode = u32(bank, 20);
  const bool basic_headers = (bank_mode & 0x02u) != 0;
  if (bank_hdr + uint64_t(header_bytes) > bank.size()) return fail("sample headers past the end");
  uint64_t offset = is_fsb4 ? ((bank_hdr + uint64_t(header_bytes) + kAlign - 1) & ~uint64_t(kAlign - 1))
                            : (bank_hdr + uint64_t(header_bytes));
  size_t at = bank_hdr;
  const size_t end = bank_hdr + header_bytes;
  FsbSample first_template{};
  for (uint32_t i = 0; i < count; ++i) {
    FsbSample s;
    if (basic_headers && i > 0) {
      if (at + 8 > end) return fail("basic sample header past the header block");
      s.name = "sample_" + std::to_string(i);
      s.frames = u32(bank, at);
      s.bytes = u32(bank, at + 4);
      s.loop_start = 0;
      s.loop_end = s.frames > 0 ? (s.frames - 1u) : 0u;
      s.mode = first_template.mode;
      s.rate = first_template.rate;
      s.channels = first_template.channels;
      s.xma_block_count = 1;
      at += 8;
      if (is_fsb3 && first_template.xma() && at < end) {
        size_t skip = 0;
        s.xma_block_count = parse_fsb3_xma_blocks(bank, at, end - at, &skip);
        at += skip;
      }
      s.offset = offset;
      if (offset + s.bytes > (bank_size ? bank_size : bank.size())) return fail("sample data past the end of the bank");
      out.push_back(std::move(s));
      const uint64_t next_off = offset + out.back().bytes;
      offset = is_fsb4 ? ((next_off + kAlign - 1) & ~uint64_t(kAlign - 1)) : next_off;
      continue;
    }
    if (at + kSampleHeader > end) return fail("sample header past the header block");
    const uint16_t record = u16(bank, at);
    if (record < kSampleHeader || at + record > end) return fail("short sample header");
    const char* name = reinterpret_cast<const char*>(bank.data() + at + 2);
    s.name.assign(name, strnlen(name, 30));
    s.frames = u32(bank, at + 32);
    s.bytes = u32(bank, at + 36);
    s.loop_start = u32(bank, at + 40);
    s.loop_end = u32(bank, at + 44);
    s.mode = u32(bank, at + 48);
    s.rate = int32_t(u32(bank, at + 52));
    s.channels = u16(bank, at + 62);
    s.xma_block_count = 1;
    if (s.xma() && record >= kSampleHeader + 4) {
      const size_t extra_bytes = size_t(record) - kSampleHeader;
      if (is_fsb3) {
        s.xma_block_count = parse_fsb3_xma_blocks(bank, at + kSampleHeader, extra_bytes, nullptr);
      } else {
        const uint32_t n_le = u32(bank, at + kSampleHeader);
        const uint32_t n_be =
            ((n_le & 0xFFu) << 24) | ((n_le & 0xFF00u) << 8) | ((n_le >> 8) & 0xFF00u) | ((n_le >> 24) & 0xFFu);
        if (n_le > 0 && 4ull + uint64_t(n_le) * 4ull <= extra_bytes) {
          s.xma_block_count = uint16_t(std::min<uint32_t>(n_le, 65535u));
        } else if (n_be > 0 && 4ull + uint64_t(n_be) * 4ull <= extra_bytes) {
          s.xma_block_count = uint16_t(std::min<uint32_t>(n_be, 65535u));
        }
      }
    }
    s.offset = offset;
    if (offset + s.bytes > (bank_size ? bank_size : bank.size())) return fail("sample data past the end of the bank");
    if (i == 0) first_template = s;
    out.push_back(std::move(s));
    offset = is_fsb4 ? ((offset + out.back().bytes + kAlign - 1) & ~uint64_t(kAlign - 1)) : (offset + out.back().bytes);
    at += record;
  }
  return true;
}

bool read_fsb4_file_headers(const std::filesystem::path& path, std::vector<FsbSample>& out, std::string* error) {
  auto fail = [&](const char* what) {
    if (error) *error = what;
    return false;
  };
  out.clear();
  uint64_t file_size = 0;
  if (!io_file_size(path, file_size) || file_size < kFsb3Header) return fail("cannot stat FSB bank");
  const size_t probe_len = size_t(std::min<uint64_t>(file_size, kFsb4Header));
  std::vector<uint8_t> head;
  if (!io_read_range(path, 0, uint32_t(probe_len), head) || head.size() < kFsb3Header)
    return fail("cannot read FSB header");
  const bool is_fsb4 = std::memcmp(head.data(), "FSB4", 4) == 0;
  const bool is_fsb3 = !is_fsb4 && std::memcmp(head.data(), "FSB3", 4) == 0;
  if (!is_fsb4 && !is_fsb3) return fail("not an FSB3/FSB4 bank");
  const size_t bank_hdr = is_fsb4 ? kFsb4Header : kFsb3Header;
  if (file_size < bank_hdr) return fail("truncated FSB header");
  const uint32_t header_bytes = u32(head, 8);
  constexpr uint32_t kMaxHeaderBytes = 16u * 1024u * 1024u;
  if (header_bytes > kMaxHeaderBytes || bank_hdr + uint64_t(header_bytes) > file_size) {
    return fail("sample headers past the end");
  }
  std::vector<uint8_t> buf;
  if (!io_read_range(path, 0, uint32_t(bank_hdr + header_bytes), buf)) {
    return fail("cannot read FSB sample headers");
  }
  return read_fsb4(buf, out, error, file_size);
}

std::vector<uint8_t> xma2_wave(const FsbSample& s, std::span<const uint8_t> data) {
  const uint32_t channels = s.channels ? s.channels : 1;
  const uint32_t num_streams = (channels + 1u) / 2u;
  uint32_t mask = 0x4u;
  if (channels == 1) mask = 0x4u;
  else if (channels == 2) mask = 0x3u;
  else if (channels == 4) mask = 0x33u;
  else if (channels == 6) mask = 0x3Fu;
  else if (channels == 8) mask = 0x63Fu;
  else mask = (channels < 32u) ? ((1u << channels) - 1u) : 0xFFFFFFFFu;
  const size_t body = data.size() / kXmaPacket * kXmaPacket;
  const uint16_t block_count = std::max<uint16_t>(1u, s.xma_block_count);
  const uint32_t bytes_per_block =
      (block_count > 1u && body > 0)
          ? uint32_t((((body + block_count - 1u) / block_count + kXmaPacket - 1u) / kXmaPacket) * kXmaPacket)
          : uint32_t(data.size());
  const bool looping = (s.mode & 0x02u) != 0 && s.loop_end > s.loop_start && s.loop_end <= s.frames;
  const uint32_t loop_begin = looping ? s.loop_start : 0u;
  const uint32_t loop_length = looping ? (s.loop_end - s.loop_start) : 0u;
  std::vector<uint8_t> extra;
  put16(extra, num_streams);       // streams ((channels + 1) / 2 stereo pairs)
  put32(extra, mask);              // channel mask
  put32(extra, s.frames);          // samples encoded
  put32(extra, bytes_per_block);   // bytes per block
  put32(extra, 0);                 // play begin
  put32(extra, s.frames);          // play length
  put32(extra, loop_begin);        // loop begin
  put32(extra, loop_length);       // loop length
  extra.push_back(looping ? 255 : 0);  // loop count
  extra.push_back(4);              // encoder version
  put16(extra, block_count);       // block count
  std::vector<uint8_t> fmt;
  put16(fmt, 0x166);
  put16(fmt, channels);
  put32(fmt, uint32_t(s.rate));
  put32(fmt, uint32_t(s.rate) * channels * 2);
  put16(fmt, uint32_t(kXmaPacket));
  put16(fmt, 16);
  put16(fmt, uint32_t(extra.size()));
  fmt.insert(fmt.end(), extra.begin(), extra.end());
  std::vector<uint8_t> w;
  tag(w, "RIFF");
  put32(w, uint32_t(4 + 8 + fmt.size() + 8 + body));
  tag(w, "WAVE");
  tag(w, "fmt ");
  put32(w, uint32_t(fmt.size()));
  w.insert(w.end(), fmt.begin(), fmt.end());
  tag(w, "data");
  put32(w, uint32_t(body));
  w.insert(w.end(), data.begin(), data.begin() + long(body));
  return w;
}

}  // namespace audio
