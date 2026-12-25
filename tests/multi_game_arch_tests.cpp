// Synthetic unit tests for Phase 1 (MG-1) multi-game architecture:
//   ARCH-01/02: shift_core (IGameModule, GameDescriptor, TitleRegistry, state roots)
//   ARCH-03/04: games/fh1 (Fh1GameModule cartridge)
//   ARCH-05/06/08: shift_vfs (layered VFS, XISO, nested ZIP, codecs) + Forza360Layout
//   ARCH-07: setup multi-title XEX2 & disc/ISO fingerprinting
//   ARCH-09/10/11: shift_catalog (ForzaSqliteCatalog, merge.slt, .sql patch) + parameterized EventRestrictions
//
// Also supports `--corpus` mode (CTest label `corpus`, exit 77 when env vars unset)
// to verify against local FH1 / FH2 ISO / FM3 discs without committing game data.
#include <sqlite3.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "audio/fev.h"
#include "audio/multi_title_audio.h"
#include "audio/video_decoder.h"
#include "audio/xma_decode.h"
#include "cars/mod_manager.h"
#include "data/event_restrictions.h"
#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "fh1data/archive.h"
#include "fh1data/bytes.h"
#include "fh1data/car_recording.h"
#include "fh1data/carbin.h"
#include "fh1data/collision.h"
#include "fh1data/crowd.h"
#include "fh1data/rmb.h"
#include "forzatech360/layout.h"
#include "games/demo_arcade/demo_arcade_module.h"
#include "games/fh1/fh1_module.h"
#include "games/fh2/fh2_module.h"
#include "games/fm3/fm3_module.h"
#include "profile/profiles.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "setup/title_fingerprint.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/game_module.h"
#include "shift/title_registry.h"
#include "shift/vfs/codecs.h"
#include "shift/vfs/vfs.h"
#include "world/material_profile.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world_backend.h"

namespace fs = std::filesystem;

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
    path = fs::temp_directory_path() / ("shift_mg1_" + std::string(tag));
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void write_bytes(const fs::path& p, const std::vector<uint8_t>& data) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

void write_text(const fs::path& p, std::string_view text) {
  std::vector<uint8_t> b(text.begin(), text.end());
  write_bytes(p, b);
}

void put_u16_le(std::vector<uint8_t>& buf, size_t off, uint16_t v) {
  buf[off + 0] = uint8_t(v & 0xFFu);
  buf[off + 1] = uint8_t((v >> 8) & 0xFFu);
}

void put_u32_le(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off + 0] = uint8_t(v & 0xFFu);
  buf[off + 1] = uint8_t((v >> 8) & 0xFFu);
  buf[off + 2] = uint8_t((v >> 16) & 0xFFu);
  buf[off + 3] = uint8_t((v >> 24) & 0xFFu);
}

void put_u32_be(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off + 0] = uint8_t((v >> 24) & 0xFFu);
  buf[off + 1] = uint8_t((v >> 16) & 0xFFu);
  buf[off + 2] = uint8_t((v >> 8) & 0xFFu);
  buf[off + 3] = uint8_t(v & 0xFFu);
}

// Builds a minimal valid XEX2 header containing only the Execution ID metadata.
std::vector<uint8_t> make_synthetic_xex2(uint32_t title_id, uint32_t media_id, uint8_t disc_num = 1,
                                         uint8_t disc_cnt = 1) {
  std::vector<uint8_t> buf(128, 0);
  std::memcpy(buf.data(), "XEX2", 4);
  put_u32_be(buf, 20, 1);           // 1 optional header
  put_u32_be(buf, 24, 0x00040006u); // Execution ID key
  put_u32_be(buf, 28, 64u);         // offset of 24-byte Execution ID block
  put_u32_be(buf, 64, media_id);
  put_u32_be(buf, 68, 0x00000001u);
  put_u32_be(buf, 72, 0x00000001u);
  put_u32_be(buf, 76, title_id);
  buf[80] = 0;
  buf[81] = 0;
  buf[82] = disc_num;
  buf[83] = disc_cnt;
  return buf;
}

// Builds a minimal valid stored ZIP archive with one or more files.
std::vector<uint8_t> make_stored_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
  std::vector<uint8_t> out;
  struct CdEntry {
    std::string name;
    uint32_t crc;
    uint32_t size;
    uint32_t local_off;
  };
  std::vector<CdEntry> cd;
  for (const auto& [name, data] : files) {
    const uint32_t local_off = static_cast<uint32_t>(out.size());
    const uint32_t crc = fh1::crc32(data);
    const uint32_t sz = static_cast<uint32_t>(data.size());
    const size_t base = out.size();
    out.resize(base + 30 + name.size());
    out[base + 0] = 0x50;
    out[base + 1] = 0x4B;
    out[base + 2] = 0x03;
    out[base + 3] = 0x04;
    put_u16_le(out, base + 4, 20);
    put_u16_le(out, base + 8, 0);  // stored
    put_u32_le(out, base + 14, crc);
    put_u32_le(out, base + 18, sz);
    put_u32_le(out, base + 22, sz);
    put_u16_le(out, base + 26, static_cast<uint16_t>(name.size()));
    std::memcpy(out.data() + base + 30, name.data(), name.size());
    out.insert(out.end(), data.begin(), data.end());
    cd.push_back({name, crc, sz, local_off});
  }
  const uint32_t cd_off = static_cast<uint32_t>(out.size());
  for (const auto& e : cd) {
    const size_t base = out.size();
    out.resize(base + 46 + e.name.size());
    out[base + 0] = 0x50;
    out[base + 1] = 0x4B;
    out[base + 2] = 0x01;
    out[base + 3] = 0x02;
    put_u16_le(out, base + 4, 20);
    put_u16_le(out, base + 6, 20);
    put_u16_le(out, base + 10, 0);
    put_u32_le(out, base + 16, e.crc);
    put_u32_le(out, base + 20, e.size);
    put_u32_le(out, base + 24, e.size);
    put_u16_le(out, base + 28, static_cast<uint16_t>(e.name.size()));
    put_u32_le(out, base + 42, e.local_off);
    std::memcpy(out.data() + base + 46, e.name.data(), e.name.size());
  }
  const uint32_t cd_sz = static_cast<uint32_t>(out.size()) - cd_off;
  const size_t eocd = out.size();
  out.resize(eocd + 22);
  out[eocd + 0] = 0x50;
  out[eocd + 1] = 0x4B;
  out[eocd + 2] = 0x05;
  out[eocd + 3] = 0x06;
  put_u16_le(out, eocd + 8, static_cast<uint16_t>(cd.size()));
  put_u16_le(out, eocd + 10, static_cast<uint16_t>(cd.size()));
  put_u32_le(out, eocd + 12, cd_sz);
  put_u32_le(out, eocd + 16, cd_off);
  return out;
}

// Builds a minimal valid trimmed GDFX/XISO image with `default.xex` + `media/db/gamedb.slt` + `media/tracks/Anthem/bin.zip`.
std::vector<uint8_t> make_synthetic_fh2_xiso() {
  constexpr size_t kSec = 2048;
  std::vector<uint8_t> iso(48 * kSec, 0);
  // Sector 32: volume descriptor
  std::memcpy(iso.data() + 32 * kSec, "MICROSOFT*XBOX*MEDIA", 20);
  put_u32_le(iso, 32 * kSec + 20, 33);   // root dir at sector 33
  put_u32_le(iso, 32 * kSec + 24, 2048); // root dir size

  // Payload files:
  const auto xex = make_synthetic_xex2(shift::kTitleIdFh2, 0x11223344u, 1, 1);
  const std::vector<uint8_t> db_stub = {'S', 'Q', 'L', 'i', 't', 'e'};
  const auto bin_zip = make_stored_zip({{"hello.txt", {'f', 'h', '2', '!'}}});
  // Sectors: 33=root, 34=media, 35=db, 36=tracks, 37=Anthem, 38=default.xex, 39=gamedb.slt, 40=bin.zip
  std::memcpy(iso.data() + 38 * kSec, xex.data(), xex.size());
  std::memcpy(iso.data() + 39 * kSec, db_stub.data(), db_stub.size());
  std::memcpy(iso.data() + 40 * kSec, bin_zip.data(), bin_zip.size());

  auto write_entry = [&](size_t sec, size_t off, uint16_t left, uint16_t right, uint32_t fsec, uint32_t fsz,
                         uint8_t attr, std::string_view name) {
    size_t p = sec * kSec + off;
    put_u16_le(iso, p + 0, left);
    put_u16_le(iso, p + 2, right);
    put_u32_le(iso, p + 4, fsec);
    put_u32_le(iso, p + 8, fsz);
    iso[p + 12] = attr;
    iso[p + 13] = static_cast<uint8_t>(name.size());
    std::memcpy(iso.data() + p + 14, name.data(), name.size());
  };

  // Root (33): "default.xex" at off 0, right -> "media" at off 32 (32/4 = 8)
  write_entry(33, 0, 0, 8, 38, static_cast<uint32_t>(xex.size()), 0x20, "default.xex");
  write_entry(33, 32, 0, 0, 34, kSec, 0x10, "media");
  // media (34): "db" at off 0, right -> "tracks" at off 24 (24/4 = 6)
  write_entry(34, 0, 0, 6, 35, kSec, 0x10, "db");
  write_entry(34, 24, 0, 0, 36, kSec, 0x10, "tracks");
  // db (35): "gamedb.slt"
  write_entry(35, 0, 0, 0, 39, static_cast<uint32_t>(db_stub.size()), 0x20, "gamedb.slt");
  // tracks (36): "Anthem"
  write_entry(36, 0, 0, 0, 37, kSec, 0x10, "Anthem");
  // Anthem (37): "bin.zip"
  write_entry(37, 0, 0, 0, 40, static_cast<uint32_t>(bin_zip.size()), 0x20, "bin.zip");
  return iso;
}

std::vector<uint8_t> build_sqlite_bytes(std::string_view sql) {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  char* err = nullptr;
  const int rc = sqlite3_exec(db, std::string(sql).c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    std::fprintf(stderr, "sqlite build error: %s\n", err ? err : "?");
    sqlite3_free(err);
    CHECK(false);
  }
  sqlite3_int64 sz = 0;
  unsigned char* raw = sqlite3_serialize(db, "main", &sz, 0);
  CHECK(raw != nullptr && sz > 0);
  std::vector<uint8_t> out(raw, raw + sz);
  sqlite3_free(raw);
  sqlite3_close(db);
  return out;
}

void test_core_and_registry() {
  shift::TitleRegistry reg;
  shift::games::fh1::register_all_builtin_games(reg);
  shift::games::fh2::register_fh2_module(reg);
  shift::games::fm3::register_fm3_module(reg);
  CHECK(reg.size() == 4);
  CHECK(reg.find("fh1") != nullptr);
  CHECK(reg.find("FH1")->playable_runtime_ready());
  CHECK(reg.find("forza-horizon") == reg.find("fh1"));
  CHECK(reg.find("horizon2") == reg.find("fh2"));
  CHECK(reg.find("forza3") == reg.find("fm3"));
  CHECK(reg.find("motorsport4") == reg.find("fm4"));
  CHECK(reg.find_by_title_id(shift::kTitleIdFh1) == reg.find("fh1"));
  CHECK(reg.find_by_title_id(shift::kTitleIdFh2) == reg.find("fh2"));
  CHECK(reg.find_by_title_id(shift::kTitleIdFm3) == reg.find("fm3"));
  CHECK(reg.find_by_title_id(shift::kTitleIdFm4) == reg.find("fm4"));

  // Register a synthetic non-Forza arcade racer to verify racing-only core extensibility (FUT-11..20).
  shift::GameDescriptor arcade;
  arcade.id = "demo_arcade";
  arcade.display_name = "Synthetic Arcade Racer";
  arcade.short_name = "ARC";
  arcade.platform_era = "thirdparty";
  arcade.format_family = shift::FormatFamilyKind::kThirdParty;
  arcade.world_mode = shift::WorldMode::kCircuit;
  arcade.lighting_model = shift::LightingModel::kDynamicWeather;
  arcade.ui_runtime = shift::UiRuntimeKind::kCustomRetained;
  arcade.audio_backend = shift::AudioBackendKind::kCustomPcm;
  arcade.video_codec = shift::VideoCodecKind::kGenericFfmpeg;
  arcade.physics_profile = shift::PhysicsProfileKind::kArcadeSimcade;
  arcade.capabilities.has_boost_nitrous = true;
  arcade.capabilities.has_drift_scoring = true;
  CHECK(reg.register_module(std::make_unique<shift::DescriptorGameModule>(arcade, "SYN_GT_01")));
  CHECK(reg.find("demo_arcade") != nullptr);
  CHECK(reg.find("demo_arcade")->descriptor().capabilities.has_boost_nitrous);

  // Per-game isolated state paths + FH1 legacy fallback.
  TempDir tmp("state_roots");
  const auto fm3_paths = shift::resolve_game_state_paths(tmp.path, "fm3");
  CHECK(!fm3_paths.using_legacy_fh1_layout);
  CHECK(fm3_paths.root == tmp.path / "games" / "fm3");
  CHECK(fm3_paths.saves_dir == tmp.path / "games" / "fm3" / "saves");

  // Fresh FH1 without legacy folders uses games/fh1.
  const auto fh1_fresh = shift::resolve_game_state_paths(tmp.path, "fh1");
  CHECK(!fh1_fresh.using_legacy_fh1_layout);
  CHECK(fh1_fresh.root == tmp.path / "games" / "fh1");

  // Legacy FH1 layout preserved automatically when <base>/saves exists without games/fh1.
  fs::create_directories(tmp.path / "saves");
  const auto fh1_legacy = shift::resolve_game_state_paths(tmp.path, "fh1", true);
  CHECK(fh1_legacy.using_legacy_fh1_layout);
  CHECK(fh1_legacy.root == tmp.path);
  CHECK(fh1_legacy.saves_dir == tmp.path / "saves");

  // Directory auto-detection across FH1, FH2, FM3, FM4.
  TempDir discs("detect_discs");
  write_text(discs.path / "fh1/media/db/gamedb.slt", "db");
  write_text(discs.path / "fh1/media/tracks/colorado/bin.zip", "bin");
  write_text(discs.path / "fh2/media/db/gamedb.slt", "db");
  write_text(discs.path / "fh2/media/tracks/Anthem/bin.zip", "bin");
  write_text(discs.path / "fm3/Media/DB/gamedb.slt", "db");
  write_text(discs.path / "fm3/Media/DigitalGauges/Dash_A.zip", "dg");
  write_text(discs.path / "fm3/Media/Tracks/AmalfiGP/bin.zip", "bin");
  write_text(discs.path / "fm4/Media/DB/gamedb.slt", "db");
  write_text(discs.path / "fm4/Media/Tracks/BerneseAlps/bin.zip", "bin");

  CHECK(reg.detect_from_directory(discs.path / "fh1") == reg.find("fh1"));
  CHECK(reg.detect_from_directory(discs.path / "fh2") == reg.find("fh2"));
  CHECK(reg.detect_from_directory(discs.path / "fm3") == reg.find("fm3"));
  CHECK(reg.detect_from_directory(discs.path / "fm4") == reg.find("fm4"));
}

void test_vfs_layout_and_codecs() {
  // Forza360Layout & ft360 alias
  const auto l_fh1 = ft360::forza360_layout_fh1();
  const auto l_fh2 = ft360::forza360_layout_fh2();
  const auto l_fm3 = ft360::forza360_layout_fm3();
  const auto l_fm4 = ft360::forza360_layout_fm4();
  CHECK(l_fh1.track_bin_zip("colorado") == "media/tracks/colorado/bin.zip");
  CHECK(l_fh2.expected_fpvs_version == 0x33u);
  CHECK(l_fm3.expected_carbin_minor == 0x0Du);
  CHECK(l_fm3.expected_fev_version == 0x3700u);
  CHECK(!l_fm3.uses_tiled_fiz_collision);
  CHECK(l_fm4.title_id == shift::kTitleIdFm4);

  // VFS mount priority & case folding & nested ZIP & concurrent reads.
  shift::vfs::VirtualFileSystem vfs;
  auto base = std::make_shared<shift::vfs::MemoryMount>("base");
  base->add_text("Media/DB/GameDB.SLT", "base_db");
  base->add_text("media/shared.txt", "from_base");
  auto disc2 = std::make_shared<shift::vfs::MemoryMount>("disc2");
  disc2->add_text("media/shared.txt", "from_disc2");
  disc2->add_text("media/disc2_only.txt", "d2");
  auto dlc_lo = std::make_shared<shift::vfs::MemoryMount>("dlc_50");
  dlc_lo->add_text("media/shared.txt", "from_dlc_50");
  auto dlc_hi = std::make_shared<shift::vfs::MemoryMount>("dlc_65");
  dlc_hi->add_text("media/shared.txt", "from_dlc_65");
  auto mod = std::make_shared<shift::vfs::MemoryMount>("mod");
  mod->add_text("media/shared.txt", "from_mod");
  const auto zip_data = make_stored_zip({{"inner/config.xml", {'<', 'o', 'k', '/', '>'}}});
  base->add_file("media/pack.zip", zip_data);

  vfs.mount(base, shift::vfs::MountLayer::kBaseDisc);
  vfs.mount(disc2, shift::vfs::MountLayer::kInstallDisc2);
  vfs.mount(dlc_lo, shift::vfs::MountLayer::kDlc, 50);
  vfs.mount(dlc_hi, shift::vfs::MountLayer::kDlc, 65);
  vfs.mount(mod, shift::vfs::MountLayer::kUserMod);

  std::vector<uint8_t> buf;
  CHECK(vfs.exists("MEDIA\\DB\\gamedb.slt"));
  CHECK(vfs.read_file("media/shared.txt", buf));
  CHECK(std::string(buf.begin(), buf.end()) == "from_mod");
  auto origin = vfs.resolve_origin("media/shared.txt");
  CHECK(origin && origin->layer == shift::vfs::MountLayer::kUserMod);

  vfs.unmount_layer(shift::vfs::MountLayer::kUserMod);
  CHECK(vfs.read_file("media/shared.txt", buf));
  CHECK(std::string(buf.begin(), buf.end()) == "from_dlc_65");

  CHECK(vfs.read_nested_member("media/pack.zip", "INNER\\Config.XML", buf));
  CHECK(std::string(buf.begin(), buf.end()) == "<ok/>");

  // Concurrent reads from 4 worker threads.
  std::atomic<int> ok_reads{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t) {
    threads.emplace_back([&]() {
      std::vector<uint8_t> tmp;
      for (int i = 0; i < 64; ++i) {
        if (vfs.read_file("media/shared.txt", tmp) && tmp.size() == 11) ++ok_reads;
      }
    });
  }
  for (auto& th : threads) th.join();
  CHECK(ok_reads.load() == 256);

  // Synthetic XISO mount + nested ZIP read directly from ISO!
  TempDir tmp("xiso");
  const fs::path iso_path = tmp.path / "fh2_synth.iso";
  write_bytes(iso_path, make_synthetic_fh2_xiso());
  std::string err;
  auto xiso = shift::vfs::XisoMount::open(iso_path, &err);
  CHECK(xiso != nullptr);
  if (xiso) {
    shift::vfs::VirtualFileSystem iso_vfs;
    iso_vfs.mount(xiso, shift::vfs::MountLayer::kBaseDisc);
    CHECK(iso_vfs.exists("media/tracks/anthem/bin.zip"));
    CHECK(iso_vfs.read_nested_member("media/tracks/anthem/bin.zip", "hello.txt", buf, &err));
    CHECK(std::string(buf.begin(), buf.end()) == "fh2!");
  }

  // Codec registries (ARCH-08).
  shift::vfs::ArchiveCodecRegistry arc_reg;
  shift::vfs::register_builtin_archive_codecs(arc_reg);
  CHECK(arc_reg.find_zip_method(0) != nullptr);
  CHECK(arc_reg.find_zip_method(8) != nullptr);
  CHECK(arc_reg.find_zip_method(21) != nullptr);
  CHECK(arc_reg.find("xiso_gdfx") != nullptr);
  CHECK(arc_reg.find("stfs") != nullptr);
  const std::vector<uint8_t> stfs_hdr = {'L', 'I', 'V', 'E', 0, 0};
  CHECK(arc_reg.detect_container(stfs_hdr) == arc_reg.find("stfs"));

  shift::vfs::TextureCodecRegistry tex_reg;
  shift::vfs::register_builtin_texture_codecs(tex_reg);
  CHECK(tex_reg.find("xds_v3") != nullptr);
  CHECK(tex_reg.find("dds") != nullptr);
  CHECK(tex_reg.find("tga") != nullptr);

  // Synthetic 2x2 uncompressed 32-bit TGA decode.
  std::vector<uint8_t> tga(18 + 16, 0);
  tga[2] = 2;   // uncompressed truecolor
  put_u16_le(tga, 12, 2);
  put_u16_le(tga, 14, 2);
  tga[16] = 32;
  tga[17] = 0x20;  // top-left origin
  // BGRA pixel (0,0) = (10, 20, 30, 255) -> RGBA (30, 20, 10, 255)
  tga[18] = 10;
  tga[19] = 20;
  tga[20] = 30;
  tga[21] = 255;
  shift::vfs::DecodedTexture decoded;
  CHECK(tex_reg.decode(tga, decoded, ".tga", &err));
  CHECK(decoded.width == 2 && decoded.height == 2 && decoded.pixels[0] == 30 && decoded.pixels[2] == 10);

  // Synthetic 4x4 DXT1 DDS decode.
  std::vector<uint8_t> dds(128 + 8, 0);
  std::memcpy(dds.data(), "DDS ", 4);
  put_u32_le(dds, 12, 4);
  put_u32_le(dds, 16, 4);
  put_u32_le(dds, 28, 1);
  put_u32_le(dds, 80, 0x4u);         // DDPF_FOURCC
  put_u32_le(dds, 84, 0x31545844u);  // DXT1
  CHECK(tex_reg.decode(dds, decoded, ".dds", &err));
  CHECK(decoded.format == shift::vfs::DecodedPixelFormat::kBc1 && decoded.pixels.size() == 8);
}

