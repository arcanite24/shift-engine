// Native Wave P2-3 custom UI4 renderers bridge (CUIMapRenderer, CUIMovieRenderer/WMV9,
// CUI4PresentationRenderer / UIThumbnail / UIThumBig / CLiveryRenderManager RTTs).
#include "forzatech_ui4_custom_bridge.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#ifdef __ANDROID__
#include <sys/resource.h>
#endif

#include "fmv_player.h"
#include "forzatech_hud.h"
#include "render/ui4_ff_executor.h"
#include "screens/map/driving_minimap.h"
#include "shift/core/string_utils.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_render {
namespace {

std::string normalize_movie_vfs_path(std::string_view raw) {
  std::string s = shift::core::lower_ascii(raw);
  std::replace(s.begin(), s.end(), '\\', '/');
  if (s.rfind("game:", 0) == 0)
    s = s.substr(5);
  else if (s.rfind("t:", 0) == 0)
    s = s.substr(2);
  while (!s.empty() && s.front() == '/') s.erase(s.begin());
  return s;
}

uint32_t pick_present_dim(uint32_t explicit_dim, float vp_dim, float rect_dim, uint32_t fallback) {
  if (explicit_dim >= 16u && explicit_dim <= 2048u) return explicit_dim;
  if (std::isfinite(vp_dim) && vp_dim >= 16.0f && vp_dim <= 2048.0f) return uint32_t(vp_dim);
  if (std::isfinite(rect_dim) && rect_dim >= 16.0f && rect_dim <= 2048.0f) return uint32_t(rect_dim);
  return fallback;
}

}  // namespace

uint32_t snap_ui4_map_vp_dim(float raw_dim, uint32_t fallback) {
  if (!std::isfinite(raw_dim) || raw_dim < 16.0f) return fallback;
  const uint32_t clamped = std::clamp(uint32_t(raw_dim), 16u, 512u);
  const uint32_t snapped = clamped & ~7u;
  return (snapped >= 16u) ? snapped : 16u;
}

void apply_ui4_movie_color_grade(std::span<const uint8_t> src_rgba, const float grade[7],
                                 std::vector<uint8_t>& out_rgba) {
  out_rgba.resize(src_rgba.size());
  if (src_rgba.size() < 4u) return;
  const float alpha = std::clamp(std::isfinite(grade[0]) ? grade[0] : 1.0f, 0.0f, 1.0f);
  const float sat = std::clamp(std::isfinite(grade[1]) ? grade[1] : 1.0f, 0.0f, 4.0f);
  const float bias_r = std::isfinite(grade[2]) ? grade[2] : 0.0f;
  const float bias_g = std::isfinite(grade[3]) ? grade[3] : 0.0f;
  const float bias_b = std::isfinite(grade[4]) ? grade[4] : 0.0f;
  // Retail defaults: brightness=0.5 (neutral offset 0), contrast=0.5 (neutral slope 1.0).
  const float bright = (std::isfinite(grade[5]) ? grade[5] : 0.5f) - 0.5f;
  const float contrast = std::max(0.0f, (std::isfinite(grade[6]) ? grade[6] : 0.5f) * 2.0f);

  const bool identity = (std::fabs(alpha - 1.0f) < 1e-4f) && (std::fabs(sat - 1.0f) < 1e-4f) &&
                        (std::fabs(bias_r) < 1e-4f) && (std::fabs(bias_g) < 1e-4f) && (std::fabs(bias_b) < 1e-4f) &&
                        (std::fabs(bright) < 1e-4f) && (std::fabs(contrast - 1.0f) < 1e-4f);
  if (identity) {
    std::memcpy(out_rgba.data(), src_rgba.data(), src_rgba.size());
    return;
  }

  const size_t px_count = src_rgba.size() / 4u;
  auto fast_u8 = [](float v) noexcept -> uint8_t {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
  };
  for (size_t i = 0; i < px_count; ++i) {
    const float r0 = float(src_rgba[i * 4u + 0u]) * (1.0f / 255.0f);
    const float g0 = float(src_rgba[i * 4u + 1u]) * (1.0f / 255.0f);
    const float b0 = float(src_rgba[i * 4u + 2u]) * (1.0f / 255.0f);
    const float a0 = float(src_rgba[i * 4u + 3u]) * (1.0f / 255.0f);
    const float luma = r0 * 0.2125f + g0 * 0.7154f + b0 * 0.0721f;
    auto grade_ch = [&](float c, float bias) -> uint8_t {
      const float s = luma + (c - luma) * sat;
      return fast_u8((s - 0.5f) * contrast + 0.5f + bright + bias);
    };
    out_rgba[i * 4u + 0u] = grade_ch(r0, bias_r);
    out_rgba[i * 4u + 1u] = grade_ch(g0, bias_g);
    out_rgba[i * 4u + 2u] = grade_ch(b0, bias_b);
    out_rgba[i * 4u + 3u] = fast_u8(a0 * alpha);
  }
}

