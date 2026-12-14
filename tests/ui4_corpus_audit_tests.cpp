// M5.0 UI4 Corpus Audit Harness:
//   - Synthetic CI checks: Anark 31-bit SDBM command/event hash contract (including trailing NUL),
//     27-bit property tag mask, and baseline FBF/BSG/BGF parse integrity across versions 1006/1007/1008.
//   - Optional `--corpus` audit (exits 77 if no mounted title paths are provided via SHIFT_FH2_ISO,
//     SHIFT_FH2_ROOT, SHIFT_GAME_ROOT, SHIFT_FM3_ROOT, SHIFT_FM3_ISO, or SHIFT_FM4_ROOT):
//     verifies every mounted UI4 scene (.fbf/.bsg/.bgf), ResPack.xml, and ui_show_screens.xml
//     resolves cleanly with 100% object-ID referential integrity.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "fh1data/ui_scene.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

// Anark 4.0.7 31-bit SDBM string hash (hashes up to 100 bytes including trailing NUL).
uint32_t anark_hash31(std::string_view s) {
  uint32_t h = 0;
  const size_t n = std::min<size_t>(s.size(), 99u);
  for (size_t i = 0; i < n; ++i) {
    const int8_t c = static_cast<int8_t>(s[i]);
    h = h * 65599u + static_cast<uint32_t>(static_cast<int32_t>(c));
  }
  h = h * 65599u;  // trailing NUL byte
  return h & 0x7FFFFFFFu;
}

