// Phase 4 VFS streaming unit tests: lock-free positioned reads, bounded handle
// pool, read-amplification-capped window coalescing, batched archive reads,
// corrupt-member CRC rejection, resolved-extent warming, and overlay precedence.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "fh1data/archive.h"
#include "fh1data/inflate.h"
#include "shift/vfs/archive_extent_cache.h"
#include "shift/vfs/positioned_reader.h"
#include "shift/vfs/vfs.h"

namespace {

int failures = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

void push_u16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(uint8_t(v & 0xFFu));
  b.push_back(uint8_t((v >> 8) & 0xFFu));
}

void push_u32(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(uint8_t(v & 0xFFu));
  b.push_back(uint8_t((v >> 8) & 0xFFu));
  b.push_back(uint8_t((v >> 16) & 0xFFu));
  b.push_back(uint8_t((v >> 24) & 0xFFu));
}

struct SyntheticEntry {
  std::string name;
  std::vector<uint8_t> data;
  bool corrupt_crc = false;
  uint32_t gap_before = 0;
};

// Builds a synthetic ForzaTech-style stored ZIP with 0x1123 payload offsets
// plus optional unreferenced trailing data (mimicking duplicate archive tails).
std::vector<uint8_t> build_synthetic_zip(const std::vector<SyntheticEntry>& items, size_t trailing_junk_bytes = 0) {
  std::vector<uint8_t> zip;
  struct CdRec {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t lhdr_off = 0;
    uint32_t payload_off = 0;
  };
  std::vector<CdRec> cds;
  for (const auto& item : items) {
    if (item.gap_before > 0) zip.resize(zip.size() + item.gap_before, 0xCCu);
    const uint32_t lhdr_off = uint32_t(zip.size());
    uint32_t crc = fh1::crc32(item.data);
    if (item.corrupt_crc) crc ^= 0xDEADBEEFu;
    const uint32_t sz = uint32_t(item.data.size());
    push_u32(zip, 0x04034B50u);
    push_u16(zip, 20u);
    push_u16(zip, 0u);
    push_u16(zip, 0u);  // stored
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u32(zip, crc);
    push_u32(zip, sz);
    push_u32(zip, sz);
    push_u16(zip, uint16_t(item.name.size()));
    push_u16(zip, 0u);
    zip.insert(zip.end(), item.name.begin(), item.name.end());
    const uint32_t payload_off = uint32_t(zip.size());
    zip.insert(zip.end(), item.data.begin(), item.data.end());
    cds.push_back({item.name, crc, sz, lhdr_off, payload_off});
  }
  if (trailing_junk_bytes > 0) zip.resize(zip.size() + trailing_junk_bytes, 0x5Au);

  const uint32_t cd_off = uint32_t(zip.size());
  for (const auto& r : cds) {
    push_u32(zip, 0x02014B50u);
    push_u16(zip, 20u);
    push_u16(zip, 20u);
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u32(zip, r.crc);
    push_u32(zip, r.size);
    push_u32(zip, r.size);
    push_u16(zip, uint16_t(r.name.size()));
    push_u16(zip, 8u);  // 0x1123 extra field (4 hdr + 4 payload_off)
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u16(zip, 0u);
    push_u32(zip, 0u);
    push_u32(zip, r.lhdr_off);
    zip.insert(zip.end(), r.name.begin(), r.name.end());
    push_u16(zip, 0x1123u);
    push_u16(zip, 4u);
    push_u32(zip, r.payload_off);
  }
  const uint32_t cd_sz = uint32_t(zip.size()) - cd_off;
  push_u32(zip, 0x06054B50u);
  push_u16(zip, 0u);
  push_u16(zip, 0u);
  push_u16(zip, uint16_t(cds.size()));
  push_u16(zip, uint16_t(cds.size()));
  push_u32(zip, cd_sz);
  push_u32(zip, cd_off);
  push_u16(zip, 0u);
  return zip;
}

void test_positioned_reader_parallel_and_pool() {
  namespace fs = std::filesystem;
  const fs::path tmp_dir = fs::temp_directory_path() / "shift_vfs_streaming_tests";
  std::error_code ec;
  fs::remove_all(tmp_dir, ec);
  fs::create_directories(tmp_dir, ec);

  const fs::path big_path = tmp_dir / "positioned_test.bin";
  constexpr size_t kSize = 256u * 1024u;
  std::vector<uint8_t> truth(kSize);
  for (size_t i = 0; i < kSize; ++i) truth[i] = uint8_t((i * 131u + 17u) & 0xFFu);
  {
    std::ofstream f(big_path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(truth.data()), std::streamsize(truth.size()));
  }

  shift::vfs::PositionedFileReader reader;
  CHECK(reader.open(big_path));
  CHECK(reader.file_size() == kSize);

  std::atomic<int> bad{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t) {
    threads.emplace_back([&, t]() {
      std::vector<uint8_t> buf(4096u);
      for (int iter = 0; iter < 64; ++iter) {
        const uint64_t off = uint64_t(((t * 37 + iter * 997) % 60)) * 4096u + uint64_t((t + iter) & 31);
        const size_t len = 1024u + size_t((t * 17 + iter) % 2048);
        if (!reader.read_at(off, buf.data(), len) || std::memcmp(buf.data(), truth.data() + off, len) != 0) {
          bad.fetch_add(1);
        }
      }
    });
  }
  for (auto& th : threads) th.join();
  CHECK(bad.load() == 0);
  reader.close();

  // Bounded pool caps open descriptors while serving all files accurately.
  shift::vfs::PositionedFilePool pool(4u);
  for (int i = 0; i < 10; ++i) {
    const fs::path p = tmp_dir / ("f_" + std::to_string(i) + ".bin");
    std::ofstream f(p, std::ios::binary);
    const uint8_t v = uint8_t(i + 40);
    f.write(reinterpret_cast<const char*>(&v), 1);
    f.close();
    auto r = pool.get_or_open(p);
    CHECK(r != nullptr);
    uint8_t got = 0;
    CHECK(r && r->read_at(0, &got, 1) && got == v);
  }
  CHECK(pool.size() <= 4u);
  pool.clear();
  fs::remove_all(tmp_dir, ec);
}