struct ForzaTechUi4CustomBridge::AsyncMapWorker {
  struct Job {
    const ForzaTechHud* hud = nullptr;
    uint64_t rtt_id = 0u;
    uint32_t dim = 0u;
    uint32_t upload_w = 0u;
    uint32_t upload_h = 0u;
    uint32_t vx = 0u;
    uint32_t vy = 0u;
    bool embed_in_canvas = false;
    bool in_race = false;
    double fx = 0.0;
    double fz = 0.0;
    float hdg = 0.0f;
    double range_m = 0.0;
    uint64_t content_sig = 0u;
    std::vector<ForzaTechHud::CustomMapBlip> blips;
    std::vector<std::array<double, 2>> gps_route;
    std::vector<carview::MinimapEllipse> ellipses;
  };
  struct Result {
    uint64_t rtt_id = 0u;
    uint32_t dim = 0u;
    uint32_t upload_w = 0u;
    uint32_t upload_h = 0u;
    uint32_t vx = 0u;
    uint32_t vy = 0u;
    bool embed_in_canvas = false;
    bool in_race = false;
    double fx = 0.0;
    double fz = 0.0;
    float hdg = 0.0f;
    uint64_t content_sig = 0u;
    std::vector<uint8_t> rgba;
  };

  std::mutex mtx;
  std::condition_variable cv;
  std::thread thread;
  bool stop = false;
  bool pending = false;
  bool running = false;
  bool ready = false;
  Job job;
  Result result;

  void start() {
    if (thread.joinable()) return;
    stop = pending = running = ready = false;
    thread = std::thread([this]() { run_loop(); });
  }

  void shutdown() {
    if (!thread.joinable()) return;
    {
      std::lock_guard<std::mutex> lk(mtx);
      stop = true;
      pending = false;
    }
    cv.notify_one();
    thread.join();
    ready = running = false;
  }

  void run_loop() {
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, 0, 10);
#endif
    std::vector<uint8_t> scratch;
    for (;;) {
      Job j;
      {
        std::unique_lock<std::mutex> lk(mtx);
        cv.wait(lk, [this]() { return stop || pending; });
        if (stop) return;
        j = std::move(job);
        pending = false;
        running = true;
      }
      bool ok = false;
      if (j.hud) {
        ok = j.hud->render_custom_map_rgba(j.fx, j.fz, j.hdg, j.range_m, j.dim, scratch, j.blips, j.gps_route,
                                           j.ellipses, j.in_race);
      }
      {
        std::lock_guard<std::mutex> lk(mtx);
        running = false;
        if (!stop && ok && scratch.size() == size_t(j.dim) * size_t(j.dim) * 4u) {
          result.rtt_id = j.rtt_id;
          result.dim = j.dim;
          result.upload_w = j.upload_w;
          result.upload_h = j.upload_h;
          result.vx = j.vx;
          result.vy = j.vy;
          result.embed_in_canvas = j.embed_in_canvas;
          result.in_race = j.in_race;
          result.fx = j.fx;
          result.fz = j.fz;
          result.hdg = j.hdg;
          result.content_sig = j.content_sig;
          result.rgba.swap(scratch);
          ready = true;
        }
      }
    }
  }
};

