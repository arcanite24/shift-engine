// Multi-title offline format inspection & decompression helper (`shift-re-tool`).
// Supports directories and direct Xbox 360 XISO/XGD3 ISOs via shift_vfs (including
// XMem LZX method 21 decompression), carbin/FEV/UI4/track corpus audits, and hex dumps.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "asset_query.h"
#include "audio/fev.h"
#include "fh1data/archive.h"
#include "fh1data/carbin.h"
#include "fh1data/collision.h"
#include "fh1data/hex_pvs.h"
#include "fh1data/rmb.h"
#include "fh1data/ui_scene.h"
#include "setup/title_fingerprint.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace fs = std::filesystem;

namespace {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

bool mount_source(shift::vfs::VirtualFileSystem& vfs, const fs::path& src, std::string& err) {
  std::error_code ec;
  if (fs::is_directory(src, ec)) {
    auto m = shift::vfs::DirectoryMount::open(src, &err);
    if (!m) return false;
    vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
    return true;
  }
  auto m = shift::vfs::XisoMount::open(src, &err);
  if (!m) return false;
  vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
  return true;
}

int cmd_census_fev(const fs::path& src) {
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!mount_source(vfs, src, err)) {
    std::fprintf(stderr, "mount failed: %s\n", err.c_str());
    return 1;
  }
  auto files = vfs.list_files("media/audio");
  size_t total = 0, ok = 0, fail = 0;
  for (const auto& f : files) {
    if (!shift::core::iends_with_ascii(f, ".fev")) continue;
    ++total;
    std::vector<uint8_t> bytes;
    if (!vfs.read_file(f, bytes, &err)) {
      std::printf("READ_FAIL %s: %s\n", f.c_str(), err.c_str());
      ++fail;
      continue;
    }
    audio::FevProject proj;
    std::string perr;
    if (audio::parse_fev(bytes, proj, &perr)) {
      ++ok;
    } else {
      ++fail;
      uint32_t ver = 0;
      if (bytes.size() >= 8) {
        ver = uint32_t(bytes[4]) | (uint32_t(bytes[5]) << 8) | (uint32_t(bytes[6]) << 16) |
              (uint32_t(bytes[7]) << 24);
      }
      std::printf("PARSE_FAIL %s (ver=0x%08X, len=%zu): %s\n", f.c_str(), ver, bytes.size(), perr.c_str());
    }
  }
  std::printf("fev_summary: total=%zu ok=%zu fail=%zu\n", total, ok, fail);
  return fail == 0 ? 0 : 1;
}

