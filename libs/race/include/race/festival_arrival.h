#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace shift::vfs {
class VirtualFileSystem;
}

namespace race {

class FestivalArrival {
 public:
  bool load(const shift::vfs::VirtualFileSystem& vfs, std::string_view member);
  bool update(const std::array<double, 3>& position);
  void reset() { previous_.reset(); }
  const auto& waypoint() const { return waypoint_; }

 private:
  bool loaded_ = false;
  std::array<double, 3> waypoint_{};
  std::array<std::array<double, 3>, 2> triggers_{};
  std::optional<std::array<double, 3>> previous_;
};

}  // namespace race