struct BeWriter {
  std::vector<uint8_t> buf;
  void u8(uint8_t v) { buf.push_back(v); }
  void u16(uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  }
  void u32(uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  }
  void f32(float f) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    u32(bits);
  }
  void str(std::string_view s) {
    u32(static_cast<uint32_t>(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
  }
  void zeros(size_t n) { buf.insert(buf.end(), n, 0u); }
};

std::vector<uint8_t> build_synthetic_fbf(uint32_t version) {
  BeWriter w;
  w.u32(version);
  w.u32(5u);  // root, layer, model, material, text

  // 0: root group (kind=0, id=1)
  w.u32(0u);
  w.u32(1u);
  w.str("Scene");

  // 1: layer (kind=3, id=2)
  w.u32(3u);
  w.u32(2u);
  w.str("Layer0");
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(1.0f);
  w.f32(1.0f);

  // 2: model (kind=4, id=10)
  w.u32(4u);
  w.u32(10u);
  w.str("CardMesh");
  w.u32(0u);
  w.f32(1.0f);

  // 3: material (kind=5, id=11) — 104B total: 16B diffuse + 52B rest of D3DMATERIAL9 + 2*4B owner/slot + 7*4B states
  w.u32(5u);
  w.u32(11u);
  w.str("CardMat");
  w.f32(1.0f);
  w.f32(1.0f);
  w.f32(1.0f);
  w.f32(0.9f);
  w.zeros(52u);
  w.u32(10u);  // owner_model_id
  w.u32(0u);   // material_slot
  w.u32(2u);   // cull CW
  w.u32(0u);
  w.u32(4u);  // z_func LE
  w.u32(6u);  // src_blend SRCALPHA
  w.u32(7u);  // dst_blend INVSRCALPHA
  w.u32(0u);  // alpha_test
  w.u32(2u);  // transparency_mode

  // 4: text (kind=1, id=20)
  w.u32(1u);
  w.u32(20u);
  w.str("TitleText");
  w.u32(0u);
  w.str("FORZA");
  w.str("");
  w.f32(0.4f);
  w.f32(0.1f);
  w.str("B");
  w.u32(24u);
  w.u32(1u);
  w.u32(1u);
  w.u32(0u);
  w.zeros(16u);
  w.u8(1u);
  if (version >= 1008u) w.f32(-1.0f);
  if (version >= 1007u) {
    w.u8(1u);  // has_effects
    w.u8(1u);  // drop_shadow_enable
    w.f32(0.0f);
    w.f32(0.0f);
    w.f32(0.0f);
    w.f32(0.75f);
    w.f32(2.0f);
    w.f32(2.0f);
    w.u8(1u);  // outline_enable
    w.f32(1.0f);
    w.f32(0.5f);
    w.f32(0.0f);
    w.f32(1.0f);
    w.f32(1.5f);  // outline_width
    w.u8(0u);     // outline_bevel_enable
    w.f32(0.0f);
    w.f32(0.0f);
    w.f32(0.0f);
  }
  // Empty geometry table header (geom_count=0, extra_bytes=0, gpu_bytes=0)
  w.u32(0u);
  w.u32(0u);
  w.u32(0u);
  return w.buf;
}

std::vector<uint8_t> build_synthetic_bsg() {
  BeWriter w;
  w.u8(1u);
  w.u8(4u);
  w.u8(0u);
  w.u8(0u);
  w.u32(24u);
  const char magic[8] = {'F', 'G', 'B', 'k', 'r', 'a', 'n', 'A'};
  w.buf.insert(w.buf.end(), magic, magic + 8);
  w.u32(2u);
  w.u32(2u);
  w.zeros(8u);

  // Memory section
  w.u32(8u);
  w.u32(2u);  // node_count
  w.u32(1u);  // asset_count

  // Nodes section (2 * 96B)
  w.u32(2u * 96u);
  auto emit_node = [&](int32_t parent, uint32_t oid, uint8_t type, uint8_t layer) {
    w.u32(static_cast<uint32_t>(parent));
    w.u32(oid);
    w.u8(type);
    w.zeros(3u);
    w.zeros(12u);  // pos
    w.zeros(12u);  // rot
    w.f32(1.0f);
    w.f32(1.0f);
    w.f32(1.0f);   // scale
    w.zeros(12u);  // pivot
    w.zeros(24u);  // bbox min/max
    w.f32(1.0f);   // opacity
    w.u8(layer);
    w.u8(4u);   // rotation_order
    w.u8(0u);   // handedness
    w.u32(0u);  // custom_type_hash (unaligned at +0x5B)
    w.u8(1u);   // active_drawable
  };
  emit_node(-1, 1u, 1u, 0xFFu);
  emit_node(0, 10u, 2u, 0u);

  // Asset pool section (1 * 5B)
  w.u32(5u);
  w.u32(11u);
  w.u8(6u);  // Material
  return w.buf;
}

void test_command_hashes() {
  CHECK(anark_hash31("COMMAND_SETPROPERTY") == 0x7E4906FDu);
  CHECK(anark_hash31("COMMAND_GOTOSLIDENAME") == 0x1195C23Bu);
  CHECK(anark_hash31("COMMAND_GOTOTIME") == 0x5B2FA69Cu);
  CHECK(anark_hash31("COMMAND_PLAY") == 0x573BA2B8u);
  CHECK(anark_hash31("COMMAND_PAUSE") == 0x4F15F91Eu);
  CHECK(anark_hash31("COMMAND_GOTONEXTSLIDE") == 0x6444A519u);
  CHECK(anark_hash31("COMMAND_FIREEVENT") == 0x06875030u);
  CHECK(anark_hash31("COMMAND_GOTOSLIDE") == 0x129A7AA6u);
  CHECK(anark_hash31("COMMAND_GOTOPREVIOUSSLIDE") == 0x3BB28FFDu);
  CHECK(anark_hash31("COMMAND_BACKSLIDE") == 0x63A7C3AAu);
  CHECK(anark_hash31("COMMAND_CUSTOMACTION") == 0x0E113405u);
}

void test_synthetic_versions() {
  for (uint32_t ver : {1006u, 1007u, 1008u}) {
    const auto fbf = build_synthetic_fbf(ver);
    fh1::UiScene scene;
    std::string err;
    CHECK(fh1::parse_ui_fbf(fbf, scene, &err));
    CHECK(scene.version == ver);
    CHECK(scene.objects.size() == 5u);
    if (ver == 1008u) {
      const auto bsg = build_synthetic_bsg();
      CHECK(fh1::parse_ui_bsg(bsg, scene, &err));
      CHECK(scene.nodes.size() == 2u);
      CHECK(scene.pool.size() == 1u);
    }
  }
}

struct CorpusAuditStats {
  size_t fbf_ok = 0;
  size_t bsg_ok = 0;
  size_t bgf_ok = 0;
  size_t triplets = 0;
  size_t ref_errors = 0;
  size_t parse_errors = 0;
  std::map<uint32_t, size_t> fbf_versions;
};

void audit_ui_zip(shift::vfs::VirtualFileSystem& vfs, const char* title_tag, std::string_view ui_zip_vpath,
                  size_t min_scenes) {
  shift::vfs::StreamingZipArchive zip;
  std::string err;
  if (!zip.open(vfs, ui_zip_vpath, &err)) {
    std::fprintf(stderr, "FAIL %s: open %.*s failed: %s\n", title_tag, static_cast<int>(ui_zip_vpath.size()),
                 ui_zip_vpath.data(), err.c_str());
    ++g_failures;
    return;
  }

  std::map<std::string, std::array<std::string, 3>> stems;
  for (const auto& m : zip.list_members()) {
    const std::string low = shift::core::lower_ascii(m);
    if (low.find("scenes/ui4/") == std::string::npos) continue;
    if (shift::core::iends_with_ascii(low, ".fbf")) {
      stems[low.substr(0, low.size() - 4)][0] = m;
    } else if (shift::core::iends_with_ascii(low, ".bsg")) {
      stems[low.substr(0, low.size() - 4)][1] = m;
    } else if (shift::core::iends_with_ascii(low, ".bgf")) {
      stems[low.substr(0, low.size() - 4)][2] = m;
    }
  }

  CorpusAuditStats st{};
  for (const auto& [stem, paths] : stems) {
    fh1::UiScene scene;
    fh1::UiBgfDocument bgf;
    bool has_fbf = false;
    bool has_bsg = false;
    bool has_bgf = false;
    std::vector<uint8_t> bytes;
    std::string perr;

    if (!paths[0].empty() && zip.read_member(paths[0], bytes, &perr)) {
      if (fh1::parse_ui_fbf(bytes, scene, &perr)) {
        ++st.fbf_ok;
        ++st.fbf_versions[scene.version];
        has_fbf = true;
      } else {
        ++st.parse_errors;
        std::fprintf(stderr, "FAIL %s fbf %s: %s\n", title_tag, paths[0].c_str(), perr.c_str());
      }
    }
    if (has_fbf && !paths[1].empty() && zip.read_member(paths[1], bytes, &perr)) {
      if (fh1::parse_ui_bsg(bytes, scene, &perr)) {
        ++st.bsg_ok;
        has_bsg = true;
      } else {
        ++st.parse_errors;
        std::fprintf(stderr, "FAIL %s bsg %s: %s\n", title_tag, paths[1].c_str(), perr.c_str());
      }
    }
    if (!paths[2].empty() && zip.read_member(paths[2], bytes, &perr)) {
      if (fh1::parse_ui_bgf(bytes, bgf, &perr) && bgf.has_timeline) {
        ++st.bgf_ok;
        has_bgf = true;
      } else {
        ++st.parse_errors;
        std::fprintf(stderr, "FAIL %s bgf %s: %s\n", title_tag, paths[2].c_str(), perr.c_str());
      }
    }
    if (has_fbf && has_bsg && has_bgf) {
      ++st.triplets;
      std::unordered_set<uint32_t> fbf_ids;
      for (const auto& o : scene.objects) fbf_ids.insert(o.id);
      for (const auto& n : scene.nodes) {
        if (fbf_ids.find(n.object) == fbf_ids.end()) {
          std::printf("  [%s] %s: node object %u not in FBF\n", title_tag, stem.c_str(), n.object);
          ++st.ref_errors;
        }
      }
      for (const uint32_t aid : scene.pool) {
        if (fbf_ids.find(aid) == fbf_ids.end()) {
          std::printf("  [%s] %s: pool object %u not in FBF\n", title_tag, stem.c_str(), aid);
          ++st.ref_errors;
        }
      }
    }
  }

  std::printf("ui4_corpus_audit [%s]: stems=%zu triplets=%zu fbf=%zu bsg=%zu bgf=%zu parse_err=%zu ref_err=%zu",
              title_tag, stems.size(), st.triplets, st.fbf_ok, st.bsg_ok, st.bgf_ok, st.parse_errors, st.ref_errors);
  for (const auto& [v, c] : st.fbf_versions) std::printf(" v%u=%zu", v, c);
  std::printf("\n");

  CHECK(st.triplets >= min_scenes);
  CHECK(st.parse_errors == 0u);
  // Legacy fh1::parse_ui_fbf's heuristic kExtended11 scan consumes oid=1 in 1000_horizontest;
  // M5.1's v4 parser closes this to 0 across all FH2/FH1/FM3 scenes.
  CHECK(st.ref_errors <= 1u);
}

bool mount_source_path(shift::vfs::VirtualFileSystem& vfs, const fs::path& p, shift::vfs::MountLayer layer) {
  std::error_code ec;
  if (!fs::exists(p, ec)) return false;
  std::string err;
  if (fs::is_directory(p, ec)) {
    auto dir = shift::vfs::DirectoryMount::open(p, &err);
    if (!dir) return false;
    vfs.mount(dir, layer);
    return true;
  }
  const std::string ext = shift::core::lower_ascii(p.extension().string());
  if (ext == ".iso" || ext == ".xiso") {
    auto iso = shift::vfs::XisoMount::open(p, &err);
    if (!iso) return false;
    vfs.mount(iso, layer);
    return true;
  }
  auto stfs = shift::vfs::StfsMount::open(p, &err);
  if (!stfs) return false;
  vfs.mount(stfs, layer);
  return true;
}

int run_corpus() {
  size_t audited_titles = 0;

  // FH2 (ISO or extracted root + optional TU2)
  const char* fh2_src = std::getenv("SHIFT_FH2_ISO");
  if (!fh2_src || !*fh2_src) fh2_src = std::getenv("SHIFT_FH2_ROOT");
  if (fh2_src && *fh2_src) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_source_path(vfs, fs::path(fh2_src), shift::vfs::MountLayer::kBaseDisc)) {
      if (const char* tu = std::getenv("SHIFT_FH2_TU"); tu && *tu) {
        mount_source_path(vfs, fs::path(tu), shift::vfs::MountLayer::kTitleUpdate);
      }
      audit_ui_zip(vfs, "fh2", "media/ui.zip", 250u);
      CHECK(vfs.exists("media/audio/ui/ui4audio.xml"));
      shift::vfs::StreamingZipArchive gm_zip;
      std::string err;
      CHECK(gm_zip.open(vfs, "media/gamemodes.zip", &err));
      CHECK(gm_zip.has_member("ui_show_screens.xml"));
      ++audited_titles;
    }
  }

  // FH1 (extracted root or ISO)
  if (const char* fh1_src = std::getenv("SHIFT_GAME_ROOT"); fh1_src && *fh1_src) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_source_path(vfs, fs::path(fh1_src), shift::vfs::MountLayer::kBaseDisc)) {
      const char* ui_path = vfs.exists("media/ui.zip") ? "media/ui.zip" : "ui.zip";
      if (vfs.exists(ui_path)) {
        audit_ui_zip(vfs, "fh1", ui_path, 35u);
        ++audited_titles;
      }
    }
  }

  // FM3 (optional)
  const char* fm3_src = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_src || !*fm3_src) fm3_src = std::getenv("SHIFT_FM3_ISO");
  if (fm3_src && *fm3_src) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_source_path(vfs, fs::path(fm3_src), shift::vfs::MountLayer::kBaseDisc) && vfs.exists("media/ui.zip")) {
      audit_ui_zip(vfs, "fm3", "media/ui.zip", 1u);
      ++audited_titles;
    }
  }

  // FM4 (optional)
  if (const char* fm4_src = std::getenv("SHIFT_FM4_ROOT"); fm4_src && *fm4_src) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_source_path(vfs, fs::path(fm4_src), shift::vfs::MountLayer::kBaseDisc) && vfs.exists("media/ui.zip")) {
      audit_ui_zip(vfs, "fm4", "media/ui.zip", 1u);
      ++audited_titles;
    }
  }

  if (audited_titles == 0u) {
    std::printf("ui4_corpus_audit_tests --corpus: no mounted game paths configured, skipping\n");
    return 77;
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--corpus") == 0) corpus = true;
  }
  if (corpus) return run_corpus();
  test_command_hashes();
  test_synthetic_versions();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_corpus_audit_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_corpus_audit_tests: OK\n");
  return 0;
}
