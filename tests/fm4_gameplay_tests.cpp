// Comprehensive synthetic CI tests & optional env-gated `--corpus` verification for
// Pillar 4A: Forza Motorsport 4 (Xbox 360) cartridge (`FM4-01`, `FM4-03`, `FM4-04`).
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "data/event_restrictions.h"
#include "fh1data/archive.h"
#include "fh1data/carbin.h"
#include "fh1data/collision.h"
#include "fh1data/rmb.h"
#include "fh1data/xds.h"
#include "games/fm4/fm4_career.h"
#include "games/fm4/fm4_career_data.h"
#include "games/fm4/fm4_lighting.h"
#include "games/fm4/fm4_module.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/title_registry.h"
#include "shift/vfs/vfs.h"
#include "world/sky_lighting.h"
#include "world/world_backend.h"

namespace fs = std::filesystem;
using namespace shift::games::fm4;
namespace {
int g_failures = 0;
void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}
#define CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)
struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    path = fs::temp_directory_path() / ("shift_fm4_gp_" + std::string(tag));
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
void write_bytes(const fs::path& p, const std::vector<uint8_t>& bytes) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary);
  CHECK(static_cast<bool>(f));
  if (!bytes.empty()) {
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
}
void write_text(const fs::path& p, std::string_view text) {
  std::vector<uint8_t> bytes(text.begin(), text.end());
  write_bytes(p, bytes);
}
void put_u16_le(std::vector<uint8_t>& b, size_t off, uint16_t v) {
  b[off + 0] = static_cast<uint8_t>(v & 0xFFu);
  b[off + 1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
}
void put_u32_le(std::vector<uint8_t>& b, size_t off, uint32_t v) {
  b[off + 0] = static_cast<uint8_t>(v & 0xFFu);
  b[off + 1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  b[off + 2] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
  b[off + 3] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
}
void put_u16_be(std::vector<uint8_t>& b, size_t off, uint16_t v) {
  b[off + 0] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  b[off + 1] = static_cast<uint8_t>(v & 0xFFu);
}
void put_u24_be(std::vector<uint8_t>& b, size_t off, uint32_t v) {
  b[off + 0] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
  b[off + 1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  b[off + 2] = static_cast<uint8_t>(v & 0xFFu);
}
void put_u24_le(std::vector<uint8_t>& b, size_t off, uint32_t v) {
  b[off + 0] = static_cast<uint8_t>(v & 0xFFu);
  b[off + 1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  b[off + 2] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
}
void put_u32_be(std::vector<uint8_t>& b, size_t off, uint32_t v) {
  b[off + 0] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
  b[off + 1] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
  b[off + 2] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  b[off + 3] = static_cast<uint8_t>(v & 0xFFu);
}
void append_u32_be(std::vector<uint8_t>& b, uint32_t v) {
  const size_t off = b.size();
  b.resize(off + 4u);
  put_u32_be(b, off, v);
}
struct SynthFile {
  std::string path;
  std::vector<uint8_t> data;
};
SynthFile make_text_file(std::string path, std::string_view text) {
  return SynthFile{std::move(path), std::vector<uint8_t>(text.begin(), text.end())};
}
// Builds a valid uncompressed (method 0) ZIP archive with accurate CRC-32 values.
std::vector<uint8_t> build_stored_zip(const std::vector<SynthFile>& members) {
  std::vector<uint8_t> out;
  struct CdRec {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t lh_off = 0;
  };
  std::vector<CdRec> cds;
  cds.reserve(members.size());
  for (const auto& m : members) {
    CdRec rec;
    rec.name = m.path;
    rec.crc = fh1::crc32(m.data);
    rec.size = static_cast<uint32_t>(m.data.size());
    rec.lh_off = static_cast<uint32_t>(out.size());
    const size_t base = out.size();
    out.resize(base + 30u + m.path.size() + m.data.size(), 0);
    out[base + 0] = 0x50u;
    out[base + 1] = 0x4Bu;
    out[base + 2] = 0x03u;
    out[base + 3] = 0x04u;
    put_u16_le(out, base + 4u, 20u);
    put_u16_le(out, base + 8u, 0u);  // stored
    put_u32_le(out, base + 14u, rec.crc);
    put_u32_le(out, base + 18u, rec.size);
    put_u32_le(out, base + 22u, rec.size);
    put_u16_le(out, base + 26u, static_cast<uint16_t>(m.path.size()));
    std::memcpy(out.data() + base + 30u, m.path.data(), m.path.size());
    if (!m.data.empty()) {
      std::memcpy(out.data() + base + 30u + m.path.size(), m.data.data(), m.data.size());
    }
    cds.push_back(std::move(rec));
  }
  const uint32_t cd_off = static_cast<uint32_t>(out.size());
  for (const auto& rec : cds) {
    const size_t base = out.size();
    out.resize(base + 46u + rec.name.size(), 0);
    out[base + 0] = 0x50u;
    out[base + 1] = 0x4Bu;
    out[base + 2] = 0x01u;
    out[base + 3] = 0x02u;
    put_u16_le(out, base + 4u, 20u);
    put_u16_le(out, base + 6u, 20u);
    put_u16_le(out, base + 10u, 0u);
    put_u32_le(out, base + 16u, rec.crc);
    put_u32_le(out, base + 20u, rec.size);
    put_u32_le(out, base + 24u, rec.size);
    put_u16_le(out, base + 28u, static_cast<uint16_t>(rec.name.size()));
    put_u32_le(out, base + 42u, rec.lh_off);
    std::memcpy(out.data() + base + 46u, rec.name.data(), rec.name.size());
  }
  const uint32_t cd_size = static_cast<uint32_t>(out.size()) - cd_off;
  const size_t eocd = out.size();
  out.resize(eocd + 22u, 0);
  out[eocd + 0] = 0x50u;
  out[eocd + 1] = 0x4Bu;
  out[eocd + 2] = 0x05u;
  out[eocd + 3] = 0x06u;
  put_u16_le(out, eocd + 8u, static_cast<uint16_t>(cds.size()));
  put_u16_le(out, eocd + 10u, static_cast<uint16_t>(cds.size()));
  put_u32_le(out, eocd + 12u, cd_size);
  put_u32_le(out, eocd + 16u, cd_off);
  return out;
}
// Builds a valid read-only Xbox 360 STFS (LIVE / PIRS / CON ) container.
std::vector<uint8_t> build_synthetic_stfs(const char magic[4], uint32_t title_id, uint32_t content_type,
                                          const std::string& display_name, const std::vector<SynthFile>& files) {
  constexpr uint32_t kBlock = 0x1000u;
  constexpr uint32_t kDataOff = 0xA000u;
  constexpr uint32_t kEndBlk = 0xFFFFFFu;
  struct Entry {
    std::string name;
    int16_t parent = -1;
    bool is_dir = false;
    uint32_t start_block = 0;
    uint32_t block_count = 0;
    uint32_t size = 0;
  };
  std::vector<Entry> entries;
  std::unordered_map<std::string, int16_t> dir_index;
  auto ensure_dir = [&](const std::string& dir_path) -> int16_t {
    if (dir_path.empty()) return -1;
    auto it = dir_index.find(dir_path);
    if (it != dir_index.end()) return it->second;
    int16_t parent = -1;
    std::string accum;
    size_t pos = 0;
    while (pos < dir_path.size()) {
      const size_t slash = dir_path.find('/', pos);
      const std::string seg = (slash == std::string::npos) ? dir_path.substr(pos) : dir_path.substr(pos, slash - pos);
      pos = (slash == std::string::npos) ? dir_path.size() : slash + 1;
      accum = accum.empty() ? seg : (accum + "/" + seg);
      auto dit = dir_index.find(accum);
      if (dit != dir_index.end()) {
        parent = dit->second;
      } else {
        const int16_t idx = static_cast<int16_t>(entries.size());
        entries.push_back(Entry{seg, parent, true, 0, 0, 0});
        dir_index[accum] = idx;
        parent = idx;
      }
    }
    return parent;
  };
  uint32_t next_block = 1;  // block 0 = file table
  struct BlockPayload {
    uint32_t logical_block = 0;
    uint32_t next_logical = kEndBlk;
    std::vector<uint8_t> bytes;
  };
  std::vector<BlockPayload> blocks;
  for (const auto& f : files) {
    const size_t slash = f.path.rfind('/');
    const std::string dir = (slash == std::string::npos) ? std::string{} : f.path.substr(0, slash);
    const std::string name = (slash == std::string::npos) ? f.path : f.path.substr(slash + 1);
    const int16_t parent = ensure_dir(dir);
    const uint32_t nblks = static_cast<uint32_t>((f.data.size() + kBlock - 1u) / kBlock);
    Entry e;
    e.name = name;
    e.parent = parent;
    e.is_dir = false;
    e.size = static_cast<uint32_t>(f.data.size());
    e.block_count = nblks;
    if (nblks > 0) {
      e.start_block = next_block;
      for (uint32_t i = 0; i < nblks; ++i) {
        const uint32_t blk = next_block++;
        const size_t off = static_cast<size_t>(i) * kBlock;
        const size_t len = std::min<size_t>(kBlock, f.data.size() - off);
        BlockPayload bp;
        bp.logical_block = blk;
        bp.next_logical = (i + 1u < nblks) ? (blk + 1u) : kEndBlk;
        bp.bytes.assign(f.data.begin() + static_cast<std::ptrdiff_t>(off),
                        f.data.begin() + static_cast<std::ptrdiff_t>(off + len));
        blocks.push_back(std::move(bp));
      }
    }
    entries.push_back(std::move(e));
  }
  CHECK(next_block < 170u);
  const uint32_t total_backing_blocks = next_block + 1u;
  std::vector<uint8_t> img(kDataOff + static_cast<size_t>(total_backing_blocks) * kBlock, 0);
  std::memcpy(img.data(), magic, 4);
  put_u32_be(img, 0x0340u, 0x971Au);  // aligns to 0xA000
  put_u32_be(img, 0x0344u, content_type);
  put_u32_be(img, 0x0360u, title_id);
  img[0x037Bu] = 0x01u;  // read_only = true
  put_u16_le(img, 0x037Cu, 1u);
  put_u24_le(img, 0x037Eu, 0u);
  put_u32_be(img, 0x0395u, next_block);
  put_u32_be(img, 0x03A9u, 0u);  // STFS volume descriptor
  for (size_t i = 0; i < display_name.size() && i < 60u; ++i) {
    put_u16_be(img, 0x0411u + i * 2u, static_cast<uint16_t>(static_cast<unsigned char>(display_name[i])));
  }
  put_u24_be(img, kDataOff + 21u, kEndBlk);  // block 0 end-of-chain
  const size_t ft_off = kDataOff + 1u * kBlock;
  for (size_t i = 0; i < entries.size(); ++i) {
    const size_t eo = ft_off + i * 64u;
    const auto& e = entries[i];
    std::memcpy(img.data() + eo, e.name.data(), e.name.size());
    uint8_t flags = static_cast<uint8_t>(e.name.size() & 0x3Fu);
    if (e.is_dir) {
      flags |= 0x80u;
    } else {
      flags |= 0x40u;  // contiguous
    }
    img[eo + 0x28u] = flags;
    put_u24_le(img, eo + 0x29u, e.block_count);
    put_u24_le(img, eo + 0x2Cu, e.block_count);
    put_u24_le(img, eo + 0x2Fu, e.start_block);
    put_u16_be(img, eo + 0x32u, static_cast<uint16_t>(e.parent));
    put_u32_be(img, eo + 0x34u, e.size);
  }
  for (const auto& bp : blocks) {
    put_u24_be(img, kDataOff + static_cast<size_t>(bp.logical_block) * 24u + 21u, bp.next_logical);
    const size_t dst_off = kDataOff + static_cast<size_t>(bp.logical_block + 1u) * kBlock;
    if (!bp.bytes.empty()) {
      std::memcpy(img.data() + dst_off, bp.bytes.data(), bp.bytes.size());
    }
  }
  return img;
}
std::vector<uint8_t> build_sqlite_bytes(std::string_view ddl_and_inserts) {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  char* errmsg = nullptr;
  const std::string sql(ddl_and_inserts);
  const int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errmsg);
  if (rc != SQLITE_OK) {
    std::fprintf(stderr, "SQLite test setup error: %s\n", errmsg ? errmsg : "unknown");
    sqlite3_free(errmsg);
    ++g_failures;
  }
  sqlite3_int64 sz = 0;
  unsigned char* raw = sqlite3_serialize(db, "main", &sz, 0);
  std::vector<uint8_t> out;
  if (raw && sz > 0) {
    out.assign(raw, raw + sz);
  }
  sqlite3_free(raw);
  sqlite3_close(db);
  return out;
}
// Builds a minimal structurally valid FM4 `.carbin` (kind=2, draw-list, marker=5, pver=2, stride=32, 24B footer).
std::vector<uint8_t> build_synthetic_fm4_carbin(std::string_view part_name, uint32_t lods = 5u, int32_t vert_count = 4,
                                                uint32_t stride = 32u) {
  std::vector<uint8_t> b;
  append_u32_be(b, 2u);  // FM4 exterior kind = 2
  append_u32_be(b, 0u);
  append_u32_be(b, 0u);
  append_u32_be(b, 0u);
  // Draw-list block: (4, 4, lods, 2*lods empty lists, 1)
  append_u32_be(b, 4u);
  append_u32_be(b, 4u);
  append_u32_be(b, lods);
  for (uint32_t k = 0; k < lods * 2u; ++k) append_u32_be(b, 0u);
  append_u32_be(b, 1u);
  // part_count = 1
  append_u32_be(b, 1u);
  // Part 0: marker = 5, 9x f32 bounds (36B), 28B unk1, 0 records, 4B unk2, 0 shorts, 12B unk3, u8 len + name
  append_u32_be(b, 5u);
  b.resize(b.size() + 36u + 28u, 0u);
  append_u32_be(b, 0u);  // records
  append_u32_be(b, 0u);  // unk2
  append_u32_be(b, 0u);  // shorts
  b.resize(b.size() + 12u, 0u);
  b.push_back(static_cast<uint8_t>(part_name.size()));
  b.insert(b.end(), part_name.begin(), part_name.end());
  append_u32_be(b, 2u);  // FM4 part_version = 2
  append_u32_be(b, static_cast<uint32_t>(vert_count));
  append_u32_be(b, stride);
  b.resize(b.size() + static_cast<size_t>(std::max(0, vert_count)) * stride, 0x11u);
  // Canonical 24-byte footer: (1, 0, 1, 0, 1, 0)
  append_u32_be(b, 1u);
  append_u32_be(b, 0u);
  append_u32_be(b, 1u);
  append_u32_be(b, 0u);
  append_u32_be(b, 1u);
  append_u32_be(b, 0u);
  return b;
}
// 1. Descriptor, Layout, Registry & Playable Runtime Readiness
void test_fm4_descriptor_and_layout() {
  Fm4GameModule mod;
  CHECK(mod.playable_runtime_ready());
  CHECK(mod.descriptor().id == "fm4");
  CHECK(mod.descriptor().short_name == "FM4");
  CHECK(mod.descriptor().title_id == shift::kTitleIdFm4);
  CHECK(mod.descriptor().title_id == 0x4D530910u);
  CHECK(mod.descriptor().world_mode == shift::WorldMode::kCircuit);
  CHECK(mod.descriptor().lighting_model == shift::LightingModel::kIblMultiTod);
  CHECK(mod.descriptor().capabilities.has_circuit_tracks);
  CHECK(mod.descriptor().capabilities.has_autovista);
  CHECK(mod.descriptor().capabilities.has_digital_gauges);
  CHECK(mod.descriptor().capabilities.max_grid_cars == 12u);
  CHECK(mod.layout().game_id == "fm4");
  CHECK(mod.layout().title_id == 0x4D530910u);
  CHECK(mod.layout().cars_dir == "media/cars");
  CHECK(mod.layout().tracks_dir == "media/tracks");
  CHECK(mod.layout().db_rel_path == "media/db/gamedb.slt");
  CHECK(mod.layout().expected_fpvs_version == 0x1Bu);
  CHECK(mod.layout().expected_fev_version == 0x4000u);
  CHECK(Fm4GameModule::sky_lighting_kind() == world::SkyLightingKind::kMultiTodIbl);
  CHECK(!mod.default_spawn().id.empty());
  CHECK(mod.named_spawns().size() >= 3u);
  shift::TitleRegistry reg;
  register_fm4_module(reg);
  const shift::IGameModule* found_id = reg.find("fm4");
  const shift::IGameModule* found_alias = reg.find("motorsport4");
  const shift::IGameModule* found_tid = reg.find_by_title_id(0x4D530910u);
  CHECK(found_id != nullptr && found_id == found_alias && found_id == found_tid);
  CHECK(found_id->playable_runtime_ready());
}
// 2. Multi-STFS DLC/TU Mount Priority, Title ID Filtering & Zip Wrappers
void test_fm4_stfs_mount_priority_and_filtering() {
  TempDir tmp("stfs_mount");
  // 2a. FM4 Title Update STFS (0x4D530910, 0x000B0000) with `disc001/media.zip` + `tu_mount.xml`
  const auto tu_patch_bin_zip = build_stored_zip({
      make_text_file("LeMans.stx.bin", "STX_PATCH"),
  });
  const auto tu_media_zip = build_stored_zip({
      make_text_file("tu_mount.xml",
                     "<zipmount><looseZip Name=\"Media\\tracks\\LeMans\\patch_bin.zip\" "
                     "Mount=\"game:\\Media\\tracks\\LeMans\\patch_bin\\\" /></zipmount>"),
      make_text_file("db/patch/900_execute.sql",
                     "CREATE TABLE CarPIOverrides (CarID INTEGER PRIMARY KEY);\n"
                     "INSERT INTO CarPIOverrides VALUES (263);\n"
                     "INSERT INTO PlayerLevelDef VALUES (151, 6600000, 5);\n"),
      make_text_file("db/patch/23500_execute.sql",
                     "UPDATE Data_Car SET PerformanceIndex=0.585 WHERE MediaName='POR_997GT3_07';\n"),
      make_text_file("shared_override.txt", "from_tu"),
      make_text_file("tracks/lemans/ribbon_01/lemans_01.pvspatch", "PVSPATCH"),
  });
  const auto tu_stfs = build_synthetic_stfs("LIVE", shift::kTitleIdFm4, Fm4GameModule::kStfsContentTypeTitleUpdate,
                                            "Forza Motorsport 4 Title Update",
                                            {
                                                {"disc001/media.zip", tu_media_zip},
                                                {"disc001/Media/tracks/LeMans/patch_bin.zip", tu_patch_bin_zip},
                                            });
  write_bytes(tmp.path / "TU_v4" / "tu00000008_00000000", tu_stfs);
  // 2b. FM4 DLC Pack #1: Synthetic Porsche Expansion (0x4D530910, 0x00000002)
  const auto por_merge_slt = build_sqlite_bytes(R"(
    CREATE TABLE List_CarMake (ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INTEGER);
    INSERT INTO List_CarMake VALUES (39, 'Porsche', 'POR', 3);
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, ModelShort TEXT,
      MediaName TEXT, ClassID INTEGER, BaseCost INTEGER, PerformanceIndex REAL, DriveTypeID INTEGER, CurbWeight REAL);
    INSERT INTO Data_Car VALUES (263, 2007, 39, '2007 Porsche 911 GT3', '911 GT3', 'POR_997GT3_07', 5, 80000, 0.517, 2, 13.95);
    CREATE TABLE Events (Id INTEGER PRIMARY KEY, Name TEXT, Level INTEGER, CareerTypeId INTEGER, NumberOfRaces INTEGER,
      NumberOfDrivers INTEGER, CashPrize INTEGER, IsDLC INTEGER);
    INSERT INTO Events VALUES (728, 'Porsche World Tour', 5, 42, 3, 11, 25000, 1);
    CREATE TABLE EventRestrictions (ID INTEGER PRIMARY KEY, EventID INTEGER, BucketId INTEGER, Value TEXT);
    INSERT INTO EventRestrictions VALUES (415, 728, 0, '00002000040027');
  )");
  const auto por_carbin = build_synthetic_fm4_carbin("body_por", 5u, 6, 32u);
  const auto por_pri65_zip = build_stored_zip({
      {"media/cars/POR_997GT3_07/por_997gt3_07.carbin", por_carbin},
      {"media/db/patch/34000_merge.slt", por_merge_slt},
      make_text_file("media/shared_override.txt", "from_dlc"),
      make_text_file("media/Tracks/PhysicsTrack/Ribbon_00/PhysicsTrack_00.pvs", "FPVS"),
  });
  const auto por_stfs = build_synthetic_stfs(
      "LIVE", shift::kTitleIdFm4, Fm4GameModule::kStfsContentTypeDlc, "Porsche Expansion Pack",
      {
          {"Media/DLCZips/34_pri_65.zip", por_pri65_zip},
          make_text_file("Media/DLCZips/zipmount.xml",
                         "<zipmount><zip Name=\"UI_pri_25034\" Mount=\"game:\\Media\\audio\\UI\\\" /></zipmount>"),
          make_text_file("Media/DLCZips/UI_pri_25034/ui4audio.xml", "<ui4audio/>"),
          make_text_file("Media/DLCZips/34_pri_65/Media/Tracks/PhysicsTrack/Ribbon_00/PhysicsTrack_track_00.col",
                         "COL_DUMMY"),
      });
  write_bytes(tmp.path / "PorschePack" / "00000002" / "E3470A83732B9093", por_stfs);
  // 2c. FM4 DLC Pack #2 wrapped inside a `.zip` archive (Synthetic SRT Viper Pack + Autovista SLOD)
  const auto viper_carbin = build_synthetic_fm4_carbin("wingrace", 5u, 4, 32u);
  const auto viper_slod_carbin = build_synthetic_fm4_carbin("glassLTL", 1u, 4, 32u);
  const auto viper_pri65_zip = build_stored_zip({
      {"media/cars/VIP_Viper_13/vip_viper_13.carbin", viper_carbin},
      {"media/cars/VIP_Viper_13_SLOD/vip_viper_13_s_lod0.carbin", viper_slod_carbin},
  });
  const auto viper_stfs =
      build_synthetic_stfs("LIVE", shift::kTitleIdFm4, Fm4GameModule::kStfsContentTypeDlc, "2013 SRT Viper Pack",
                           {
                               {"Media/DLCZips/36_pri_65.zip", viper_pri65_zip},
                           });
  const auto viper_wrapper_zip = build_stored_zip({
      {"00000002/4BCFA3FDBC6A7199", viper_stfs},
  });
  write_bytes(tmp.path / "ViperPackWrapped.zip", viper_wrapper_zip);
  // 2d. Non-FM4 STFS (FM3 Title ID 0x4D53084D) -> MUST be ignored!
  const auto fm3_stfs =
      build_synthetic_stfs("LIVE", shift::kTitleIdFm3, Fm4GameModule::kStfsContentTypeDlc, "Wrong Title FM3 Pack",
                           {
                               make_text_file("media/fm3_should_not_mount.txt", "wrong_title"),
                           });
  write_bytes(tmp.path / "MixedOtherGame" / "FM3Pack", fm3_stfs);
  // 2e. FM4 Avatar Award STFS (0x4D530910, 0x00009000) -> MUST be skipped!
  const auto avatar_stfs =
      build_synthetic_stfs("LIVE", shift::kTitleIdFm4, Fm4GameModule::kStfsContentTypeAvatarAward, "FM4 Racing Helmet",
                           {
                               make_text_file("asset_v2.bin", "AVATAR"),
                               make_text_file("icon.png", "PNG"),
                           });
  write_bytes(tmp.path / "AvatarAwards" / "00009000" / "00000544F03D", avatar_stfs);
  // 2f. User Mod overlay via state_root/mods/ -> MUST override DLC (priority 50 > 40)!
  TempDir state_tmp("state_mods");
  write_text(state_tmp.path / "mods" / "media" / "mod_override.txt", "from_user_mod");
  Fm4GameModule mod;
  CHECK(mod.matches_directory(tmp.path));
  shift::vfs::VirtualFileSystem vfs;
  Fm4MountStats stats;
  std::string err;
  CHECK(mod.mount_content(vfs, tmp.path, nullptr, nullptr, nullptr, &state_tmp.path, &stats, &err));
  CHECK(!stats.disc1_mounted);
  CHECK(!stats.disc2_mounted);
  CHECK(stats.tu_mounted);
  CHECK(stats.dlc_packages_mounted == 2u);
  CHECK(stats.dlc_files_mounted >= 6u);
  CHECK(stats.cars_discovered == 2u);
  CHECK(stats.tracks_discovered == 1u);
  CHECK(stats.mounted_pack_names.size() == 2u);
  // Verify Title ID & Avatar Award filtering.
  CHECK(!vfs.exists("media/fm3_should_not_mount.txt"));
  CHECK(!vfs.exists("asset_v2.bin"));
  // Verify TU companion looseZip + zipmount.xml directory mount + priority (DLC > TU).
  CHECK(vfs.exists("media/tracks/lemans/patch_bin/lemans.stx.bin"));
  CHECK(vfs.exists("media/audio/ui/ui4audio.xml"));
  CHECK(vfs.exists("media/mod_override.txt"));
  std::vector<uint8_t> ov_bytes;
  CHECK(vfs.read_file("media/shared_override.txt", ov_bytes, &err));
  CHECK(std::string(ov_bytes.begin(), ov_bytes.end()) == "from_dlc");
  const auto origin = vfs.resolve_origin("media/shared_override.txt");
  CHECK(origin.has_value() && origin->layer == shift::vfs::MountLayer::kDlc);
  // Verify car, track & Autovista SLOD discovery (LeMans partial pvspatch excluded from playable tracks).
  const auto cars = mod.discover_cars(vfs);
  CHECK(cars.size() == 2u);
  CHECK(std::find(cars.begin(), cars.end(), "por_997gt3_07") != cars.end());
  CHECK(std::find(cars.begin(), cars.end(), "vip_viper_13") != cars.end());
  const auto slods = mod.discover_autovista_slods(vfs);
  CHECK(slods.size() == 1u && slods[0] == "vip_viper_13_slod");
  const auto tracks = mod.discover_tracks(vfs);
  CHECK(tracks.size() == 1u && tracks[0] == "physicstrack");
  // 2g. Standalone Fm4DlcCatalog synthesis from mounted DLC/TU overlays + discovered VFS assets!
  auto cat = mod.open_catalog(vfs, &err);
  CHECK(cat != nullptr);
  CHECK(cat->schema_info().detected_profile == "fm4");
  CHECK(cat->cars().size() == 2u);
  CHECK(cat->tracks().size() == 1u);
  CHECK(cat->events().size() == 1u);
  CHECK(cat->schema_info().restriction_rows_total == 1u);
  CHECK(cat->schema_info().restriction_rows_decoded == 1u);
  const auto* por = cat->find_car_by_media("POR_997GT3_07");
  CHECK(por != nullptr);
  // TU `23500_execute.sql` updated PerformanceIndex from 0.517 -> 0.585 -> normalized PI 585!
  CHECK(por->performance_index == 585);
  CHECK(std::fabs(por->curb_weight - 1395.0) < 1e-3);
  CHECK(por->year == 2007);
  const auto* por_make = cat->find_make(por->make_id);
  CHECK(por_make != nullptr && por_make->display_name == "Porsche");
  // Synthesized car (VIP_Viper_13 had no SQLite row — synthesized cleanly from VFS discovery).
  const auto* viper = cat->find_car_by_media("VIP_Viper_13");
  CHECK(viper != nullptr);
  CHECK(viper->year == 2013);
  CHECK(viper->performance_index >= 100 && viper->performance_index <= 999);
  CHECK(viper->curb_weight > 500.0);
  const auto* viper_make = cat->find_make(viper->make_id);
  CHECK(viper_make != nullptr && viper_make->manufacturer_code == "VIP" && !viper_make->display_name.empty());
  // Synthesized track (PhysicsTrack -> Benchmark High Speed Ring).
  CHECK(cat->tracks()[0].media_name == "physicstrack");
  CHECK(cat->tracks()[0].display_name == "Benchmark High Speed Ring");
}
// 3. Base Disc 1 Catalog + Overlay Merge Mode
void test_fm4_base_disc_catalog_with_overlays() {
  const auto base_db = build_sqlite_bytes(R"(
    CREATE TABLE List_CarMake (ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INTEGER);
    INSERT INTO List_CarMake VALUES (1, 'Ferrari', 'FER', 2);
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, ModelShort TEXT,
      MediaName TEXT, ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER, DriveTypeID INTEGER, CurbWeight REAL);
    INSERT INTO Data_Car VALUES (100, 2010, 1, 'Ferrari 458 Italia', '458 Italia', 'FER_458Italia_10', 6, 240000, 623, 2, 1380.0);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, ShortDisplayName TEXT, MediaName TEXT,
      RibbonIndex INTEGER, ReverseIndex INTEGER, Length REAL, Active INTEGER, IsHomespace INTEGER, IsReverse INTEGER);
    INSERT INTO Tracks VALUES (1, 'Bernese Alps', 'Alps', 'BerneseAlps', 0, -1, 5900.0, 1, 0, 0);
  )");
  const auto dlc_merge = build_sqlite_bytes(R"(
    CREATE TABLE List_CarMake (ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INTEGER);
    INSERT INTO List_CarMake VALUES (39, 'Porsche', 'POR', 3);
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, ModelShort TEXT,
      MediaName TEXT, ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER, DriveTypeID INTEGER, CurbWeight REAL);
    INSERT INTO Data_Car VALUES (263, 2007, 39, 'Porsche 911 GT3', '911 GT3', 'POR_997GT3_07', 5, 80000, 560, 2, 1395.0);
  )");
  auto disc1 = std::make_shared<shift::vfs::MemoryMount>("fm4_disc1");
  disc1->add_file("Media/DB/gamedb.slt", base_db);
  auto dlc = std::make_shared<shift::vfs::MemoryMount>("fm4_dlc");
  dlc->add_file("Media/DB/patch/34000_merge.slt", dlc_merge);
  dlc->add_text("Media/DB/patch/99999_execute.sql",
                "UPDATE Data_Car SET BaseCost=250000 WHERE MediaName='FER_458Italia_10';");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(disc1, shift::vfs::MountLayer::kBaseDisc);
  vfs.mount(dlc, shift::vfs::MountLayer::kDlc);
  Fm4GameModule mod;
  std::string err;
  auto cat = mod.open_catalog(vfs, &err);
  CHECK(cat != nullptr);
  CHECK(cat->cars().size() == 2u);
  const auto* fer = cat->find_car_by_media("FER_458Italia_10");
  const auto* por = cat->find_car_by_media("POR_997GT3_07");
  CHECK(fer != nullptr && fer->base_cost == 250000);
  CHECK(por != nullptr && por->id == 263);
  CHECK(cat->tracks().size() == 1u);
}
// 4. Circuit/Showroom Manifests, Multi-TOD IBL Lighting & FM4 Carbin Probe
void test_fm4_manifests_lighting_and_carbin_probe() {
  Fm4GameModule mod;
  const auto circuit = mod.circuit_manifest("PhysicsTrack", "ribbon_00");
  CHECK(circuit.game_id == "fm4");
  CHECK(circuit.world_name == "physicstrack");
  CHECK(circuit.ribbon_name == "ribbon_00");
  CHECK(circuit.kind == world::WorldKind::kCircuit);
  CHECK(!circuit.is_showroom);
  CHECK(circuit.col_vpath == "media/tracks/physicstrack/ribbon_00/physicstrack_track_00.col");
  CHECK(circuit.pvs_vpath == "media/tracks/physicstrack/ribbon_00/physicstrack_00.pvs");
  CHECK(circuit.crowd_vpath == "media/tracks/physicstrack/ribbon_00/physicstrack_track_00.crowd");
  // Verify world::create_sky_lighting_model selects MultiTodIbl for FM4 manifests.
  const auto sky = world::create_sky_lighting_model(circuit, nullptr, world::IblTodPreset::kDusk);
  CHECK(sky != nullptr);
  CHECK(sky->kind() == world::SkyLightingKind::kMultiTodIbl);
  const auto sample = sky->evaluate(18.0f);
  CHECK(sample.kind == world::SkyLightingKind::kMultiTodIbl);
  // Showroom manifest opens cleanly with synthetic flat turntable fallback on empty VFS.
  const auto showroom = mod.showroom_manifest("Homespace");
  CHECK(showroom.game_id == "fm4");
  CHECK(showroom.world_name == "homespace");
  CHECK(showroom.is_showroom);
  shift::vfs::VirtualFileSystem empty_vfs;
  world::CircuitTrackBackend backend;
  std::string err;
  CHECK(backend.open_from_vfs(empty_vfs, showroom, 0, &err));
  CHECK(backend.loaded());
  CHECK(backend.collision().triangle_count() >= 2u);
  // FM4 carbin header/part probe check.
  const auto synth_cb = build_synthetic_fm4_carbin("exhausta", 5u, 202, 32u);
  Fm4CarbinHeaderInfo info;
  CHECK(probe_fm4_carbin(synth_cb, info, &err));
  CHECK(info.kind == 2u);
  CHECK(info.draw_list_lods == 5u);
  CHECK(info.part_count == 1u);
  CHECK(info.first_part_marker == 5u);
  CHECK(info.first_part_version == 2u);
  CHECK(info.first_lod_vertex_count == 202);
  CHECK(info.first_lod_vertex_stride == 32u);
  CHECK(info.first_part_name == "exhausta");
  CHECK(info.valid_footer);
}
// 4b. FM4 World Tour (10 Seasons), Manufacturer Affinity (1..50),
//     Driver Level (1..999) Multi-Choice Gift Cars, Rivals Ghosts & Bounties,
//     FM3 -> FM4 Loyalty Import, and Atomic Save/Load (FM4-25, 26, 27, 29)
void test_fm4_career_world_tour_affinity_rivals_loyalty_and_save() {
  // A. Static tables: Season names 1..10, Affinity XP 1..50, Discount curve, Driver Level XP 1..999.
  CHECK(std::string_view(Fm4CareerSession::season_name(1)) == "Rookie");
  CHECK(std::string_view(Fm4CareerSession::season_name(5)) == "Semi-Pro");
  CHECK(std::string_view(Fm4CareerSession::season_name(10)) == "World Champion");
  for (int lv = 1; lv <= Fm4CareerSession::kMaxAffinityLevel; ++lv) {
    CHECK(Fm4CareerSession::affinity_xp_threshold(lv) > Fm4CareerSession::affinity_xp_threshold(lv - 1));
    CHECK(Fm4CareerSession::affinity_level_credit_bonus(lv) > Fm4CareerSession::affinity_level_credit_bonus(lv - 1));
  }
  CHECK(Fm4CareerSession::upgrade_discount_for_level(0) == 0);
  CHECK(Fm4CareerSession::upgrade_discount_for_level(1) == 25);
  CHECK(Fm4CareerSession::upgrade_discount_for_level(2) == 50);
  CHECK(Fm4CareerSession::upgrade_discount_for_level(3) == 75);
  CHECK(Fm4CareerSession::upgrade_discount_for_level(4) == 100);
  CHECK(Fm4CareerSession::upgrade_discount_for_level(50) == 100);
  for (int lv = 2; lv <= Fm4CareerSession::kMaxDriverLevel; ++lv) {
    CHECK(Fm4CareerSession::driver_xp_threshold(lv) > Fm4CareerSession::driver_xp_threshold(lv - 1));
  }
  CHECK(Fm4CareerSession::compute_driver_level(0) == 1);
  CHECK(Fm4CareerSession::compute_driver_level(Fm4CareerSession::driver_xp_threshold(999)) == 999);
  // B. 10-Season Adaptive World Tour cards & progression.
  Fm4CareerSession career;
  CHECK(career.world_tour_season() == 1);
  CHECK(career.world_tour_stop() == 1);
  CHECK(!career.world_tour_completed());
  const auto s1_cards = career.build_adaptive_event_cards(/*current_car_class=*/5, "Porsche");
  CHECK(s1_cards.size() == 3u);
  CHECK(s1_cards[0].category == "Manufacturer Cup");
  CHECK(s1_cards[0].required_make == "Porsche");
  CHECK(s1_cards[1].category == "Class Showcase");
  CHECK(s1_cards[1].target_class == 5);
  CHECK(s1_cards[2].category == "Track Championship");
  CHECK(s1_cards[0].track_media != s1_cards[1].track_media);
  CHECK(s1_cards[1].track_media != s1_cards[2].track_media);
  CHECK(s1_cards[0].track_media != s1_cards[2].track_media);
  CHECK(!s1_cards[0].is_championship_finale);
  // Run first race in P1 -> Gold medal, CR + Driver XP + Porsche Affinity XP.
  const int64_t cr_before = career.credits();
  const auto r1 = career.record_world_tour_race_result(s1_cards[0], /*finish_position=*/1, "Porsche",
                                                       /*difficulty_bonus_pct=*/25, /*clean_lap=*/true);
  CHECK(r1.medal_awarded == Fm4EventMedal::kGold);
  CHECK(career.event_medal(s1_cards[0].event_id) == Fm4EventMedal::kGold);
  CHECK(r1.total_cr_earned > s1_cards[0].base_cr_payout);
  CHECK(career.credits() == cr_before + r1.total_cr_earned);
  CHECK(career.world_tour_season() == 1 && career.world_tour_stop() == 2);
  // Re-running same event in P3 (Bronze) must never downgrade existing Gold medal!
  Fm4RaceResultInput replay_in{};
  replay_in.event_id = s1_cards[0].event_id;
  replay_in.finish_position = 3;
  replay_in.car_make = "Porsche";
  replay_in.base_cr_payout = 5000;
  replay_in.base_driver_xp = 500;
  replay_in.base_affinity_xp = 500;
  replay_in.advance_world_tour = false;
  const auto r_replay = career.record_world_tour_race_result(replay_in);
  CHECK(r_replay.medal_awarded == Fm4EventMedal::kBronze);
  CHECK(career.event_medal(s1_cards[0].event_id) == Fm4EventMedal::kGold);
  // Advance remaining stops in Season 1 up to the Season Championship finale and into Season 2.
  for (int stop = 2; stop <= Fm4CareerSession::stops_in_season(1); ++stop) {
    const auto cards = career.build_adaptive_event_cards(5, "Porsche");
    CHECK(cards.size() == 3u);
    if (stop == Fm4CareerSession::stops_in_season(1)) {
      CHECK(cards[0].is_championship_finale);
      CHECK(cards[0].category == "Season Championship");
    }
    const auto res = career.record_world_tour_race_result(cards[0], 1, "Porsche", 10, true);
    if (stop == Fm4CareerSession::stops_in_season(1)) {
      CHECK(res.season_advanced);
      CHECK(res.new_season == 2 && res.new_stop == 1);
    }
  }
  CHECK(career.world_tour_season() == 2 && career.world_tour_stop() == 1);
  // Verify advancing all the way through Season 10 sets world_tour_completed = true.
  Fm4CareerSession full_tour;
  const int total_stops = Fm4CareerSession::kMaxSeason * Fm4CareerSession::kStopsPerSeason;
  for (int i = 0; i < total_stops; ++i) {
    const auto cards = full_tour.build_adaptive_event_cards(std::min(9, full_tour.world_tour_season() - 1), "Ferrari");
    (void)full_tour.record_world_tour_race_result(cards[1], 1, "Ferrari", 15, true);
  }
  CHECK(full_tour.world_tour_season() == 10);
  CHECK(full_tour.world_tour_completed());
  CHECK(full_tour.world_tour_races_completed() == total_stops);
  // C. Manufacturer Affinity 1..50 & 100% Free Upgrade Parts at Level 4+.
  Fm4CareerSession aff_sess;
  CHECK(aff_sess.upgrade_discount_percent("SRT") == 0);
  CHECK(aff_sess.discounted_upgrade_price("SRT", 10000) == 10000);
  int64_t bonus1 = 0;
  CHECK(aff_sess.add_manufacturer_affinity_xp("SRT", Fm4CareerSession::affinity_xp_threshold(1), &bonus1) == 1);
  CHECK(bonus1 == Fm4CareerSession::affinity_level_credit_bonus(1));
  CHECK(aff_sess.upgrade_discount_percent("srt") == 25);
  CHECK(aff_sess.discounted_upgrade_price("SRT", 10000) == 7500);
  const int64_t delta_to_2 = Fm4CareerSession::affinity_xp_threshold(2) - Fm4CareerSession::affinity_xp_threshold(1);
  CHECK(aff_sess.add_manufacturer_affinity_xp("srt", delta_to_2) == 2);
  CHECK(aff_sess.upgrade_discount_percent("SRT") == 50);
  const int64_t delta_to_3 = Fm4CareerSession::affinity_xp_threshold(3) - Fm4CareerSession::affinity_xp_threshold(2);
  CHECK(aff_sess.add_manufacturer_affinity_xp("SRT", delta_to_3) == 3);
  CHECK(aff_sess.upgrade_discount_percent("SRT") == 75);
  const int64_t delta_to_4 = Fm4CareerSession::affinity_xp_threshold(4) - Fm4CareerSession::affinity_xp_threshold(3);
  CHECK(aff_sess.add_manufacturer_affinity_xp("SRT", delta_to_4) == 4);
  CHECK(aff_sess.upgrade_discount_percent("SRT") == 100);
  CHECK(aff_sess.discounted_upgrade_price("SRT", 18000) == 0);
  // Push SRT all the way to Affinity Level 50.
  int64_t bonus50 = 0;
  CHECK(aff_sess.add_manufacturer_affinity_xp("SRT", Fm4CareerSession::affinity_xp_threshold(50), &bonus50) == 50);
  CHECK(bonus50 > 0);
  CHECK(aff_sess.upgrade_discount_percent("SRT") == 100);
  const auto* srt_aff = aff_sess.manufacturer_affinity("srt");
  CHECK(srt_aff != nullptr && srt_aff->level == 50);
  // D. Driver Level 1..999 & Multi-Choice Gift Car Rewards.
  Fm4CareerSession drv_sess;
  CHECK(drv_sess.driver_level() == 1);
  const auto offers_lv2 = drv_sess.add_driver_xp(Fm4CareerSession::driver_xp_threshold(2));
  CHECK(drv_sess.driver_level() == 2);
  CHECK(offers_lv2.size() == 1u);
  CHECK(offers_lv2[0].choices.size() >= 3u && offers_lv2[0].choices.size() <= 4u);
  CHECK(drv_sess.pending_level_offers().size() == 1u);
  const std::string picked_media = offers_lv2[0].choices[1].media_name;
  std::string claim_err;
  CHECK(!drv_sess.claim_level_reward_car(99, 2, &claim_err));  // out of range
  CHECK(drv_sess.claim_level_reward_car(1, 2, &claim_err));
  CHECK(drv_sess.owns_car(picked_media));
  CHECK(drv_sess.pending_level_offers().empty());
  CHECK(!drv_sess.claim_level_reward_car(1, 2, &claim_err));  // already claimed
  // Scale Driver Level all the way to 999!
  const auto offers_to_999 = drv_sess.add_driver_xp(Fm4CareerSession::driver_xp_threshold(999));
  CHECK(drv_sess.driver_level() == 999);
  CHECK(offers_to_999.size() == 997u);  // levels 3..999
  CHECK(offers_to_999.back().driver_level == 999);
  CHECK(offers_to_999.back().choices.size() >= 3u && offers_to_999.back().choices.size() <= 4u);
  CHECK(drv_sess.claim_level_reward_car(0, 999, &claim_err));
  CHECK(drv_sess.owns_car(offers_to_999.back().choices[0].media_name));
  // E. Rivals Mode: Clean-vs-Dirty Lap Verification, Bounty, Next-Rival Promotion & `.fm4ghost` Round-Trip.
  CHECK(rivals_lap_beats(125.0, /*clean=*/true, 118.5, /*clean=*/false));  // slower clean ALWAYS beats faster dirty
  CHECK(!rivals_lap_beats(95.0, /*clean=*/false, 114.2, /*clean=*/true));  // faster dirty NEVER beats clean
  CHECK(rivals_lap_beats(113.9, /*clean=*/true, 114.2, /*clean=*/true));   // faster clean beats slower clean
  TempDir tmp("career_rivals_save");
  RivalsGhostRecord ghost{};
  ghost.event_id = "rivals_alps_a";
  ghost.track_media = "BerneseAlps";
  ghost.car_media = "POR_997GT3_07";
  ghost.lap_time_s = 113.500;
  ghost.clean_lap = true;
  ghost.driver_tag = "PLAYER";
  ghost.samples = {
      {0.0, 0.0, 0.0, 0.0, 0.0, 35.0, 0.0},
      {1.0, 40.0, 1.0, 2.0, 0.1, 45.0, 0.05},
      {2.0, 90.0, 2.0, 6.0, 0.2, 55.0, -0.02},
  };
  const fs::path ghost_path = tmp.path / "alps_best.fm4ghost";
  std::string gerr;
  CHECK(save_fm4_ghost(ghost_path, ghost, &gerr));
  RivalsGhostRecord loaded_ghost;
  CHECK(load_fm4_ghost(ghost_path, loaded_ghost, &gerr));
  CHECK(loaded_ghost.event_id == ghost.event_id);
  CHECK(loaded_ghost.track_media == ghost.track_media);
  CHECK(loaded_ghost.car_media == ghost.car_media);
  CHECK(loaded_ghost.clean_lap == true);
  CHECK(std::fabs(loaded_ghost.lap_time_s - 113.500) < 1e-4);
  CHECK(loaded_ghost.samples.size() == 3u);
  RivalsGhostSample interp{};
  CHECK(sample_fm4_ghost(loaded_ghost, 0.5, interp));
  CHECK(std::fabs(interp.x - 20.0) < 1e-4 && std::fabs(interp.speed_ms - 40.0) < 1e-4);
  // Active rival 0 on `rivals_alps_a` is dirty (118.5s); a slower CLEAN lap (119.8s) beats it & promotes to rival 1!
  const auto* riv0 = career.active_rival("rivals_alps_a");
  CHECK(riv0 != nullptr && !riv0->clean_lap);
  const int64_t cr_pre_riv = career.credits();
  const auto lap0 = career.submit_rivals_lap("rivals_alps_a", 119.800, /*clean=*/true, "POR_997GT3_07", "Porsche");
  CHECK(lap0.accepted && lap0.new_personal_best && lap0.beat_rival && lap0.promoted_next_rival);
  CHECK(lap0.bounty_cr_earned == riv0->bounty_cr);
  CHECK(career.credits() >= cr_pre_riv + riv0->bounty_cr);
  // Active rival 1 is clean (114.2s); a much faster DIRTY lap (101.0s) MUST NOT beat it!
  const auto* riv1 = career.active_rival("rivals_alps_a");
  CHECK(riv1 != nullptr && riv1->clean_lap);
  const auto dirty_try =
      career.submit_rivals_lap("rivals_alps_a", 101.000, /*clean=*/false, "POR_997GT3_07", "Porsche");
  CHECK(dirty_try.accepted && !dirty_try.beat_rival && !dirty_try.new_personal_best && dirty_try.bounty_cr_earned == 0);
  // Now submit a CLEAN 113.5s lap with ghost -> beats rival 1, stores ghost, promotes to rival 2!
  const auto clean_beat =
      career.submit_rivals_lap("rivals_alps_a", 113.500, /*clean=*/true, "POR_997GT3_07", "Porsche", &loaded_ghost);
  CHECK(clean_beat.beat_rival && clean_beat.new_personal_best && clean_beat.promoted_next_rival);
  CHECK(career.best_rivals_ghost("rivals_alps_a") != nullptr);
  CHECK(career.total_rivals_beaten() == 2);
  // F. FM3 -> FM4 Profile Loyalty Importer (both `fm3_career.txt` and `career.fm3save` key=value + idempotency!).
  const fs::path fm3_txt_path = tmp.path / "games" / "fm3" / "saves" / "fm3_career.txt";
  write_text(fm3_txt_path,
             "shift-fm3-career 1\n"
             "credits 450000 920000\n"
             "driver 28 650000 28 100\n");
  Fm4LoyaltyImportResult loy1{};
  std::string loy_err;
  const int64_t cr_before_loy = career.credits();
  const size_t garage_before_loy = career.garage().size();
  CHECK(career.import_fm3_loyalty(fm3_txt_path, loy1, &loy_err));
  CHECK(loy1.ok && !loy1.already_imported);
  CHECK(loy1.fm3_driver_level == 28);
  CHECK(loy1.bonus_cr_awarded == 280000);      // 28 * 10,000 CR
  CHECK(loy1.gift_cars_awarded.size() == 4u);  // Lv 1, 5, 10, 25 milestones
  CHECK(career.loyalty_imported() && career.loyalty_fm3_level() == 28);
  CHECK(career.credits() == cr_before_loy + 280000);
  CHECK(career.garage().size() == garage_before_loy + 4u);
  CHECK(career.owns_car("FER_458Italia_10"));
  // Second import MUST be strictly idempotent (zero duplicate CR or gift cars)!
  Fm4LoyaltyImportResult loy2{};
  const int64_t cr_after_loy1 = career.credits();
  const size_t garage_after_loy1 = career.garage().size();
  CHECK(career.import_fm3_loyalty(fm3_txt_path, loy2, &loy_err));
  CHECK(loy2.ok && loy2.already_imported && loy2.bonus_cr_awarded == 0 && loy2.gift_cars_awarded.empty());
  CHECK(career.credits() == cr_after_loy1);
  CHECK(career.garage().size() == garage_after_loy1);
  // Also test key=value `career.fm3save` at FM3 Level 50 (awards 500,000 CR + all 5 cars incl. Peugeot 908 LMP1).
  const fs::path fm3_kv_path = tmp.path / "games" / "fm3" / "saves" / "career.fm3save";
  write_text(fm3_kv_path, "driver_level=50\ncredits=1250000\n");
  Fm4CareerSession loy50_sess;
  Fm4LoyaltyImportResult loy50{};
  CHECK(loy50_sess.import_fm3_loyalty(fm3_kv_path, loy50, &loy_err));
  CHECK(loy50.ok && loy50.fm3_driver_level == 50 && loy50.bonus_cr_awarded == 500000);
  CHECK(loy50.gift_cars_awarded.size() == 5u);
  CHECK(loy50_sess.owns_car("PEU_908_09"));
  // Also test Lv 1 minimum bonus CR floor (25,000 CR).
  const fs::path fm3_lv1_path = tmp.path / "lv1.fm3save";
  write_text(fm3_lv1_path, "driver_level=1\n");
  Fm4CareerSession loy1_sess;
  Fm4LoyaltyImportResult loy_min{};
  CHECK(loy1_sess.import_fm3_loyalty(fm3_lv1_path, loy_min, &loy_err));
  CHECK(loy_min.ok && loy_min.bonus_cr_awarded == 25000 && loy_min.gift_cars_awarded.size() == 1u);
  // G. Atomic Save/Load Persistence (`games/fm4/saves/career.fm4save`).
  const fs::path save_path = Fm4CareerSession::default_save_path(tmp.path / "state");
  CHECK(save_path.filename() == "career.fm4save");
  std::string save_err;
  CHECK(career.save(save_path, &save_err));
  CHECK(fs::exists(save_path));
  CHECK(!fs::exists(save_path.string() + ".tmp"));
  Fm4CareerSession restored;
  CHECK(restored.load(save_path, &save_err));
  CHECK(restored.credits() == career.credits());
  CHECK(restored.driver_level() == career.driver_level());
  CHECK(restored.driver_xp() == career.driver_xp());
  CHECK(restored.world_tour_season() == career.world_tour_season());
  CHECK(restored.world_tour_stop() == career.world_tour_stop());
  CHECK(restored.world_tour_races_completed() == career.world_tour_races_completed());
  CHECK(restored.garage().size() == career.garage().size());
  CHECK(restored.event_medals().size() == career.event_medals().size());
  CHECK(restored.event_medal(s1_cards[0].event_id) == Fm4EventMedal::kGold);
  CHECK(restored.loyalty_imported() == true);
  CHECK(restored.loyalty_fm3_level() == 28);
  CHECK(restored.total_rivals_beaten() == 2);
  const auto* rest_por = restored.manufacturer_affinity("Porsche");
  const auto* orig_por = career.manufacturer_affinity("Porsche");
  CHECK(rest_por != nullptr && orig_por != nullptr && rest_por->xp == orig_por->xp &&
        rest_por->level == orig_por->level);
  const auto* rest_riv = restored.find_rivals_event("rivals_alps_a");
  CHECK(rest_riv != nullptr && rest_riv->active_rival_index == 2u && rest_riv->has_player_best &&
        std::fabs(rest_riv->player_best_time_s - 113.500) < 1e-4);
}
void test_fm4_m64_mounted_data_ribbons_and_ibl() {
  TempDir tmp("m64_data_ibl");
  const std::vector<uint8_t> stub{1u, 2u, 3u, 4u};
  write_bytes(tmp.path / "media/tracks/mugellocustom/bin.zip", stub);
  write_bytes(tmp.path / "media/tracks/mugellocustom/ribbon_00/mugellocustom_track_00.col", stub);
  write_bytes(tmp.path / "media/tracks/mugellocustom/ribbon_01/mugellocustom_track_01.pvs", stub);
  write_bytes(tmp.path / "media/tracks/mugellocustom/staticcarcubemap.xpr", stub);
  write_bytes(tmp.path / "media/tracks/mugellocustom/staticcarcubemap_dusk.xpr", stub);
  write_text(tmp.path / "media/tracks/mugellocustom/tracksettings.xml",
             "<TrackSettings><SkyboxHeightOffset value=\"42.5\"/>"
             "<LightAmbient r=\"0.32\" g=\"0.34\" b=\"0.38\"/>"
             "<SHLighting SHTopRed=\"0.44\" SHTopGreen=\"0.56\" SHTopBlue=\"0.82\""
             " SHBottomRed=\"0.18\" SHBottomGreen=\"0.16\" SHBottomBlue=\"0.14\""
             " SHDirRed=\"1.05\" SHDirGreen=\"0.98\" SHDirBlue=\"0.88\"/>"
             "<ShadowLightDirection x=\"0.3\" y=\"-0.8\" z=\"-0.5\"/>"
             "<Fog><Settings0 Enabled=\"1\" ColorR=\"0.72\" ColorG=\"0.78\" ColorB=\"0.86\""
             " Near=\"120\" Far=\"1800\" FarDensity=\"0.45\"/></Fog></TrackSettings>");
  write_text(tmp.path / "media/tracks/mugellocustom/tracksettings_dusk.xml",
             "<TrackSettings><SkyboxHeightOffset value=\"15.0\"/>"
             "<LightAmbient r=\"0.18\" g=\"0.14\" b=\"0.22\"/>"
             "<SHLighting SHDirRed=\"1.20\" SHDirGreen=\"0.52\" SHDirBlue=\"0.24\"/>"
             "<ShadowLightDirection x=\"-0.8\" y=\"-0.15\" z=\"-0.5\"/></TrackSettings>");
  write_bytes(tmp.path / "media/tracks/suzakacustom/bin.zip", stub);
  write_bytes(tmp.path / "media/tracks/suzakacustom/ribbon_02/suzakacustom_track_02.col", stub);
  write_bytes(tmp.path / "media/cars/POR_CustomGT3_12.zip", stub);
  write_bytes(tmp.path / "media/cars/FER_Custom458_12.zip", stub);
  write_bytes(tmp.path / "media/cars/BMW_CustomM3_12.zip", stub);
  write_bytes(tmp.path / "media/cars/AUD_CustomR8_12.zip", stub);
  write_bytes(
      tmp.path / "media/db/gamedb.slt",
      build_sqlite_bytes(
          "CREATE TABLE List_CarMake(ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INT);"
          "INSERT INTO List_CarMake "
          "VALUES(1,'Porsche','POR',3),(2,'Ferrari','FER',2),(3,'BMW','BMW',3),(4,'Audi','AUD',3);"
          "CREATE TABLE Data_Car(Id INTEGER PRIMARY KEY, MakeID INT, Year INT, DisplayName TEXT, ModelShort TEXT,"
          " MediaName TEXT, ClassID INT, BaseCost INT, PerformanceIndex INT, DriveTypeID INT, CurbWeight REAL);"
          "INSERT INTO Data_Car VALUES"
          "(10,1,2012,'2012 Porsche Custom GT3','GT3','POR_CustomGT3_12',5,115000,585,2,1395.0),"
          "(11,2,2012,'2012 Ferrari Custom 458','458','FER_Custom458_12',6,230000,635,2,1380.0),"
          "(12,3,2012,'2012 BMW Custom M3','M3','BMW_CustomM3_12',5,65000,540,2,1580.0),"
          "(13,4,2012,'2012 Audi Custom R8','R8','AUD_CustomR8_12',5,120000,565,3,1560.0);"
          "CREATE TABLE Tracks(id INTEGER PRIMARY KEY, DisplayName TEXT, ShortDisplayName TEXT, MediaName TEXT,"
          " RibbonIndex INT, ReverseIndex INT, Length REAL, Active INT, IsHomespace INT, IsReverse INT);"
          "INSERT INTO Tracks VALUES(1,'Mugello Custom','Mugello','MugelloCustom',0,-1,5245.0,1,0,0),"
          "(2,'Suzuka Custom','Suzuka','SuzakaCustom',2,-1,5807.0,1,0,0);"
          "CREATE TABLE Events(Id INTEGER PRIMARY KEY, Name TEXT, Level INT, CashPrize INT, TargetClass INT,"
          " NumberOfRaces INT);"
          "INSERT INTO Events VALUES(100,'Mounted GT Trophy',1,24000,5,1),(101,'Mounted Cup Finale',2,48000,6,3);"));
  Fm4GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  CHECK(mod.mount_content(vfs, tmp.path, nullptr, nullptr, nullptr, nullptr, nullptr, &err));
  auto cat = mod.open_catalog(vfs, &err);
  CHECK(cat != nullptr);
  const auto tracks = mod.discover_tracks(vfs);
  const auto targets = discover_fm4_track_ribbon_targets(vfs, tracks, cat.get());
  CHECK(targets.size() == 3u);
  const auto [rt, rr] = resolve_fm4_track_and_ribbon(vfs, tracks, cat.get(), "MugelloCustom/ribbon_01", false);
  CHECK(rt == "mugellocustom" && rr == "ribbon_01");
  Fm4CareerSession sess;
  CHECK(sess.load_from_mounted_catalog(vfs, cat.get(), &err));
  CHECK(sess.has_mounted_catalog());
  const auto cards = sess.build_adaptive_event_cards(5, "Porsche");
  CHECK(cards.size() == 3u && cards[0].title == "Mounted GT Trophy" && cards[0].base_cr_payout >= 24000);
  const auto offers = sess.add_driver_xp(5000);
  CHECK(!offers.empty() && !offers[0].choices.empty());
  CHECK(offers[0].choices[0].media_name.find("Custom") != std::string::npos);
  CHECK(sess.claim_level_reward_car(0, offers[0].driver_level, &err));
  CHECK(sess.owns_car(offers[0].choices[0].media_name));
  CHECK(!sess.rivals_events().empty() && sess.rivals_events()[0].track_media == "MugelloCustom");
  RivalsGhostRecord gr{sess.rivals_events()[0].event_id,
                       "MugelloCustom",
                       "POR_CustomGT3_12",
                       102.5,
                       true,
                       "PLAYER",
                       {{0.0, 0.0, 0.0, 0.0, 0.0, 40.0, 0.0}, {102.5, 10.0, 0.0, 50.0, 0.1, 45.0, 0.0}}};
  const fs::path gdir = tmp.path / "ghosts";
  CHECK(save_fm4_rivals_ghost_in_dir(gdir, gr));
  CHECK(load_fm4_rivals_ghosts_dir(gdir, sess) == 1u);
  CHECK(sess.best_rivals_ghost(gr.event_id) != nullptr);
  world::CircuitTrackLighting ts{};
  bool preset_spec = false;
  std::string src_vp;
  CHECK(load_fm4_track_settings_from_vfs(vfs, "MugelloCustom", "ribbon_00", world::IblTodPreset::kNoon, ts,
                                         &preset_spec, &src_vp));
  CHECK(!preset_spec && std::fabs(ts.skybox_height_offset - 42.5f) < 1e-3f);
  const std::string noon_cube =
      resolve_fm4_ibl_cubemap_vpath(vfs, "MugelloCustom", "ribbon_00", world::IblTodPreset::kNoon);
  const std::string dusk_cube =
      resolve_fm4_ibl_cubemap_vpath(vfs, "MugelloCustom", "ribbon_00", world::IblTodPreset::kDusk);
  CHECK(noon_cube == "media/tracks/mugellocustom/staticcarcubemap.xpr");
  CHECK(dusk_cube == "media/tracks/mugellocustom/staticcarcubemap_dusk.xpr");
  Fm4TrackSettingsIblModel noon_model(world::IblTodPreset::kNoon, noon_cube, ts, false);
  const auto noon_s = noon_model.evaluate(12.0f);
  CHECK(noon_model.kind() == world::SkyLightingKind::kMultiTodIbl &&
        std::fabs(noon_s.skybox_height_offset - 42.5f) < 1e-3f);
  CHECK(load_fm4_track_settings_from_vfs(vfs, "MugelloCustom", "ribbon_00", world::IblTodPreset::kDusk, ts,
                                         &preset_spec, &src_vp));
  CHECK(preset_spec && std::fabs(ts.skybox_height_offset - 15.0f) < 1e-3f);
  Fm4TrackSettingsIblModel dusk_model(world::IblTodPreset::kDusk, dusk_cube, ts, true);
  const auto dusk_s = dusk_model.evaluate(19.0f);
  CHECK(dusk_s.sun_rgb[0] > dusk_s.sun_rgb[2] && std::fabs(dusk_s.skybox_height_offset - 15.0f) < 1e-3f);
}
// 5. Optional Local `--corpus` Verification (Env-Gated, Exit 77 When Unset)
int run_corpus() {
  const char* env_dlc = std::getenv("SHIFT_FM4_DLC_DIR");
  const char* env_root = std::getenv("SHIFT_FM4_ROOT");
  const char* env_tu = std::getenv("SHIFT_FM4_TU");
  const bool has_dlc = (env_dlc && env_dlc[0] != '\0');
  const bool has_root = (env_root && env_root[0] != '\0');
  const bool has_tu = (env_tu && env_tu[0] != '\0');
  if (!has_dlc && !has_root && !has_tu) {
    std::printf("fm4_gameplay_tests --corpus: SHIFT_FM4_DLC_DIR / SHIFT_FM4_ROOT / SHIFT_FM4_TU unset (skip 77)\n");
    return 77;
  }
  const fs::path primary = has_root ? fs::path(env_root) : (has_dlc ? fs::path(env_dlc) : fs::path(env_tu));
  const fs::path tu_p = has_tu ? fs::path(env_tu) : fs::path{};
  const fs::path dlc_p = (has_root && has_dlc) ? fs::path(env_dlc) : fs::path{};
  Fm4GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  Fm4MountStats stats;
  std::string err;
  CHECK(mod.mount_content(vfs, primary, nullptr, tu_p.empty() ? nullptr : &tu_p, dlc_p.empty() ? nullptr : &dlc_p,
                          nullptr, &stats, &err));
  if (!err.empty()) std::fprintf(stderr, "[corpus] mount error: %s\n", err.c_str());
  std::printf("[corpus] FM4 mount: disc1=%d tu=%d dlc_pkgs=%zu dlc_files=%zu cars=%zu tracks=%zu\n",
              int(stats.disc1_mounted), int(stats.tu_mounted), stats.dlc_packages_mounted, stats.dlc_files_mounted,
              stats.cars_discovered, stats.tracks_discovered);
  CHECK(stats.dlc_packages_mounted > 0u || stats.disc1_mounted || stats.tu_mounted);
  // Open catalog (either full base DB or standalone Fm4DlcCatalog).
  auto cat = mod.open_catalog(vfs, &err);
  CHECK(cat != nullptr);
  if (cat) {
    std::printf("[corpus] FM4 catalog (%s): makes=%zu cars=%zu tracks=%zu events=%zu patches=%zu\n",
                cat->schema_info().detected_profile.c_str(), cat->makes().size(), cat->cars().size(),
                cat->tracks().size(), cat->events().size(), cat->schema_info().patches_applied.size());
    CHECK(!cat->cars().empty() || !cat->tracks().empty());
  }
  // Probe real FM4 `.carbin` and `.xds` files from Porsche Expansion / SRT Viper / discovered cars.
  const auto cars = mod.discover_cars(vfs);
  size_t carbins_probed = 0;
  size_t xds_probed = 0;
  for (const auto& car : cars) {
    const std::string car_prefix = "media/cars/" + car;
    for (const auto& vpath : vfs.list_files(car_prefix)) {
      if (carbins_probed < 8u && vpath.size() > 7u && vpath.compare(vpath.size() - 7u, 7u, ".carbin") == 0) {
        std::vector<uint8_t> raw;
        if (vfs.read_file(vpath, raw, &err)) {
          Fm4CarbinHeaderInfo info;
          CHECK(probe_fm4_carbin(raw, info, &err));
          CHECK(info.kind == 1u || info.kind == 2u);
          CHECK(info.first_part_marker == 5u);
          CHECK(info.first_part_version == 2u);
          CHECK(info.valid_footer);
          fh1::Carbin parsed_cb;
          std::string cb_err;
          const bool cb_ok = fh1::parse_carbin(raw, parsed_cb, &cb_err);
          if (!cb_ok) {
            std::fprintf(stderr, "parse_carbin(%s) failed: %s (size=%zu)\n", vpath.c_str(), cb_err.c_str(), raw.size());
            const auto pos = cb_err.find(" at ");
            if (pos != std::string::npos) {
              const size_t off = std::strtoull(cb_err.c_str() + pos + 4, nullptr, 10);
              std::fprintf(stderr, "  bytes@%zu:", off);
              for (size_t k = 0; k < 48 && off + k < raw.size(); ++k) {
                std::fprintf(stderr, " %02X", raw[off + k]);
              }
              std::fprintf(stderr, "\n");
            }
          }
          CHECK(cb_ok);
          CHECK(!parsed_cb.parts.empty());
          ++carbins_probed;
        }
      } else if (xds_probed < 4u && vpath.size() > 4u && vpath.compare(vpath.size() - 4u, 4u, ".xds") == 0) {
        std::vector<uint8_t> raw;
        if (vfs.read_file(vpath, raw, &err)) {
          fh1::XdsHeader hdr;
          CHECK(fh1::parse_xds_header(raw, hdr, &err));
          CHECK(hdr.width > 0u && hdr.height > 0u);
          ++xds_probed;
        }
      }
    }
    if (carbins_probed >= 8u && xds_probed >= 4u) break;
  }
  if (!cars.empty()) {
    CHECK(carbins_probed > 0u);
    CHECK(xds_probed > 0u);
    std::printf("[corpus] FM4 vehicle assets verified: carbins=%zu xds=%zu\n", carbins_probed, xds_probed);
  }
  // Explicitly verify VIP_Viper_13.carbin and POR_045_GT3RSR_11.carbin.
  for (const char* vip_path :
       {"media/cars/vip_viper_13/vip_viper_13.carbin", "media/cars/por_045_gt3rsr_11/por_045_gt3rsr_11.carbin"}) {
    std::vector<uint8_t> raw;
    if (vfs.read_file(vip_path, raw, nullptr)) {
      fh1::Carbin cb;
      std::string cerr;
      const bool ok = fh1::parse_carbin(raw, cb, &cerr);
      std::printf("[corpus] FM4 hero %s: ok=%d parts=%zu%s%s\n", vip_path, ok ? 1 : 0, cb.parts.size(),
                  ok ? "" : " err=", ok ? "" : cerr.c_str());
      CHECK(ok);
      CHECK(!cb.parts.empty());
    }
  }
  // Probe real Launch Track Pack geometry (`Soccer` / `PhysicsTrack`) when mounted!
  const auto tracks = mod.discover_tracks(vfs);
  for (const auto& trk : tracks) {
    const auto manifest = mod.circuit_manifest(trk, "ribbon_00");
    std::vector<uint8_t> pvs_bytes;
    if (vfs.read_file(manifest.pvs_vpath, pvs_bytes, nullptr) && pvs_bytes.size() >= 8u) {
      CHECK(std::memcmp(pvs_bytes.data(), "FPVS", 4) == 0);
      const uint32_t ver = (static_cast<uint32_t>(pvs_bytes[4]) << 24u) | (static_cast<uint32_t>(pvs_bytes[5]) << 16u) |
                           (static_cast<uint32_t>(pvs_bytes[6]) << 8u) | static_cast<uint32_t>(pvs_bytes[7]);
      CHECK(ver == 0x1Bu);
    }
    std::vector<uint8_t> col_bytes;
    if (vfs.read_file(manifest.col_vpath, col_bytes, nullptr)) {
      fh1::ColIndex idx;
      std::vector<fh1::FizTile> tiles;
      CHECK(fh1::parse_monolithic_col(col_bytes, idx, tiles, &err));
      CHECK(!tiles.empty());
    }
    // Verify `.rmb.bin` parsing coverage (`kind == 6`) on FM4 track.
    const auto trk_files = vfs.list_files("media/tracks/" + trk);
    size_t rmb_total = 0, rmb_ok = 0, rmb_fail = 0;
    std::string first_rmb_err;
    for (const auto& f : trk_files) {
      if (f.size() > 8u && f.compare(f.size() - 8u, 8u, ".rmb.bin") == 0) {
        ++rmb_total;
        std::vector<uint8_t> rmb_bytes;
        if (vfs.read_file(f, rmb_bytes, nullptr)) {
          fh1::RenderModel rmb;
          std::string rerr;
          if (fh1::parse_render_model(rmb_bytes, rmb, &rerr)) {
            CHECK(rmb.kind == 6u);
            ++rmb_ok;
          } else {
            ++rmb_fail;
            if (first_rmb_err.empty()) first_rmb_err = f + ": " + rerr;
          }
        }
      }
    }
    std::printf("[corpus] FM4 track %s rmb coverage: ok=%zu/%zu fail=%zu%s%s\n", trk.c_str(), rmb_ok, rmb_total,
                rmb_fail, first_rmb_err.empty() ? "" : " first_err=", first_rmb_err.c_str());
    {
      fh1::PvsObjectTable pvs_dbg;
      std::string perr;
      const bool pok = fh1::parse_object_table(pvs_bytes, pvs_dbg, &perr);
      std::printf("  pvs: ok=%d ver=0x%X tex=%zu obj=%zu fm3_inst=%zu model_tex=%zu err='%s'\n", pok ? 1 : 0,
                  pvs_dbg.version, pvs_dbg.textures.size(), pvs_dbg.objects.size(), pvs_dbg.fm3_instances.size(),
                  pvs_dbg.model_textures.size(), pvs_dbg.texture_list_error.c_str());
      CHECK(pok);
      CHECK(!pvs_dbg.fm3_instances.empty());
      CHECK(!pvs_dbg.model_textures.empty());
    }
    CHECK(rmb_ok > 0u);
    // Load through unified CircuitTrackBackend (capped RMB count for fast corpus test).
    world::CircuitTrackBackend backend;
    CHECK(backend.open_from_vfs(vfs, manifest, /*max_rmb_models=*/24u, &err));
    CHECK(backend.loaded());
    CHECK(backend.collision().triangle_count() > 0u);
    CHECK(backend.rmb_models_loaded() > 0u);
    std::printf("[corpus] FM4 track %s: %s\n", trk.c_str(), backend.summary().c_str());
  }
  return g_failures ? 1 : 0;
}
}  // namespace
int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      return run_corpus();
    }
  }
  test_fm4_descriptor_and_layout();
  test_fm4_stfs_mount_priority_and_filtering();
  test_fm4_base_disc_catalog_with_overlays();
  test_fm4_manifests_lighting_and_carbin_probe();
  test_fm4_career_world_tour_affinity_rivals_loyalty_and_save();
  test_fm4_m64_mounted_data_ribbons_and_ibl();
  if (g_failures) {
    std::fprintf(stderr, "fm4_gameplay_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("fm4_gameplay_tests: all synthetic checks passed\n");
  return 0;
}
