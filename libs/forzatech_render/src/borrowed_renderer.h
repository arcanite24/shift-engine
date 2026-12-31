// Internal bridge between Renderer and the borrowed-VkDevice C ABI.
#pragma once

#include <cstdint>
#include <string>

#include "renderer.h"
#include "shift/forzatech_render_api.h"

namespace carview {

class ShiftFixedFuncUiExecutor;

class BorrowedVulkanBridge {
 public:
  struct LumReadbackState {
    Renderer::Buffer buf[Renderer::kFramesInFlight]{};
    void* mapped[Renderer::kFramesInFlight]{};
    uint32_t format_bpp = 4;  // 4 = R16G16_SFLOAT, 8 = R32G32_SFLOAT
    float last_luminance = 0.5f;
    bool ready = false;
  };

  struct FmvBlitState {
    Renderer::Buffer staging[Renderer::kFramesInFlight]{};
    void* mapped[Renderer::kFramesInFlight]{};
    VkImage src_image = VK_NULL_HANDLE;
    VmaAllocation src_alloc = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t slot = 0;
    bool src_initialized = false;
  };

  static bool init_borrowed(Renderer& r, const ShiftBorrowedVulkanDesc& desc, LumReadbackState& lum,
                            std::string& error);
  static bool ensure_3d_passes_initialized(Renderer& r, std::string& error);
  static void shutdown_lum_readback(Renderer& r, LumReadbackState& lum);
  static bool blit_rgba_to_target(Renderer& r, FmvBlitState& state, const uint8_t* rgba, uint32_t src_w, uint32_t src_h,
                                  const ShiftRenderTargetDesc& target, std::string& error);
  static void shutdown_fmv_blit(Renderer& r, FmvBlitState& state);
  static bool ensure_target_format_and_size(Renderer& r, uint32_t width, uint32_t height, VkFormat format,
                                            std::string& error);
  static bool prewarm_targets_ex(Renderer& r, uint32_t width, uint32_t height, VkFormat format,
                                 bool want_motion_vectors, std::string& error);
  static void reset_auto_exposure(Renderer& r);
  static void bind_render_thread(Renderer& r);
  static void reset_motion_history(Renderer& r);
  static void sync_stepped_motion_history(Renderer& r, bool stepped, float saved_prev_vp[16],
                                          Renderer::MotionSceneState& saved_prev_scene, bool& saved_valid,
                                          float saved_post_prev_vp[16], bool& saved_post_valid);
  static bool record_clear_only_frame(const LumReadbackState& lum, const ShiftRenderTargetDesc& target,
                                      ShiftRenderFrameOutput& out);
  static bool record_borrowed_frame(Renderer& r, LumReadbackState& lum, const ShiftRenderTargetDesc& target,
                                    const FrameConstants& fc, bool want_motion_vectors, bool hud_only_diff,
                                    ShiftRenderFrameOutput& out, std::string& error);
  static bool record_hud_overlay(Renderer& r, const ShiftRenderTargetDesc& target, std::string& error);
  static bool init_ui4_ff_executor(Renderer& r, ShiftFixedFuncUiExecutor& exec, VkPipelineCache& ui4_cache,
                                   std::string& error);
  static void destroy_ui4_pipeline_cache(Renderer& r, VkPipelineCache& ui4_cache);
  static bool record_ui4_ff_stream(Renderer& r, ShiftFixedFuncUiExecutor& exec, VkPipelineCache& ui4_cache,
                                   const ShiftRenderTargetDesc& target, const ShiftUi4FixedFuncCommandStream& stream,
                                   uint64_t frame_index, bool default_gamma2, bool default_fm3_snap,
                                   std::string& error);
  static bool readback_resolved_depth(Renderer& r, uint32_t& out_w, uint32_t& out_h, std::vector<float>& out_raw_depth,
                                      std::string& error);
  static bool render_car_thumbnail_hdr(Renderer& r, class Showroom& sr, uint32_t width, uint32_t height,
                                       uint32_t& out_color_format, std::vector<uint8_t>& out_color_bytes,
                                       std::vector<float>& out_depth, std::string& error);
  static void get_shadow_config(const Renderer& r, uint32_t& out_size, uint32_t& out_cascades);
  static uint64_t shadow_view_handle(const Renderer& r);
  static void apply_quality_preset(modern::GraphicsSettings& g, uint8_t preset, uint8_t rt_mode, uint32_t msaa);
  static void apply_quality_preset_for_platform(modern::GraphicsSettings& g, uint8_t preset, uint8_t rt_mode,
                                                uint32_t msaa, bool is_mobile);

 private:
  static void init_lum_readback(Renderer& r, LumReadbackState& lum);
  static bool ensure_fmv_resources(Renderer& r, FmvBlitState& st, uint32_t w, uint32_t h, std::string& error);
  static void sync_motion_targets(Renderer& r, bool want_motion_vectors, bool hud_only_diff);
};

}  // namespace carview