void test_setup_fingerprinting() {
  // XEX2 header metadata parser.
  const auto xex_fm3 = make_synthetic_xex2(shift::kTitleIdFm3, 0x6F74359Du, 1, 2);
  setup::Xex2ExecutionId eid{};
  CHECK(setup::parse_xex2_execution_id(xex_fm3, eid));
  CHECK(eid.title_id == shift::kTitleIdFm3 && eid.media_id == 0x6F74359Du && eid.disc_number == 1 &&
        eid.disc_count == 2);

  // Directory fingerprinting for FM3 Disc 1 & Disc 2.
  TempDir tmp("fingerprint");
  write_bytes(tmp.path / "fm3_d1/default.xex", xex_fm3);
  write_text(tmp.path / "fm3_d1/Media/DB/gamedb.slt", "db");
  write_text(tmp.path / "fm3_d1/Media/Cars/AUD_R8V10_10.zip", "car");
  write_text(tmp.path / "fm3_d1/Media/Tracks/LagunaSeca/bin.zip", "track");
  write_text(tmp.path / "fm3_d1/Media/DigitalGauges/Dash_AUD_R8V10_10.zip", "dash");
  const auto fp_d1 = setup::fingerprint_directory(tmp.path / "fm3_d1");
  CHECK(fp_d1.valid && fp_d1.title == setup::DetectedTitle::kFm3Disc1 && fp_d1.game_id == "fm3" &&
        fp_d1.car_zip_count == 1 && fp_d1.has_digital_gauges);

  write_bytes(tmp.path / "fm3_d2/default.xex", make_synthetic_xex2(shift::kTitleIdFm3, 0x11111111u, 2, 2));
  write_text(tmp.path / "fm3_d2/Content/0000000000000000/4D53084D/00000002/4D53084D0CCF0030", "PIRS");
  const auto fp_d2 = setup::fingerprint_directory(tmp.path / "fm3_d2");
  CHECK(fp_d2.valid && fp_d2.title == setup::DetectedTitle::kFm3Disc2 && fp_d2.is_content_install_disc &&
        fp_d2.stfs_package_count == 1);

  // ISO fingerprinting for synthetic FH2 ISO.
  const fs::path iso_path = tmp.path / "fh2.iso";
  write_bytes(iso_path, make_synthetic_fh2_xiso());
  const auto fp_iso = setup::fingerprint_iso_path(iso_path);
  CHECK(fp_iso.valid && fp_iso.title == setup::DetectedTitle::kFh2 && fp_iso.title_id == shift::kTitleIdFh2 &&
        fp_iso.format_label == "XISO");
}

void test_catalog_and_parameterized_restrictions() {
  // Parameterized FM3 restriction rules (bit 0 = Class 1B, bit 23 = CarModel 2B, bit 34 = flag).
  const auto fm3_rules = shift::data::restriction_rules_fm3();
  const auto dec_fm3_cls = shift::data::decode_restriction_value("010000000405", fm3_rules);
  CHECK(dec_fm3_cls.ok());
  CHECK(dec_fm3_cls.set.flag34);
  CHECK(dec_fm3_cls.set.extra_fields.size() == 1 && dec_fm3_cls.set.extra_fields[0].first == 0 &&
        dec_fm3_cls.set.extra_fields[0].second == 5u);
  CHECK(shift::data::encode_restriction_value(dec_fm3_cls.set, fm3_rules) == "010000000405");
  // Same value must still be rejected by strict FH1 default rules (bit 0 unknown in FH1).
  CHECK(!shift::data::decode_restriction_value("010000000405").ok());

  // Synthetic FM3-shaped SQLite DB (2-column EventRestrictions, missing FH1 IsSelectable/IsDrivable).
  const auto fm3_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE List_CarMake (ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INTEGER, IconPath TEXT);
    INSERT INTO List_CarMake VALUES (1, 'Audi', 'AUD', 4, 'audi.xds');
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, ModelShort TEXT,
                           MediaName TEXT, ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER,
                           DriveTypeID INTEGER, RegionID INTEGER, CountryID INTEGER, StockWheelID INTEGER,
                           GaugeID INTEGER, CurbWeight REAL);
    INSERT INTO Data_Car VALUES (10, 2010, 1, 'R8 5.2 FSI', 'R8 V10', 'AUD_R8V10_10', 6, 150000, 580, 3, 2, 4, 1, 7, 1620.0);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, ShortDisplayName TEXT, MediaName TEXT,
                         RibbonIndex INTEGER, ReverseIndex INTEGER, Length REAL, Active INTEGER);
    INSERT INTO Tracks VALUES (100, 'Laguna Seca', 'Laguna', 'LagunaSeca', 0, -1, 3602.0, 1);
    CREATE TABLE Events (Id INTEGER PRIMARY KEY, Name TEXT, Level INTEGER, CareerTypeId INTEGER,
                         NumberOfRaces INTEGER, NumberOfDrivers INTEGER, CashPrize INTEGER, TargetClass INTEGER, IsDLC INTEGER);
    INSERT INTO Events VALUES (2, 'European Cup', 1, 1, 3, 8, 5000, 6, 0);
    CREATE TABLE EventRestrictions (EventID INTEGER, Value TEXT);
    INSERT INTO EventRestrictions VALUES (2, '008000000401');
    CREATE TABLE List_DigitalGauges (Id INTEGER PRIMARY KEY, Name TEXT);
    CREATE TABLE ChampSeries (Id INTEGER PRIMARY KEY, Name TEXT);
  )SQL");

  shift::catalog::ForzaSqliteCatalog cat;
  std::string err;
  CHECK(cat.open_bytes(fm3_db, "", &err));
  CHECK(cat.schema_info().detected_profile == "fm3");
  CHECK(cat.schema_info().has_digital_gauges && !cat.schema_info().has_event_buckets);
  CHECK(cat.cars().size() == 1 && cat.find_car_by_media("aud_r8v10_10") != nullptr);
  CHECK(cat.find_car(10)->selectable && cat.find_car(10)->drivable);  // sensible default when cols absent
  CHECK(cat.tracks().size() == 1 && cat.find_track(100)->media_name == "LagunaSeca");
  CHECK(cat.events().size() == 1 && cat.events()[0].restrictions.buckets[0].region == 1u);
  CHECK(cat.schema_info().restriction_rows_total == 1 && cat.schema_info().restriction_rows_decoded == 1);

  // In-memory *_merge.slt overlay (ARCH-10): adds a Disc 2 car + track.
  const auto merge_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, MediaName TEXT,
                           ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER);
    INSERT INTO Data_Car VALUES (20, 2009, 1, 'Zonda R', 'PAG_ZondaR_10', 9, 1700000, 998);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, MediaName TEXT, RibbonIndex INTEGER, Length REAL, Active INTEGER);
    INSERT INTO Tracks VALUES (200, 'Fujimi Kaido', 'FujimiKaido', 0, 16600.0, 1);
  )SQL");
  CHECK(cat.apply_merge_sqlite(merge_db, "disc2_pack30", &err));
  CHECK(cat.cars().size() == 2 && cat.find_car(20) != nullptr);
  CHECK(cat.tracks().size() == 2 && cat.find_track(200) != nullptr);

  // In-memory .sql patch (ARCH-10) + rollback safety on invalid SQL.
  CHECK(cat.apply_sql_patch("UPDATE Data_Car SET PerformanceIndex = 605 WHERE Id = 10;", "patch_sql_1", &err));
  CHECK(cat.find_car(10)->performance_index == 605);
  CHECK(!cat.apply_sql_patch("UPDATE NonExistentTable SET X = 1;", "bad_sql", &err));
  CHECK(cat.find_car(10)->performance_index == 605);  // untouched after rollback
  CHECK(!cat.find_car(10)->has_ratings);
}

void test_catalog_fh2_physics_and_ratings() {
  // Synthetic FH2-shaped gamedb.slt with retail ForzaTech units:
  //   - PerformanceIndex as normalized float in (0.0, 1.5]
  //   - CurbWeight in hundreds of kg (e.g. 11.9703 -> 1197.03 kg)
  //   - SimPeakPower in hundreds of watts (e.g. 1453.99 -> 145.399 kW)
  //   - SimPeakTorque in hundreds of N*m (e.g. 1.76254 -> 176.254 N*m)
  //   - SimRedlineAngVel in rad/s (e.g. 879.645 -> 8400 RPM)
  //   - DriveTypeID: 1=FWD, 2=RWD, 3=AWD
  //   - Autoshow 0-10 ratings, aero drag/downforce, off-road scalers, and stock transmission ratios.
  const auto fh2_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE RoadTrips (Id INTEGER PRIMARY KEY);
    CREATE TABLE Perks (Id INTEGER PRIMARY KEY);
    CREATE TABLE Data_Car (
      Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, MediaName TEXT,
      ClassID INTEGER, BaseCost INTEGER, PerformanceIndex REAL, DriveTypeID INTEGER,
      CurbWeight REAL, WeightDistribution REAL, NumGears INTEGER,
      SimPeakPower REAL, SimPeakTorque REAL, SimRedlineAngVel REAL,
      BodyAeroLongitudinalDrag REAL, BodyAeroForwardDownforceFront REAL, BodyAeroForwardDownforceRear REAL,
      OffRoadEnginePowerScale REAL, OffRoadFrontWheelGripScale REAL, OffRoadRearWheelGripScale REAL,
      SimLatGees120MPH REAL, SimTopSpeed REAL,
      SpeedRating REAL, HandlingRating REAL, AccelerationRating REAL, LaunchRating REAL, BrakingRating REAL
    );
    INSERT INTO Data_Car VALUES (
      101, 2001, 1, 'Integra Type-R', 'ACU_IntegraR_01',
      3, 18000, 0.589414, 1,
      11.9703, 0.62, 5,
      1453.99, 1.76254, 879.645,
      184.3, 4.0, 8.0,
      0.86, 0.82, 0.80,
      0.84, 65.0,
      5.4, 5.8, 5.2, 5.0, 5.5
    );
    INSERT INTO Data_Car VALUES (
      202, 2014, 2, 'Hypercar S2', 'SYN_HyperS2_14',
      8, 1200000, 0.960, 2,
      13.65, 0.43, 7,
      7080.0, 9.00, 942.4778,
      210.0, 45.0, 110.0,
      0.68, 0.65, 0.66,
      1.48, 104.0,
      9.6, 9.8, 9.9, 9.4, 9.7
    );
    INSERT INTO Data_Car VALUES (
      303, 2012, 3, 'Rally AWD', 'SYN_RallyAWD_12',
      5, 42000, 680.0, 3,
      1480.0, 0.55, 6,
      2240.0, 4.10, 733.0383,
      0.36, 10.0, 22.0,
      0.98, 1.02, 1.00,
      1.02, 72.0,
      6.9, 7.1, 7.8, 8.4, 7.2
    );
    CREATE TABLE List_UpgradeDrivetrain (Id INTEGER PRIMARY KEY, Ordinal INTEGER, DrivetrainID INTEGER, IsStock INTEGER);
    INSERT INTO List_UpgradeDrivetrain VALUES (1, 101, 501, 1);
    CREATE TABLE List_UpgradeDrivetrainTransmission (
      Id INTEGER PRIMARY KEY, DrivetrainID INTEGER, IsStock INTEGER, NumGears INTEGER, FinalDriveRatio REAL,
      GearRatio0 REAL, GearRatio1 REAL, GearRatio2 REAL, GearRatio3 REAL, GearRatio4 REAL, GearRatio5 REAL, GearRatio6 REAL
    );
    INSERT INTO List_UpgradeDrivetrainTransmission VALUES (1, 501, 1, 6, 4.40, -3.00, 3.23, 2.105, 1.458, 1.107, 0.848, 0.0);
  )SQL");

  shift::catalog::ForzaSqliteCatalog cat;
  std::string err;
  CHECK(cat.open_bytes(fh2_db, "", &err));
  CHECK(cat.schema_info().detected_profile == "fh2");

  // Normalized PI, CurbWeight, and 0-10 Autoshow ratings on CatalogCar.
  const auto* integra = cat.find_car(101);
  CHECK(integra != nullptr);
  CHECK(integra->performance_index == 589);
  CHECK(std::fabs(integra->curb_weight - 1197.03) < 0.05);
  CHECK(integra->has_ratings);
  CHECK(std::fabs(integra->ratings_0_10[0] - 5.4f) < 1e-4f);
  CHECK(std::fabs(integra->ratings_0_10[1] - 5.8f) < 1e-4f);
  CHECK(std::fabs(integra->ratings_0_10[2] - 5.2f) < 1e-4f);
  CHECK(std::fabs(integra->ratings_0_10[3] - 5.0f) < 1e-4f);
  CHECK(std::fabs(integra->ratings_0_10[4] - 5.5f) < 1e-4f);

  const auto* rally = cat.find_car(303);
  CHECK(rally != nullptr);
  CHECK(rally->performance_index == 680);  // already-integer PI preserved verbatim
  CHECK(std::fabs(rally->curb_weight - 1480.0) < 0.05);

  // Polymorphic query_car_physics via IRacingCatalog interface.
  const shift::catalog::IRacingCatalog& icat = cat;
  const auto p_fwd = icat.query_car_physics(101);
  CHECK(p_fwd.loaded_from_db);
  CHECK(p_fwd.car_id == 101);
  CHECK(p_fwd.drive_type == 0);  // 1 -> FWD
  CHECK(std::fabs(p_fwd.mass_kg - 1197.03) < 0.05);
  CHECK(std::fabs(p_fwd.weight_dist_front - 0.62) < 1e-4);
  CHECK(std::fabs(p_fwd.peak_power_kw - 145.399) < 0.05);
  CHECK(std::fabs(p_fwd.peak_torque_nm - 176.254) < 0.05);
  CHECK(std::fabs(p_fwd.redline_rpm - 8400.0) < 1.0);
  CHECK(std::fabs(p_fwd.rev_limit_rpm - 8750.0) < 1.0);
  CHECK(p_fwd.num_gears == 5);
  CHECK(p_fwd.gear_ratios.size() == 5);
  CHECK(std::fabs(p_fwd.final_drive - 4.40) < 1e-4);
  CHECK(std::fabs(p_fwd.gear_ratios[0] - 3.23) < 1e-4);
  CHECK(std::fabs(p_fwd.gear_ratios[4] - 0.848) < 1e-4);
  CHECK(std::fabs(p_fwd.drag_coeff - 0.32) < 0.02);
  CHECK(std::fabs(p_fwd.front_downforce_n - 4.0 * 9.80665) < 0.1);
  CHECK(std::fabs(p_fwd.rear_downforce_n - 8.0 * 9.80665) < 0.1);
  CHECK(std::fabs(p_fwd.offroad_power_scale - 0.86) < 1e-4);
  CHECK(std::fabs(p_fwd.offroad_front_grip_scale - 0.82) < 1e-4);
  CHECK(std::fabs(p_fwd.offroad_rear_grip_scale - 0.80) < 1e-4);

  // S2 RWD hypercar without transmission table row -> synthesized 7-speed ratios & higher grip.
  const auto p_rwd = icat.query_car_physics(202);
  CHECK(p_rwd.loaded_from_db);
  CHECK(p_rwd.drive_type == 1);  // 2 -> RWD
  CHECK(std::fabs(p_rwd.mass_kg - 1365.0) < 0.05);
  CHECK(std::fabs(p_rwd.peak_power_kw - 708.0) < 0.1);
  CHECK(std::fabs(p_rwd.peak_torque_nm - 900.0) < 0.1);
  CHECK(std::fabs(p_rwd.redline_rpm - 9000.0) < 1.0);
  CHECK(p_rwd.num_gears == 7 && p_rwd.gear_ratios.size() == 7);
  for (size_t i = 1; i < p_rwd.gear_ratios.size(); ++i) {
    CHECK(p_rwd.gear_ratios[i] < p_rwd.gear_ratios[i - 1]);
  }
  CHECK(p_rwd.tyre_grip_scale > p_fwd.tyre_grip_scale + 0.15);
  CHECK(p_rwd.tyre_grip_scale >= 0.94 && p_rwd.tyre_grip_scale <= 1.28);

  // AWD rally car: DriveTypeID 3 -> AWD (2), direct Cd drag, higher off-road grip.
  const auto p_awd = icat.query_car_physics(303);
  CHECK(p_awd.loaded_from_db);
  CHECK(p_awd.drive_type == 2);  // 3 -> AWD
  CHECK(std::fabs(p_awd.mass_kg - 1480.0) < 0.05);
  CHECK(std::fabs(p_awd.drag_coeff - 0.36) < 1e-4);
  CHECK(p_awd.offroad_front_grip_scale > p_rwd.offroad_front_grip_scale);
  CHECK(p_awd.num_gears == 6 && p_awd.gear_ratios.size() == 6);

  // Missing car ID returns loaded_from_db == false.
  CHECK(!icat.query_car_physics(99999).loaded_from_db);
}

void test_catalog_cylinders_aspiration_and_oem_paints() {
  // Synthetic FH2-shaped gamedb with List_Cylinders, List_Aspiration, and Combo_Colors.
  const auto fh2_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE RoadTrips (Id INTEGER PRIMARY KEY);
    CREATE TABLE Perks (Id INTEGER PRIMARY KEY);
    CREATE TABLE List_Cylinders (Id INTEGER PRIMARY KEY, NumCylinders INTEGER, DisplayName TEXT, IsRotary INTEGER);
    INSERT INTO List_Cylinders VALUES
      (1, 4, '4', 0),
      (2, 5, '5', 0),
      (3, 6, '6', 0),
      (4, 8, '8', 0),
      (5, 10, '10', 0),
      (6, 12, '12', 0),
      (7, 16, '16', 0),
      (8, 2, '2 Rotor', 1),
      (9, 3, '3 Rotor', 1),
      (10, 0, 'Electric', 0),
      (11, 3, '3', 0),
      (12, 4, '4 Rotor', 1);
    CREATE TABLE List_Aspiration (Id INTEGER PRIMARY KEY, Name TEXT);
    INSERT INTO List_Aspiration VALUES
      (1, 'Natural'),
      (2, 'Turbo'),
      (3, 'Twin Turbo'),
      (4, 'Quad Turbo'),
      (5, 'DSC'),
      (6, 'CSC'),
      (7, 'Both Turbo/SC'),
      (8, 'None');
    CREATE TABLE Data_Car (
      Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, MediaName TEXT,
      CylinderID INTEGER, AspirationTypeId INTEGER
    );
    INSERT INTO Data_Car VALUES
      (101, 2001, 1, 'Inline-4 NA', 'SYN_I4NA_01', 1, 1),
      (340, 1987, 2, 'Twin-Turbo V8 Hero', 'SYN_V8TT_87', 4, 3),
      (333, 2002, 2, 'NA V12 Supercar', 'SYN_V12NA_02', 6, 1),
      (404, 1997, 3, 'Rotary Coupe', 'SYN_ROT2_97', 8, 1),
      (505, 2013, 4, 'Supercharged V8', 'SYN_V8SC_13', 4, 5),
      (606, 2014, 5, 'Electric Roadster', 'SYN_EV_14', 10, 8);
    CREATE TABLE Combo_Colors (
      ID INTEGER PRIMARY KEY, Ordinal INTEGER, Sequence INTEGER, Metallic INTEGER, RGB INTEGER,
      BaseTexture TEXT, DamageTexture TEXT, ColorClassId INTEGER
    );
    INSERT INTO Combo_Colors VALUES
      (1, 340, 3, 1, 1056816, '', '', 1),
      (2, 340, 1, 0, 12582912, '', '', 1),
      (3, 340, 2, 1, 16766720, '', '', 1),
      (4, 340, 0, 0, NULL, 'livery.xds', '', 1),
      (5, 333, 1, 0, 12582912, '', '', 1),
      (6, 333, 2, 1, 0, '', '', 1);
  )SQL");

  shift::catalog::ForzaSqliteCatalog cat;
  std::string err;
  CHECK(cat.open_bytes(fh2_db, "", &err));
  const shift::catalog::IRacingCatalog& icat = cat;

  // 4N
  const auto* c_4n = icat.find_car(101);
  CHECK(c_4n != nullptr);
  CHECK(c_4n->cylinder_count == 4 && !c_4n->is_rotary && c_4n->aspiration_code == 'N');
  CHECK(!c_4n->has_oem_paint);
  CHECK(icat.query_car_oem_paints(101).empty());

  // 8T + 0x00C00000 Rosso Corsa hero paint (lowest non-null Sequence=1, non-metallic) + 3 swatches
  const auto* c_8t = icat.find_car(340);
  CHECK(c_8t != nullptr);
  CHECK(c_8t->cylinder_count == 8 && !c_8t->is_rotary && c_8t->aspiration_code == 'T');
  CHECK(c_8t->has_oem_paint);
  CHECK(!c_8t->oem_paint_metallic);
  CHECK(std::fabs(c_8t->oem_paint_rgb[0] - (192.0f / 255.0f)) < 1e-4f);
  CHECK(std::fabs(c_8t->oem_paint_rgb[1] - 0.0f) < 1e-4f);
  CHECK(std::fabs(c_8t->oem_paint_rgb[2] - 0.0f) < 1e-4f);

  const auto swatches_340 = icat.query_car_oem_paints(340);
  CHECK(swatches_340.size() == 3);
  if (swatches_340.size() == 3) {
    CHECK(swatches_340[0].sequence == 1 && !swatches_340[0].metallic);
    CHECK(std::fabs(swatches_340[0].rgb[0] - (192.0f / 255.0f)) < 1e-4f);
    CHECK(std::fabs(swatches_340[0].rgb[1] - 0.0f) < 1e-4f);
    CHECK(std::fabs(swatches_340[0].rgb[2] - 0.0f) < 1e-4f);

    CHECK(swatches_340[1].sequence == 2 && swatches_340[1].metallic);
    CHECK(std::fabs(swatches_340[1].rgb[0] - 1.0f) < 1e-4f);
    CHECK(std::fabs(swatches_340[1].rgb[1] - (215.0f / 255.0f)) < 1e-4f);
    CHECK(std::fabs(swatches_340[1].rgb[2] - 0.0f) < 1e-4f);

    CHECK(swatches_340[2].sequence == 3 && swatches_340[2].metallic);
    CHECK(std::fabs(swatches_340[2].rgb[0] - (16.0f / 255.0f)) < 1e-4f);
    CHECK(std::fabs(swatches_340[2].rgb[1] - (32.0f / 255.0f)) < 1e-4f);
    CHECK(std::fabs(swatches_340[2].rgb[2] - (48.0f / 255.0f)) < 1e-4f);
  }

  // 12N + 0x00C00000 hero paint + pure black (0x00000000) secondary swatch
  const auto* c_12n = icat.find_car(333);
  CHECK(c_12n != nullptr);
  CHECK(c_12n->cylinder_count == 12 && !c_12n->is_rotary && c_12n->aspiration_code == 'N');
  CHECK(c_12n->has_oem_paint && !c_12n->oem_paint_metallic);
  CHECK(std::fabs(c_12n->oem_paint_rgb[0] - (192.0f / 255.0f)) < 1e-4f);
  const auto swatches_333 = icat.query_car_oem_paints(333);
  CHECK(swatches_333.size() == 2);
  if (swatches_333.size() == 2) {
    CHECK(swatches_333[1].sequence == 2 && swatches_333[1].metallic);
    CHECK(swatches_333[1].rgb[0] == 0.0f && swatches_333[1].rgb[1] == 0.0f && swatches_333[1].rgb[2] == 0.0f);
  }

  // 2RN (2-rotor rotary, naturally aspirated), 8S (DSC supercharged), and 0N (electric)
  const auto* c_2rn = icat.find_car(404);
  CHECK(c_2rn != nullptr);
  CHECK(c_2rn->cylinder_count == 2 && c_2rn->is_rotary && c_2rn->aspiration_code == 'N');

  const auto* c_8s = icat.find_car(505);
  CHECK(c_8s != nullptr);
  CHECK(c_8s->cylinder_count == 8 && !c_8s->is_rotary && c_8s->aspiration_code == 'S');

  const auto* c_ev = icat.find_car(606);
  CHECK(c_ev != nullptr);
  CHECK(c_ev->cylinder_count == 0 && !c_ev->is_rotary && c_ev->aspiration_code == 'N');

  // Fallback mapping when List_Cylinders / List_Aspiration tables are absent.
  const auto fallback_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE Data_Car (
      Id INTEGER PRIMARY KEY, DisplayName TEXT, MediaName TEXT,
      CylinderID INTEGER, AspirationTypeId INTEGER
    );
    INSERT INTO Data_Car VALUES
      (1, 'FB 4N', 'SYN_FB4N', 1, 1),
      (2, 'FB 8T', 'SYN_FB8T', 4, 3),
      (3, 'FB 12N', 'SYN_FB12N', 6, 1),
      (4, 'FB 2RN', 'SYN_FB2RN', 8, 1),
      (5, 'FB 8S', 'SYN_FB8S', 4, 6),
      (6, 'FB 4RT', 'SYN_FB4RT', 12, 7);
  )SQL");
  shift::catalog::ForzaSqliteCatalog fb_cat;
  CHECK(fb_cat.open_bytes(fallback_db, "", &err));
  CHECK(fb_cat.find_car(1)->cylinder_count == 4 && !fb_cat.find_car(1)->is_rotary &&
        fb_cat.find_car(1)->aspiration_code == 'N');
  CHECK(fb_cat.find_car(2)->cylinder_count == 8 && !fb_cat.find_car(2)->is_rotary &&
        fb_cat.find_car(2)->aspiration_code == 'T');
  CHECK(fb_cat.find_car(3)->cylinder_count == 12 && !fb_cat.find_car(3)->is_rotary &&
        fb_cat.find_car(3)->aspiration_code == 'N');
  CHECK(fb_cat.find_car(4)->cylinder_count == 2 && fb_cat.find_car(4)->is_rotary &&
        fb_cat.find_car(4)->aspiration_code == 'N');
  CHECK(fb_cat.find_car(5)->cylinder_count == 8 && !fb_cat.find_car(5)->is_rotary &&
        fb_cat.find_car(5)->aspiration_code == 'S');
  CHECK(fb_cat.find_car(6)->cylinder_count == 4 && fb_cat.find_car(6)->is_rotary &&
        fb_cat.find_car(6)->aspiration_code == 'T');
  CHECK(fb_cat.query_car_oem_paints(1).empty());
}