ForzaTechUi4CustomBridge::ForzaTechUi4CustomBridge() = default;
ForzaTechUi4CustomBridge::~ForzaTechUi4CustomBridge() {
  shutdown();
}

void ForzaTechUi4CustomBridge::stop_async_map_worker() {
  if (async_map_) async_map_->shutdown();
}

void ForzaTechUi4CustomBridge::shutdown() {
  stop_async_map_worker();
  for (auto& [id, slot] : movies_) {
    if (slot.player) slot.player->close();
  }
  movies_.clear();
  cached_map_exec_ = nullptr;
  cached_map_view_ = VK_NULL_HANDLE;
  cached_map_rtt_id_ = 0u;
  cached_map_dim_ = cached_map_cw_ = cached_map_ch_ = 0u;
}

void ForzaTechUi4CustomBridge::set_frame_context(std::array<float, 3> world_pos, float heading_rad, float dt_sec,
                                                 const ShiftDrivingHudState* hud_state) {
  world_pos_ = world_pos;
  heading_rad_ = heading_rad;
  dt_sec_ = std::clamp(std::isfinite(dt_sec) ? dt_sec : (1.0f / 60.0f), 1.0f / 240.0f, 0.1f);
  cached_map_age_s_ = std::min(cached_map_age_s_ + dt_sec_, 10.0f);
  hud_state_ = hud_state;
}

void ForzaTechUi4CustomBridge::prewarm_map(carview::ShiftFixedFuncUiExecutor& exec, uint32_t canvas_w,
                                           uint32_t canvas_h) {
  // Single-shot cold-start prewarm only (FH1/FH2 RTT path; FM4 composites CUSTOM_MAP inline).
  if (exec.fm4_alpha_sq() || exec.stream_has_map_pass()) return;
  if (cached_map_exec_ == &exec && cached_map_view_ != VK_NULL_HANDLE) return;
  if (!hud_ || !hud_->has_roads()) return;
  if (std::fabs(world_pos_[0]) <= 1e-3f && std::fabs(world_pos_[2]) <= 1e-3f) return;
  ShiftUi4CmdCustomMap cm{};
  cm.viewport[2] = 256.0f;
  cm.viewport[3] = 256.0f;
  cm.alpha = 1.0f;
  handle_map(exec, VK_NULL_HANDLE, cm, nullptr, canvas_w ? canvas_w : 1280u, canvas_h ? canvas_h : 720u);
}

void ForzaTechUi4CustomBridge::attach(carview::ShiftFixedFuncUiExecutor& exec, const shift::vfs::VirtualFileSystem* vfs,
                                      const ForzaTechHud* hud) {
  if (hud_ != hud) stop_async_map_worker();
  if (cached_map_exec_ != &exec) {
    cached_map_exec_ = nullptr;
    cached_map_view_ = VK_NULL_HANDLE;
  }
  vfs_ = vfs;
  hud_ = hud;
  carview::Ui4FfCustomCallbacks cbs{};
  cbs.on_map_ext = [this, &exec](VkCommandBuffer cmd, const ShiftUi4CmdCustomMap& cm, const ShiftUi4CustomMapExt* ext,
                                 uint32_t w, uint32_t h) { handle_map(exec, cmd, cm, ext, w, h); };
  cbs.on_movie_ext = [this, &exec](VkCommandBuffer cmd, const ShiftUi4CmdCustomMovie& cm,
                                   const ShiftUi4CustomMovieExt* ext, const ShiftUi4CustomMovieSyncExt* sync_ext,
                                   uint32_t w, uint32_t h) { handle_movie(exec, cmd, cm, ext, sync_ext, w, h); };
  cbs.on_present_ext = [this, &exec](VkCommandBuffer cmd, const ShiftUi4CmdCustomPresent& cp,
                                     const ShiftUi4CustomPresentExt* ext, uint32_t w,
                                     uint32_t h) { handle_present(exec, cmd, cp, ext, w, h); };
  exec.set_custom_callbacks(std::move(cbs));
}

