// Pure math for native car thumbnails (UIThumBig 303 / UIThumbnail 302):
// retail ThumbnailCamSettings.xml cameras and 2x supersample Hable/alpha/shadow downsample.
#pragma once

#include <cstdint>

#include "shift/forzatech_render_extras.h"
#include "shift/forzatech_title_types.h"

namespace shift::forzatech_render {

struct ThumbnailCameraSpec {
  float view_proj[16]{};  // Column-major Vulkan clip-from-world matrix.
  float eye[3]{};
  float near_z = 0.1f;
  float far_z = 20000.0f;
  float fov_deg = 28.666201f;
};

struct ThumbnailTonemapParams {
  float hable[6]{0.151f, 0.038f, 0.566f, 0.210f, 0.003f, 0.141f};
  float white_point = 1.50f;
  float exposure_mul = 1.0f;
  bool reverse_z = true;
};

// Builds a column-major Vulkan VP matrix from ShiftCarThumbnailDesc.
// Uses desc.view_mat_guest when has_view_mat != 0 and valid; otherwise uses
// exact retail media/ThumbnailCamSettings.xml defaults for track 302 / 303
// matching the mounted title (FH1 default, FH2 when title_id == SHIFT_TITLE_FH2).
bool build_thumbnail_camera_vp(const ShiftCarThumbnailDesc& desc, bool reverse_z, ThumbnailCameraSpec& out,
                               ShiftTitleId title_id = SHIFT_TITLE_FH1);

// Downsamples a 2x supersampled offscreen car render into straight-alpha RGBA8.
// Supports VK_FORMAT_R16G16B16A16_SFLOAT (97), VK_FORMAT_B10G11R11_UFLOAT_PACK32 (122),
// VK_FORMAT_R8G8B8A8_UNORM (37), VK_FORMAT_B8G8R8A8_UNORM (44), and A2B10G10R10_UNORM (64).
void downsample_thumbnail_2x_with_alpha(uint32_t out_w, uint32_t out_h, uint32_t color_vk_format,
                                        const uint8_t* color_bytes_2x, const float* depth_2x, const float inv_vp[16],
                                        const float car_bmin[3], const float car_bmax[3],
                                        const ThumbnailTonemapParams& tonemap, uint8_t* out_rgba);

}  // namespace shift::forzatech_render
