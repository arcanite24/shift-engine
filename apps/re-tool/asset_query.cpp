#include "asset_query.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <iostream>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <vector>

#include "collision_inspect.h"
#include "games/fh2/fh2_module.h"
#include "media_inspect.h"
#include "sha256.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace re_tool {
namespace {

namespace fs = std::filesystem;
using shift::vfs::MountLayer;
using shift::vfs::MountOrigin;
using shift::vfs::StreamingZipArchive;
using shift::vfs::VirtualFileSystem;

constexpr size_t kChunkSize = 1u << 20;

std::string quoted_json(std::string_view text) {
  return "\"" + shift::core::json_escape(text) + "\"";
}

std::string checked_key(std::string_view path) {
  std::string raw(path);
  std::replace(raw.begin(), raw.end(), '\\', '/');
  const std::string key = shift::vfs::normalize_vpath(raw);
  if (key.empty() || raw.starts_with('/') || raw.find(':') != raw.npos || ("/" + raw + "/").find("/../") != raw.npos)
    throw std::invalid_argument("invalid virtual path: " + raw);
  return key;
}

size_t number(std::string_view text) {
  size_t value = 0;
  const auto* end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end || value == 0)
    throw std::invalid_argument("expected a positive integer: " + std::string(text));
  return value;
}

void mount(VirtualFileSystem& vfs, const Options& options) {
  namespace fh2 = shift::games::fh2;
  fh2::Fh2GameModule game;
  fh2::Fh2MountStats stats;
  std::string error;
  const auto* update = options.update.empty() ? nullptr : &options.update;
  if (!game.mount_content(vfs, options.source, nullptr, &error, update, &stats)) throw std::runtime_error(error);
  if (!update) return;
  if (!stats.tu_mounted || !stats.tu_file_count) throw std::runtime_error("empty title update");
  if (stats.tu_title_id && stats.tu_title_id != fh2::kFh2BaseTitleId)
    throw std::runtime_error("title update does not match FH2");
  if (stats.tu_packages_mounted && vfs.exists("media.zip") && !stats.tu_media_zip_members)
    throw std::runtime_error("title update media.zip failed to mount");
}

// The physical ZIP is a distinct candidate from the mounted loose/updated path.
struct Candidate {
  MountOrigin origin;
  std::string path;
  std::string member;
};

void print_candidate(const Candidate& c) {
  std::cout << "{\"layer\":" << quoted_json(shift::vfs::to_string(c.origin.layer))
            << ",\"priority\":" << c.origin.sub_priority << ",\"mount\":" << quoted_json(c.origin.mount_name)
            << ",\"key\":" << quoted_json(c.path) << ",\"source_key\":" << quoted_json(c.origin.resolved_path)
            << ",\"member\":" << (c.member.empty() ? "null" : quoted_json(c.member)) << '}';
}

void print_archive_candidates(const Options& options, const VirtualFileSystem& vfs) {
  std::cout << ",\"archive_candidates\":[";
  bool first = true;
  for (const auto& origin : vfs.resolve_candidates(options.path)) {
    if (!first) std::cout << ',';
    print_candidate({origin, options.path, {}});
    first = false;
  }
  std::cout << ']';
}

struct Archive {
  StreamingZipArchive zip;
  VirtualFileSystem backing;

  void open(const VirtualFileSystem& vfs, const std::string& path) {
    std::string error;
    if (vfs.file_size(path)) {
      if (!zip.open(vfs, path, &error)) throw std::runtime_error("cannot stream " + path + ": " + error);
      return;
    }
    // A ZIP mounted as a loose TU can itself contain a compressed ZIP member. Only that
    // member needs decoding before streaming. XISO and directory files never take this path.
    const auto origin = vfs.resolve_origin(path);
    if (!origin || origin->layer != MountLayer::kTitleUpdate) throw std::runtime_error("missing archive: " + path);
    auto memory = std::make_shared<shift::vfs::MemoryMount>();
    std::vector<uint8_t> bytes;
    if (!vfs.read_file(path, bytes, &error)) throw std::runtime_error(error);
    memory->add_file(path, std::move(bytes));
    backing.mount(std::move(memory), MountLayer::kTitleUpdate);
    if (!zip.open(backing, path, &error)) throw std::runtime_error(error);
  }
};

