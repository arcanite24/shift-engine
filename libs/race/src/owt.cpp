#include "race/owt.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include "fh1data/archive.h"
#include "shift/vfs/vfs.h"

namespace race {
namespace {

uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
float bef(const uint8_t* p) {
  const uint32_t u = be32(p);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

constexpr size_t kHeader = 32, kPoint = 48, kTrailer = 16;

}  // namespace

float AiLinePoint::half_width() const { return std::sqrt(lx * lx + ly * ly + lz * lz); }

bool parse_owt(std::span<const uint8_t> b, AiLineFile& out, std::string* error) {
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  if (b.size() < kHeader + kTrailer) return fail("owt: shorter than a header and trailer");
  if (std::memcmp(b.data(), "OWTM", 4) != 0) return fail("owt: no OWTM magic");
  const uint32_t ver = be32(b.data() + 4);
  uint32_t n = be32(b.data() + 16);
  size_t pts_offset = kHeader;
  if (ver == 2u) {
    // FH2 OWTM v2: 32-byte header (offset +16 = segment count), followed by
    // seg_count * 32-byte route segment descriptors (each ending with 0xCAFEFEED),
    // followed by N * 48-byte AiLinePoint entries and the 16-byte "OWTM" trailer.
    const size_t seg_bytes = size_t(n) * 32u;
    if (kHeader + seg_bytes + kTrailer > b.size()) return fail("owt: v2 segment table exceeds file size");
    const size_t payload_bytes = b.size() - kHeader - seg_bytes - kTrailer;
    if (payload_bytes % kPoint != 0) return fail("owt: v2 point payload is not a multiple of 48 bytes");
    pts_offset = kHeader + seg_bytes;
    n = uint32_t(payload_bytes / kPoint);
  } else {
    if (b.size() != kHeader + size_t(n) * kPoint + kTrailer) return fail("owt: size is not header + points + trailer");
  }
  const uint8_t* t = b.data() + pts_offset + size_t(n) * kPoint;
  if (std::memcmp(t, "OWTM", 4) != 0) return fail("owt: no trailer magic");
  out = {};
  out.version = ver;
  out.closed = be32(b.data() + 20) != 0;
  out.points.resize(n);
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* p = b.data() + pts_offset + size_t(i) * kPoint;
    AiLinePoint& q = out.points[i];
    q.x = bef(p), q.y = bef(p + 4), q.z = bef(p + 8);
    q.lx = bef(p + 16), q.ly = bef(p + 20), q.lz = bef(p + 24);
    // Version 2 stores two lane values before the racing-line displacement.
    q.offset = bef(p + (ver == 2u ? 40 : 32));
  }
  return true;
}

bool load_owt(const std::filesystem::path& game_root, int route_id, AiLineFile& out, std::string* error,
              std::string_view world, std::string_view ribbon) {
  char file[32];
  std::snprintf(file, sizeof file, "route_%03d.owt", route_id);
  // Check loose AIOpenWorld/<world>/<ribbon>/route_NNN.owt first (e.g. Rally ColoradoDirt).
  std::string lower_world(world);
  for (char& c : lower_world) {
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  }
  const std::filesystem::path loose_candidates[] = {
      game_root / "media" / "AIOpenWorld" / std::string(world) / std::string(ribbon) / file,
      game_root / "media" / "AIOpenWorld" / lower_world / std::string(ribbon) / file,
      game_root / "Media" / "AIOpenWorld" / std::string(world) / std::string(ribbon) / file,
      game_root / "Media" / "AIOpenWorld" / lower_world / std::string(ribbon) / file,
  };
  for (const auto& cand : loose_candidates) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(cand, ec) && !ec) {
      return load_owt_file(cand, out, error);
    }
  }
  auto zip = fh1::Archive::open(game_root / "media" / "aiopenworld.zip", error);
  if (!zip) return false;
  const std::string member = lower_world + "/" + std::string(ribbon) + "/" + file;
  auto r = zip->read(member);
  if (!r.ok()) {
    if (error) *error = member + ": " + r.error;
    return false;
  }
  return parse_owt(r.data, out, error);
}

bool load_owt_file(const std::filesystem::path& path, AiLineFile& out, std::string* error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    if (error) *error = "cannot read " + path.string();
    return false;
  }
  const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return parse_owt(bytes, out, error);
}

bool read_owt_route(const shift::vfs::VirtualFileSystem& vfs, int route_id, std::string_view world,
                    std::string_view ribbon, std::vector<uint8_t>& out) {
  if (route_id <= 0) return false;
  char retail_name[64];
  char legacy_name[64];
  std::snprintf(retail_name, sizeof(retail_name), "Route%d.owt", route_id);
  std::snprintf(legacy_name, sizeof(legacy_name), "route_%03d.owt", route_id);
  const std::string directory = "media/aiopenworld/" + std::string(world) + "/" + std::string(ribbon) + "/";
  for (const char* candidate : {retail_name, legacy_name}) {
    if (vfs.read_file(directory + candidate, out)) return true;
  }
  shift::vfs::StreamingZipArchive zip;
  if (!zip.open(vfs, "media/aiopenworld.zip", nullptr)) return false;
  std::string member;
  for (const char* candidate : {retail_name, legacy_name}) {
    if (zip.find_by_basename(candidate, member) && zip.read_member(member, out)) return true;
  }
  return false;
}

std::vector<std::string> owt_members(const std::filesystem::path& game_root, std::string* error) {
  std::vector<std::string> out;
  auto zip = fh1::Archive::open(game_root / "media" / "aiopenworld.zip", error);
  if (!zip) return out;
  for (const auto& m : zip->members())
    if (m.name.size() > 4 && m.name.compare(m.name.size() - 4, 4, ".owt") == 0) out.push_back(m.name);
  return out;
}

namespace {
template <class F>
double length_of(const AiLineFile& l, F at) {
  const size_t n = l.points.size();
  double s = 0;
  for (size_t i = 0; i + 1 < n + (l.closed ? 1 : 0); ++i) {
    float ax, ay, az, bx, by, bz;
    at(l.points[i], ax, ay, az);
    at(l.points[(i + 1) % n], bx, by, bz);
    s += std::sqrt(double(bx - ax) * (bx - ax) + double(by - ay) * (by - ay) + double(bz - az) * (bz - az));
  }
  return s;
}
}  // namespace

double centre_length(const AiLineFile& l) {
  return length_of(l, [](const AiLinePoint& p, float& x, float& y, float& z) { x = p.x, y = p.y, z = p.z; });
}
double racing_length(const AiLineFile& l) {
  return length_of(l, [](const AiLinePoint& p, float& x, float& y, float& z) {
    x = p.race_x(), y = p.race_y(), z = p.race_z();
  });
}

bool load_owt_route(const shift::vfs::VirtualFileSystem& vfs, int route_id, std::string_view world,
                    std::string_view ribbon, std::string_view fallback_path, AiLineFile& out, std::string* error) {
  std::vector<uint8_t> bytes;
  const bool found = (route_id > 0 && read_owt_route(vfs, route_id, world, ribbon, bytes)) ||
                     (!fallback_path.empty() && vfs.read_file(fallback_path, bytes));
  return found && !bytes.empty() && parse_owt(bytes, out, error);
}

std::vector<std::array<double, 3>> centre_waypoints(const AiLineFile& line) {
  std::vector<std::array<double, 3>> points;
  points.reserve(line.points.size());
  for (const auto& p : line.points) points.push_back({p.x, p.y, p.z});
  return points;
}

}  // namespace race