namespace {

uint64_t collect_hud_map_inputs(const ShiftDrivingHudState* hud_state, bool& out_in_race,
                                std::vector<ForzaTechHud::CustomMapBlip>& blips,
                                std::vector<std::array<double, 2>>& gps_route,
                                std::vector<carview::MinimapEllipse>& ellipses) {
  out_in_race = (hud_state && hud_state->in_race != 0u);
  uint64_t sig = out_in_race ? 0x9E3779B97F4A7C15ull : 0x517CC1B727220A95ull;
  auto mix = [&sig](uint64_t v) { sig ^= v + 0x9E3779B97F4A7C15ull + (sig << 6u) + (sig >> 2u); };
  if (!hud_state) return sig;
  if (hud_state->blips && hud_state->blip_count > 0u) {
    const uint32_t bn = std::min(hud_state->blip_count, 64u);
    blips.reserve(bn);
    for (uint32_t i = 0u; i < bn; ++i) {
      const auto& b = hud_state->blips[i];
      blips.push_back({b.world_x, b.world_z, b.color_rgba, b.kind, b.poi_icon_id, b.is_new, b.is_completed});
      mix((uint64_t(int64_t(std::llround(b.world_x * 2.0))) << 32u) ^
          uint64_t(uint32_t(int32_t(std::llround(b.world_z * 2.0)))));
      mix((uint64_t(b.color_rgba) << 32u) ^ (uint64_t(b.kind) << 24u) ^ (uint64_t(b.poi_icon_id) << 16u) ^
          (uint64_t(b.is_new) << 8u) ^ uint64_t(b.is_completed));
    }
  }
  if (!out_in_race && hud_state->barn_find_zones && hud_state->barn_find_zone_count > 0u) {
    const uint32_t zn = std::min(hud_state->barn_find_zone_count, 9u);
    ellipses.reserve(zn);
    for (uint32_t i = 0u; i < zn; ++i) {
      const auto& z = hud_state->barn_find_zones[i];
      ellipses.push_back({z.world_x, z.world_z, z.radius_x_m, z.radius_z_m});
      mix((uint64_t(int64_t(std::llround(z.world_x))) << 32u) ^ uint64_t(uint32_t(int32_t(std::llround(z.world_z)))));
      mix((uint64_t(uint32_t(std::lround(z.radius_x_m))) << 16u) ^ uint64_t(uint32_t(std::lround(z.radius_z_m))));
    }
  }
  if (hud_state->gps_route && hud_state->gps_route_count >= 2u) {
    const uint32_t rn = std::min(hud_state->gps_route_count, 256u);
    gps_route.reserve(rn);
    for (uint32_t i = 0u; i < rn; ++i) {
      gps_route.push_back({hud_state->gps_route[i].world_x, hud_state->gps_route[i].world_z});
    }
    mix((uint64_t(rn) << 40u) ^ uint64_t(int64_t(std::llround(gps_route.front()[0]))) ^
        (uint64_t(int64_t(std::llround(gps_route.back()[1]))) << 16u));
  }
  return sig;
}

void fill_fallback_minimap_rgba(std::vector<uint8_t>& rgba, uint32_t dim) {
  rgba.assign(size_t(dim) * size_t(dim) * 4u, 0u);
  for (size_t i = 0; i < size_t(dim) * size_t(dim); ++i) {
    rgba[i * 4u + 0u] = 18u, rgba[i * 4u + 1u] = 22u, rgba[i * 4u + 2u] = 28u, rgba[i * 4u + 3u] = 220u;
  }
}

}  // namespace

