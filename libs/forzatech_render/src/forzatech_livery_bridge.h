// Native BC1/BC3/RGBA8 livery upload & AVX2/NEON vector livery compositor bridge.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "cars/livery.h"
#include "shift/forzatech_render_api.h"

namespace carview {
class SceneHost;
}  // namespace carview

namespace shift::forzatech_render {

class ForzaTechLiveryBridge {
 public:
  void set_game_root(const std::filesystem::path& game_root);

  bool upload_encoded(carview::SceneHost& scene, size_t asset_index, const uint8_t* data, size_t data_bytes,
                      uint32_t width, uint32_t height, uint32_t format, std::string& error);

  bool compose_and_upload(carview::SceneHost& scene, size_t asset_index, const char* car_media_name,
                          const ShiftVinylLayerDesc* layers, uint32_t layer_count, uint32_t size, std::string& error);

 private:
  void ensure_library_loaded();
  const cars::LiveryMaskSet* load_masks_cached(const std::string& car_media);

  std::filesystem::path game_root_;
  cars::LiveryLibrary lib_;
  bool lib_attempted_ = false;
  std::unordered_map<std::string, cars::LiveryMaskSet> masks_cache_;
  std::vector<uint8_t> compose_rgba_;
};

}  // namespace shift::forzatech_render
