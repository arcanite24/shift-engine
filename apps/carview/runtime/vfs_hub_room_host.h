// Shared title-agnostic VFS Hub / Showroom / Workshop Bay room host.
// Parameterizes indoor showroom tracks (uiautoshow, uiworkshop, uipaintshop, UITrack, Homespace)
// over IWorldBackend + SceneHost without hardcoding per-title paths or disk-only World::open().
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "world/world_backend.h"

namespace carview {

struct GameSession;

enum class SharedHubRoom : uint8_t {
  kNone = 0,
  kAutoshow = 1,
  kWorkshop = 2,
  kPaintShop = 3,
};

class VfsHubRoomHost {
 public:
  bool enter_room(GameSession& s, SharedHubRoom room, const world::WorldManifest& room_manifest,
                  std::string* error = nullptr);
  bool exit_room(GameSession& s, const world::WorldManifest& return_manifest, std::string* error = nullptr);

  bool is_in_room() const { return active_room_ != SharedHubRoom::kNone; }
  SharedHubRoom active_room() const { return active_room_; }
  const std::string& active_world_name() const { return active_world_name_; }
  const std::array<double, 3>& saved_world_pos() const { return saved_pos_; }
  double saved_world_heading() const { return saved_heading_; }

 private:
  SharedHubRoom active_room_ = SharedHubRoom::kNone;
  std::string active_world_name_;
  std::array<double, 3> saved_pos_{};
  double saved_heading_ = 0.0;
  bool saved_had_pose_ = false;
  bool saved_has_tod_ = false;
  double saved_tod_hour_ = 12.0;
  bool saved_showroom_interior_ = false;
};

}  // namespace carview