void ForzaTechUi4CustomBridge::upload_and_cache_map(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd,
                                                    uint64_t rtt_id, uint32_t cache_dim, uint32_t upload_w,
                                                    uint32_t upload_h, uint32_t vx, uint32_t vy, uint32_t dim,
                                                    bool embed_in_canvas, bool is_fm4_inline, float fm4_x, float fm4_y,
                                                    uint32_t fm4_w, uint32_t fm4_h, float fm4_alpha, double fx,
                                                    double fz, float hdg, uint64_t content_sig, bool in_race,
                                                    const std::vector<uint8_t>& pixels) {
  // render_custom_map_rgba pre-linearizes into linear RGBA8 (is_srgb=false) for single sqrt() encode in ui4_ff.frag.
  // Invalidate cached view prior to resize/re-upload so a failed upload never re-binds a retired view.
  if (cached_map_exec_ == &exec && (cached_map_rtt_id_ != rtt_id || cached_map_dim_ != cache_dim ||
                                    cached_map_cw_ != upload_w || cached_map_ch_ != upload_h)) {
    cached_map_view_ = VK_NULL_HANDLE;
  }
  VkImageView view = VK_NULL_HANDLE;
  const bool uploaded = embed_in_canvas
                            ? exec.upload_external_rgba_subrect_cmd(cmd, rtt_id, upload_w, upload_h, vx, vy, dim, dim,
                                                                    pixels, &view, /*is_srgb=*/false)
                            : exec.upload_external_rgba_cmd(cmd, rtt_id, upload_w, upload_h, pixels, &view,
                                                            /*is_srgb=*/false);
  if (uploaded && view) {
    exec.set_active_custom_view(6u, view);
    exec.set_persistent_custom_view(6u, view);
    if (is_fm4_inline) exec.set_inline_custom_map_quad(view, fm4_x, fm4_y, float(fm4_w), float(fm4_h), fm4_alpha);
    cached_map_exec_ = &exec;
    cached_map_view_ = view;
    cached_map_rtt_id_ = rtt_id;
    cached_map_x_ = fx;
    cached_map_z_ = fz;
    cached_map_hdg_ = hdg;
    cached_map_dim_ = cache_dim;
    cached_map_cw_ = upload_w;
    cached_map_ch_ = upload_h;
    cached_map_sig_ = content_sig;
    cached_map_in_race_ = in_race;
    cached_map_age_s_ = 0.0f;
    ++map_renders_;
  } else {
    cached_map_exec_ = nullptr;
    cached_map_view_ = VK_NULL_HANDLE;
  }
}

bool ForzaTechUi4CustomBridge::drain_async_map_result(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd,
                                                      uint64_t rtt_id, uint32_t cache_dim, uint32_t dim,
                                                      uint32_t upload_w, uint32_t upload_h) {
  if (!async_map_) return false;
  AsyncMapWorker::Result res{};
  {
    std::lock_guard<std::mutex> lk(async_map_->mtx);
    if (!async_map_->ready || async_map_->result.rtt_id != rtt_id || async_map_->result.dim != dim ||
        async_map_->result.upload_w != upload_w || async_map_->result.upload_h != upload_h) {
      return false;
    }
    res = std::move(async_map_->result);
    async_map_->ready = false;
  }
  map_rgba_scratch_.swap(res.rgba);
  upload_and_cache_map(exec, cmd, res.rtt_id, cache_dim, res.upload_w, res.upload_h, res.vx, res.vy, res.dim,
                       res.embed_in_canvas, false, 0.0f, 0.0f, 0u, 0u, 1.0f, res.fx, res.fz, res.hdg, res.content_sig,
                       res.in_race, map_rgba_scratch_);
  return true;
}