int cmd_census_ui4(const fs::path& src, bool include_gauges, bool as_json) {
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!mount_source(vfs, src, err)) {
    std::fprintf(stderr, "mount failed: %s\n", err.c_str());
    return 1;
  }

  std::unordered_map<std::string, size_t> contract_counts;
  std::unordered_map<uint32_t, size_t> handler_counts;
  std::unordered_map<std::string, size_t> font_counts;
  size_t non_quad_geoms = 0;
  size_t persp_cameras = 0;
  size_t total_nodes = 0;
  size_t total_textures = 0;
  std::vector<std::string> scene_names;

  auto audit_zip = [&](const std::string& zip_vfs_path, const char* tag, size_t& ok_out, size_t& fail_out) {
    std::vector<uint8_t> zbytes;
    if (!vfs.read_file(zip_vfs_path, zbytes, &err)) {
      if (!as_json) std::printf("[%s] read failed %s: %s\n", tag, zip_vfs_path.c_str(), err.c_str());
      return;
    }
    std::vector<shift::vfs::ZipMemberInfo> entries;
    if (!shift::vfs::list_zip_members_from_bytes(zbytes, entries, &err)) {
      if (!as_json) std::printf("[%s] list_zip failed %s: %s\n", tag, zip_vfs_path.c_str(), err.c_str());
      return;
    }
    std::unordered_map<std::string, std::array<int, 3>> scenes;  // stem -> {fbf, bsg, bgf}
    for (size_t i = 0; i < entries.size(); ++i) {
      const std::string lo = lower_ascii(entries[i].name);
      const int slot = iends_with_ascii(lo, ".fbf")   ? 0
                       : iends_with_ascii(lo, ".bsg") ? 1
                       : iends_with_ascii(lo, ".bgf") ? 2
                                                      : -1;
      if (slot < 0) continue;
      const std::string stem = lo.substr(0, lo.size() - 4);
      auto it = scenes.find(stem);
      if (it == scenes.end()) it = scenes.emplace(stem, std::array<int, 3>{-1, -1, -1}).first;
      it->second[slot] = int(i);
    }
    size_t shown_fails = 0;
    for (const auto& [stem, idx] : scenes) {
      if (idx[0] < 0 || idx[1] < 0) continue;
      std::vector<uint8_t> fbf, bsg, bgf;
      std::string derr;
      if (!shift::vfs::read_zip_member_from_bytes(zbytes, entries[idx[0]].name, fbf, &derr) ||
          !shift::vfs::read_zip_member_from_bytes(zbytes, entries[idx[1]].name, bsg, &derr)) {
        ++fail_out;
        if (!as_json && shown_fails++ < 15) std::printf("[%s] DECOMP_FAIL %s: %s\n", tag, stem.c_str(), derr.c_str());
        continue;
      }
      if (idx[2] >= 0) shift::vfs::read_zip_member_from_bytes(zbytes, entries[idx[2]].name, bgf, &derr);
      fh1::UiScene sc;
      std::string perr;
      const bool ok = fh1::parse_ui_fbf(fbf, sc, &perr) && fh1::parse_ui_bsg(bsg, sc, &perr) &&
                      (bgf.empty() || fh1::parse_ui_bgf(bgf, sc.bgf, &perr));
      if (ok) {
        ++ok_out;
        scene_names.push_back(std::string(tag) + ":" + stem);
        total_nodes += sc.nodes.size();
        for (const auto& g : sc.geometries) {
          if (!g.is_unit_quad) ++non_quad_geoms;
        }
        for (const auto& o : sc.objects) {
          if (o.kind == fh1::UiObjectKind::kCamera && !o.camera_orthographic) ++persp_cameras;
          if (o.kind == fh1::UiObjectKind::kText && !o.font.empty()) ++font_counts[o.font];
          if (o.kind == fh1::UiObjectKind::kTexture) ++total_textures;
        }
        for (const auto& c : sc.bgf.contracts) {
          if (!c.type.empty()) ++contract_counts[c.type];
        }
        for (const auto& a : sc.bgf.actions) {
          ++handler_counts[a.handler];
        }
      } else {
        ++fail_out;
        if (!as_json && shown_fails++ < 20) {
          uint32_t fbf_ver = fbf.size() >= 8 ? (uint32_t(fbf[4]) << 24 | uint32_t(fbf[5]) << 16 |
                                                uint32_t(fbf[6]) << 8 | uint32_t(fbf[7]))
                                             : 0;
          std::printf("[%s] PARSE_FAIL %s (fbf_len=%zu ver=%u bsg=%zu bgf=%zu): %s\n", tag, stem.c_str(), fbf.size(),
                      fbf_ver, bsg.size(), bgf.size(), perr.c_str());
        }
      }
    }
  };

  size_t ui_ok = 0, ui_fail = 0;
  audit_zip("media/ui.zip", "UI", ui_ok, ui_fail);
  size_t dg_ok = 0, dg_fail = 0;
  if (include_gauges) {
    auto dg_files = vfs.list_files("media/digitalgauges");
    for (const auto& f : dg_files) {
      if (!shift::core::iends_with_ascii(f, ".zip")) continue;
      audit_zip(f, "DG", dg_ok, dg_fail);
    }
  }
  if (as_json) {
    std::printf("{\n");
    std::printf("  \"ui_ok\": %zu, \"ui_fail\": %zu,\n", ui_ok, ui_fail);
    std::printf("  \"digital_gauges_ok\": %zu, \"digital_gauges_fail\": %zu,\n", dg_ok, dg_fail);
    std::printf("  \"total_nodes\": %zu, \"non_quad_geoms\": %zu, \"persp_cameras\": %zu, \"textures\": %zu,\n",
                total_nodes, non_quad_geoms, persp_cameras, total_textures);
    std::printf("  \"unique_contracts\": %zu, \"unique_handlers\": %zu, \"unique_fonts\": %zu,\n",
                contract_counts.size(), handler_counts.size(), font_counts.size());
    std::printf("  \"handlers\": {");
    bool first = true;
    for (const auto& [h, cnt] : handler_counts) {
      std::printf("%s\"0x%08X\": %zu", first ? "" : ", ", h, cnt);
      first = false;
    }
    std::printf("},\n  \"top_contracts\": {");
    std::vector<std::pair<std::string, size_t>> cv(contract_counts.begin(), contract_counts.end());
    std::sort(cv.begin(), cv.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (size_t i = 0; i < std::min<size_t>(cv.size(), 40); ++i) {
      std::printf("%s\"%s\": %zu", i == 0 ? "" : ", ", cv[i].first.c_str(), cv[i].second);
    }
    std::printf("}\n}\n");
  } else {
    std::printf("ui_zip_summary: ok=%zu fail=%zu\n", ui_ok, ui_fail);
    if (include_gauges) std::printf("digital_gauges_summary: ok=%zu fail=%zu\n", dg_ok, dg_fail);
    std::printf("metrics: nodes=%zu non_quad=%zu persp_cam=%zu textures=%zu contracts=%zu handlers=%zu fonts=%zu\n",
                total_nodes, non_quad_geoms, persp_cameras, total_textures, contract_counts.size(),
                handler_counts.size(), font_counts.size());
  }
  return (ui_fail == 0 && dg_fail == 0) ? 0 : 1;
}

