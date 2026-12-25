// Per-Showroom race driver variant assets (Driver02.skinbin / Driver02_D.xds)
// and TU4 driver_hands_mode / OpenCockpit state kept outside showroom.h monolith.
#pragma once

#include <cstdint>
#include <functional>

#include <volk.h>

#include "world/world_anim.h"

namespace carview {

class Showroom;

struct DriverRaceVariant {
  world::SpectatorMeshLod body_mesh;
  VkImageView tex_view = VK_NULL_HANDLE;
  VkDescriptorSet tex_set = VK_NULL_HANDLE;
  std::function<void()> destroy_tex;
  VkDescriptorSet hands_tex_set = VK_NULL_HANDLE;
  std::function<void()> destroy_hands_tex;
  bool loaded = false;
  bool open_cockpit = false;
};

void set_driver_hands_mode(uint8_t mode);
uint8_t current_driver_hands_mode();

DriverRaceVariant& driver_race_variant(const Showroom* owner);
const DriverRaceVariant* find_driver_race_variant(const Showroom* owner);
void set_driver_open_cockpit(const Showroom* owner, bool open_cockpit);
bool is_driver_open_cockpit(const Showroom* owner);
void destroy_driver_race_variant(const Showroom* owner);

}  // namespace carview
