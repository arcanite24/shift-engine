#include "race/festival_arrival.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "audio/xml.h"
#include "drive/vehicle.h"
#include "shift/vfs/vfs.h"

namespace race {
namespace {

bool read_position(const audio::XmlNode* node, std::array<double, 3>& position) {
  constexpr double missing = std::numeric_limits<double>::quiet_NaN();
  if (!node) return false;
  position = {node->number("PositionX", missing), node->number("PositionY", missing),
              node->number("PositionZ", missing)};
  return std::ranges::all_of(position, [](double coord) { return std::isfinite(coord); });
}

}  // namespace

bool FestivalArrival::load(const shift::vfs::VirtualFileSystem& vfs, std::string_view member) {
  std::vector<uint8_t> bytes;
  shift::vfs::StreamingZipArchive zip;
  loaded_ = false;
  reset();
  if (!vfs.read_file("media/gametunablesettings/" + std::string(member), bytes) &&
      (!zip.open(vfs, "media/gametunablesettings.zip", nullptr) || !zip.read_member(member, bytes)))
    return false;
  audio::XmlNode root;
  if (!audio::parse_xml(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), root, nullptr))
    return false;
  loaded_ = read_position(root.child("FestivalRevealTriggerPosition"), triggers_[0]) &&
            read_position(root.child("FestivalRevealBackupTriggerPosition"), triggers_[1]) &&
            read_position(root.find("FestivalWaypoints/FestivalWaypoint"), waypoint_);
  return loaded_;
}

bool FestivalArrival::update(const std::array<double, 3>& position) {
  if (!loaded_) return false;
  const auto previous = std::exchange(previous_, position);
  const auto& from = previous ? *previous : position;
  const drive::Vec3 segment{position[0] - from[0], position[1] - from[1], position[2] - from[2]};
  const double length_sq = drive::dot(segment, segment);
  constexpr double radius_sq = 20.0 * 20.0;
  return std::ranges::any_of(triggers_, [&](const auto& center) {
    const drive::Vec3 offset{from[0] - center[0], from[1] - center[1], from[2] - center[2]};
    if (length_sq == 0.0) return drive::dot(offset, offset) < radius_sq;
    const auto closest = offset + segment * std::clamp(-drive::dot(offset, segment) / length_sq, 0.0, 1.0);
    return drive::dot(closest, closest) <= radius_sq;
  });
}

}  // namespace race