void ForzaTechUi4CustomBridge::handle_map(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd,
                                          const ShiftUi4CmdCustomMap& cm, const ShiftUi4CustomMapExt* ext,
                                          uint32_t target_w, uint32_t target_h) {
  // Yield to guest-authoritative CMapRenderer Vulkan pass when present in this command stream.
  if (exec.stream_has_map_pass()) return;
  const float raw_x = (ext && ext->viewport[2] > 1.0f) ? ext->viewport[0] : cm.viewport[0];
  const float raw_y = (ext && ext->viewport[3] > 1.0f) ? ext->viewport[1] : cm.viewport[1];
  const float raw_w = (ext && ext->viewport[2] > 1.0f) ? ext->viewport[2] : cm.viewport[2];
  const float raw_h = (ext && ext->viewport[3] > 1.0f) ? ext->viewport[3] : cm.viewport[3];
  const bool snap_edram = (!ext || ext->use_material_vp != 0u);
  const bool is_fm4_inline = exec.fm4_alpha_sq() && ext && ext->use_material_vp == 0u;
  const uint32_t dim = snap_edram ? snap_ui4_map_vp_dim(std::min(raw_w, raw_h), 256u)
                                  : std::clamp(uint32_t(std::max(raw_w, raw_h)), 64u, 512u);
  const uint32_t fm4_w =
      (std::isfinite(raw_w) && raw_w >= 16.0f && raw_w <= 512.0f) ? uint32_t(std::lround(raw_w)) : 193u;
  const uint32_t fm4_h =
      (std::isfinite(raw_h) && raw_h >= 16.0f && raw_h <= 512.0f) ? uint32_t(std::lround(raw_h)) : 186u;
  const float fm4_x = (std::isfinite(raw_x) && raw_x > 1.0f) ? raw_x : 65.0f;
  const float fm4_y = (std::isfinite(raw_y) && raw_y > 1.0f) ? raw_y : 500.0f;
  const float fm4_alpha = (std::isfinite(cm.alpha) && cm.alpha > 0.01f) ? std::clamp(cm.alpha, 0.0f, 1.0f) : 1.0f;
  const auto focus_xz = resolve_ui4_map_focus_xz(raw_w, world_pos_, ext ? ext->focus_xyz : nullptr);
  const double fx = focus_xz[0];
  const double fz = focus_xz[1];
  const bool has_ext_hdg = ext && std::isfinite(ext->heading_rad) && std::fabs(ext->heading_rad) > 1e-5f;
  const float hdg = has_ext_hdg ? ext->heading_rad : heading_rad_;
  const double range_m = (raw_w >= 640.0f) ? 1800.0 : carview::kMinimapBaseRangeM;

  // Retail X360 CUIMapRenderer renders the 256x256 minimap into the top-left [vx, vy, dim, dim] sub-viewport
  // of a full canvas RTT (1280x720), and HUD DRAW_FF_MESH samples [0..dim/canvas_w, 0..dim/canvas_h] via uv_transform.
  const uint32_t canvas_w = (target_w >= dim && target_w <= 2048u) ? target_w : 1280u;
  const uint32_t canvas_h = (target_h >= dim && target_h <= 2048u) ? target_h : 720u;
  const bool embed_in_canvas = !is_fm4_inline && snap_edram && (dim < canvas_w || dim < canvas_h);
  const uint32_t upload_w = is_fm4_inline ? fm4_w : (embed_in_canvas ? canvas_w : dim);
  const uint32_t upload_h = is_fm4_inline ? fm4_h : (embed_in_canvas ? canvas_h : dim);
  const uint32_t cache_dim = is_fm4_inline ? fm4_w : dim;
  const uint32_t vx = (std::isfinite(raw_x) && raw_x >= 0.0f) ? uint32_t(raw_x) : 0u;
  const uint32_t vy = (std::isfinite(raw_y) && raw_y >= 0.0f) ? uint32_t(raw_y) : 0u;
  const uint64_t rtt_id =
      (ext && ext->rtt_stable_id != 0u) ? ext->rtt_stable_id : (0x4D41505254000000ull | uint64_t(cm.map_id));

  std::vector<ForzaTechHud::CustomMapBlip> blips;
  std::vector<std::array<double, 2>> gps_route;
  std::vector<carview::MinimapEllipse> ellipses;
  bool in_race = false;
  const uint64_t content_sig = collect_hud_map_inputs(hud_state_, in_race, blips, gps_route, ellipses);

  const bool same_target =
      (cached_map_exec_ == &exec && cached_map_view_ != VK_NULL_HANDLE && cached_map_rtt_id_ == rtt_id &&
       cached_map_dim_ == cache_dim && cached_map_cw_ == upload_w && cached_map_ch_ == upload_h);
  // Drain completed async minimap raster from the background worker in-band (< 0.1 ms GPU copy).
  const bool drained_async = (!is_fm4_inline && raw_w < 640.0f) &&
                             drain_async_map_result(exec, cmd, rtt_id, cache_dim, dim, upload_w, upload_h);

  const bool pos_still = (std::fabs(fx - cached_map_x_) < 0.25 && std::fabs(fz - cached_map_z_) < 0.25 &&
                          std::fabs(hdg - cached_map_hdg_) < 0.005f);
  const bool cache_hit = same_target && cached_map_sig_ == content_sig && pos_still;
  static const bool kForceSyncMap = []() {
    const char* v = std::getenv("SHIFT_UI4_ORACLE_DUMP_DIR");
    return v && v[0] != '\0';
  }();
  const bool allow_async_minimap = !kForceSyncMap && !is_fm4_inline && raw_w < 640.0f && hud_ && cmd != VK_NULL_HANDLE;
  if (cache_hit || allow_async_minimap) {
    // Offload freeroam minimap CPU rasterization off SUBMISSION_WORKER so ui4 map= stays < 0.2 ms.
    if (!cache_hit && allow_async_minimap) {
      if (!async_map_) async_map_ = std::make_unique<AsyncMapWorker>();
      async_map_->start();
      bool kick = false;
      {
        std::lock_guard<std::mutex> lk(async_map_->mtx);
        if (!async_map_->running && !async_map_->pending) {
          async_map_->job = {hud_,
                             rtt_id,
                             dim,
                             upload_w,
                             upload_h,
                             vx,
                             vy,
                             embed_in_canvas,
                             in_race,
                             fx,
                             fz,
                             hdg,
                             range_m,
                             content_sig,
                             std::move(blips),
                             std::move(gps_route),
                             std::move(ellipses)};
          async_map_->pending = true;
          kick = true;
        }
      }
      if (kick) async_map_->cv.notify_one();
    }
    if (!drained_async) {
      if (cached_map_exec_ == &exec && cached_map_view_ != VK_NULL_HANDLE) {
        exec.set_active_custom_view(6u, cached_map_view_);
        exec.set_persistent_custom_view(6u, cached_map_view_);
        if (is_fm4_inline)
          exec.set_inline_custom_map_quad(cached_map_view_, fm4_x, fm4_y, float(fm4_w), float(fm4_h), fm4_alpha);
        ++map_renders_;
      }
    }
    return;
  }

  bool rendered = false;
  if (hud_) {
    rendered = is_fm4_inline ? hud_->render_fm4_inline_minimap_rgba(fx, fz, hdg, fm4_w, fm4_h, map_rgba_scratch_, blips)
                             : hud_->render_custom_map_rgba(fx, fz, hdg, range_m, dim, map_rgba_scratch_, blips,
                                                            gps_route, ellipses, in_race);
  }
  if (!rendered) {
    if (is_fm4_inline) return;
    fill_fallback_minimap_rgba(map_rgba_scratch_, dim);
  }
  upload_and_cache_map(exec, cmd, rtt_id, cache_dim, upload_w, upload_h, vx, vy, dim, embed_in_canvas, is_fm4_inline,
                       fm4_x, fm4_y, fm4_w, fm4_h, fm4_alpha, fx, fz, hdg, content_sig, in_race, map_rgba_scratch_);
}