// Only a bare name requests a basename lookup. "./file" explicitly chooses the root even
// when the archive also contains a file in a subdirectory with the same name.
std::string lookup_member(const Options& options, const VirtualFileSystem& vfs, const StreamingZipArchive& zip,
                          const std::string& prefix) {
  const auto name = checked_key(options.member);
  if (options.member.find_first_of("/\\") != options.member.npos) return name;
  std::set<std::string> names;
  const auto match = [&](const std::string& key) {
    if (key == name || key.ends_with("/" + name)) names.insert(key);
  };
  for (const auto& item : zip.list_members()) match(item);
  if (!options.raw_member) {
    for (const auto& item : vfs.list_files(prefix)) {
      if (item.starts_with(prefix)) match(item.substr(prefix.size()));
    }
  }
  if (names.empty()) throw std::runtime_error("no member named " + name);
  if (names.size() == 1) return *names.begin();
  std::string message = "ambiguous basename, select a full member path:";
  for (const auto& item : names) message += " " + (item == name ? "./" + item : item);
  throw std::runtime_error(message);
}

std::vector<Candidate> resolve(const Options& options, const VirtualFileSystem& vfs, Archive& archive) {
  const auto& path = options.path;
  std::vector<Candidate> chain;
  if (options.member.empty()) {
    for (const auto& origin : vfs.resolve_candidates(path)) chain.push_back({origin, path, {}});
  } else {
    archive.open(vfs, path);
    const auto prefix = path.substr(0, path.size() - 4) + "/";
    const auto member = lookup_member(options, vfs, archive.zip, prefix);
    if (!options.raw_member) {
      const auto loose = prefix + member;
      for (const auto& origin : vfs.resolve_candidates(loose)) chain.push_back({origin, loose, {}});
    }
    // Replacing the archive shadows the entire previous archive, even when the
    // new archive has no such member. Report archive origins separately.
    if (archive.zip.has_member(member)) chain.push_back({vfs.resolve_origin(path).value(), path, member});
    std::stable_sort(chain.begin(), chain.end(),
                     [](const Candidate& a, const Candidate& b) { return a.origin.layer > b.origin.layer; });
  }
  if (chain.empty()) throw std::runtime_error("no match for " + path + " " + options.member);
  const auto layer = shift::vfs::to_string(chain.front().origin.layer);
  if (!options.expect_layer.empty() && options.expect_layer != layer)
    throw std::runtime_error("expected " + options.expect_layer + ", resolved " + layer);
  return chain;
}

void list(const Options& options, const VirtualFileSystem& vfs) {
  Archive archive;
  const bool packed = options.command == "list-zip";
  if (packed) archive.open(vfs, options.path);
  const auto items = packed ? archive.zip.list_members() : vfs.list_files(options.path);
  if (options.json) {
    std::cout << "{\"total\":" << items.size() << ",\"items\":[";
  } else {
    std::cout << (packed ? "entries=" : "total=") << items.size() << '\n';
  }
  const size_t count = options.limit ? std::min(options.limit, items.size()) : items.size();
  for (size_t i = 0; i < count; ++i) {
    const auto& key = items[i];
    const auto info = packed ? archive.zip.member_info(key) : std::nullopt;
    if (options.json) {
      if (i) std::cout << ',';
      std::cout << "{\"key\":" << quoted_json(key);
      if (info)
        std::cout << ",\"method\":" << info->method << ",\"compressed_size\":" << info->compressed_size
                  << ",\"size\":" << info->uncompressed_size;
      else
        std::cout << ",\"layer\":" << quoted_json(shift::vfs::to_string(vfs.resolve_origin(key).value().layer));
      std::cout << '}';
    } else {
      std::cout << key;
      if (info)
        std::cout << "\tmethod=" << info->method << "\tcsize=" << info->compressed_size
                  << "\tusize=" << info->uncompressed_size;
      std::cout << '\n';
    }
  }
  if (!options.json) return;
  std::cout << ']';
  if (packed) print_archive_candidates(options, vfs);
  std::cout << "}\n";
}

void dump_hex(std::span<const uint8_t> data) {
  for (size_t i = 0; i < data.size(); i += 16) {
    std::printf("%06zx: ", i);
    for (size_t j = i; j < i + 16; ++j) {
      if (j < data.size())
        std::printf("%02X ", data[j]);
      else
        std::printf("   ");
    }
    std::printf(" ");
    for (const auto b : data.subspan(i, std::min<size_t>(16, data.size() - i)))
      std::printf("%c", (b >= 32 && b < 127) ? char(b) : '.');
    std::printf("\n");
  }
}