void test_coalesced_window_amplification_cap() {
  // Dense adjacent extents coalesce into a single window with low amplification.
  const std::vector<shift::vfs::ResolvedExtent> dense = {
      {1000u, 8000u, 0u},
      {9500u, 8000u, 1u},
      {18000u, 8000u, 2u},
  };
  const auto w_dense = shift::vfs::plan_coalesced_read_windows(dense, 2u << 20, 256u << 10, 2.0);
  CHECK(w_dense.size() == 1u);
  CHECK(w_dense[0].request_indices.size() == 3u);
  CHECK(double(w_dense[0].length) <= 2.0 * double(w_dense[0].useful_bytes));

  // Sparse tiny extents separated by 100 KiB must NOT merge past 2.0x amplification!
  const std::vector<shift::vfs::ResolvedExtent> sparse = {
      {1000u, 1024u, 0u},
      {1000u + 100000u, 1024u, 1u},
  };
  const auto w_sparse = shift::vfs::plan_coalesced_read_windows(sparse, 2u << 20, 256u << 10, 2.0);
  CHECK(w_sparse.size() == 2u);
  for (const auto& w : w_sparse) {
    CHECK(double(w.length) <= 2.0 * double(w.useful_bytes));
  }
}

void test_batched_reads_warming_crc_and_overlays() {
  std::vector<SyntheticEntry> base_items;
  for (int i = 0; i < 6; ++i) {
    std::vector<uint8_t> d(4096u);
    for (size_t k = 0; k < d.size(); ++k) d[k] = uint8_t((i * 31u + k * 7u) & 0xFFu);
    base_items.push_back({"chunks/c" + std::to_string(i) + ".bin", std::move(d), false, i == 3 ? 65536u : 128u});
  }
  base_items.push_back({"chunks/corrupt.bin", {1, 2, 3, 4, 5, 6, 7, 8}, true, 64u});

  // Add 3 MiB of trailing unreferenced bytes to confirm extent warming ignores them.
  auto base_zip = build_synthetic_zip(base_items, 3u << 20);
  auto base_mount = std::make_shared<shift::vfs::MemoryMount>("base");
  base_mount->add_file("media/bin.zip", base_zip);

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(base_mount, shift::vfs::MountLayer::kBaseDisc);

  shift::vfs::StreamingZipArchive szip;
  CHECK(szip.open(vfs, "media/bin.zip"));

  // Resolved selected span must strictly exclude the 3 MiB trailing unreferenced region.
  const auto [lo, hi] = szip.resolved_selected_span();
  CHECK(hi > lo && (hi - lo) < (512u << 10));

  // Batched read matches read_member byte-for-byte and rejects corrupt CRC member.
  const std::vector<std::string_view> req = {
      "chunks/c5.bin", "chunks/c0.bin", "chunks/c3.bin", "chunks/corrupt.bin", "chunks/missing.bin",
  };
  std::vector<std::vector<uint8_t>> bufs;
  std::vector<uint8_t> ok;
  const size_t n_ok = szip.read_members_batched(req, bufs, ok);
  CHECK(n_ok == 3u);
  CHECK(ok[0] == 1u && ok[1] == 1u && ok[2] == 1u);
  CHECK(ok[3] == 0u);  // Corrupt CRC member MUST fail!
  CHECK(ok[4] == 0u);  // Missing member MUST fail!

  for (size_t i = 0; i < 3; ++i) {
    std::vector<uint8_t> single;
    CHECK(szip.read_member(req[i], single));
    CHECK(single == bufs[i]);
  }

  // Optional extent warming caches only resolved span and serves hits cleanly.
  CHECK(szip.start_extent_warming(4u << 20));
  for (int wait = 0; wait < 200; ++wait) {
    if (szip.extent_cache_stats().complete) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  const auto st = szip.extent_cache_stats();
  CHECK(st.complete && st.resident_bytes == (hi - lo));
  std::vector<uint8_t> warmed;
  CHECK(szip.read_member("chunks/c2.bin", warmed));
  CHECK(szip.extent_cache_stats().hits >= 1u);
  szip.stop_extent_warming();
  CHECK(szip.extent_cache_stats().resident_bytes == 0u);

  // Higher-priority Title Update mount overrides base archive cleanly.
  std::vector<SyntheticEntry> tu_items = {{"chunks/c0.bin", {9, 8, 7, 6}, false, 0}};
  auto tu_mount = std::make_shared<shift::vfs::MemoryMount>("tu");
  tu_mount->add_file("media/bin.zip", build_synthetic_zip(tu_items));
  vfs.mount(tu_mount, shift::vfs::MountLayer::kTitleUpdate);

  shift::vfs::StreamingZipArchive tu_szip;
  CHECK(tu_szip.open(vfs, "media/bin.zip"));
  std::vector<uint8_t> tu_out;
  CHECK(tu_szip.read_member("chunks/c0.bin", tu_out));
  CHECK(tu_out == std::vector<uint8_t>({9, 8, 7, 6}));
}

}  // namespace

int main() {
  test_positioned_reader_parallel_and_pool();
  test_coalesced_window_amplification_cap();
  test_batched_reads_warming_crc_and_overlays();
  if (failures == 0) std::printf("vfs_streaming_tests: ok\n");
  return failures == 0 ? 0 : 1;
}