void ForzaTechUi4CustomBridge::handle_movie(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd,
                                            const ShiftUi4CmdCustomMovie& cm, const ShiftUi4CustomMovieExt* ext,
                                            const ShiftUi4CustomMovieSyncExt* sync_ext, uint32_t /*target_w*/,
                                            uint32_t /*target_h*/) {
  if (!ext || !vfs_) return;
  const uint64_t tex_id = ext->tex_stable_id ? ext->tex_stable_id : cm.movie_id;
  if (tex_id == 0u) return;
  const size_t path_len = ::strnlen(ext->vfs_path, sizeof(ext->vfs_path));
  const std::string vpath = normalize_movie_vfs_path(std::string_view(ext->vfs_path, path_len));
  if (vpath.empty()) return;

  auto& slot = movies_[tex_id];
  if (!slot.player || slot.vfs_path != vpath) {
    if (slot.player) slot.player->close();
    slot.player = std::make_unique<carview::FmvPlayer>();
    slot.vfs_path = vpath;
    slot.loop = (ext->loop != 0u);
    std::string err;
    const int tw = (cm.rect[2] >= 64.0f && cm.rect[2] <= 1920.0f) ? int(cm.rect[2]) : 1280;
    const int th = (cm.rect[3] >= 64.0f && cm.rect[3] <= 1080.0f) ? int(cm.rect[3]) : 720;
    if (auto host_p = vfs_->resolve_host_path(vpath)) {
      (void)slot.player->open(*host_p, "EN", tw, th, &err, slot.loop);
    } else {
      std::vector<uint8_t> bytes;
      if (vfs_->read_file(vpath, bytes, nullptr) && !bytes.empty()) {
        (void)slot.player->open_bytes(std::move(bytes), vpath, {}, "EN", tw, th, &err, slot.loop, false);
      }
    }
  }
  if (!slot.player || !slot.player->active()) return;
  if (sync_ext && sync_ext->guest_pts_sec >= 0.0f) {
    (void)slot.player->sync_to_pts(double(sync_ext->guest_pts_sec));
  } else if (sync_ext && sync_ext->guest_frame_index > 0u) {
    const double fps = std::max(1.0, slot.player->fps());
    (void)slot.player->sync_to_pts(double(sync_ext->guest_frame_index - 1u) / fps);
  } else if (ext->playing != 0u || ext->autoplay != 0u) {
    (void)slot.player->update(double(dt_sec_), false);
  }
  const auto& frame = slot.player->current_frame();
  const uint32_t fw = (slot.player->width() > 0) ? uint32_t(slot.player->width()) : 0u;
  const uint32_t fh = (slot.player->height() > 0) ? uint32_t(slot.player->height()) : 0u;
  if (fw == 0u || fh == 0u || frame.size() < size_t(fw) * size_t(fh) * 4u) return;

  apply_ui4_movie_color_grade(std::span<const uint8_t>(frame.data(), size_t(fw) * size_t(fh) * 4u), ext->grade,
                              movie_grade_scratch_);
  // Decoded WMV9/Bink movie frames are sRGB RGBA8 (retail #354 PWL decode before gamma-2.0 sqrt).
  VkImageView view = VK_NULL_HANDLE;
  if (exec.upload_external_rgba_cmd(cmd, tex_id, fw, fh, movie_grade_scratch_, &view, /*is_srgb=*/true) && view) {
    exec.set_active_custom_view(5u, view);
    ++movie_renders_;
  }
}

