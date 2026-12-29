// Per-Showroom race driver variant assets (Driver02.skinbin / Driver02_D.xds)
// and TU4 driver_hands_mode / OpenCockpit state kept outside showroom.h monolith.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include <volk.h>

#include "cars/bake.h"
#include "render/car_driver_attribs.h"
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
  std::array<VkDescriptorSet, 8> wristband_tex_set{};
  std::array<std::function<void()>, 8> destroy_wristband_tex;
  bool loaded = false;
  bool open_cockpit = false;
  CarDriverAttribs attribs{};
};

void set_driver_hands_mode(uint8_t mode);
uint8_t current_driver_hands_mode();
void set_driver_wristband_tier(uint8_t tier);
uint8_t current_driver_wristband_tier();
VkDescriptorSet select_driver_wristband_tex_set(const DriverRaceVariant* variant, uint8_t tier);
void compute_steering_wheel_pivot_and_axis(const std::vector<cars::bake::Vertex>& pool, std::array<float, 3>& out_pivot,
                                           std::array<float, 3>& out_axis, float& out_radius, bool& out_valid,
                                           bool* out_butterfly = nullptr);

DriverRaceVariant& driver_race_variant(const Showroom* owner);
const DriverRaceVariant* find_driver_race_variant(const Showroom* owner);
void set_driver_open_cockpit(const Showroom* owner, bool open_cockpit);
bool is_driver_open_cockpit(const Showroom* owner);
void set_driver_attribs(const Showroom* owner, const CarDriverAttribs& attribs);
void set_driver_butterfly_wheel(const Showroom* owner, bool butterfly);
CarDriverAttribs driver_attribs(const Showroom* owner);
void destroy_driver_race_variant(const Showroom* owner);

}  // namespace carview
