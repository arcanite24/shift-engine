// VFS-backed kind-5 .carbin lamp points and per-car ShaderSettings.xml loader for Showroom.
#include "showroom_internal.h"

#include <string>

#include "cars/livery.h"

namespace carview {

void Showroom::load_car_lamps_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const std::string& car) {
  lamp_points_.clear();
  lamp_colors_ = drive::LampColorTable{};
  if (car.empty()) return;
  std::string shader_xml;
  (void)cars::load_car_lamps_from_vfs(vfs, car, lamp_points_, shader_xml);
  if (!shader_xml.empty()) lamp_colors_.load_shader_settings_xml(shader_xml);
}

}  // namespace carview