struct Result {
  uint64_t size = 0;
  std::string hash;
  std::string inspection;
  std::vector<uint8_t> preview;
};

Result read_asset(const Options& options, const VirtualFileSystem& vfs, const StreamingZipArchive& zip,
                  const Candidate& selected) {
  std::string error;
  std::vector<uint8_t> bytes;
  const auto size = vfs.file_size(selected.path);
  const size_t inspection_limit = options.inspect == "collision" ? kChunkSize : 64 * kChunkSize;
  const bool stream = selected.member.empty() && size.has_value() && options.inspect.empty();
  if (!options.inspect.empty() && selected.member.empty() && size && *size > inspection_limit)
    throw std::runtime_error("asset exceeds inspection size limit");
  if (!selected.member.empty()) {
    const auto info = zip.member_info(selected.member);
    if (!info || (!options.inspect.empty() && info->uncompressed_size > inspection_limit))
      throw std::runtime_error("missing member or member exceeds inspection size limit");
    if (!zip.read_member(selected.member, bytes, &error)) throw std::runtime_error(error);
    if (bytes.size() != info->uncompressed_size) throw std::runtime_error("archive member size mismatch");
  } else if (!stream && !vfs.read_file(selected.path, bytes, &error)) {
    throw std::runtime_error(error);
  }
  Result result;
  result.size = stream ? *size : bytes.size();
  if (!options.inspect.empty()) {
    if (result.size > inspection_limit || (selected.member.empty() && size && *size != result.size))
      throw std::runtime_error("inspection size mismatch or limit exceeded");
    const auto& name = selected.member.empty() ? selected.path : selected.member;
    if (options.inspect == "collision") result.inspection = inspect_collision(name, bytes);
    if (options.inspect == "ui4") result.inspection = inspect_ui4(name, bytes);
    if (options.inspect == "fev") result.inspection = inspect_fev(name, bytes);
    if (options.inspect == "fsb") result.inspection = inspect_fsb(name, bytes);
    if (options.inspect == "snapshots") result.inspection = inspect_snapshots(name, bytes);
    if (options.inspect == "ui-audio") result.inspection = inspect_ui_audio(name, bytes);
    if (result.inspection.empty()) throw std::runtime_error("inspection failed");
  }
  std::unique_ptr<std::FILE, decltype(&std::fclose)> file(nullptr, std::fclose);
  if (!options.output.empty()) {
    if (options.output.has_parent_path()) fs::create_directories(options.output.parent_path());
    file.reset(std::fopen(options.output.string().c_str(), "wbx"));
    if (!file) throw std::runtime_error("cannot create new output file: " + options.output.string());
  }
  const uint64_t limit = (!options.json && !file) ? std::min<uint64_t>(options.hex, result.size) : result.size;
  launcher::Sha256 sha;
  for (uint64_t offset = 0; offset < limit;) {
    const size_t n = static_cast<size_t>(std::min<uint64_t>(limit - offset, kChunkSize));
    if (stream && (!vfs.read_file_range(selected.path, offset, n, bytes, &error) || bytes.size() != n))
      throw std::runtime_error("short read: " + error);
    const auto chunk = std::span<const uint8_t>(bytes).subspan(stream ? 0 : size_t(offset), n);
    if (options.json) sha.update(chunk);
    if (file && std::fwrite(chunk.data(), 1, n, file.get()) != n) throw std::runtime_error("short write");
    const size_t copied = std::min(n, options.hex - result.preview.size());
    result.preview.insert(result.preview.end(), chunk.begin(), chunk.begin() + copied);
    offset += n;
  }
  if (file && std::fclose(file.release()) != 0) throw std::runtime_error("output close failed");
  if (options.json) result.hash = launcher::to_hex_lower(sha.finish());
  return result;
}

}  // namespace