void test_pillar1_carbin_fev_xma_mlp_saves_mods() {
  // 1. ARCH-12: Synthetic FM3 carbin (part_marker == 2, 16-byte FLOAT16_4 vertices).
  {
    std::vector<uint8_t> b;
    auto push_u8 = [&](uint8_t v) { b.push_back(v); };
    auto push_be16 = [&](uint16_t v) {
      b.push_back(uint8_t(v >> 8));
      b.push_back(uint8_t(v & 0xFFu));
    };
    auto push_be32 = [&](uint32_t v) {
      b.push_back(uint8_t(v >> 24));
      b.push_back(uint8_t(v >> 16));
      b.push_back(uint8_t(v >> 8));
      b.push_back(uint8_t(v & 0xFFu));
    };
    auto push_bef32 = [&](float f) {
      uint32_t u = 0;
      std::memcpy(&u, &f, 4);
      push_be32(u);
    };
    // Header: kind=1, 0x0D, 0x0B + draw-list block (4, 4, lods=1, trans=0, opaque=1 [0x00000000], 1).
    push_be32(1);
    push_be32(0x0D);
    push_be32(0x0B);
    push_be32(4);
    push_be32(4);
    push_be32(1);  // 1 lod
    push_be32(0);  // transparent list 0 count
    push_be32(1);  // opaque list 0 count
    push_be32(0);  // part 0 sub 0
    push_be32(1);  // draw list sentinel
    push_be32(1);  // 1 part
    // FM3 Part (marker 2)
    push_be32(2);
    for (float f : {0.0f, 0.0f, 0.0f, -1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f}) push_bef32(f);
    for (int i = 0; i < 28; ++i) push_u8(0);  // unknown1
    push_be32(0);                              // 0 records
    push_be32(1);                              // unknown2
    push_be32(0);                              // 0 shorts
    for (int i = 0; i < 5; ++i) push_u8(0);    // fm3 unknown3 (5B)
    const std::string pname = "rotorLF";
    push_be32(uint32_t(pname.size()));
    b.insert(b.end(), pname.begin(), pname.end());
    push_be32(2);  // version=2
    // lod_pool: empty
    push_be32(0);
    push_be32(0);
    push_be32(1);  // unknown4
    push_be32(1);  // 1 subsection
    // FM3 subsection
    push_be32(2);  // sub_ver
    for (int i = 0; i < 5; ++i) push_u8(0);
    const std::string mat = "rotor";
    push_be32(uint32_t(mat.size()));
    b.insert(b.end(), mat.begin(), mat.end());
    push_be32(0);  // lod 0
    push_be32(4);  // TriangleList
    for (int i = 0; i < 60; ++i) push_u8(0);
    push_be32(3);  // 3 indices
    push_be32(2);  // u16
    push_be16(0);
    push_be16(1);
    push_be16(2);
    push_be32(0);  // end
    push_be32(2);  // unknown5
    // lod0_pool: 3 vertices x 16 bytes (FLOAT16_4: dir=(1,0,0), len=0.5 (0x3800); uv=(0.5,0.5); norm=0x000001FF)
    push_be32(3);
    push_be32(16);
    for (int vi = 0; vi < 3; ++vi) {
      push_be16(0x3C00);  // +1.0
      push_be16(0x0000);
      push_be16(0x0000);
      push_be16(0x3800);  // 0.5 m
      push_be16(0x3800);  // u=0.5
      push_be16(0x3800);  // v=0.5
      push_be32(0x000001FFu);
    }
    // 24-byte footer
    for (uint32_t w : {1u, 0u, 1u, 0u, 1u, 0u}) push_be32(w);

    fh1::Carbin parsed;
    std::string cerr;
    CHECK(fh1::parse_carbin(b, parsed, &cerr));
    CHECK(parsed.format_version == 2);
    CHECK(parsed.parts.size() == 1 && parsed.parts[0].name == "rotorLF");
    CHECK(parsed.parts[0].lod0_pool.vertices.size() == 3);
    CHECK(fh1::carbin_bad_indices(parsed) == 0);
    const auto p0 = fh1::carbin_position(parsed.parts[0], parsed.parts[0].lod0_pool.vertices[0]);
    CHECK(p0[0] > 0.45f && p0[0] < 0.55f);
  }

  // 2. ARCH-29 & ARCH-30: FEV1 IAudioEventBank seam + RIFF/WAVE 0x0165 XMA header parsing.
  {
    audio::FevProject proj;
    proj.version = 0x00350000u;
    proj.name = "tires";
    audio::FevWavebank wb;
    wb.name = "tires_bank";
    proj.wavebanks.push_back(wb);
    audio::FevEvent ev;
    ev.path = "tires/skid/asphalt";
    ev.name = "asphalt";
    proj.events.push_back(ev);
    audio::FevAudioEventBank bank(std::move(proj));
    const audio::IAudioEventBank& ibank = bank;
    CHECK(ibank.bank_name() == "tires" && ibank.format_version() == 0x00350000u);
    CHECK(ibank.event_count() == 1 && ibank.has_event("skid/asphalt"));
    CHECK(ibank.wavebank_names().size() == 1 && ibank.wavebank_names()[0] == "tires_bank");

    // Synthetic RIFF/WAVE 0x0165 XMA header (32-byte fmt + 2048-byte data chunk).
    std::vector<uint8_t> wav;
    auto push_str = [&](const char* s) { wav.insert(wav.end(), s, s + 4); };
    auto push_le16 = [&](uint16_t v) {
      wav.push_back(uint8_t(v & 0xFFu));
      wav.push_back(uint8_t(v >> 8));
    };
    auto push_le32 = [&](uint32_t v) {
      for (int k = 0; k < 4; ++k) wav.push_back(uint8_t((v >> (8 * k)) & 0xFFu));
    };
    push_str("RIFF");
    push_le32(4 + 8 + 32 + 8 + 2048);
    push_str("WAVE");
    push_str("fmt ");
    push_le32(32);
    push_le16(0x0165u);  // WAVE_FORMAT_XMA
    push_le16(16);       // bits
    push_le16(0);        // encode_options
    push_le16(0);        // largest_skip
    push_le16(1);        // num_streams
    wav.push_back(0);    // loop_count
    wav.push_back(2);    // version
    // 20-byte XMASTREAMFORMAT
    push_le32(16000);    // bytes/sec
    push_le32(32000);    // sample rate = 32 kHz
    push_le32(0);        // loop_start
    push_le32(0);        // loop_end
    wav.push_back(0);    // subframe_data
    wav.push_back(2);    // channels = 2
    push_le16(0x0003u);  // channel mask
    push_str("data");
    push_le32(2048);
    wav.resize(wav.size() + 2048, 0);

    audio::RiffXmaInfo xinfo;
    std::string xerr;
    CHECK(audio::parse_riff_xma_header(wav, xinfo, &xerr));
    CHECK(xinfo.format_tag == 0x0165u && xinfo.channels == 2 && xinfo.sample_rate == 32000 && xinfo.data_size == 2048);
  }

  // 3. ARCH-21: Synthetic MLPDataStart .geo / .seg / .pit + unified IRacingLineProvider.
  {
    auto build_mlp = [](const std::vector<std::pair<std::string, std::vector<uint8_t>>>& entries) {
      // Reserve header space, compute exact offsets, pack big-endian payload.
      std::string hdr = "MLPDataStart:\n";
      std::vector<size_t> sizes;
      for (const auto& [decl, payload] : entries) {
        hdr += decl + ":      000000\n";
        sizes.push_back(payload.size());
      }
      size_t cur = hdr.size();
      std::string final_hdr = "MLPDataStart:\n";
      for (size_t i = 0; i < entries.size(); ++i) {
        final_hdr += entries[i].first + ":" + std::to_string(cur) + "\n";
        cur += sizes[i];
      }
      // Pad final_hdr to exact original hdr.size() so offsets stay exact.
      while (final_hdr.size() < hdr.size()) final_hdr.push_back(' ');
      std::vector<uint8_t> out(final_hdr.begin(), final_hdr.end());
      for (const auto& [_, payload] : entries) out.insert(out.end(), payload.begin(), payload.end());
      return out;
    };
    auto be_f32s = [](std::initializer_list<float> vals) {
      std::vector<uint8_t> b;
      for (float f : vals) {
        uint32_t u = 0;
        std::memcpy(&u, &f, 4);
        b.push_back(uint8_t(u >> 24));
        b.push_back(uint8_t(u >> 16));
        b.push_back(uint8_t(u >> 8));
        b.push_back(uint8_t(u & 0xFFu));
      }
      return b;
    };
    auto be_i32s = [](std::initializer_list<int32_t> vals) {
      std::vector<uint8_t> b;
      for (int32_t v : vals) {
        const uint32_t u = static_cast<uint32_t>(v);
        b.push_back(uint8_t(u >> 24));
        b.push_back(uint8_t(u >> 16));
        b.push_back(uint8_t(u >> 8));
        b.push_back(uint8_t(u & 0xFFu));
      }
      return b;
    };
    const auto geo_bytes = build_mlp({
        {"fWaypointX:float:4:1", be_f32s({0.0f, 100.0f, 100.0f, 0.0f})},
        {"fWaypointY:float:4:1", be_f32s({0.0f, 0.0f, 100.0f, 100.0f})},
        {"fWaypointZ:float:4:1", be_f32s({0.0f, 0.0f, 0.0f, 0.0f})},
        {"fLeftWallChi:float:4:1", be_f32s({-6.0f, -6.0f, -6.0f, -6.0f})},
        {"fRightWallChi:float:4:1", be_f32s({6.0f, 6.0f, 6.0f, 6.0f})},
        {"fChiOptimal:float:4:1", be_f32s({1.5f, 0.0f, -1.5f, 0.0f})},
    });
    const auto seg_bytes = build_mlp({
        {"iStart:int32:2:1", be_i32s({0, 2})},
        {"iApex:int32:2:1", be_i32s({1, 3})},
        {"iEnd:int32:2:1", be_i32s({2, 3})},
    });
    const auto pit_bytes = build_mlp({
        {"pitin:float:3:2", be_f32s({10.0f, 20.0f, 0.0f, 0.0f, 5.0f, 15.0f})},
        {"pitout:float:3:2", be_f32s({30.0f, 40.0f, 0.0f, 0.0f, 15.0f, 5.0f})},
    });

    race::MlpCircuitData circuit;
    std::string merr;
    CHECK(race::parse_mlp_geo(geo_bytes, circuit, &merr));
    CHECK(race::parse_mlp_seg(seg_bytes, circuit.sectors, &merr));
    CHECK(race::parse_mlp_pit(pit_bytes, circuit.pit_lane, &merr));
    race::MlpRacingLineProvider prov(std::move(circuit));
    const race::IRacingLineProvider& iprov = prov;
    CHECK(iprov.format_name() == "MLPDataStart");
    CHECK(iprov.ai_line().points.size() == 4);
    CHECK(iprov.sectors().size() == 2 && iprov.sectors()[0].apex_index == 1);
    CHECK(iprov.pit_lane() != nullptr && iprov.pit_lane()->pit_in.size() == 2);
    CHECK(iprov.lap_length_m() > 250.0);
  }

  // 4. ARCH-38 & ARCH-39: Title-scoped profile saves + game_id mod filtering.
  {
    TempDir tmp("pillar1_saves_mods");
    fs::create_directories(tmp.path / "drive");
    const auto fh1_save = profile::profiles::resolve_title_save_paths(tmp.path, "fh1", true);
    CHECK(fh1_save.using_legacy_fh1 && fh1_save.default_save_dir == tmp.path / "drive");
    const auto fm3_save = profile::profiles::resolve_title_save_paths(tmp.path, "fm3", true);
    CHECK(!fm3_save.using_legacy_fh1 && fm3_save.default_save_dir == tmp.path / "games" / "fm3" / "saves" / "default");

    cars::modmgr::ModInfo m_fh1, m_fm3, m_any;
    m_fh1.name = "legacy_fh1";
    CHECK(cars::modmgr::parse_manifest_toml("name = \"legacy_fh1\"\ntitle = \"Legacy FH1\"\n", m_fh1.manifest));
    m_fm3.name = "fm3_pack";
    CHECK(cars::modmgr::parse_manifest_toml("name = \"fm3_pack\"\ngame_id = \"fm3\"\n", m_fm3.manifest));
    m_any.name = "shared_hud";
    CHECK(cars::modmgr::parse_manifest_toml("name = \"shared_hud\"\ngame_id = \"any\"\n", m_any.manifest));

    std::vector<cars::modmgr::ModInfo> mods{m_fh1, m_fm3, m_any};
    cars::modmgr::Config cfg;
    const auto r_fh1 = cars::modmgr::resolve(mods, cfg, cars::modmgr::GameBuild::kAny, "fh1");
    CHECK(r_fh1.active.size() == 2);  // legacy_fh1 + shared_hud (fm3_pack excluded)
    const auto r_fm3 = cars::modmgr::resolve(mods, cfg, cars::modmgr::GameBuild::kAny, "fm3");
    CHECK(r_fm3.active.size() == 2);  // fm3_pack + shared_hud (legacy_fh1 excluded)
    const auto r_fh2 = cars::modmgr::resolve(mods, cfg, cars::modmgr::GameBuild::kAny, "fh2");
    CHECK(r_fh2.active.size() == 1);  // only shared_hud active on fh2
  }
}

std::vector<uint8_t> make_synthetic_monolithic_col(float y_height, uint8_t surface_id) {
  auto put_be32 = [](std::vector<uint8_t>& buf, size_t off, uint32_t v) {
    buf[off + 0] = uint8_t((v >> 24) & 0xFF);
    buf[off + 1] = uint8_t((v >> 16) & 0xFF);
    buf[off + 2] = uint8_t((v >> 8) & 0xFF);
    buf[off + 3] = uint8_t(v & 0xFF);
  };
  auto put_bef32 = [&](std::vector<uint8_t>& buf, size_t off, float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    put_be32(buf, off, u);
  };

  // Header (84 bytes) + 1 record (24 bytes) = 108 bytes, padded to 128; tile at offset 128.
  // Tile: 68B header + 4 vertices * 32B (at off 68..196) + 2 triangles * 32B (at off 196..260).
  const uint32_t tile_off = 128;
  const uint32_t v_off = 68;
  const uint32_t t_off = v_off + 4 * 32;
  const uint32_t tile_size = t_off + 2 * 32;
  std::vector<uint8_t> col(tile_off + tile_size, 0);

  put_be32(col, 0, 1);         // width = 1
  put_be32(col, 4, 1);         // height = 1
  put_bef32(col, 8, -100.0f);  // x0
  put_bef32(col, 12, -100.0f); // z0
  put_bef32(col, 52, 200.0f);  // cell_size
  put_be32(col, 76, 1);        // count = 1
  put_be32(col, 80, 84);       // table offset = 84

  // Record 0 at offset 84 (24 bytes).
  put_be32(col, 84, tile_off);
  put_be32(col, 88, 1001);
  put_be32(col, 92, 0);
  put_be32(col, 96, tile_off);
  put_be32(col, 100, tile_size);

  // Tile header at tile_off.
  put_be32(col, tile_off + 0, 4);     // vertex_count
  put_be32(col, tile_off + 4, 2);     // triangle_count
  put_be32(col, tile_off + 8, v_off);
  put_be32(col, tile_off + 12, t_off);
  put_be32(col, tile_off + 16, 1);    // grid_x
  put_be32(col, tile_off + 20, 1);    // grid_z

  const float verts[4][3] = {
      {-80.0f, y_height, -80.0f},
      {80.0f, y_height, -80.0f},
      {80.0f, y_height, 80.0f},
      {-80.0f, y_height, 80.0f},
  };
  for (uint32_t i = 0; i < 4; ++i) {
    const size_t base = tile_off + v_off + i * 32;
    put_bef32(col, base + 0, verts[i][0]);
    put_bef32(col, base + 4, verts[i][1]);
    put_bef32(col, base + 8, verts[i][2]);
  }
  const uint32_t tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
  for (uint32_t i = 0; i < 2; ++i) {
    const size_t base = tile_off + t_off + i * 32;
    col[base + 0] = 0;
    col[base + 1] = surface_id;
    put_be32(col, base + 4, v_off + tris[i][0] * 32);
    put_be32(col, base + 8, v_off + tris[i][1] * 32);
    put_be32(col, base + 12, v_off + tris[i][2] * 32);
    put_bef32(col, base + 16, 0.0f);
    put_bef32(col, base + 20, 1.0f);
    put_bef32(col, base + 24, 0.0f);
  }
  return col;
}

std::vector<uint8_t> make_synthetic_fm3_rmb() {
  std::vector<uint8_t> out;
  auto push_be32 = [&](uint32_t v) {
    out.push_back(uint8_t((v >> 24) & 0xFF));
    out.push_back(uint8_t((v >> 16) & 0xFF));
    out.push_back(uint8_t((v >> 8) & 0xFF));
    out.push_back(uint8_t(v & 0xFF));
  };
  auto push_be16 = [&](uint16_t v) {
    out.push_back(uint8_t((v >> 8) & 0xFF));
    out.push_back(uint8_t(v & 0xFF));
  };
  auto push_bef32 = [&](float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    push_be32(u);
  };
  auto push_str = [&](std::string_view s) {
    push_be32(uint32_t(s.size()));
    for (char c : s) out.push_back(uint8_t(c));
  };

  push_be32(4);          // FM3 model kind == 4
  for (int i = 0; i < 8; ++i) push_bef32(0.0f);   // box_min (vec3+pad) + box_max (vec3+pad)
  for (int i = 0; i < 16; ++i) push_bef32(0.0f);  // 4x4 matrix
  push_be32(4); push_be32(4); push_be32(0); push_be32(1);  // header_words[4]
  push_be32(1);          // 1 object
  push_be32(1);          // object tag == 1
  for (int i = 0; i < 12; ++i) push_bef32(0.0f);  // centre, -half, +half (3 * vec3_pad)
  push_be32(1);          // object count word == 1
  push_str("road_seg0"); // object name
  push_be32(3);          // vertex_format
  push_be32(3);          // 3 vertices
  push_be32(12);         // stride = 12 (FM3 kind 4 omits trailing zero word)
  // 3 vertices (3 * 12 bytes)
  push_bef32(0.0f); push_bef32(0.0f); push_bef32(0.0f);
  push_bef32(4.0f); push_bef32(0.0f); push_bef32(0.0f);
  push_bef32(0.0f); push_bef32(0.0f); push_bef32(4.0f);
  push_be32(1);          // word after vertices == 1
  push_be32(1);          // 1 submesh
  push_be32(1);          // submesh tag == 1
  push_be32(2);          // submesh tag word 2 == 2
  push_str("asphalt_mat");
  push_be32(0);          // submesh header word 0 == 0
  push_be32(uint32_t(fh1::RmbPrimitive::kTriangleList));
  push_be32(0);          // material_index
  push_be32(1);          // submesh header word 3 == 1
  for (int i = 0; i < 4; ++i) push_be32(0);       // 16B reserved
  for (int i = 0; i < 4; ++i) push_bef32(1.0f);   // colour[4]
  for (int i = 0; i < 4; ++i) push_bef32(0.0f);   // sphere[4]
  push_be32(3);          // FM3 submesh version word (3; omits trailing zero word before count)
  push_be32(3);          // index_count
  push_be32(2);          // index_size = 2 bytes
  push_be16(0); push_be16(1); push_be16(2);
  push_be32(0);          // trailer
  return out;
}