void ForzaTechUi4CustomBridge::handle_present(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd,
                                              const ShiftUi4CmdCustomPresent& cp, const ShiftUi4CustomPresentExt* ext,
                                              uint32_t /*target_w*/, uint32_t /*target_h*/) {
  const uint64_t target_id = (ext && ext->target_rtt_id != 0u) ? ext->target_rtt_id : cp.view_id;
  if (target_id == 0u) return;
  // Retail ThumbnailCamSettings.xml defaults: UIThumbnail=288x160 (id 302), UIThumBig=608x288 (id 303).
  const uint32_t def_w = (cp.view_id == 303u) ? 608u : 288u;
  const uint32_t def_h = (cp.view_id == 303u) ? 288u : 160u;
  const uint32_t rw = pick_present_dim(ext ? ext->target_w : 0u, ext ? ext->viewport[2] : 0.0f, cp.rect[2], def_w);
  const uint32_t rh = pick_present_dim(ext ? ext->target_h : 0u, ext ? ext->viewport[3] : 0.0f, cp.rect[3], def_h);
  if (carview::Ui4RttTarget* rt = exec.acquire_rtt_target(target_id, rw, rh, nullptr)) {
    exec.begin_rtt_target(cmd, *rt, true);
    exec.end_rtt_target(cmd, *rt);
    exec.set_active_custom_view(2u, rt->color_view);
    exec.set_active_custom_view(4u, rt->color_view);
    ++present_renders_;
  }
}

}  // namespace shift::forzatech_render