Options parse_options(int argc, char** argv) {
  if (argc < 3) throw std::invalid_argument("missing command or source");
  Options o;
  o.command = argv[1];
  o.source = argv[2];
  const bool query = o.command == "explain" || o.command == "extract";
  const bool listing = o.command == "list" || o.command == "list-zip";
  const bool census = o.command == "census-fev" || o.command == "census-ui4" || o.command == "census-carbins";
  if (!query && !listing && !census) throw std::invalid_argument("unknown command");
  if (o.source.empty() || std::string_view(argv[2]).starts_with("-")) throw std::invalid_argument("missing source");
  o.json = o.command == "explain";
  std::set<std::string_view> flags;
  for (int i = 3; i < argc; ++i) {
    const std::string_view arg = argv[i];
    const auto value = [&]() -> std::string_view {
      if (++i >= argc || !*argv[i] || std::string_view(argv[i]).starts_with("-"))
        throw std::invalid_argument("missing value for " + std::string(arg));
      return argv[i];
    };
    if (!arg.starts_with("-") && !census && o.path.empty()) {
      o.path = checked_key(arg);
      continue;
    }
    if (!flags.insert(arg).second) throw std::invalid_argument("duplicate option: " + std::string(arg));
    if (arg == "--json" && (!census || o.command == "census-ui4"))
      o.json = true;
    else if (arg == "--tu" && !census)
      o.update = value();
    else if (arg == "--member" && query)
      o.member = value();
    else if (arg == "--raw-member" && query)
      o.raw_member = true;
    else if (query && (arg == "--inspect-collision" || arg == "--inspect-ui4" || arg == "--inspect-fev" ||
                       arg == "--inspect-fsb" || arg == "--inspect-snapshots" || arg == "--inspect-ui-audio")) {
      if (!o.inspect.empty()) throw std::invalid_argument("choose only one inspection format");
      o.inspect = arg.substr(std::string_view("--inspect-").size());
      o.json = true;
    } else if (arg == "--expect-layer" && query)
      o.expect_layer = value();
    else if (arg == "--hex" && o.command == "extract")
      o.hex = number(value());
    else if (arg == "--out" && o.command == "extract")
      o.output = value();
    else if (arg == "--limit" && listing)
      o.limit = number(value());
    else if (arg == "--max-zips" && o.command == "census-carbins")
      o.limit = number(value());
    else if (arg == "--gauges" && o.command == "census-ui4")
      o.gauges = true;
    else
      throw std::invalid_argument("unexpected argument: " + std::string(arg));
  }
  if (o.path.empty() && (query || o.command == "list-zip")) throw std::invalid_argument("missing path");
  if (o.hex > kChunkSize) throw std::invalid_argument("--hex limit is 1 MiB");
  if (o.raw_member && o.member.empty()) throw std::invalid_argument("--raw-member requires --member");
  if (!o.member.empty() && !o.path.ends_with(".zip")) throw std::invalid_argument("--member requires a ZIP path");
  if (!o.expect_layer.empty() && o.expect_layer != "base_disc" && o.expect_layer != "title_update")
    throw std::invalid_argument("invalid expected layer");
  if (o.command == "extract" && !o.json && !o.hex && o.output.empty())
    throw std::invalid_argument("extract needs --out, --hex or --json");
  return o;
}

void run_query(const Options& options) {
  VirtualFileSystem vfs;
  mount(vfs, options);
  if (options.command == "list" || options.command == "list-zip") return list(options, vfs);
  Archive archive;
  const auto chain = resolve(options, vfs, archive);
  const auto result = read_asset(options, vfs, archive.zip, chain.front());
  if (!options.json) {
    if (!options.output.empty())
      std::cout << "extracted " << result.size << " bytes -> " << options.output.string() << '\n';
    if (options.hex) {
      std::cout << "size=" << result.size << " bytes\n";
      dump_hex(result.preview);
    }
    return;
  }
  std::cout << "{\"source\":" << quoted_json(options.source.generic_string())
            << ",\"update\":" << quoted_json(options.update.generic_string())
            << ",\"policy\":" << quoted_json(options.raw_member ? "archive_only" : "layer_then_loose")
            << ",\"size\":" << result.size << ",\"sha256\":" << quoted_json(result.hash) << ",\"winner\":";
  print_candidate(chain.front());
  std::cout << ",\"candidates\":[";
  for (size_t i = 0; i < chain.size(); ++i) {
    if (i) std::cout << ',';
    print_candidate(chain[i]);
  }
  std::cout << ']';
  if (!options.member.empty()) print_archive_candidates(options, vfs);
  if (!result.inspection.empty()) std::cout << ',' << quoted_json(options.inspect) << ':' << result.inspection;
  if (options.hex) {
    std::cout << ",\"hex\":\"";
    for (const auto b : result.preview) std::printf("%02x", b);
    std::cout << '"';
  }
  std::cout << "}\n";
}

}  // namespace re_tool