void test_pillar3_world_backends_and_cartridges() {
  // 1. Registry + playable cartridges for FH1, FH2, FM3 (FM4 remains descriptor-only).
  {
    shift::TitleRegistry reg;
    shift::games::fh1::register_all_builtin_games(reg);
    shift::games::fh2::register_fh2_module(reg);
    shift::games::fm3::register_fm3_module(reg);
    CHECK(reg.find("fh1") && reg.find("fh1")->playable_runtime_ready());
    CHECK(reg.find("fh2") && reg.find("fh2")->playable_runtime_ready());
    CHECK(reg.find("fm3") && reg.find("fm3")->playable_runtime_ready());
    CHECK(reg.find("fm4") && !reg.find("fm4")->playable_runtime_ready());
  }

  // 2. Monolithic FM3 .col parser + BVH8 MeshCollisionWorld + FM3 kind==4 .rmb.bin + TrackSettings.xml.
  {
    const auto col_bytes = make_synthetic_monolithic_col(12.5f, 3u);
    fh1::ColIndex idx;
    std::vector<fh1::FizTile> tiles;
    std::string err;
    CHECK(fh1::parse_monolithic_col(col_bytes, idx, tiles, &err));
    CHECK(tiles.size() == 1 && tiles[0].vertices.size() == 4 && tiles[0].triangles.size() == 2);

    world::MeshCollisionWorld cw;
    cw.build_from_tiles(tiles);
    CHECK(cw.triangle_count() == 2);
    double y = 0.0;
    int surf = -1;
    CHECK(cw.sample_height(0.0, 0.0, y, &surf));
    CHECK(std::fabs(y - 12.5) < 1e-3 && surf == 3);

    const auto rmb_bytes = make_synthetic_fm3_rmb();
    fh1::RenderModel rmb;
    CHECK(fh1::parse_render_model(rmb_bytes, rmb, &err));
    CHECK(rmb.kind == 4 && rmb.objects.size() == 1);
    if (rmb.objects.size() == 1) {
      CHECK(rmb.objects[0].vertex_count == 3);
      CHECK(rmb.objects[0].submeshes.size() == 1 && rmb.objects[0].submeshes[0].material == "asphalt_mat");
    }

    world::CircuitTrackLighting lit;
    const char* xml =
        "<TrackSettings>"
        "<SkyboxHeightOffset value=\"-15.0\"/>"
        "<LightAmbient r=\"0.20\" g=\"0.22\" b=\"0.25\"/>"
        "<SHLighting SHTopRed=\"0.5\" SHTopGreen=\"0.6\" SHTopBlue=\"0.8\" "
        "SHBottomRed=\"0.1\" SHBottomGreen=\"0.1\" SHBottomBlue=\"0.1\" "
        "SHDirRed=\"1.0\" SHDirGreen=\"0.9\" SHDirBlue=\"0.8\"/>"
        "</TrackSettings>";
    CHECK(world::parse_track_settings_xml(xml, lit));
    CHECK(lit.parsed && std::fabs(lit.skybox_height_offset + 15.0f) < 1e-4f);
    CHECK(std::fabs(lit.sh_dir_rgb[0] - 1.0f) < 1e-4f);
  }

  // 3. Synthetic FM3 CircuitTrackBackend + drive::Vehicle physics step on monolithic .col ground.
  {
    TempDir tmp("pillar3_fm3_circuit");
    const fs::path track_dir = tmp.path / "Media" / "Tracks" / "TestCircuit";
    fs::create_directories(track_dir / "ribbon_00");
    {
      const auto col = make_synthetic_monolithic_col(5.0f, 0u);
      std::ofstream f(track_dir / "ribbon_00" / "testcircuit_track_00.col", std::ios::binary);
      f.write(reinterpret_cast<const char*>(col.data()), std::streamsize(col.size()));
    }
    {
      uint8_t fpvs[8] = {'F', 'P', 'V', 'S', 0, 0, 0, 0x18};
      std::ofstream f(track_dir / "ribbon_00" / "testcircuit_00.pvs", std::ios::binary);
      f.write(reinterpret_cast<const char*>(fpvs), 8);
    }
    write_text(track_dir / "TrackSettings.xml",
               "<TrackSettings><LightAmbient r=\"0.3\" g=\"0.3\" b=\"0.3\"/></TrackSettings>");

    shift::games::fm3::Fm3GameModule fm3;
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    CHECK(fm3.mount_content(vfs, tmp.path, nullptr, nullptr, &err));

    world::CircuitTrackBackend ct;
    CHECK(ct.open_from_vfs(vfs, fm3.circuit_manifest("TestCircuit", "ribbon_00"), 16, &err));
    CHECK(ct.loaded() && ct.fpvs_version() == 0x18u && ct.col_tile_count() == 1 && ct.lighting().parsed);

    drive::CarParams cp{};
    const double wr = 0.32;
    cp.wheel_centres = {drive::Vec3{-0.78, wr, 1.30}, drive::Vec3{0.78, wr, 1.30}, drive::Vec3{-0.79, wr, -1.25},
                        drive::Vec3{0.79, wr, -1.25}};
    cp.tyre_radius = {wr, wr, wr, wr};
    cp.centre_of_mass = {0.0, 0.5, 0.05};
    drive::Vehicle veh(cp);
    veh.reset({0.0, 5.15, 0.0}, 0.0);
    veh.settle_on_ground(*ct.collision().ground());
    drive::Input in{};
    in.throttle = 1.0;
    for (int i = 0; i < 120; ++i) veh.step(in, *ct.collision().ground());
    int grounded = 0;
    for (const auto& w : veh.wheels()) {
      if (w.contact) ++grounded;
    }
    CHECK(grounded == 4);
    CHECK(veh.speed() > 2.0);
  }

  // 4. ARCH-23 ISkyLightingModel (BakedTrack, Dynamic24h, MultiTodIbl) & ARCH-24 MaterialProfile.
  {
    world::CircuitTrackLighting ctl;
    ctl.parsed = true;
    ctl.ambient_rgb = {0.22f, 0.24f, 0.28f};
    ctl.sh_top_rgb = {0.48f, 0.56f, 0.72f};
    ctl.sh_dir_rgb = {1.0f, 0.94f, 0.82f};
    auto fm3_sky = world::create_sky_lighting_model("fm3", &ctl);
    CHECK(fm3_sky && fm3_sky->kind() == world::SkyLightingKind::kBakedTrack);
    const auto fm3_s = fm3_sky->evaluate(12.0f);
    CHECK(fm3_s.sky_top_rgb[2] > fm3_s.sky_top_rgb[0]);

    auto fh2_sky = world::create_sky_lighting_model("fh2");
    CHECK(fh2_sky && fh2_sky->kind() == world::SkyLightingKind::kDynamic24h);
    const auto noon = fh2_sky->evaluate(13.0f);
    const auto night = fh2_sky->evaluate(2.0f);
    CHECK(noon.sky_top_rgb[2] > night.sky_top_rgb[2] * 3.0f);
    CHECK(noon.sun_direction[1] > night.sun_direction[1]);

    auto fm4_sky = world::create_sky_lighting_model("fm4", nullptr, world::IblTodPreset::kDusk);
    CHECK(fm4_sky && fm4_sky->kind() == world::SkyLightingKind::kMultiTodIbl);
    const auto dusk = fm4_sky->evaluate(18.0f);
    CHECK(dusk.sky_horizon_rgb[0] > dusk.sky_horizon_rgb[2]);

    const auto mp_fh1 = world::material_profile_for_game("fh1");
    const auto mp_fh2 = world::material_profile_for_game("fh2");
    const auto mp_fm3 = world::material_profile_for_game("fm3");
    const auto mp_fm4 = world::material_profile_for_game("fm4");
    CHECK(mp_fh1.game_id == "fh1" && mp_fh2.game_id == "fh2" && mp_fm3.game_id == "fm3" && mp_fm4.game_id == "fm4");
    CHECK(mp_fm3.brake_rotor_glow_scale > mp_fh2.brake_rotor_glow_scale);
    CHECK(mp_fm3.track_rubber_groove_darkening > mp_fh2.track_rubber_groove_darkening);
  }
}

void test_pillar2_motorsport_physics_tuning_ai_pits() {
  // 1. ARCH-13 HandlingPolicy presets.
  {
    const auto p_fh1 = drive::handling_policy_for_game("fh1");
    const auto p_fm3 = drive::handling_policy_for_game("fm3");
    const auto p_fm4 = drive::handling_policy_for_game("fm4");
    const auto p_arc = drive::handling_policy_for_game("demo_arcade");
    CHECK(p_fh1.kind == drive::HandlingPolicyKind::kForzaHorizon && !p_fh1.enable_thermal_wear);
    CHECK(p_fm3.kind == drive::HandlingPolicyKind::kMotorsport360Hz && p_fm3.enable_thermal_wear && p_fm3.enable_fuel_mass);
    CHECK(p_fm4.kind == drive::HandlingPolicyKind::kMotorsportPirelli && p_fm4.substep_hz == 360.0);
    CHECK(p_arc.kind == drive::HandlingPolicyKind::kArcadeSimcade && p_arc.boost_torque_mult > 1.2);
  }

  auto make_car = []() {
    drive::CarParams cp{};
    const double r = 0.33;
    cp.wheel_centres = {drive::Vec3{-0.78, r, 1.30}, drive::Vec3{0.78, r, 1.30}, drive::Vec3{-0.79, r, -1.25},
                        drive::Vec3{0.79, r, -1.25}};
    cp.tyre_radius = {r, r, r, r};
    cp.centre_of_mass = {0.0, 0.48, 0.04};
    cp.physics_hz = 360.0;
    return cp;
  };

  // 2. ARCH-36 MotorsportTuning round-trip + measurable acceleration sensitivity (short vs tall final drive).
  {
    drive::MotorsportTuning t{};
    t.tyre_psi_front = 28.5;
    t.final_drive = 4.60;
    t.camber_front_deg = -2.8;
    t.downforce_rear_n = 1200.0;
    t.brake_balance_front = 0.62;
    const std::string saved = drive::serialize_tuning(t);
    drive::MotorsportTuning loaded{};
    CHECK(drive::parse_tuning(saved, loaded));
    CHECK(std::fabs(loaded.final_drive - 4.60) < 1e-3);
    CHECK(std::fabs(loaded.camber_front_deg + 2.8) < 1e-2);
    CHECK(std::fabs(loaded.downforce_rear_n - 1200.0) < 1.0);

    drive::CarParams p_short = make_car();
    drive::CarParams p_tall = make_car();
    drive::MotorsportTuning t_short = t;
    t_short.final_drive = 5.80;
    drive::MotorsportTuning t_tall = t;
    t_tall.final_drive = 2.40;
    drive::apply_tuning_to_car_params(t_short, p_short);
    drive::apply_tuning_to_car_params(t_tall, p_tall);
    CHECK(p_short.final_drive > p_tall.final_drive);

    drive::FlatGround flat(0.0);
    drive::Vehicle v_short(p_short), v_tall(p_tall);
    // Start rolling at 38 m/s: short 5.80 gearing accelerates harder initially or hits rev ceiling earlier.
    v_short.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 38.0);
    v_tall.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 38.0);
    drive::Input wot{};
    wot.throttle = 1.0;
    for (int i = 0; i < 480; ++i) {
      v_short.step(wot, flat);
      v_tall.step(wot, flat);
    }
    if (std::fabs(v_tall.speed() - v_short.speed()) <= 0.5 && std::fabs(v_tall.rpm() - v_short.rpm()) <= 200.0) {
      std::printf("DEBUG short=(v=%.2f rpm=%.0f g=%d) tall=(v=%.2f rpm=%.0f g=%d)\n",
                  v_short.speed(), v_short.rpm(), v_short.gear(), v_tall.speed(), v_tall.rpm(), v_tall.gear());
    }
    CHECK(std::fabs(v_tall.speed() - v_short.speed()) > 0.5 || std::fabs(v_tall.rpm() - v_short.rpm()) > 200.0);
  }

  // 3. ARCH-14 360 Hz Consumables (3-zone tyre heat, PSI expansion, wear, fuel burn, brake heat, pit service).
  {
    drive::CarParams cp = make_car();
    drive::MotorsportTuning tune{};
    tune.camber_front_deg = -3.0;
    drive::apply_tuning_to_car_params(tune, cp);
    const auto policy = drive::handling_policy_for_game("fm3");

    drive::Vehicle v(cp);
    v.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 45.0);
    drive::ConsumablesState cons{};
    drive::init_consumables(cons, cp, tune, 50.0);
    const double init_fuel = cons.fuel_liters;
    const double init_mass = cons.current_mass_kg;
    drive::FlatGround flat(0.0);

    // Corner at speed for 1.5s to heat 3-zone tread unevenly, then heavy threshold brake from high speed.
    for (int i = 0; i < 360; ++i) {
      drive::Input in{};
      in.throttle = (i < 180) ? 1.0 : 0.0;
      in.brake = (i >= 180) ? 0.95 : 0.0;
      in.steer = (i < 180) ? 0.22 : 0.0;
      v.step(in, flat);
      drive::step_consumables(cons, v, tune, policy, drive::Vehicle::kStep);
    }
    CHECK(cons.fuel_liters < init_fuel);
    CHECK(cons.current_mass_kg < init_mass);
    CHECK(cons.max_tyre_wear() > 0.0);
    CHECK(std::fabs(cons.tyres[0].temp_inner_c - cons.tyres[0].temp_outer_c) > 0.2);
    CHECK(cons.tyres[0].brake_temp_c > 120.0);
    CHECK(cons.tyres[0].pressure_psi > tune.tyre_psi_front);

    cons.damage.engine = 0.4;
    drive::service_pit_stop(cons, tune, true, true, true);
    CHECK(cons.max_tyre_wear() == 0.0);
    CHECK(std::fabs(cons.fuel_liters - 50.0) < 1e-6);
    CHECK(cons.damage.engine == 0.0);
  }

  // 4. ARCH-15, ARCH-34, ARCH-35: 16-car contact pack + drafting + RaceDirector + UnifiedSplineAiBrain + PitStopController.
  {
    // Build a smooth synthetic closed oval (radius 120 m, 120 points).
    race::AiLineFile oval{};
    oval.version = 1;
    oval.closed = true;
    constexpr int kPts = 120;
    for (int i = 0; i < kPts; ++i) {
      const double a = double(i) / double(kPts) * 2.0 * 3.14159265358979323846;
      const double nx = std::cos(a);
      const double nz = std::sin(a);
      race::AiLinePoint pt{};
      pt.x = float(nx * 120.0);
      pt.y = 0.0f;
      pt.z = float(nz * 120.0);
      pt.lx = float(-nx * 8.0);  // inward radial left vector (half-width 8 m)
      pt.ly = 0.0f;
      pt.lz = float(-nz * 8.0);
      pt.offset = 0.0f;
      oval.points.push_back(pt);
    }
    race::OwtRacingLineProvider provider(oval);
    race::RaceDirector dir;
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kCircuitRace;
    rcfg.total_laps = 2;
    constexpr size_t kPack = 16;
    dir.configure(provider, rcfg, kPack);
    const auto grid = dir.build_starting_grid(kPack, 7.0, 2.0);
    CHECK(grid.size() == kPack);

    drive::CarParams cp = make_car();
    drive::FlatGround flat(0.0);
    std::vector<std::unique_ptr<drive::Vehicle>> fleet;
    std::vector<drive::ConsumablesState> cons(kPack);
    std::vector<std::unique_ptr<race::UnifiedSplineAiBrain>> brains;
    drive::MotorsportTuning tune{};
    for (size_t i = 0; i < kPack; ++i) {
      auto v = std::make_unique<drive::Vehicle>(cp);
      v->reset({grid[i].x, 0.15, grid[i].z}, grid[i].heading_rad);
      v->settle_on_ground(flat);
      drive::init_consumables(cons[i], cp, tune, 50.0);
      fleet.push_back(std::move(v));
      brains.push_back(std::make_unique<race::UnifiedSplineAiBrain>(provider, race::AiDriverProfile{0.85, 0.5, 0.0}));
    }

    std::vector<drive::Vehicle*> mut_p(kPack);
    std::vector<const drive::Vehicle*> const_p(kPack);
    for (size_t i = 0; i < kPack; ++i) {
      mut_p[i] = fleet[i].get();
      const_p[i] = fleet[i].get();
    }
    for (int step = 0; step < 180; ++step) {
      for (size_t i = 0; i < kPack; ++i) {
        const auto in = brains[i]->compute_input(i, *fleet[i], const_p, &cons[i], nullptr, drive::Vehicle::kStep);
        fleet[i]->set_draft(drive::compute_field_draft(i, const_p));
        fleet[i]->step(in, flat);
      }
      (void)drive::resolve_multi_car_contacts(mut_p, cons);
      dir.step(const_p, drive::Vehicle::kStep);
    }
    for (size_t i = 0; i < kPack; ++i) {
      const auto p = fleet[i]->position();
      CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
      CHECK(fleet[i]->speed() > 1.0);
    }
    CHECK(dir.standings().size() == kPack);

    // PitStopController end-to-end service cycle.
    drive::PitStopController pit{};
    pit.service_duration_s = 0.25;
    pit.request_pit_entry();
    cons[0].tyres[0].wear = 0.85;
    cons[0].fuel_liters = 10.0;
    const std::vector<std::array<float, 3>> pin{{float(fleet[0]->position().x), 0.0f, float(fleet[0]->position().z)}};
    const std::vector<std::array<float, 3>> pout = pin;
    for (int step = 0; step < 120 && pit.state != drive::PitState::kOnTrack; ++step) {
      drive::Input pin_in{};
      pit.step(*fleet[0], cons[0], tune, pin, pout, drive::Vehicle::kStep, pin_in);
    }
    CHECK(pit.stops_completed == 1 && pit.state == drive::PitState::kOnTrack);
    CHECK(cons[0].tyres[0].wear == 0.0 && cons[0].fuel_liters > 49.0);
  }
}

