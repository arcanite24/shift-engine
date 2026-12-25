// Native WMV9 / WMA Pro FMV bridge for shift_forzatech_render.dll.
#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>

#include "borrowed_renderer.h"
#include "fmv_player.h"
#include "shift/forzatech_render_api.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace shift::forzatech_render {

class ForzaTechFmvBridge {
 public:
  ForzaTechFmvBridge() = default;
  ~ForzaTechFmvBridge() { close(); }

  bool open_file(const char* path_utf8, const char* language, uint32_t target_w, uint32_t target_h, bool loop,
                 std::string& error);
  bool open_vfs(const shift::vfs::VirtualFileSystem& vfs, const char* vpath_utf8, const char* language,
                uint32_t target_w, uint32_t target_h, bool loop, std::string& error);
  void close();
  bool update(double dt_sec, bool audio_synced, bool& out_finished);
  int32_t read_audio_stereo(float* out_interleaved_lr, int32_t frames);
  bool record_frame(carview::Renderer& r, const ShiftRenderTargetDesc& target, std::string& error);
  void shutdown_gpu(carview::Renderer& r);

 private:
  void cleanup_temp_file_locked();

  std::mutex mu_;
  carview::FmvPlayer player_;
  carview::BorrowedVulkanBridge::FmvBlitState blit_{};
  std::filesystem::path temp_vfs_file_;
  bool open_ = false;
};

}  // namespace shift::forzatech_render