int cmd_census_carbins(const fs::path& src, size_t max_zips) {
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!mount_source(vfs, src, err)) {
    std::fprintf(stderr, "mount failed: %s\n", err.c_str());
    return 1;
  }
  auto files = vfs.list_files("media/cars");
  size_t zips = 0, total = 0, ok = 0, fail = 0, shown = 0;
  for (const auto& f : files) {
    if (!shift::core::iends_with_ascii(f, ".zip")) continue;
    if (max_zips > 0 && zips >= max_zips) break;
    ++zips;
    std::vector<uint8_t> zbytes;
    if (!vfs.read_file(f, zbytes, &err)) continue;
    std::vector<shift::vfs::ZipMemberInfo> entries;
    if (!shift::vfs::list_zip_members_from_bytes(zbytes, entries, &err)) continue;
    for (const auto& e : entries) {
      const std::string lo = shift::core::lower_ascii(e.name);
      if (!shift::core::iends_with_ascii(lo, ".carbin")) continue;
      if (lo.find("stripped_") != std::string::npos) continue;
      ++total;
      std::vector<uint8_t> cb;
      std::string derr;
      if (!shift::vfs::read_zip_member_from_bytes(zbytes, e.name, cb, &derr)) {
        ++fail;
        continue;
      }
      fh1::Carbin model;
      std::string perr;
      if (fh1::parse_carbin(cb, model, &perr)) {
        ++ok;
      } else {
        ++fail;
        if (shown++ < 15) {
          uint32_t w0 = cb.size() >= 4 ? (uint32_t(cb[0]) << 24 | uint32_t(cb[1]) << 16 | uint32_t(cb[2]) << 8 | cb[3])
                                       : 0;
          uint32_t w1 = cb.size() >= 8 ? (uint32_t(cb[4]) << 24 | uint32_t(cb[5]) << 16 | uint32_t(cb[6]) << 8 | cb[7])
                                       : 0;
          std::printf("CARBIN_FAIL %s:%s (len=%zu w0=%u w1=0x%08X): %s\n", f.c_str(), e.name.c_str(), cb.size(), w0,
                      w1, perr.c_str());
        }
      }
    }
  }
  std::printf("carbin_summary: zips=%zu total=%zu ok=%zu fail=%zu\n", zips, total, ok, fail);
  return fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  const char* help =
      "usage:\n"
      "  shift-re-tool list <root|iso> [prefix] [--limit N] [--tu path] [--json]\n"
      "  shift-re-tool list-zip <root|iso> <zip_path> [--limit N] [--tu path] [--json]\n"
      "  shift-re-tool explain <root|iso> <path> [--tu path] [--member key] [--raw-member] [--expect-layer layer]\n"
      "  shift-re-tool extract <root|iso> <path> [as above] [--out file] [--hex N] [--json]\n"
      "  shift-re-tool census-fev <root|iso>\n"
      "  shift-re-tool census-ui4 <root|iso> [--gauges] [--json]\n"
      "  shift-re-tool census-carbins <root|iso> [--max-zips N]\n"
      "  --out creates a new file. --hex previews at most 1 MiB.\n"
      "  --inspect-collision adds the shared parser summary to JSON for a .col or .fiz asset.\n"
      "  --inspect-ui4, --inspect-fev or --inspect-fsb reads the selected file with the shared parser (64 MiB).\n"
      "  --inspect-snapshots reads AudioMixerSnapshots.xml. --inspect-ui-audio reads UI4Audio.xml.\n"
      "  --tu mounts an FH2 update. Layers are base_disc and title_update.\n"
      "  --member uses an exact logical key with overlays. Use ./name for a ZIP root member.\n"
      "  --raw-member limits lookup to the physical archive. explain always returns JSON.\n";
  if (argc == 2 && std::string_view(argv[1]) == "--help") {
    std::fputs(help, stdout);
    return 0;
  }
  try {
    const auto options = re_tool::parse_options(argc, argv);
    if (options.command == "census-fev") return cmd_census_fev(options.source);
    if (options.command == "census-ui4") return cmd_census_ui4(options.source, options.gauges, options.json);
    if (options.command == "census-carbins") return cmd_census_carbins(options.source, options.limit);
    re_tool::run_query(options);
    return 0;
  } catch (const std::invalid_argument& e) {
    std::fprintf(stderr, "%s\n%s", e.what(), help);
    return 2;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "asset query failed: %s\n", e.what());
    return 1;
  }
}