int run_corpus() {
  const char* fh1_env = std::getenv("SHIFT_FH1_ROOT");
  if (!fh1_env || !*fh1_env) fh1_env = std::getenv("SHIFT_GAME_ROOT");
  const char* fh2_env = std::getenv("SHIFT_FH2_ISO");
  const char* fm3_env = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ISO");
  if ((!fh1_env || !*fh1_env) && (!fh2_env || !*fh2_env) && (!fm3_env || !*fm3_env)) {
    return 77;  // CTest skip code when no local disc env vars are set
  }

  shift::TitleRegistry reg;
  shift::games::fh1::register_all_builtin_games(reg);
  shift::games::fh2::register_fh2_module(reg);
  shift::games::fm3::register_fm3_module(reg);

  if (fh1_env && *fh1_env) {
    const fs::path root(fh1_env);
    const auto fp = setup::fingerprint_directory(root);
    std::printf("[corpus] FH1 fingerprint: %s\n", fp.summary.c_str());
    CHECK(fp.valid && fp.title == setup::DetectedTitle::kFh1);
    CHECK(reg.detect_from_directory(root) == reg.find("fh1"));

    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    auto fh1_mod = static_cast<const shift::games::fh1::Fh1GameModule*>(reg.find("fh1"));
    CHECK(fh1_mod->mount_content(vfs, root, nullptr, &err));
    shift::catalog::ForzaSqliteCatalog cat;
    CHECK(cat.load_from_vfs(vfs, fh1_mod->layout(), &err));
    std::printf("[corpus] FH1 catalog: tables=%zu cars=%zu makes=%zu tracks=%zu events=%zu restrictions=%zu/%zu\n",
                cat.schema_info().table_count, cat.cars().size(), cat.makes().size(), cat.tracks().size(),
                cat.events().size(), cat.schema_info().restriction_rows_decoded,
                cat.schema_info().restriction_rows_total);
    CHECK(cat.schema_info().table_count >= 200 && cat.cars().size() >= 150);
    CHECK(cat.schema_info().restriction_rows_decoded == cat.schema_info().restriction_rows_total);

    // ARCH-33: Probe 100% of FH1 .wmv videos.
    size_t fh1_wmv_ok = 0, fh1_wmv_total = 0;
    for (const auto& f : vfs.list_files("media/ui/videos")) {
      if (f.size() > 4 && f.compare(f.size() - 4, 4, ".wmv") == 0) {
        ++fh1_wmv_total;
        audio::VideoTrackInfo vi{};
        if (audio::probe_video_file(root / f, vi, nullptr) && vi.kind == audio::VideoContainerKind::kWmvAsf) {
          ++fh1_wmv_ok;
        }
      }
    }
    std::printf("[corpus] FH1 WMV9 videos: %zu/%zu parsed\n", fh1_wmv_ok, fh1_wmv_total);
    CHECK(fh1_wmv_total > 0 && fh1_wmv_ok == fh1_wmv_total);
  }

  if (fh2_env && *fh2_env) {
    const fs::path iso_path(fh2_env);
    const auto fp = setup::fingerprint_iso_path(iso_path);
    std::printf("[corpus] FH2 ISO fingerprint: %s\n", fp.summary.c_str());
    CHECK(fp.valid && fp.title == setup::DetectedTitle::kFh2);

    std::string err;
    auto iso = shift::vfs::XisoMount::open(iso_path, &err);
    CHECK(iso != nullptr);
    if (iso) {
      shift::vfs::VirtualFileSystem vfs;
      vfs.mount(iso, shift::vfs::MountLayer::kBaseDisc);
      shift::catalog::ForzaSqliteCatalog cat;
      CHECK(cat.load_from_vfs(vfs, ft360::forza360_layout_fh2(), &err));
      std::printf("[corpus] FH2 catalog: tables=%zu cars=%zu makes=%zu tracks=%zu events=%zu restrictions=%zu/%zu\n",
                  cat.schema_info().table_count, cat.cars().size(), cat.makes().size(), cat.tracks().size(),
                  cat.events().size(), cat.schema_info().restriction_rows_decoded,
                  cat.schema_info().restriction_rows_total);
      CHECK(cat.schema_info().table_count >= 250 && cat.cars().size() >= 200);
      CHECK(cat.schema_info().has_road_trips && cat.schema_info().has_perks);

      // Pillar 4 (FH2-10 & FH2-13) + Pillar 1A: Direct-from-ISO Anthem StreamingZipArchive .fiz + visual batches + textures + TOD!
      world::OpenWorldBackend anthem;
      CHECK(anthem.open_from_vfs(vfs, world::make_fh2_anthem_manifest(), 0.0, 0.0, 450.0, &err));
      std::printf("[corpus] FH2 %s\n", anthem.summary().c_str());
      CHECK(anthem.loaded() && anthem.fpvs_version() == 0x33u && anthem.col_index().width == 154u &&
            anthem.hex_grid().grid_cols == 104u);
      CHECK(anthem.loaded_fiz_tiles() > 0 && anthem.collision().triangle_count() > 1000);
      CHECK(!anthem.visual_batches().empty());
      size_t fh2_tex_ok = 0;
      for (const auto& vb : anthem.visual_batches()) {
        if (vb.tex_record_id == 0 && vb.tex_member_hint.empty()) continue;
        fh1::WorldTexture wt;
        if (anthem.read_world_texture(vb.tex_record_id, vb.tex_member_hint, wt, nullptr) && wt.width > 0) {
          ++fh2_tex_ok;
          if (fh2_tex_ok >= 16) break;
        }
      }
      std::printf("[corpus] FH2 Anthem visual_batches=%zu decoded_world_textures=%zu\n",
                  anthem.visual_batches().size(), fh2_tex_ok);
      CHECK(fh2_tex_ok > 0);

      world::TodSystem fh2_tod;
      CHECK(fh2_tod.load_from_vfs(vfs, "media/tracks/anthem", &err));
      CHECK(fh2_tod.loaded_tod);
      world::Dynamic24hSkyModel fh2_tod_sky(true, &fh2_tod);
      const auto fh2_noon = fh2_tod_sky.evaluate(12.0f);
      CHECK(fh2_noon.sun_direction[1] > 0.1f);

      // Pillar 4 (FH2-20): Parse 100% of FH2 ISO .fcx / .fcr car recordings!
      size_t rec_ok = 0, rec_total = 0, rec_frames = 0;
      for (const auto& f : vfs.list_files("media/carrecordings")) {
        const bool is_rec =
            (f.size() > 4 && (f.compare(f.size() - 4, 4, ".fcx") == 0 || f.compare(f.size() - 4, 4, ".fcr") == 0));
        if (!is_rec) continue;
        ++rec_total;
        std::vector<uint8_t> rbytes;
        fh1::CarRecording rec;
        if (vfs.read_file(f, rbytes, nullptr) && fh1::parse_car_recording(rbytes, rec, nullptr)) {
          ++rec_ok;
          rec_frames += rec.frames.size();
        }
      }
      std::printf("[corpus] FH2 ISO .fcx/.fcr recordings: %zu/%zu parsed (total_frames=%zu)\n", rec_ok, rec_total,
                  rec_frames);
      CHECK(rec_total >= 250 && rec_ok == rec_total && rec_frames > 1000);

      // ARCH-33: Probe 100% of FH2 ISO .wmv videos directly from XGD3 ISO.
      size_t fh2_wmv_ok = 0, fh2_wmv_total = 0;
      for (const auto& f : vfs.list_files("media/ui/videos")) {
        if (f.size() > 4 && f.compare(f.size() - 4, 4, ".wmv") == 0) {
          ++fh2_wmv_total;
          std::vector<uint8_t> head;
          if (vfs.read_file(f, head, nullptr)) {
            audio::VideoTrackInfo vi{};
            if (audio::probe_video_bytes(head, vi, nullptr) && vi.kind == audio::VideoContainerKind::kWmvAsf) {
              ++fh2_wmv_ok;
            }
          }
        }
      }
      std::printf("[corpus] FH2 ISO WMV9 videos: %zu/%zu parsed\n", fh2_wmv_ok, fh2_wmv_total);
      CHECK(fh2_wmv_total > 0 && fh2_wmv_ok == fh2_wmv_total);
    }
  }

  if (fm3_env && *fm3_env) {
    const fs::path root(fm3_env);
    std::error_code ec;
    const bool is_iso = fs::is_regular_file(root, ec);
    const auto fp = is_iso ? setup::fingerprint_iso_path(root) : setup::fingerprint_directory(root);
    std::printf("[corpus] FM3 fingerprint: %s\n", fp.summary.c_str());
    CHECK(fp.valid && fp.title == setup::DetectedTitle::kFm3Disc1);
    if (!is_iso) CHECK(reg.detect_from_directory(root) == reg.find("fm3"));

    std::string err;
    std::shared_ptr<shift::vfs::IMountSource> src;
    if (is_iso) {
      src = shift::vfs::XisoMount::open(root, &err);
    } else {
      src = shift::vfs::DirectoryMount::open(root, &err);
    }
    CHECK(src != nullptr);
    if (src) {
      shift::vfs::VirtualFileSystem vfs;
      vfs.mount(src, shift::vfs::MountLayer::kBaseDisc);
      shift::catalog::ForzaSqliteCatalog cat;
      CHECK(cat.load_from_vfs(vfs, ft360::forza360_layout_fm3(), &err));
      std::printf("[corpus] FM3 catalog: tables=%zu cars=%zu makes=%zu tracks=%zu events=%zu restrictions=%zu/%zu\n",
                  cat.schema_info().table_count, cat.cars().size(), cat.makes().size(), cat.tracks().size(),
                  cat.events().size(), cat.schema_info().restriction_rows_decoded,
                  cat.schema_info().restriction_rows_total);
      CHECK(cat.schema_info().table_count >= 170 && cat.cars().size() >= 300);
      CHECK(cat.schema_info().has_digital_gauges);
      CHECK(cat.schema_info().restriction_rows_decoded == cat.schema_info().restriction_rows_total);

      // FM3-04: Optional Disc 2 STFS mount (directory or ISO) + automatic _merge.slt / .sql overlay.
      const char* fm3_d2_env = std::getenv("SHIFT_FM3_DISC2_ROOT");
      if (!fm3_d2_env || !*fm3_d2_env) fm3_d2_env = std::getenv("SHIFT_FM3_DISC2_ISO");
      if (fm3_d2_env && *fm3_d2_env) {
        const auto* fm3_mod = static_cast<const shift::games::fm3::Fm3GameModule*>(reg.find("fm3"));
        auto count_top_children = [](const shift::vfs::VirtualFileSystem& v, std::string_view dir) -> size_t {
          std::set<std::string> names;
          const std::string pfx = std::string(dir) + "/";
          for (const auto& f : v.list_files(dir)) {
            if (f.size() <= pfx.size() || f.compare(0, pfx.size(), pfx) != 0) continue;
            std::string_view tail(f.data() + pfx.size(), f.size() - pfx.size());
            const size_t sl = tail.find('/');
            std::string_view item = (sl == std::string_view::npos) ? tail : tail.substr(0, sl);
            if (item.size() > 4 && item.compare(item.size() - 4, 4, ".zip") == 0) {
              item.remove_suffix(4);
            }
            if (!item.empty()) names.emplace(item);
          }
          return names.size();
        };

        const size_t base_cars = cat.cars().size();
        const size_t base_tracks = cat.tracks().size();
        const size_t base_car_assets = count_top_children(vfs, "media/cars");
        const size_t base_track_assets = count_top_children(vfs, "media/tracks");
        size_t pkgs_mounted = 0;
        std::string d2_err;
        CHECK(shift::games::fm3::Fm3GameModule::mount_disc2(vfs, fs::path(fm3_d2_env), &pkgs_mounted, &d2_err));
        if (!d2_err.empty()) std::fprintf(stderr, "[corpus] FM3 Disc 2 mount error: %s\n", d2_err.c_str());
        CHECK(pkgs_mounted >= 1u);
        auto merged_cat = fm3_mod->open_catalog(vfs, &d2_err);
        if (!merged_cat) std::fprintf(stderr, "[corpus] FM3 Disc 2 open_catalog error: %s\n", d2_err.c_str());
        CHECK(merged_cat != nullptr);
        if (merged_cat) {
          const size_t merged_car_assets = count_top_children(vfs, "media/cars");
          const size_t merged_track_assets = count_top_children(vfs, "media/tracks");
          std::printf(
              "[corpus] FM3 Disc 2: packages=%zu patches=%zu db_cars=%zu->%zu db_tracks=%zu->%zu "
              "vfs_cars=%zu->%zu vfs_tracks=%zu->%zu\n",
              pkgs_mounted, merged_cat->schema_info().patches_applied.size(), base_cars, merged_cat->cars().size(),
              base_tracks, merged_cat->tracks().size(), base_car_assets, merged_car_assets, base_track_assets,
              merged_track_assets);
          CHECK(!merged_cat->schema_info().patches_applied.empty());
          CHECK(merged_cat->cars().size() >= base_cars);
          CHECK(merged_cat->tracks().size() >= base_tracks);
          CHECK(merged_car_assets > base_car_assets);
          CHECK(merged_track_assets > base_track_assets);

          // Spot-check streaming a Disc 2 track collision file & carbin directly from STFS/NestedZip!
          std::vector<uint8_t> d2_bytes;
          if (vfs.exists("media/tracks/fujimikaido/ribbon_00/fujimikaido_track_00.col")) {
            CHECK(vfs.read_file("media/tracks/fujimikaido/ribbon_00/fujimikaido_track_00.col", d2_bytes, &d2_err));
            fh1::ColIndex fidx;
            std::vector<fh1::FizTile> ftiles;
            CHECK(fh1::parse_monolithic_col(d2_bytes, fidx, ftiles, &d2_err) && !ftiles.empty());
          }
          if (vfs.exists("media/cars/aud_r8lms_09/aud_r8lms_09.carbin")) {
            CHECK(vfs.read_file("media/cars/aud_r8lms_09/aud_r8lms_09.carbin", d2_bytes, &d2_err));
            fh1::Carbin d2_car;
            CHECK(fh1::parse_carbin(d2_bytes, d2_car, &d2_err) && d2_car.format_version == 2 &&
                  fh1::carbin_bad_indices(d2_car) == 0);
          }
        }
      }

      // Pillar 1 real-disc FM3 checks: FEV1 0x00350000 (tires.fev), loose XMA music, MLP LagunaSeca_00.
      std::vector<uint8_t> tires_fev;
      if (vfs.read_file("media/audio/cars/tires/tires.fev", tires_fev, &err)) {
        audio::FevProject fp_tires;
        CHECK(audio::parse_fev(tires_fev, fp_tires, &err));
        CHECK(fp_tires.version == 0x00350000u && !fp_tires.events.empty());
      }
      race::MlpCircuitData laguna;
      if (!is_iso) {
        CHECK(race::load_mlp_circuit_bundle(root / "Media" / "AI" / "Tracks", "LagunaSeca_00", laguna, &err));
      } else {
        std::vector<uint8_t> gbytes, sbytes, pbytes;
        if (vfs.read_file("media/ai/tracks/lagunaseca_00.geo", gbytes, &err)) {
          CHECK(race::parse_mlp_geo(gbytes, laguna, &err));
        }
        if (vfs.read_file("media/ai/tracks/lagunaseca_00.seg", sbytes, nullptr)) {
          (void)race::parse_mlp_seg(sbytes, laguna.sectors, nullptr);
        }
        if (vfs.read_file("media/ai/tracks/lagunaseca_00.pit", pbytes, nullptr)) {
          (void)race::parse_mlp_pit(pbytes, laguna.pit_lane, nullptr);
        }
      }
      CHECK(laguna.line.points.size() > 500 && !laguna.sectors.empty() && laguna.pit_lane.valid());
      std::printf("[corpus] FM3 LagunaSeca_00 MLP: pts=%zu sectors=%zu pit_in=%zu len=%.1fm\n",
                  laguna.line.points.size(), laguna.sectors.size(), laguna.pit_lane.pit_in.size(),
                  race::centre_length(laguna.line));
      std::vector<uint8_t> carbin_bytes;
      if (vfs.read_nested_member("media/cars/acu_15_arx01b_08.zip", "acu_15_arx01b_08.carbin", carbin_bytes, &err)) {
        fh1::Carbin fm3_car;
        CHECK(fh1::parse_carbin(carbin_bytes, fm3_car, &err));
        CHECK(fm3_car.format_version == 2 && fm3_car.parts.size() >= 10 && fh1::carbin_bad_indices(fm3_car) == 0);
      }

      // Pillar 3 + Pillar 1A real-disc FM3 LagunaSeca CircuitTrackBackend: full .rmb.bin + .crowd + decoded track textures.
      world::CircuitTrackBackend ct;
      CHECK(ct.open_from_vfs(vfs, world::make_fm3_circuit_manifest("LagunaSeca", "ribbon_00"), 0, &err));
      std::printf("[corpus] FM3 %s\n", ct.summary().c_str());
      CHECK(ct.loaded() && ct.col_tile_count() >= 50 && ct.collision().triangle_count() > 10000);
      CHECK(ct.fpvs_version() == 0x18u && ct.lighting().parsed && ct.rmb_models_loaded() >= 16);
      CHECK(ct.visual_batches().size() > 200u);
      CHECK(ct.crowd_instances().size() > 1000u);
      size_t fm3_tex_ok = 0;
      for (const auto& vb : ct.visual_batches()) {
        if (vb.tex_record_id == 0 && vb.tex_member_hint.empty()) continue;
        fh1::WorldTexture wt;
        if (ct.read_world_texture(vb.tex_record_id, vb.tex_member_hint, wt, nullptr) && wt.width > 0) {
          ++fm3_tex_ok;
          if (fm3_tex_ok >= 16) break;
        }
      }
      std::printf("[corpus] FM3 LagunaSeca visual_batches=%zu crowd=%zu decoded_textures=%zu\n",
                  ct.visual_batches().size(), ct.crowd_instances().size(), fm3_tex_ok);
      CHECK(fm3_tex_ok > 0);
      if (!laguna.line.points.empty()) {
        double ground_y = 0.0;
        const auto& p0 = laguna.line.points[0];
        CHECK(ct.collision().sample_height(double(p0.x), double(p0.z), ground_y));
        std::printf("[corpus] FM3 LagunaSeca start ground_y=%.2f vs mlp_y=%.2f\n", ground_y, double(p0.y));
        CHECK(std::fabs(ground_y - double(p0.y)) < 3.0);
        drive::CarParams cp{};
        const double wr = 0.32;
        cp.wheel_centres = {drive::Vec3{-0.78, wr, 1.30}, drive::Vec3{0.78, wr, 1.30}, drive::Vec3{-0.79, wr, -1.25},
                            drive::Vec3{0.79, wr, -1.25}};
        cp.tyre_radius = {wr, wr, wr, wr};
        cp.centre_of_mass = {0.0, 0.5, 0.05};
        drive::Vehicle veh(cp);
        const double hdg =
            (laguna.line.points.size() > 5)
                ? std::atan2(double(laguna.line.points[5].x - p0.x), double(laguna.line.points[5].z - p0.z))
                : 0.0;
        veh.reset({double(p0.x), ground_y + 0.18, double(p0.z)}, hdg);
        veh.settle_on_ground(*ct.collision().ground());
        drive::Input in{};
        in.throttle = 0.9;
        for (int i = 0; i < 120; ++i) veh.step(in, *ct.collision().ground());
        int grounded = 0;
        for (const auto& w : veh.wheels()) {
          if (w.contact) ++grounded;
        }
        CHECK(grounded == 4 && veh.speed() > 1.5);
      }

      if (!is_iso) {
        // ARCH-33: Probe 100% of FM3 .bik Bink 1 videos.
        size_t fm3_bik_ok = 0, fm3_bik_total = 0;
        for (const auto& f : vfs.list_files("media")) {
          if (f.size() > 4 && f.compare(f.size() - 4, 4, ".bik") == 0) {
            ++fm3_bik_total;
            audio::VideoTrackInfo vi{};
            if (audio::probe_video_file(root / f, vi, nullptr) && vi.kind == audio::VideoContainerKind::kBink1 &&
                vi.width > 0 && vi.frame_count > 0) {
              ++fm3_bik_ok;
            }
          }
        }
        std::printf("[corpus] FM3 Bink 1 videos: %zu/%zu parsed\n", fm3_bik_ok, fm3_bik_total);
        CHECK(fm3_bik_total == 9 && fm3_bik_ok == fm3_bik_total);

        // ARCH-30: Decode real FM3 loose .xma soundtrack into MultiTitleMusicDirector.
        audio::MultiTitleMusicDirector fm3_music;
        for (const auto& mf : vfs.list_files("media/audio/music")) {
          if (mf.size() > 4 && mf.compare(mf.size() - 4, 4, ".xma") == 0 && mf.find("_intro") == std::string::npos) {
            audio::MusicTrackEntry tr{};
            tr.id = mf;
            tr.title = mf;
            if (fm3_music.load_loose_xma_file(tr, root / mf, nullptr)) {
              std::printf("[corpus] FM3 loose XMA decoded: %s (%zu frames @ %dHz)\n", mf.c_str(),
                          fm3_music.decoded_track_frames(0), fm3_music.decoded_track_rate(0));
              break;
            }
          }
        }
        CHECK(fm3_music.track_count() == 1 && fm3_music.decoded_track_frames(0) > 10000);
      }
    }
  }

  return g_failures ? 1 : 0;
}

}  // namespace

void test_pillar3_audio_music_vo_and_fmv() {
  // 1. ARCH-31: Per-title audio calibration profiles.
  const auto pf_fh1 = audio::audio_profile_for_game("fh1");
  const auto pf_fh2 = audio::audio_profile_for_game("fh2");
  const auto pf_fm3 = audio::audio_profile_for_game("fm3");
  const auto pf_fm4 = audio::audio_profile_for_game("fm4");
  CHECK(pf_fm3.uses_loose_xma_music && pf_fm4.uses_loose_xma_music);
  CHECK(!pf_fh1.uses_loose_xma_music && !pf_fh2.uses_loose_xma_music);
  CHECK(pf_fm3.gearbox_whine_gain > pf_fh2.gearbox_whine_gain);
  CHECK(pf_fm3.pit_lane_ambience_gain > 0.0f && pf_fh1.pit_lane_ambience_gain == 0.0f);

  // 2. ARCH-30: MultiTitleMusicDirector playlist, resampling, ducking, and stereo mix.
  audio::MultiTitleMusicDirector music;
  std::vector<float> sine_44k(4410 * 2, 0.0f);
  for (size_t i = 0; i < 4410; ++i) {
    const float v = 0.5f * std::sin(6.2831853f * 440.0f * float(i) / 44100.0f);
    sine_44k[i * 2] = v;
    sine_44k[i * 2 + 1] = v;
  }
  audio::MusicTrackEntry tr1{};
  tr1.id = "track1";
  tr1.title = "Test Track 1";
  tr1.station = "FM3 Soundtrack";
  CHECK(music.load_pcm_track(tr1, sine_44k, 2, 44100));
  audio::MusicTrackEntry tr2 = tr1;
  tr2.id = "track2";
  tr2.title = "Test Track 2";
  CHECK(music.load_pcm_track(tr2, sine_44k, 2, 44100));
  CHECK(music.track_count() == 2 && music.current_track_index() == 0);
  CHECK(music.next_track() && music.current_track_index() == 1);
  music.set_volume(0.5f);
  music.set_duck_gain(1.0f);
  std::vector<float> out_buf(2048 * 2, 0.0f);
  music.mix_into(out_buf.data(), 2048, 48000);
  double energy = 0.0;
  for (float s : out_buf) energy += double(s) * double(s);
  CHECK(energy > 1.0);

  // 3. ARCH-32: MultiTitleVoDirector priority queue, preemption, ducking, and locale fallback.
  audio::MultiTitleVoDirector vo;
  vo.set_preferred_locale("es-mx");
  vo.register_localized_line("nav_left", "es", "Gira a la izquierda");
  vo.register_localized_line("nav_left", "en", "Turn left");
  vo.register_localized_line("career_intro", "en", "Welcome to Motorsport");
  CHECK(vo.resolve_line("nav_left", "fallback") == "Gira a la izquierda");
  CHECK(vo.resolve_line("career_intro", "fallback") == "Welcome to Motorsport");

  int sub_events = 0;
  std::string last_sub;
  vo.set_subtitle_callback([&](const audio::VoSubtitleEvent& ev) {
    ++sub_events;
    last_sub = ev.text;
  });
  audio::VoCueRequest nav{};
  nav.cue_id = "nav_left";
  nav.speaker = "ANNA";
  nav.priority = audio::VoPriority::kNavigation;
  nav.duration_s = 2.0;
  nav.duck_music_gain = 0.35f;
  CHECK(vo.enqueue(nav));
  CHECK(vo.is_speaking() && vo.current_music_duck_gain() < 0.5f && last_sub == "Gira a la izquierda");

  // Higher-priority career critical cue preempts navigation immediately.
  audio::VoCueRequest crit{};
  crit.cue_id = "career_intro";
  crit.speaker = "Narrator";
  crit.priority = audio::VoPriority::kCareerCritical;
  crit.duration_s = 1.0;
  crit.duck_music_gain = 0.25f;
  CHECK(vo.enqueue(crit));
  CHECK(sub_events == 2 && last_sub == "Welcome to Motorsport" && vo.current_music_duck_gain() < 0.3f);
  vo.step(1.2);
  CHECK(!vo.is_speaking() && vo.current_music_duck_gain() > 0.99f);

  // 4. Synthetic stereo WAV driving stem capture with mixed music.
  std::vector<audio::DrivingAudioFrame> frames(60);
  for (size_t i = 0; i < frames.size(); ++i) {
    frames[i].rpm = 2200.0 + double(i) * 85.0;
    frames[i].redline_rpm = 7800.0;
    frames[i].throttle = 0.9;
    frames[i].speed_mps = 10.0 + double(i) * 0.5;
    frames[i].slip_mag = (i > 30) ? 0.35 : 0.05;
    frames[i].curb_intensity = (i % 10 < 3) ? 0.5 : 0.0;
  }
  const fs::path wav_path = fs::temp_directory_path() / "shift_pillar3_synth_audio.wav";
  audio::MultiTitleAudioStats astats{};
  std::string err;
  CHECK(audio::render_multi_title_driving_wav(wav_path, pf_fm3, frames, 1.0 / 60.0, &music, 48000, &astats, &err));
  CHECK(astats.total_frames >= 47000 && astats.rms_left > 0.02 && astats.rms_right > 0.02 && astats.music_mixed);
  std::error_code ec;
  fs::remove(wav_path, ec);

  // 5. ARCH-33: Synthetic Bink 1 (BIKi) & WMV9 ASF IVideoDecoder verification.
  std::vector<uint8_t> bik(44 + 12 + 5 * 4 + 32, 0);
  std::memcpy(bik.data(), "BIKi", 4);
  auto put_u32_le = [](uint8_t* p, uint32_t v) {
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
  };
  put_u32_le(bik.data() + 4, uint32_t(bik.size() - 8));
  put_u32_le(bik.data() + 8, 4);      // 4 frames
  put_u32_le(bik.data() + 12, 16);    // max_frame_size
  put_u32_le(bik.data() + 16, 4);
  put_u32_le(bik.data() + 20, 64);    // width
  put_u32_le(bik.data() + 24, 32);    // height
  put_u32_le(bik.data() + 28, 30);    // fps_num
  put_u32_le(bik.data() + 32, 1);     // fps_den
  put_u32_le(bik.data() + 36, 0x100000u);  // alpha flag
  put_u32_le(bik.data() + 40, 1);     // 1 audio track
  for (uint32_t f = 0; f <= 4; ++f) {
    put_u32_le(bik.data() + 56 + f * 4, (76u + f * 8u) | (f == 0 ? 1u : 0u));
  }
  auto bdec = audio::create_video_decoder_for_bytes(bik, &err);
  CHECK(bdec != nullptr);
  if (bdec) {
    CHECK(bdec->info().kind == audio::VideoContainerKind::kBink1);
    CHECK(bdec->info().width == 64 && bdec->info().height == 32 && bdec->info().frame_count == 4);
    CHECK(bdec->info().audio_tracks == 1 && bdec->info().has_alpha);
    std::vector<uint8_t> rgba;
    double pts = -1.0;
    CHECK(!bdec->decode_next_rgba(rgba, &pts) && rgba.empty());
    CHECK(bdec->seek_frame(2) && !bdec->decode_next_rgba(rgba, &pts));
  }
}

void test_pillar4_streaming_zip_recordings_and_demo_arcade() {
  // 1. FH2-10/13: Random-access StreamingZipArchive over MemoryMount VFS.
  {
    const std::string payload = "ANTHEM-FIZ-STREAMING-TILE-TEST-DATA";
    const auto zip_bytes =
        make_stored_zip({{"12345.fiz", std::vector<uint8_t>(payload.begin(), payload.end())}});
    auto mem = std::make_shared<shift::vfs::MemoryMount>("synth_iso");
    mem->add_file("media/tracks/anthem/bin.zip", zip_bytes);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

    shift::vfs::StreamingZipArchive szip;
    std::string err;
    CHECK(szip.open(vfs, "media/tracks/anthem/bin.zip", &err));
    CHECK(szip.is_open() && szip.member_count() == 1 && szip.has_member("12345.fiz"));
    std::vector<uint8_t> out;
    CHECK(szip.read_member("12345.fiz", out, &err));
    CHECK(std::string(out.begin(), out.end()) == payload);
  }

  // 2. FH2-20: Synthetic .fcx / .fcr car recording parser & linear pose sampler.
  {
    std::vector<uint8_t> buf(28 + 34 * 3, 0);
    auto put_be16 = [&](size_t off, uint16_t v) {
      buf[off] = uint8_t(v >> 8);
      buf[off + 1] = uint8_t(v);
    };
    auto put_be32 = [&](size_t off, uint32_t v) {
      buf[off] = uint8_t(v >> 24);
      buf[off + 1] = uint8_t(v >> 16);
      buf[off + 2] = uint8_t(v >> 8);
      buf[off + 3] = uint8_t(v);
    };
    auto put_bef32 = [&](size_t off, float f) {
      uint32_t u = 0;
      std::memcpy(&u, &f, 4);
      put_be32(off, u);
    };
    put_be32(0, 2u);  // version = 2
    buf[4] = 1u;
    put_be32(5, 1u);
    for (int k = 0; k < 3; ++k) {
      const size_t o = 28 + size_t(k) * 34;
      put_be16(o + 0, 2u);
      put_be32(o + 2, uint32_t(k * 100));
      put_bef32(o + 6, float(k) * 0.5f);
      put_bef32(o + 13, float(k) * 2.0f);
      put_bef32(o + 17, 0.0f);
      put_bef32(o + 21, float(k) * 10.0f);
    }
    fh1::CarRecording rec;
    std::string err;
    CHECK(fh1::parse_car_recording(buf, rec, &err));
    CHECK(rec.version == 2u && rec.frames.size() == 3 && std::fabs(rec.duration_s() - 1.0) < 1e-4);
    const auto mid = fh1::sample_car_recording(rec, 0.25f);
    CHECK(mid.valid && std::fabs(mid.position[0] - 1.0f) < 1e-3f && std::fabs(mid.position[2] - 5.0f) < 1e-3f);
  }

  // 3. FUT-20: Non-Forza games/demo_arcade cartridge end-to-end proof (ZERO SQLite, ZERO ForzaTech).
  {
    shift::games::demo_arcade::DemoArcadeGameModule mod;
    CHECK(mod.descriptor().id == "demo_arcade");
    CHECK(mod.descriptor().format_family == shift::FormatFamilyKind::kThirdParty);
    CHECK(mod.descriptor().physics_profile == shift::PhysicsProfileKind::kArcadeSimcade);
    CHECK(mod.descriptor().ui_runtime == shift::UiRuntimeKind::kCustomRetained);

    shift::games::demo_arcade::DemoArcadeJsonCatalog cat;
    CHECK(cat.load_builtin_defaults());
    CHECK(cat.cars().size() == 4 && cat.makes().size() == 2 && cat.tracks().size() == 2 && cat.events().size() == 3);
    CHECK(cat.find_car_by_media("vortex_proto_x") != nullptr);

    shift::games::demo_arcade::DemoArcadeWorldBackend wb;
    CHECK(wb.build_procedural_oval(160.0, 95.0, 18.0, 96));
    CHECK(wb.loaded() && wb.collision().triangle_count() == 192);
    double gy = 99.0;
    CHECK(wb.collision().sample_height(160.0, 0.0, gy) && std::fabs(gy) < 0.05);

    // Run a 4-car arcade race on the procedural oval using RaceDirector + UnifiedSplineAiBrain!
    race::RaceDirector dir;
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kCircuitRace;
    rcfg.total_laps = 2;
    dir.configure(wb.racing_line(), rcfg, 4);
    const auto grid = dir.build_starting_grid(4, 7.0, 2.0);
    CHECK(grid.size() == 4);

    drive::CarParams cp{};
    const double wr = 0.32;
    cp.wheel_centres = {drive::Vec3{-0.78, wr, 1.30}, drive::Vec3{0.78, wr, 1.30}, drive::Vec3{-0.79, wr, -1.25},
                        drive::Vec3{0.79, wr, -1.25}};
    cp.tyre_radius = {wr, wr, wr, wr};
    cp.centre_of_mass = {0.0, 0.45, 0.04};
    cp.physics_hz = mod.handling_policy().substep_hz;

    std::vector<std::unique_ptr<drive::Vehicle>> cars;
    std::vector<const drive::Vehicle*> ptrs;
    for (size_t i = 0; i < 4; ++i) {
      auto v = std::make_unique<drive::Vehicle>(cp);
      v->reset({grid[i].x, 0.15, grid[i].z}, grid[i].heading_rad);
      v->settle_on_ground(*wb.collision().ground());
      ptrs.push_back(v.get());
      cars.push_back(std::move(v));
    }
    race::AiDriverProfile prof{};
    prof.skill = 0.92;
    race::UnifiedSplineAiBrain brain(wb.racing_line(), prof);
    for (int step = 0; step < 120; ++step) {
      for (size_t i = 0; i < 4; ++i) {
        const drive::Input in = brain.compute_input(i, *cars[i], ptrs, nullptr, nullptr, drive::Vehicle::kStep);
        cars[i]->step(in, *wb.collision().ground());
      }
      dir.step(ptrs, drive::Vehicle::kStep);
    }
    CHECK(cars[0]->speed() > 3.0);
  }
}

void test_pillar1a_crowd_vfs_tod_lighting_showrooms() {
  // 1. fh1::parse_crowd_file() — stub 12B + synthetic 2-cluster / 4-spectator big-endian v2 binary.
  {
    auto make_stub_crowd = []() {
      std::vector<uint8_t> b(12, 0);
      put_u32_be(b, 0, 2u);  // version 2
      put_u32_be(b, 4, 0u);  // 0 clusters
      put_u32_be(b, 8, 0u);  // 0 spectators
      return b;
    };
    fh1::CrowdData stub;
    std::string err;
    CHECK(fh1::parse_crowd_file(make_stub_crowd(), stub, &err));
    CHECK(stub.version == 2u && stub.clusters.empty() && stub.spectators.empty());

    // Reject wrong version or truncated payload.
    std::vector<uint8_t> bad_ver = make_stub_crowd();
    put_u32_be(bad_ver, 0, 99u);
    CHECK(!fh1::parse_crowd_file(bad_ver, stub, &err));

    // 2 clusters (52B each) + 4 spectators (16B each) = 12 + 104 + 64 = 180 bytes.
    std::vector<uint8_t> crowd;
    auto push_be16 = [&](uint16_t v) {
      crowd.push_back(uint8_t(v >> 8));
      crowd.push_back(uint8_t(v & 0xFFu));
    };
    auto push_be32 = [&](uint32_t v) {
      crowd.push_back(uint8_t((v >> 24) & 0xFFu));
      crowd.push_back(uint8_t((v >> 16) & 0xFFu));
      crowd.push_back(uint8_t((v >> 8) & 0xFFu));
      crowd.push_back(uint8_t(v & 0xFFu));
    };
    auto push_bef32 = [&](float f) {
      uint32_t u = 0;
      std::memcpy(&u, &f, 4);
      push_be32(u);
    };
    push_be32(2u);  // version = 2
    push_be32(2u);  // 2 clusters
    push_be32(4u);  // 4 spectators
    // Cluster 0: center = (10, 2, -5), start=0, count=2
    for (float v : {8.0f, 0.0f, -7.0f, 12.0f, 4.0f, -3.0f, 10.0f, 2.0f, -5.0f, 3.0f}) push_bef32(v);
    push_be32(1u);  // flags
    push_be32(0u);  // start_index
    push_be32(2u);  // count
    // Cluster 1: center = (-20, 5, 30), start=2, count=2
    for (float v : {-22.0f, 3.0f, 28.0f, -18.0f, 7.0f, 32.0f, -20.0f, 5.0f, 30.0f, 4.0f}) push_bef32(v);
    push_be32(2u);  // flags
    push_be32(2u);  // start_index
    push_be32(2u);  // count

    // IEEE-754 binary16 constants:
    //   +1.0 = 0x3C00, -0.5 = 0xB800, +2.0 = 0x4000, +0.5 = 0x3800, +1.5 = 0x3E00, 0.0 = 0x0000
    auto push_spec = [&](uint8_t seated, uint8_t var, uint8_t alpha, uint8_t flags, uint16_t dx, uint16_t dy,
                         uint16_t dz, uint16_t yaw) {
      crowd.push_back(seated);
      crowd.push_back(var);
      crowd.push_back(alpha);
      crowd.push_back(flags);
      push_be32(0u);
      push_be16(dx);
      push_be16(dy);
      push_be16(dz);
      push_be16(yaw);
    };
    push_spec(1, 3, 220, 0x01, 0x3C00, 0x3800, 0xB800, 0x3E00);  // cluster 0: (10+1, 2+0.5, -5-0.5), yaw=1.5
    push_spec(0, 7, 180, 0x02, 0x0000, 0x0000, 0x4000, 0x3C00);  // cluster 0: (10, 2, -5+2), yaw=1.0
    push_spec(1, 2, 255, 0x04, 0x4000, 0xB800, 0x3C00, 0x3800);  // cluster 1: (-20+2, 5-0.5, 30+1), yaw=0.5
    push_spec(0, 5, 128, 0x08, 0xB800, 0x3C00, 0x0000, 0x0000);  // cluster 1: (-20-0.5, 5+1, 30), yaw=0.0
    CHECK(crowd.size() == 180u);

    fh1::CrowdData parsed;
    CHECK(fh1::parse_crowd_file(crowd, parsed, &err));
    CHECK(parsed.clusters.size() == 2u && parsed.spectators.size() == 4u);
    CHECK(parsed.spectators[0].seated == 1 && parsed.spectators[0].variant_id == 3 &&
          parsed.spectators[0].tint_alpha == 220 && parsed.spectators[0].cluster_index == 0u);
    CHECK(std::fabs(parsed.spectators[0].pos[0] - 11.0f) < 1e-3f &&
          std::fabs(parsed.spectators[0].pos[1] - 2.5f) < 1e-3f &&
          std::fabs(parsed.spectators[0].pos[2] - (-5.5f)) < 1e-3f &&
          std::fabs(parsed.spectators[0].yaw_rad - 1.5f) < 1e-3f);
    CHECK(parsed.spectators[2].cluster_index == 1u &&
          std::fabs(parsed.spectators[2].pos[0] - (-18.0f)) < 1e-3f &&
          std::fabs(parsed.spectators[2].pos[1] - 4.5f) < 1e-3f &&
          std::fabs(parsed.spectators[2].pos[2] - 31.0f) < 1e-3f &&
          std::fabs(parsed.spectators[2].yaw_rad - 0.5f) < 1e-3f);
  }

  // 2. StreamingZipArchive list_members(), list_members_with_suffix(), find_by_basename() with '/' and '\'.
  {
    const auto zip_bytes = make_stored_zip({
        {"Tracks\\SubDir\\Model_01.RMB.BIN", {'m', '1'}},
        {"tracks/sub/model_02.sky.rmb.bin", {'s', '1'}},
        {"Tex\\_0x00001234.BIX", {'b', '1'}},
        {"Zones/__R00Z00007.pvsz", {'p', '1'}},
    });
    auto mem = std::make_shared<shift::vfs::MemoryMount>("zip_idx");
    mem->add_file("media/tracks/test/bin.zip", zip_bytes);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

    shift::vfs::StreamingZipArchive szip;
    std::string err;
    CHECK(szip.open(vfs, "media/tracks/test/bin.zip", &err));
    CHECK(szip.list_members().size() == 4u);
    const auto rmbs = szip.list_members_with_suffix(".RMB.BIN");
    CHECK(rmbs.size() == 2u);
    std::string found;
    CHECK(szip.find_by_basename("_0X00001234.bix", found) && found == "tex/_0x00001234.bix");
    CHECK(szip.find_by_basename("any\\dir\\__r00z00007.PVSZ", found) && found == "zones/__r00z00007.pvsz");
    CHECK(!szip.find_by_basename("missing.bix", found));
  }

  // 3. Extended parse_track_settings_xml() + BakedTrackLightingModel + Dynamic24hSkyModel(TodSystem*) + MaterialProfile.
  {
    const char* xml =
        "<TrackSettings>"
        "<SkyboxHeightOffset value=\"-22.5\"/>"
        "<LightAmbient r=\"0.22\" g=\"0.24\" b=\"0.28\"/>"
        "<SHLighting SHTopRed=\"0.45\" SHTopGreen=\"0.55\" SHTopBlue=\"0.78\" "
        "SHBottomRed=\"0.12\" SHBottomGreen=\"0.11\" SHBottomBlue=\"0.09\" "
        "SHDirRed=\"1.05\" SHDirGreen=\"0.96\" SHDirBlue=\"0.82\"/>"
        "<ShadowLightDirection x=\"0.6\" y=\"-1.0\" z=\"0.0\"/>"
        "<ShadowColor r=\"0.28\" g=\"0.30\" b=\"0.36\"/>"
        "<LightColor r=\"1.10\" g=\"0.98\" b=\"0.85\"/>"
        "<DarkColor r=\"0.14\" g=\"0.16\" b=\"0.22\"/>"
        "<Fog><Settings0 Enabled=\"1\" r=\"0.65\" g=\"0.74\" b=\"0.86\" Near=\"80.0\" Far=\"1800.0\" FarDensity=\"0.55\"/></Fog>"
        "<bloomCutoff value=\"1.35\"/>"
        "<bloomScale value=\"0.85\"/>"
        "<RoadSpecular RoadSpec=\"1.40\" RoadGlossiness=\"42.0\"/>"
        "<Crowds dark_x=\"0.40\" dark_y=\"0.42\" dark_z=\"0.46\" light_x=\"1.35\" light_y=\"1.30\" light_z=\"1.20\" SpriteDistance=\"85.0\"/>"
        "</TrackSettings>";

    world::CircuitTrackLighting lit;
    CHECK(world::parse_track_settings_xml(xml, lit));
    CHECK(lit.parsed && lit.has_sun_dir);
    CHECK(lit.sun_dir[0] < -0.50f && lit.sun_dir[1] > 0.85f);  // flipped to +Y toward sun and normalized
    CHECK(std::fabs(lit.shadow_color_rgb[2] - 0.36f) < 1e-4f);
    CHECK(std::fabs(lit.light_color_rgb[0] - 1.10f) < 1e-4f);
    CHECK(std::fabs(lit.dark_color_rgb[2] - 0.22f) < 1e-4f);
    CHECK(lit.fog_enabled && std::fabs(lit.fog_color_rgb[0] - 0.65f) < 1e-4f &&
          std::fabs(lit.fog_near - 80.0f) < 1e-3f && std::fabs(lit.fog_far - 1800.0f) < 1e-3f &&
          std::fabs(lit.fog_far_density - 0.55f) < 1e-4f);
    CHECK(std::fabs(lit.bloom_cutoff - 1.35f) < 1e-4f && std::fabs(lit.bloom_scale - 0.85f) < 1e-4f);
    CHECK(std::fabs(lit.road_specular - 1.40f) < 1e-4f && std::fabs(lit.road_glossiness - 42.0f) < 1e-3f);
    CHECK(std::fabs(lit.crowd_dark_rgb[0] - 0.40f) < 1e-4f && std::fabs(lit.crowd_light_rgb[0] - 1.35f) < 1e-4f &&
          std::fabs(lit.crowd_sprite_dist - 85.0f) < 1e-3f);

    const auto manifest = world::make_fm3_circuit_manifest("LagunaSeca");
    auto sky = world::create_sky_lighting_model(manifest, &lit);
    CHECK(sky && sky->kind() == world::SkyLightingKind::kBakedTrack);
    const auto s = sky->evaluate(12.0f);
    CHECK(s.cubemap_vpath == "media/tracks/lagunaseca/staticcarcubemap.xpr");
    CHECK(std::fabs(s.sun_direction[0] - lit.sun_dir[0]) < 1e-4f && s.sun_direction[1] > 0.85f);
    CHECK(std::fabs(s.fog_rgb[0] - 0.65f) < 1e-4f && s.fog_density > 0.0001f);

    // TodSystem::load_from_vfs + Dynamic24hSkyModel using real TodSystem curves.
    auto tod_mem = std::make_shared<shift::vfs::MemoryMount>("tod_vfs");
    tod_mem->add_text(
        "media/tracks/anthem/ribbon_00/TimeOfDayA.xml",
        "<TOD>"
        "<SunPos><key time=\"720\" x=\"0\" y=\"100\" z=\"10\"/></SunPos>"
        "<SunTargetPos><key time=\"720\" x=\"0\" y=\"0\" z=\"0\"/></SunTargetPos>"
        "<SunColor><key time=\"720\" r=\"0.9\" g=\"0.8\" b=\"0.6\"/></SunColor>"
        "<AtmosphereTopColour><key time=\"720\" r=\"0.05\" g=\"0.20\" b=\"0.45\"/></AtmosphereTopColour>"
        "<AtmosphereBottomColour><key time=\"720\" r=\"0.60\" g=\"0.80\" b=\"0.95\"/></AtmosphereBottomColour>"
        "<FogColour><key time=\"720\" r=\"0.55\" g=\"0.65\" b=\"0.75\"/></FogColour>"
        "</TOD>");
    shift::vfs::VirtualFileSystem tod_vfs;
    tod_vfs.mount(tod_mem, shift::vfs::MountLayer::kBaseDisc);
    world::TodSystem tod;
    std::string terr;
    CHECK(tod.load_from_vfs(tod_vfs, "media/tracks/anthem", &terr));
    CHECK(tod.loaded_tod);
    world::Dynamic24hSkyModel tod_sky(true, &tod);
    const auto ts = tod_sky.evaluate(12.0f);
    CHECK(ts.sun_direction[1] > 0.98f);
    CHECK(std::fabs(ts.fog_rgb[0] - 0.55f) < 1e-4f);

    // Extended MaterialProfile calibration across FH1/FH2/FM3/FM4.
    const auto mp_fh2 = world::material_profile_for_game("fh2");
    const auto mp_fm3 = world::material_profile_for_game("fm3");
    const auto mp_fm4 = world::material_profile_for_game("fm4");
    CHECK(mp_fh2.water_shallow_rgb[2] > mp_fh2.water_shallow_rgb[0]);
    CHECK(mp_fh2.water_foam_strength > mp_fm3.water_foam_strength);
    CHECK(mp_fm4.road_glossiness > mp_fm3.road_glossiness && mp_fm3.road_glossiness > mp_fh2.road_glossiness);
    CHECK(mp_fh2.night_emissive_boost > mp_fm3.night_emissive_boost);
  }

  // 4. Fh2GameModule::showroom_manifest() & Fm3GameModule::showroom_manifest() + ISO/MemoryMount showroom boot (no .col).
  {
    shift::games::fh2::Fh2GameModule fh2;
    const auto fh2_world = fh2.default_world_manifest();
    CHECK(!fh2_world.is_showroom && !fh2_world.pvsz_lookup_vpath.empty() && !fh2_world.filename_map_vpath.empty() &&
          !fh2_world.cubemap_vpath.empty() && !fh2_world.crowd_vpath.empty());
    const auto fh2_room = fh2.showroom_manifest();
    CHECK(fh2_room.is_showroom && fh2_room.world_name == "uiautoshow" &&
          fh2_room.bin_zip_vpath == "media/tracks/uiautoshow/bin.zip" &&
          fh2_room.cubemap_vpath == "media/tracks/uiautoshow/staticcarcubemap.xpr");

    shift::games::fm3::Fm3GameModule fm3;
    const auto fm3_track = fm3.circuit_manifest("LagunaSeca");
    CHECK(!fm3_track.is_showroom && fm3_track.cubemap_vpath == "media/tracks/lagunaseca/staticcarcubemap.xpr" &&
          fm3_track.crowd_vpath == "media/tracks/lagunaseca/ribbon_00/lagunaseca_00.crowd");
    const auto fm3_room = fm3.showroom_manifest();
    CHECK(fm3_room.is_showroom && fm3_room.world_name == "uitrack" &&
          fm3_room.bin_zip_vpath == "media/tracks/uitrack/bin.zip");

    // Boot FM3 showroom purely from MemoryMount (no .col, local-space .rmb.bin + .sky.rmb.bin + stub .crowd).
    const auto rmb_floor = make_synthetic_fm3_rmb();  // triangle at y=0 near (0,0)
    const auto rmb_sky = make_synthetic_fm3_rmb();
    const auto bin_zip = make_stored_zip({
        {"uitrack_001.rmb.bin", rmb_floor},
        {"uitrack_002.sky.rmb.bin", rmb_sky},
    });
    std::vector<uint8_t> stub_crowd(12, 0);
    put_u32_be(stub_crowd, 0, 2u);

    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm3_showroom_iso");
    mem->add_file(fm3_room.bin_zip_vpath, bin_zip);
    mem->add_file(fm3_room.crowd_vpath, stub_crowd);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

    world::CircuitTrackBackend room_be;
    std::string rerr;
    CHECK(room_be.open_from_vfs(vfs, fm3_room, 0, &rerr));
    CHECK(room_be.loaded() && room_be.visual_batches().size() == 2u);
    CHECK((room_be.visual_batches()[1].material_flags & world::kMatSky) != 0u);
    CHECK(room_be.collision().triangle_count() >= 2u);
    CHECK(std::fabs(room_be.floor_y()) < 1e-3f);

    // Boot FH2 showroom purely from MemoryMount (no .col).
    auto mem2 = std::make_shared<shift::vfs::MemoryMount>("fh2_showroom_iso");
    mem2->add_file(fh2_room.bin_zip_vpath, make_stored_zip({{"uiautoshowout.00001.rmb.bin", rmb_floor}}));
    shift::vfs::VirtualFileSystem vfs2;
    vfs2.mount(mem2, shift::vfs::MountLayer::kBaseDisc);
    world::OpenWorldBackend fh2_room_be;
    CHECK(fh2_room_be.open_from_vfs(vfs2, fh2_room, 0.0, 0.0, 100.0, &rerr));
    CHECK(fh2_room_be.loaded() && fh2_room_be.visual_batches().size() == 1u);
    CHECK(fh2_room_be.collision().triangle_count() >= 2u);
  }
}

void test_mg1_unified_lifecycle_and_layering() {
  // (a) Enforce strict acyclic layering: zero `#include "games/` or `#include <games/` under `libs/`.
  {
    auto find_repo_root = []() -> fs::path {
      std::error_code ec;
#ifdef SHIFT_SOURCE_DIR
      {
        const fs::path p(SHIFT_SOURCE_DIR);
        if (fs::is_directory(p / "libs", ec) && fs::is_directory(p / "games", ec)) return p;
      }
#endif
      {
        fs::path p = fs::path(__FILE__).parent_path().parent_path();
        if (fs::is_directory(p / "libs", ec) && fs::is_directory(p / "games", ec)) return p;
      }
      fs::path cur = fs::current_path(ec);
      for (int depth = 0; depth < 6 && !cur.empty(); ++depth) {
        if (fs::is_directory(cur / "libs", ec) && fs::is_directory(cur / "games", ec)) return cur;
        if (!cur.has_parent_path() || cur.parent_path() == cur) break;
        cur = cur.parent_path();
      }
      return {};
    };

    const fs::path repo_root = find_repo_root();
    CHECK(!repo_root.empty());
    if (!repo_root.empty()) {
      const fs::path libs_dir = repo_root / "libs";
      size_t files_scanned = 0;
      size_t violations = 0;
      std::error_code ec;
      for (const auto& entry : fs::recursive_directory_iterator(libs_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext != ".h" && ext != ".hpp" && ext != ".hh" && ext != ".c" && ext != ".cc" && ext != ".cpp" &&
            ext != ".cxx" && ext != ".inl" && ext != ".mm") {
          continue;
        }
        ++files_scanned;
        std::ifstream in(entry.path());
        std::string line;
        size_t line_no = 0;
        while (std::getline(in, line)) {
          ++line_no;
          size_t pos = 0;
          while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
          if (pos >= line.size() || line[pos] != '#') continue;
          ++pos;
          while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
          if (line.compare(pos, 7, "include") != 0) continue;
          pos += 7;
          while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
          if (pos >= line.size() || (line[pos] != '"' && line[pos] != '<')) continue;
          ++pos;
          if (line.compare(pos, 6, "games/") == 0) {
            std::fprintf(stderr, "LAYERING VIOLATION %s:%zu: %s\n",
                         fs::relative(entry.path(), repo_root, ec).string().c_str(), line_no, line.c_str());
            ++violations;
          }
        }
      }
      CHECK(files_scanned >= 50u);
      CHECK(violations == 0u);
    }
  }

  // (b) Unified TitleRegistry resolves fh1, fh2, fm3, fm4, and demo_arcade with exact playable_runtime_ready() flags.
  shift::TitleRegistry reg;
  shift::games::fh1::register_all_builtin_games(reg);
  shift::games::fh2::register_fh2_module(reg);
  shift::games::fm3::register_fm3_module(reg);
  shift::games::demo_arcade::register_demo_arcade_module(reg);

  CHECK(reg.size() == 5u);
  const shift::IGameModule* fh1_mod = reg.find("fh1");
  const shift::IGameModule* fh2_mod = reg.find("fh2");
  const shift::IGameModule* fm3_mod = reg.find("fm3");
  const shift::IGameModule* fm4_mod = reg.find("fm4");
  const shift::IGameModule* arc_mod = reg.find("demo_arcade");

  CHECK(fh1_mod != nullptr && fh1_mod->playable_runtime_ready());
  CHECK(fh2_mod != nullptr && fh2_mod->playable_runtime_ready());
  CHECK(fm3_mod != nullptr && fm3_mod->playable_runtime_ready());
  CHECK(arc_mod != nullptr && arc_mod->playable_runtime_ready());
  CHECK(fm4_mod != nullptr && !fm4_mod->playable_runtime_ready());

  // (c) DemoArcadeGameModule boots its builtin JSON catalog + procedural oval world cleanly via polymorphic interfaces.
  if (arc_mod) {
    CHECK(arc_mod->descriptor().id == "demo_arcade");
    CHECK(arc_mod->descriptor().short_name == "ARC");
    CHECK(arc_mod->descriptor().format_family == shift::FormatFamilyKind::kThirdParty);
    CHECK(arc_mod->default_car_media_name() == "apex_gt_turbo");
    CHECK(arc_mod->default_world_name() == "neon_oval");

    shift::games::demo_arcade::DemoArcadeJsonCatalog arc_cat;
    CHECK(arc_cat.load_builtin_defaults());
    const shift::catalog::IRacingCatalog& icat = arc_cat;
    CHECK(icat.schema_info().detected_profile == "demo_arcade_json");
    CHECK(icat.cars().size() >= 4u && icat.tracks().size() >= 2u && icat.events().size() >= 3u);
    CHECK(icat.find_car_by_media(arc_mod->default_car_media_name()) != nullptr);

    shift::games::demo_arcade::DemoArcadeWorldBackend arc_world;
    CHECK(arc_world.build_procedural_oval());
    const world::IWorldBackend& iworld = arc_world;
    CHECK(iworld.loaded() && iworld.kind() == world::WorldKind::kCircuit);
    CHECK(iworld.manifest().game_id == "demo_arcade" && iworld.manifest().world_name == "neon_oval");
    CHECK(!iworld.scenery_triangles().empty());
    const race::IRacingLineProvider& iline = arc_world.racing_line();
    CHECK(iline.lap_length_m() > 500.0);

    const shift::WorldSpawn spawn = arc_mod->default_spawn();
    double gy = -99.0;
    CHECK(iworld.collision().sample_height(spawn.x, spawn.z, gy) && std::fabs(gy) < 0.05);
  }
}

void test_fm3_disc2_stfs_and_catalog_overlay() {
  struct SynthStfsFile {
    std::string path;  // e.g. "Media/DB/Patch/4048_merge.slt"
    std::vector<uint8_t> data;
    bool contiguous = true;
  };

  auto make_synthetic_stfs_pirs = [](const std::string& display_name,
                                     const std::vector<SynthStfsFile>& files) -> std::vector<uint8_t> {
    constexpr uint32_t kBlock = 0x1000u;
    constexpr uint32_t kDataOff = 0xA000u;
    constexpr uint32_t kEndBlk = 0xFFFFFFu;
    auto put_be16 = [](std::vector<uint8_t>& b, size_t off, uint16_t v) {
      b[off + 0] = uint8_t(v >> 8);
      b[off + 1] = uint8_t(v & 0xFFu);
    };
    auto put_be24 = [](std::vector<uint8_t>& b, size_t off, uint32_t v) {
      b[off + 0] = uint8_t((v >> 16) & 0xFFu);
      b[off + 1] = uint8_t((v >> 8) & 0xFFu);
      b[off + 2] = uint8_t(v & 0xFFu);
    };
    auto put_le24 = [](std::vector<uint8_t>& b, size_t off, uint32_t v) {
      b[off + 0] = uint8_t(v & 0xFFu);
      b[off + 1] = uint8_t((v >> 8) & 0xFFu);
      b[off + 2] = uint8_t((v >> 16) & 0xFFu);
    };

    // Logical block 0 = file table; backing block 0 = L0 hash table; logical block b -> backing block b + 1 (for b < 170).
    struct Entry {
      std::string name;
      int16_t parent = -1;
      bool is_dir = false;
      bool contiguous = true;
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
        const std::string seg =
            (slash == std::string::npos) ? dir_path.substr(pos) : dir_path.substr(pos, slash - pos);
        pos = (slash == std::string::npos) ? dir_path.size() : slash + 1;
        accum = accum.empty() ? seg : (accum + "/" + seg);
        auto dit = dir_index.find(accum);
        if (dit != dir_index.end()) {
          parent = dit->second;
        } else {
          const int16_t idx = static_cast<int16_t>(entries.size());
          entries.push_back(Entry{seg, parent, true, false, 0, 0, 0});
          dir_index[accum] = idx;
          parent = idx;
        }
      }
      return parent;
    };

    uint32_t next_block = 1;  // block 0 reserved for file table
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
      e.contiguous = f.contiguous;
      e.size = static_cast<uint32_t>(f.data.size());
      e.block_count = nblks;

      if (nblks > 0) {
        std::vector<uint32_t> blk_ids;
        if (f.contiguous || nblks == 1) {
          for (uint32_t i = 0; i < nblks; ++i) blk_ids.push_back(next_block++);
        } else {
          // Deliberately allocate non-contiguous out-of-order block chain (b+2, b+0, b+1, ...) to test L0 chaining!
          const uint32_t base = next_block;
          next_block += nblks;
          for (uint32_t i = 0; i < nblks; ++i) {
            blk_ids.push_back(base + ((i + nblks - 1u) % nblks));
          }
        }
        e.start_block = blk_ids[0];
        for (uint32_t i = 0; i < nblks; ++i) {
          const size_t off = size_t(i) * kBlock;
          const size_t len = std::min<size_t>(kBlock, f.data.size() - off);
          BlockPayload bp;
          bp.logical_block = blk_ids[i];
          bp.next_logical = (i + 1u < nblks) ? blk_ids[i + 1u] : kEndBlk;
          bp.bytes.assign(f.data.begin() + static_cast<std::ptrdiff_t>(off),
                          f.data.begin() + static_cast<std::ptrdiff_t>(off + len));
          blocks.push_back(std::move(bp));
        }
      }
      entries.push_back(std::move(e));
    }

    CHECK(next_block < 170u);  // keep synthetic package in single L0 group
    const uint32_t total_backing_blocks = next_block + 1u;  // 1 L0 hash block + `next_block` data blocks
    std::vector<uint8_t> img(kDataOff + total_backing_blocks * kBlock, 0);

    // Header (PIRS, read-only bit 0 set).
    std::memcpy(img.data(), "PIRS", 4);
    put_u32_be(img, 0x0340, 0x971Au);
    put_u32_be(img, 0x0344, 0x00000002u);  // Marketplace / DLC
    put_u32_be(img, 0x0360, shift::kTitleIdFm3);
    img[0x037B] = 0x01u;           // read_only = true
    put_u16_le(img, 0x037C, 1u);   // file_table_block_count = 1
    put_le24(img, 0x037E, 0u);     // file_table_block_number = 0
    put_u32_be(img, 0x0395, next_block);
    put_u32_be(img, 0x03A9, 0u);   // descriptor_type = STFS (0)
    for (size_t i = 0; i < display_name.size() && i < 60; ++i) {
      put_be16(img, 0x0411 + i * 2, static_cast<uint16_t>(static_cast<unsigned char>(display_name[i])));
    }

    // L0 hash table at backing block 0 (offset kDataOff): mark block 0 (file table) end-of-chain.
    put_be24(img, kDataOff + 0u * 24u + 21u, kEndBlk);

    // File table at logical block 0 (backing block 1).
    const size_t ft_off = kDataOff + 1u * kBlock;
    for (size_t i = 0; i < entries.size(); ++i) {
      const size_t eo = ft_off + i * 64u;
      const auto& e = entries[i];
      std::memcpy(img.data() + eo, e.name.data(), e.name.size());
      uint8_t flags = static_cast<uint8_t>(e.name.size() & 0x3Fu);
      if (e.is_dir) flags |= 0x80u;
      if (e.contiguous) flags |= 0x40u;
      img[eo + 0x28] = flags;
      put_le24(img, eo + 0x29, e.block_count);
      put_le24(img, eo + 0x2C, e.block_count);
      put_le24(img, eo + 0x2F, e.start_block);
      put_be16(img, eo + 0x32, static_cast<uint16_t>(e.parent));
      put_u32_be(img, eo + 0x34, e.size);
    }

    // Write data blocks and L0 hash table chain pointers.
    for (const auto& bp : blocks) {
      const size_t backing_off = kDataOff + (bp.logical_block + 1u) * kBlock;
      if (!bp.bytes.empty()) {
        std::memcpy(img.data() + backing_off, bp.bytes.data(), bp.bytes.size());
      }
      put_be24(img, kDataOff + bp.logical_block * 24u + 21u, bp.next_logical);
    }
    return img;
  };

  // Build synthetic base FM3 gamedb.slt + Disc 2 merge.slt & execute.sql overlays.
  const auto base_db = build_sqlite_bytes(R"SQL(
    CREATE TABLE List_CarMake (ID INTEGER PRIMARY KEY, DisplayName TEXT, ManufacturerCode TEXT, CountryID INTEGER, IconPath TEXT);
    INSERT INTO List_CarMake VALUES (1, 'Audi', 'AUD', 4, 'audi.xds');
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, ModelShort TEXT,
                           MediaName TEXT, ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER,
                           IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Data_Car VALUES (10, 2010, 1, 'R8 5.2 FSI', 'R8 V10', 'AUD_R8V10_10', 6, 150000, 580, 1, 1);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, ShortDisplayName TEXT, MediaName TEXT,
                         RibbonIndex INTEGER, ReverseIndex INTEGER, Length REAL, Active INTEGER,
                         IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Tracks VALUES (100, 'Laguna Seca', 'Laguna', 'LagunaSeca', 0, -1, 3602.0, 1, 1, 1);
    CREATE TABLE List_DigitalGauges (Id INTEGER PRIMARY KEY, Name TEXT);
    CREATE TABLE ChampSeries (Id INTEGER PRIMARY KEY, Name TEXT);
  )SQL");

  const auto merge_pack1 = build_sqlite_bytes(R"SQL(
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, MediaName TEXT,
                           ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER,
                           IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Data_Car VALUES (20, 2009, 1, 'R15 TDI', 'AUD_2_R15TDI_09', 10, 1500000, 995, 0, 0);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, MediaName TEXT, RibbonIndex INTEGER, Length REAL,
                         Active INTEGER, IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Tracks VALUES (200, 'Fujimi Kaido Full', 'FujimiKaido', 0, 16600.0, 1, 0, 0);
  )SQL");

  const auto merge_pack2 = build_sqlite_bytes(R"SQL(
    CREATE TABLE Data_Car (Id INTEGER PRIMARY KEY, Year INTEGER, MakeID INTEGER, DisplayName TEXT, MediaName TEXT,
                           ClassID INTEGER, BaseCost INTEGER, PerformanceIndex INTEGER,
                           IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Data_Car VALUES (30, 2010, 1, 'R8 LMS', 'AUD_R8LMS_09', 9, 950000, 880, 0, 0);
    CREATE TABLE Tracks (id INTEGER PRIMARY KEY, DisplayName TEXT, MediaName TEXT, RibbonIndex INTEGER, Length REAL,
                         Active INTEGER, IsInstalled INTEGER, IsPurchased INTEGER);
    INSERT INTO Tracks VALUES (300, 'Nurburgring GP', 'NurburgringF1', 0, 5148.0, 1, 0, 0);
  )SQL");

  const std::string sql_post_1 = "UPDATE Data_Car SET PerformanceIndex = 999, IsInstalled = 1, IsPurchased = 1 WHERE Id = 20;\n";
  const std::string sql_post_2 = "UPDATE Tracks SET IsInstalled = 1, IsPurchased = 1 WHERE id IN (200, 300);\n";

  // Multi-block payload (> 2 blocks = 9500 bytes) to test contiguous AND non-contiguous L0-chained reads + range slicing.
  std::vector<uint8_t> big_payload(9500u);
  for (size_t i = 0; i < big_payload.size(); ++i) big_payload[i] = static_cast<uint8_t>((i * 37u + 13u) & 0xFFu);

  // Package 1: Direct STFS files (tests direct media/db/patch, multi-block contiguous, multi-block non-contiguous chain).
  const auto pirs_direct = make_synthetic_stfs_pirs(
      "Synth Disc 2 Direct Pack",
      {
          {"Media/DB/Patch/4048_merge.slt", merge_pack1, true},
          {"Media/DB/Patch/48005_execute.sql", std::vector<uint8_t>(sql_post_1.begin(), sql_post_1.end()), true},
          {"Media/Tracks/FujimiKaido/contig.bin", big_payload, true},
          {"Media/Tracks/FujimiKaido/chained.bin", big_payload, false},
      });

  // 1. Direct StfsMount::open_buffer tests: directory traversal, read_file, read_file_range, concurrent access.
  {
    auto buf_ptr = std::make_shared<std::vector<uint8_t>>(pirs_direct);
    std::string err;
    auto stfs = shift::vfs::StfsMount::open_buffer(buf_ptr, "synth_pirs", &err);
    CHECK(stfs != nullptr);
    if (stfs) {
      CHECK(stfs->magic() == "PIRS");
      CHECK(stfs->title_id() == shift::kTitleIdFm3);
      CHECK(stfs->display_name() == "Synth Disc 2 Direct Pack");
      CHECK(stfs->file_count() == 4u);
      CHECK(stfs->exists("media/db/patch/4048_merge.slt"));
      CHECK(stfs->exists("media/tracks/fujimikaido/chained.bin"));
      CHECK(stfs->file_size("media/tracks/fujimikaido/chained.bin") == 9500u);
      CHECK(stfs->list_files("media/db/patch").size() == 2u);

      std::vector<uint8_t> out;
      CHECK(stfs->read_file("media/tracks/fujimikaido/contig.bin", out, &err) && out == big_payload);
      CHECK(stfs->read_file("media/tracks/fujimikaido/chained.bin", out, &err) && out == big_payload);

      // Cross-block range read spanning blocks 0 -> 1 -> 2 on both contiguous and non-contiguous chains!
      std::vector<uint8_t> rng_c, rng_nc;
      CHECK(stfs->read_file_range("media/tracks/fujimikaido/contig.bin", 3000u, 5500u, rng_c, &err));
      CHECK(stfs->read_file_range("media/tracks/fujimikaido/chained.bin", 3000u, 5500u, rng_nc, &err));
      const std::vector<uint8_t> expected_slice(big_payload.begin() + 3000, big_payload.begin() + 8500);
      CHECK(rng_c == expected_slice && rng_nc == expected_slice);

      // Out-of-bounds range must fail cleanly.
      CHECK(!stfs->read_file_range("media/tracks/fujimikaido/chained.bin", 9000u, 1000u, rng_nc, &err));

      // Concurrent multi-threaded range reads.
      std::atomic<int> ok_reads{0};
      std::vector<std::thread> threads;
      for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&]() {
          std::vector<uint8_t> tmp;
          for (int i = 0; i < 32; ++i) {
            if (stfs->read_file_range("media/tracks/fujimikaido/chained.bin", 3000u, 5500u, tmp) &&
                tmp == expected_slice) {
              ++ok_reads;
            }
          }
        });
      }
      for (auto& th : threads) th.join();
      CHECK(ok_reads.load() == 128);
    }
  }

  // Package 2: ForzaTech Disc 2 DLCZips structure (0035_pri_65.zip + zipmount.xml -> NurburgringF1_pri_65.zip).
  const auto overlay_zip = make_stored_zip({
      {"media/db/patch/4053_merge.slt", merge_pack2},
      {"media/db/patch/69005_execute.sql", std::vector<uint8_t>(sql_post_2.begin(), sql_post_2.end())},
      {"media/cars/AUD_R8LMS_09/carattribs.xml", {'<', 'c', '/', '>'}},
  });
  const auto track_bin_zip = make_stored_zip({
      {"nurburgringf1out.sky.rmb.bin", {'S', 'K', 'Y', '1'}},
  });
  const std::string zipmount_xml =
      "<?xml version=\"1.0\" ?>\n"
      "<zipmount>\n"
      "  <zip Name=\"NurburgringF1_pri_65.zip\" Mount=\"game:\\Media\\Tracks\\NurburgringF1\\bin\\\" />\n"
      "</zipmount>\n";
  const auto pirs_dlczips = make_synthetic_stfs_pirs(
      "Synth Disc 2 DLCZips Pack",
      {
          {"Media/DLCZips/0035_pri_65.zip", overlay_zip, true},
          {"Media/DLCZips/NurburgringF1_pri_65.zip", track_bin_zip, true},
          {"Media/DLCZips/zipmount.xml", std::vector<uint8_t>(zipmount_xml.begin(), zipmount_xml.end()), true},
      });

  // 2. Host Disc 2 directory mount via Fm3GameModule::mount_disc2 + automatic Fm3GameModule::open_catalog!
  {
    TempDir tmp("fm3_disc2_dir");
    write_bytes(tmp.path / "disc2/Content/0000000000000000/4D53084D/00000002/4D53084D0CCF0030", pirs_direct);
    write_bytes(tmp.path / "disc2/Content/0000000000000000/4D53084D/00000002/4D53084D0CCF0035", pirs_dlczips);
    write_text(tmp.path / "disc2/Media/disc2_loose.txt", "loose_ok");

    shift::vfs::VirtualFileSystem vfs;
    auto base_mem = std::make_shared<shift::vfs::MemoryMount>("fm3_d1");
    base_mem->add_file("media/db/gamedb.slt", base_db);
    vfs.mount(base_mem, shift::vfs::MountLayer::kBaseDisc);

    size_t pkgs = 0;
    std::string err;
    CHECK(shift::games::fm3::Fm3GameModule::mount_disc2(vfs, tmp.path / "disc2", &pkgs, &err));
    CHECK(pkgs == 2u);
    CHECK(!vfs.exists("media/disc2_loose.txt"));
    CHECK(vfs.exists("media/cars/aud_r8lms_09/carattribs.xml"));
    CHECK(vfs.exists("media/tracks/nurburgringf1/bin/nurburgringf1out.sky.rmb.bin"));

    std::vector<uint8_t> sky_out;
    CHECK(vfs.read_file("media/tracks/nurburgringf1/bin/nurburgringf1out.sky.rmb.bin", sky_out, &err));
    CHECK(std::string(sky_out.begin(), sky_out.end()) == "SKY1");

    shift::games::fm3::Fm3GameModule fm3;
    auto cat = fm3.open_catalog(vfs, &err);
    CHECK(cat != nullptr);
    if (cat) {
      CHECK(cat->schema_info().patches_applied.size() == 4u);
      CHECK(cat->cars().size() == 3u);
      CHECK(cat->tracks().size() == 3u);
      CHECK(cat->find_car(20) != nullptr && cat->find_car(20)->performance_index == 999);
      CHECK(cat->find_car(30) != nullptr && cat->find_car_by_media("AUD_R8LMS_09") != nullptr);
      CHECK(cat->find_track(200) != nullptr && cat->find_track(300) != nullptr);
    }
  }

  // 3. Disc 2 XISO image with embedded STFS package (zero-extraction streaming XISO -> STFS -> NestedZip!).
  {
    constexpr size_t kSec = 2048u;
    const size_t pkg_secs = (pirs_dlczips.size() + kSec - 1u) / kSec;
    std::vector<uint8_t> iso((36u + pkg_secs) * kSec, 0);
    std::memcpy(iso.data() + 32u * kSec, "MICROSOFT*XBOX*MEDIA", 20);
    put_u32_le(iso, 32u * kSec + 20, 33u);   // root dir sector
    put_u32_le(iso, 32u * kSec + 24, 2048u); // root dir size

    auto write_gdfx = [&](size_t sec, size_t off, uint32_t fsec, uint32_t fsz, uint8_t attr, std::string_view name) {
      const size_t p = sec * kSec + off;
      put_u16_le(iso, p + 0, 0);
      put_u16_le(iso, p + 2, 0);
      put_u32_le(iso, p + 4, fsec);
      put_u32_le(iso, p + 8, fsz);
      iso[p + 12] = attr;
      iso[p + 13] = static_cast<uint8_t>(name.size());
      std::memcpy(iso.data() + p + 14, name.data(), name.size());
    };
    // Sector 33: root -> "Content" (34) -> "00000002" (35) -> "4D53084D0CCF0035" (36..)
    write_gdfx(33, 0, 34, kSec, 0x10, "Content");
    write_gdfx(34, 0, 35, kSec, 0x10, "00000002");
    write_gdfx(35, 0, 36, static_cast<uint32_t>(pirs_dlczips.size()), 0x20, "4D53084D0CCF0035");
    std::memcpy(iso.data() + 36u * kSec, pirs_dlczips.data(), pirs_dlczips.size());

    TempDir tmp("fm3_disc2_iso");
    const fs::path iso_path = tmp.path / "fm3_disc2_synth.iso";
    write_bytes(iso_path, iso);

    shift::vfs::VirtualFileSystem vfs;
    auto base_mem = std::make_shared<shift::vfs::MemoryMount>("fm3_d1_iso");
    base_mem->add_file("media/db/gamedb.slt", base_db);
    vfs.mount(base_mem, shift::vfs::MountLayer::kBaseDisc);

    size_t pkgs = 0;
    std::string err;
    CHECK(shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, iso_path, shift::vfs::MountPriority::kDisc2, &pkgs, &err));
    CHECK(pkgs == 1u);
    CHECK(vfs.exists("media/cars/aud_r8lms_09/carattribs.xml"));

    shift::games::fm3::Fm3GameModule fm3;
    auto cat = fm3.open_catalog(vfs, &err);
    CHECK(cat != nullptr);
    if (cat) {
      CHECK(cat->cars().size() == 2u && cat->find_car(30) != nullptr);
      CHECK(cat->tracks().size() == 2u && cat->find_track(300) != nullptr);
    }
  }
}

void test_fm4_multi_tod_ibl_and_pirelli_physics() {
  // 1. FM4-13/14: parse_ibl_tod_preset + ibl_tod_preset_name + MultiTodIblLightingModel calibration.
  {
    CHECK(world::parse_ibl_tod_preset("morning") == world::IblTodPreset::kMorning);
    CHECK(world::parse_ibl_tod_preset("DAWN") == world::IblTodPreset::kMorning);
    CHECK(world::parse_ibl_tod_preset("sunrise") == world::IblTodPreset::kMorning);
    CHECK(world::parse_ibl_tod_preset("noon") == world::IblTodPreset::kNoon);
    CHECK(world::parse_ibl_tod_preset("Midday") == world::IblTodPreset::kNoon);
    CHECK(world::parse_ibl_tod_preset("afternoon") == world::IblTodPreset::kAfternoon);
    CHECK(world::parse_ibl_tod_preset("golden") == world::IblTodPreset::kAfternoon);
    CHECK(world::parse_ibl_tod_preset("dusk") == world::IblTodPreset::kDusk);
    CHECK(world::parse_ibl_tod_preset("Sunset") == world::IblTodPreset::kDusk);
    CHECK(world::parse_ibl_tod_preset("night") == world::IblTodPreset::kNight);
    CHECK(world::parse_ibl_tod_preset("twilight") == world::IblTodPreset::kNight);
    CHECK(world::parse_ibl_tod_preset("") == world::IblTodPreset::kNoon);
    CHECK(world::parse_ibl_tod_preset("unknown") == world::IblTodPreset::kNoon);

    CHECK(std::string_view(world::ibl_tod_preset_name(world::IblTodPreset::kMorning)) == "morning");
    CHECK(std::string_view(world::ibl_tod_preset_name(world::IblTodPreset::kNoon)) == "noon");
    CHECK(std::string_view(world::ibl_tod_preset_name(world::IblTodPreset::kAfternoon)) == "afternoon");
    CHECK(std::string_view(world::ibl_tod_preset_name(world::IblTodPreset::kDusk)) == "dusk");
    CHECK(std::string_view(world::ibl_tod_preset_name(world::IblTodPreset::kNight)) == "night");

    world::WorldManifest fm4_manifest{};
    fm4_manifest.game_id = "fm4";
    fm4_manifest.world_name = "BerneseAlps";
    fm4_manifest.kind = world::WorldKind::kCircuit;
    fm4_manifest.cubemap_vpath = "media/tracks/bernesealps/staticcarcubemap.xpr";

    auto m_morning = world::create_sky_lighting_model(fm4_manifest, nullptr, world::IblTodPreset::kMorning);
    auto m_noon = world::create_sky_lighting_model(fm4_manifest, nullptr, world::IblTodPreset::kNoon);
    auto m_afternoon = world::create_sky_lighting_model(fm4_manifest, nullptr, world::IblTodPreset::kAfternoon);
    auto m_dusk = world::create_sky_lighting_model(fm4_manifest, nullptr, world::IblTodPreset::kDusk);
    auto m_night = world::create_sky_lighting_model(fm4_manifest, nullptr, world::IblTodPreset::kNight);

    CHECK(m_morning && m_morning->kind() == world::SkyLightingKind::kMultiTodIbl);
    CHECK(m_noon && m_noon->kind() == world::SkyLightingKind::kMultiTodIbl);
    CHECK(m_afternoon && m_afternoon->kind() == world::SkyLightingKind::kMultiTodIbl);
    CHECK(m_dusk && m_dusk->kind() == world::SkyLightingKind::kMultiTodIbl);
    CHECK(m_night && m_night->kind() == world::SkyLightingKind::kMultiTodIbl);

    const auto s_morning = m_morning->evaluate(8.0f);
    const auto s_noon = m_noon->evaluate(12.0f);
    const auto s_afternoon = m_afternoon->evaluate(16.0f);
    const auto s_dusk = m_dusk->evaluate(19.0f);
    const auto s_night = m_night->evaluate(23.0f);

    CHECK(s_morning.cubemap_vpath == fm4_manifest.cubemap_vpath);

    // Sun elevations: Noon (~58 deg) > Afternoon (~30 deg) > Morning (~18 deg) > Dusk (~8 deg).
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    const float e_morning = std::asin(s_morning.sun_direction[1]) * kRadToDeg;
    const float e_noon = std::asin(s_noon.sun_direction[1]) * kRadToDeg;
    const float e_afternoon = std::asin(s_afternoon.sun_direction[1]) * kRadToDeg;
    const float e_dusk = std::asin(s_dusk.sun_direction[1]) * kRadToDeg;
    CHECK(e_morning > 15.0f && e_morning < 21.0f);
    CHECK(e_noon > 54.0f && e_noon < 62.0f);
    CHECK(e_afternoon > 27.0f && e_afternoon < 33.0f);
    CHECK(e_dusk > 5.0f && e_dusk < 11.0f);
    CHECK(e_noon > e_afternoon && e_afternoon > e_morning && e_morning > e_dusk);
    CHECK(s_morning.sun_direction[0] > 0.0f && s_dusk.sun_direction[0] < 0.0f);

    // Distinct sky/horizon/SH/fog/exposure calibration across Morning, Noon, Afternoon, Dusk, Night.
    CHECK(std::fabs(s_morning.exposure - 1.04f) < 1e-4f);
    CHECK(std::fabs(s_noon.exposure - 1.00f) < 1e-4f);
    CHECK(std::fabs(s_afternoon.exposure - 1.02f) < 1e-4f);
    CHECK(std::fabs(s_dusk.exposure - 1.08f) < 1e-4f);
    CHECK(s_dusk.fog_density > s_morning.fog_density && s_morning.fog_density > s_noon.fog_density);
    CHECK(s_noon.sky_horizon_rgb[2] > s_noon.sky_horizon_rgb[0]);          // clean white-blue noon horizon
    CHECK(s_afternoon.sky_horizon_rgb[0] > s_afternoon.sky_horizon_rgb[2]);  // warm golden afternoon horizon
    CHECK((s_dusk.sky_horizon_rgb[0] - s_dusk.sky_horizon_rgb[2]) >
          (s_morning.sky_horizon_rgb[0] - s_morning.sky_horizon_rgb[2]));  // dusk sunset much redder than morning mist
    CHECK(s_morning.sky_top_rgb[2] > s_dusk.sky_top_rgb[2]);               // morning zenith brighter blue than dusk
    CHECK(s_dusk.sky_top_rgb[2] > s_night.sky_top_rgb[2]);                 // night sky darkest navy
    CHECK(s_morning.sh_top_rgb[2] > s_morning.sh_bottom_rgb[2]);           // distinct hemisphere SH top vs bottom
    CHECK(s_dusk.sh_bottom_rgb[0] > s_dusk.sh_bottom_rgb[2]);              // warm dusk bounce SH bottom
  }

  // 2. FM4-18: handling_policy_for_game("fm4") Pirelli 360 Hz calibration & 3-zone camber thermal/grip gain vs FM3.
  {
    const auto p_fm4 = drive::handling_policy_for_game("fm4");
    const auto p_fm3 = drive::handling_policy_for_game("fm3");
    const auto p_fh1 = drive::handling_policy_for_game("fh1");
    CHECK(p_fm4.kind == drive::HandlingPolicyKind::kMotorsportPirelli);
    CHECK(std::fabs(p_fm4.substep_hz - 360.0) < 1e-6);
    CHECK(p_fm4.enable_thermal_wear && p_fm4.enable_fuel_mass && p_fm4.enable_brake_fade);
    CHECK(!p_fm4.simulation_steering);
    CHECK(std::fabs(p_fm4.optimal_tyre_temp_c - 96.0) < 1e-6);
    CHECK(std::fabs(p_fm4.pirelli_camber_sensitivity - 0.14) < 1e-6);
    CHECK(std::fabs(p_fm4.pirelli_carcass_flex_gain - 0.18) < 1e-6);
    CHECK(p_fm3.pirelli_camber_sensitivity == 0.0 && p_fm3.pirelli_carcass_flex_gain == 0.0);
    CHECK(p_fh1.pirelli_camber_sensitivity == 0.0 && !p_fh1.enable_thermal_wear);

    auto make_test_car = []() {
      drive::CarParams cp{};
      const double r = 0.33;
      cp.wheel_centres = {drive::Vec3{-0.78, r, 1.30}, drive::Vec3{0.78, r, 1.30}, drive::Vec3{-0.79, r, -1.25},
                          drive::Vec3{0.79, r, -1.25}};
      cp.tyre_radius = {r, r, r, r};
      cp.centre_of_mass = {0.0, 0.48, 0.04};
      cp.physics_hz = 360.0;
      return cp;
    };

    drive::MotorsportTuning tune_opt{};
    tune_opt.camber_front_deg = -2.0;
    tune_opt.camber_rear_deg = -1.8;

    drive::MotorsportTuning tune_zero{};
    tune_zero.camber_front_deg = 0.0;
    tune_zero.camber_rear_deg = 0.0;

    drive::CarParams cp_opt = make_test_car();
    drive::apply_tuning_to_car_params(tune_opt, cp_opt);
    drive::CarParams cp_zero = make_test_car();
    drive::apply_tuning_to_car_params(tune_zero, cp_zero);

    drive::Vehicle v_fm4(cp_opt), v_fm3(cp_opt), v_fm4_zero(cp_zero);
    v_fm4.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 42.0);
    v_fm3.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 42.0);
    v_fm4_zero.launch(drive::Vec3{0.0, 0.0, 0.0}, 0.0, 42.0);

    drive::ConsumablesState c_fm4{}, c_fm3{}, c_fm4_zero{};
    drive::init_consumables(c_fm4, cp_opt, tune_opt, 55.0);
    drive::init_consumables(c_fm3, cp_opt, tune_opt, 55.0);
    drive::init_consumables(c_fm4_zero, cp_zero, tune_zero, 55.0);

    // Pre-warm all tyres near the optimal operating window (~92 C) to measure pure camber + carcass behavior.
    for (size_t i = 0; i < drive::kWheels; ++i) {
      c_fm4.tyres[i].temp_inner_c = c_fm4.tyres[i].temp_mid_c = c_fm4.tyres[i].temp_outer_c = 92.0;
      c_fm3.tyres[i].temp_inner_c = c_fm3.tyres[i].temp_mid_c = c_fm3.tyres[i].temp_outer_c = 92.0;
      c_fm4_zero.tyres[i].temp_inner_c = c_fm4_zero.tyres[i].temp_mid_c = c_fm4_zero.tyres[i].temp_outer_c = 92.0;
    }

    drive::FlatGround flat(0.0);
    drive::Input corner{};
    corner.throttle = 0.85;
    corner.steer = 0.24;
    for (int step = 0; step < 240; ++step) {
      v_fm4.step(corner, flat);
      v_fm3.step(corner, flat);
      v_fm4_zero.step(corner, flat);
      drive::step_consumables(c_fm4, v_fm4, tune_opt, p_fm4, drive::Vehicle::kStep);
      drive::step_consumables(c_fm3, v_fm3, tune_opt, p_fm3, drive::Vehicle::kStep);
      drive::step_consumables(c_fm4_zero, v_fm4_zero, tune_zero, p_fm4, drive::Vehicle::kStep);
    }

    // Pirelli inner-to-outer thermal gradient under -2.0 deg camber is stronger than FM3 baseline.
    const double fm4_front_spread =
        ((c_fm4.tyres[0].temp_inner_c - c_fm4.tyres[0].temp_outer_c) +
         (c_fm4.tyres[1].temp_inner_c - c_fm4.tyres[1].temp_outer_c)) *
        0.5;
    const double fm3_front_spread =
        ((c_fm3.tyres[0].temp_inner_c - c_fm3.tyres[0].temp_outer_c) +
         (c_fm3.tyres[1].temp_inner_c - c_fm3.tyres[1].temp_outer_c)) *
        0.5;
    CHECK(fm4_front_spread > fm3_front_spread);

    // Optimal -2.0 deg negative camber yields measurable Pirelli grip bonus vs both FM3 baseline and 0 deg camber.
    const double fm4_front_grip = 0.5 * (c_fm4.tyres[0].grip_multiplier + c_fm4.tyres[1].grip_multiplier);
    const double fm3_front_grip = 0.5 * (c_fm3.tyres[0].grip_multiplier + c_fm3.tyres[1].grip_multiplier);
    const double fm4_zero_grip = 0.5 * (c_fm4_zero.tyres[0].grip_multiplier + c_fm4_zero.tyres[1].grip_multiplier);
    CHECK(fm4_front_grip > fm3_front_grip + 0.015);
    CHECK(fm4_front_grip > fm4_zero_grip + 0.015);
    CHECK(fm4_front_grip <= 1.08);

    // Overheated Pirelli tyres (> 115 C) exhibit realistic sharper thermal dropoff than optimal window & FM3.
    drive::ConsumablesState c_hot_fm4 = c_fm4;
    drive::ConsumablesState c_hot_fm3 = c_fm3;
    for (size_t i = 0; i < drive::kWheels; ++i) {
      c_hot_fm4.tyres[i].temp_inner_c = c_hot_fm4.tyres[i].temp_mid_c = c_hot_fm4.tyres[i].temp_outer_c = 148.0;
      c_hot_fm3.tyres[i].temp_inner_c = c_hot_fm3.tyres[i].temp_mid_c = c_hot_fm3.tyres[i].temp_outer_c = 148.0;
    }
    drive::step_consumables(c_hot_fm4, v_fm4, tune_opt, p_fm4, drive::Vehicle::kStep);
    drive::step_consumables(c_hot_fm3, v_fm3, tune_opt, p_fm3, drive::Vehicle::kStep);
    CHECK(c_hot_fm4.tyres[0].grip_multiplier < fm4_front_grip - 0.15);
    CHECK(c_hot_fm4.tyres[0].grip_multiplier < c_hot_fm3.tyres[0].grip_multiplier);
  }

  // 3. FM4-19: shape_simulation_steering Normal vs Simulation Steering behavior.
  {
    CHECK(std::fabs(drive::shape_simulation_steering(0.0, 40.0, 0.5, false)) < 1e-9);
    CHECK(std::fabs(drive::shape_simulation_steering(0.0, 40.0, 0.5, true)) < 1e-9);

    // Direct 1:1 authority at high speed in Simulation Steering vs speed-smoothed Normal mode.
    const double sim_hi = drive::shape_simulation_steering(0.7, 55.0, 0.0, true);
    const double norm_hi = drive::shape_simulation_steering(0.7, 55.0, 0.0, false);
    CHECK(std::fabs(sim_hi - 0.7) < 1e-9);
    CHECK(norm_hi > 0.35 && norm_hi < sim_hi - 0.10);

    // Unassisted counter-steer linearity in Simulation Steering vs damped counter-steer in Normal mode.
    const double sim_cs_half = drive::shape_simulation_steering(-0.4, 40.0, 0.9, true);
    const double sim_cs_full = drive::shape_simulation_steering(-0.8, 40.0, 0.9, true);
    CHECK(std::fabs(sim_cs_half + 0.4) < 1e-9);
    CHECK(std::fabs(sim_cs_full + 0.8) < 1e-9);
    CHECK(std::fabs(sim_cs_full - 2.0 * sim_cs_half) < 1e-9);

    const double norm_no_yaw = drive::shape_simulation_steering(-0.6, 40.0, 0.0, false);
    const double norm_counter = drive::shape_simulation_steering(-0.6, 40.0, 0.9, false);
    const double sim_counter = drive::shape_simulation_steering(-0.6, 40.0, 0.9, true);
    CHECK(std::fabs(norm_counter) < std::fabs(norm_no_yaw));
    CHECK(std::fabs(norm_no_yaw) < std::fabs(sim_counter));

    // Out-of-range inputs clamp cleanly to [-1, +1].
    CHECK(std::fabs(drive::shape_simulation_steering(1.5, 20.0, 0.0, true) - 1.0) < 1e-9);
    CHECK(std::fabs(drive::shape_simulation_steering(-1.5, 20.0, 0.0, false) + 1.0) < 0.35);
  }
}

void test_dds_3d_lut_rgba16_parser() {
  auto make_lut_dds = [](uint32_t w, uint32_t h, uint32_t d, uint32_t bpp, uint32_t r_mask, uint32_t g_mask,
                         uint32_t b_mask, uint32_t a_mask, bool bgra_order) {
    constexpr size_t kHdr = 128u;
    const size_t voxels = size_t(w) * size_t(h) * size_t(d);
    std::vector<uint8_t> buf(kHdr + voxels * 4u, 0u);
    std::memcpy(buf.data(), "DDS ", 4);
    put_u32_le(buf, 4, 124u);       // dwSize
    put_u32_le(buf, 12, h);         // dwHeight
    put_u32_le(buf, 16, w);         // dwWidth
    put_u32_le(buf, 24, d);         // dwDepth
    put_u32_le(buf, 76, 32u);       // ddpf.dwSize
    put_u32_le(buf, 88, bpp);       // ddpf.dwRGBBitCount
    put_u32_le(buf, 92, r_mask);    // ddpf.dwRBitMask
    put_u32_le(buf, 96, g_mask);    // ddpf.dwGBitMask
    put_u32_le(buf, 100, b_mask);   // ddpf.dwBBitMask
    put_u32_le(buf, 104, a_mask);   // ddpf.dwABitMask

    for (uint32_t z = 0; z < d; ++z) {
      for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
          const size_t idx = (size_t(z) * size_t(h) + size_t(y)) * size_t(w) + size_t(x);
          const uint8_t r = static_cast<uint8_t>(x * 17u);
          const uint8_t g = static_cast<uint8_t>(y * 17u);
          const uint8_t b = static_cast<uint8_t>(z * 17u);
          const uint8_t a = static_cast<uint8_t>((x + y + z) * 5u);
          const size_t off = kHdr + idx * 4u;
          if (bgra_order) {
            buf[off + 0] = b;
            buf[off + 1] = g;
            buf[off + 2] = r;
            buf[off + 3] = a;
          } else {
            buf[off + 0] = r;
            buf[off + 1] = g;
            buf[off + 2] = b;
            buf[off + 3] = a;
          }
        }
      }
    }
    return buf;
  };

  std::vector<uint8_t> rgba;

  // 1. Valid BGRA8 16x16x16 DDS (matching retail 0x00FF0000 / 0x0000FF00 / 0x000000FF / 0xFF000000 masks).
  {
    const auto dds =
        make_lut_dds(16u, 16u, 16u, 32u, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0xFF000000u, true);
    CHECK(world::parse_dds_3d_lut_rgba16(dds, rgba));
    CHECK(rgba.size() == 16u * 16u * 16u * 4u);
    for (uint32_t z = 0; z < 16u; ++z) {
      for (uint32_t y = 0; y < 16u; ++y) {
        for (uint32_t x = 0; x < 16u; ++x) {
          const size_t off = ((size_t(z) * 16u + size_t(y)) * 16u + size_t(x)) * 4u;
          CHECK(rgba[off + 0] == static_cast<uint8_t>(x * 17u));
          CHECK(rgba[off + 1] == static_cast<uint8_t>(y * 17u));
          CHECK(rgba[off + 2] == static_cast<uint8_t>(z * 17u));
          CHECK(rgba[off + 3] == static_cast<uint8_t>((x + y + z) * 5u));
        }
      }
    }
  }

  // 2. Valid RGBA8 16x16x16 DDS.
  {
    const auto dds =
        make_lut_dds(16u, 16u, 16u, 32u, 0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0xFF000000u, false);
    CHECK(world::parse_dds_3d_lut_rgba16(dds, rgba));
    CHECK(rgba.size() == 16u * 16u * 16u * 4u);
    const size_t sample_off = ((size_t(11) * 16u + size_t(7)) * 16u + size_t(3)) * 4u;
    CHECK(rgba[sample_off + 0] == static_cast<uint8_t>(3u * 17u));
    CHECK(rgba[sample_off + 1] == static_cast<uint8_t>(7u * 17u));
    CHECK(rgba[sample_off + 2] == static_cast<uint8_t>(11u * 17u));
    CHECK(rgba[sample_off + 3] == static_cast<uint8_t>((3u + 7u + 11u) * 5u));
  }

  // 3. Zero AMask sets alpha=255; zero RGB masks default to BGRA8.
  {
    const auto dds = make_lut_dds(16u, 16u, 16u, 32u, 0u, 0u, 0u, 0u, true);
    CHECK(world::parse_dds_3d_lut_rgba16(dds, rgba));
    CHECK(rgba.size() == 16u * 16u * 16u * 4u);
    const size_t sample_off = ((size_t(15) * 16u + size_t(4)) * 16u + size_t(2)) * 4u;
    CHECK(rgba[sample_off + 0] == static_cast<uint8_t>(2u * 17u));
    CHECK(rgba[sample_off + 1] == static_cast<uint8_t>(4u * 17u));
    CHECK(rgba[sample_off + 2] == static_cast<uint8_t>(15u * 17u));
    CHECK(rgba[sample_off + 3] == 255u);
  }

  // 4. Truncated, bad magic, wrong dimensions, and wrong bpp must return false.
  {
    auto valid = make_lut_dds(16u, 16u, 16u, 32u, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0xFF000000u, true);

    std::vector<uint8_t> truncated(valid.begin(), valid.end() - 1);
    CHECK(!world::parse_dds_3d_lut_rgba16(truncated, rgba));
    CHECK(rgba.empty());

    auto bad_magic = valid;
    bad_magic[3] = 'X';
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_magic, rgba));

    auto bad_dwsize = valid;
    put_u32_le(bad_dwsize, 4, 120u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_dwsize, rgba));

    auto bad_width = valid;
    put_u32_le(bad_width, 16, 32u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_width, rgba));

    auto bad_height = valid;
    put_u32_le(bad_height, 12, 8u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_height, rgba));

    auto bad_depth = valid;
    put_u32_le(bad_depth, 24, 1u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_depth, rgba));

    auto bad_ddpf = valid;
    put_u32_le(bad_ddpf, 76, 16u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_ddpf, rgba));

    auto bad_bpp = valid;
    put_u32_le(bad_bpp, 88, 24u);
    CHECK(!world::parse_dds_3d_lut_rgba16(bad_bpp, rgba));
  }
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      return run_corpus();
    }
  }
  test_core_and_registry();
  test_vfs_layout_and_codecs();
  test_setup_fingerprinting();
  test_catalog_and_parameterized_restrictions();
  test_catalog_fh2_physics_and_ratings();
  test_catalog_cylinders_aspiration_and_oem_paints();
  test_pillar1_carbin_fev_xma_mlp_saves_mods();
  test_pillar3_world_backends_and_cartridges();
  test_pillar2_motorsport_physics_tuning_ai_pits();
  test_pillar3_audio_music_vo_and_fmv();
  test_pillar4_streaming_zip_recordings_and_demo_arcade();
  test_pillar1a_crowd_vfs_tod_lighting_showrooms();
  test_mg1_unified_lifecycle_and_layering();
  test_fm3_disc2_stfs_and_catalog_overlay();
  test_fm4_multi_tod_ibl_and_pirelli_physics();
  test_dds_3d_lut_rgba16_parser();
  if (g_failures) {
    std::fprintf(stderr, "multi_game_arch_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("multi_game_arch_tests: all synthetic checks passed\n");
  return 0;
}
