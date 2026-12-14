#include "ui/ui4_director_host.h"

#include <algorithm>
#include <cmath>

#include "render/ui4_vk_renderer.h"
#include "shift/core/string_utils.h"
#include "ui/ui4_bgf_motion.h"

namespace carview {
namespace {

constexpr float kPi = 3.14159265358979323846f;

std::array<float, 4> px_to_clip(float x_px, float y_px, float vw, float vh) {
  const float inv_w = 2.0f / std::max(1.0f, vw);
  const float inv_h = 2.0f / std::max(1.0f, vh);
  return {x_px * inv_w - 1.0f, y_px * inv_h - 1.0f, 0.0f, 1.0f};
}

void emit_annulus_sector(shift::ui::v4::Ui4DrawList& dl, float cx, float cy, float r_in, float r_out, float a0,
                         float a1, float vw, float vh, const std::array<float, 4>& rgba,
                         shift::ui::v4::DrawCmdKind kind, shift::ui::v4::BlendMode blend, int segments) {
  if (a1 <= a0 + 1e-4f || r_out <= r_in + 0.25f) return;
  const int n = std::clamp(segments, 4, 96);
  shift::ui::v4::Ui4DrawCmd cmd{};
  cmd.kind = kind;
  cmd.blend_mode = blend;
  cmd.first_vertex = static_cast<uint32_t>(dl.vertices.size());
  cmd.vertex_count = static_cast<uint32_t>((n + 1) * 2);
  cmd.first_index = static_cast<uint32_t>(dl.indices.size());
  cmd.index_count = static_cast<uint32_t>(n * 6);

  for (int i = 0; i <= n; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(n);
    const float a = a0 + (a1 - a0) * t;
    // Matches carview's 12-o'clock-up clockwise arc convention: x = sin(a), y = -cos(a).
    const float dx = std::sin(a);
    const float dy = -std::cos(a);
    dl.vertices.push_back({px_to_clip(cx + dx * r_in, cy + dy * r_in, vw, vh), {t, 0.0f}, {t, 0.0f}, rgba});
    dl.vertices.push_back({px_to_clip(cx + dx * r_out, cy + dy * r_out, vw, vh), {t, 1.0f}, {t, 1.0f}, rgba});
  }
  for (int i = 0; i < n; ++i) {
    const uint16_t b = static_cast<uint16_t>(i * 2);
    dl.indices.push_back(b);
    dl.indices.push_back(static_cast<uint16_t>(b + 1));
    dl.indices.push_back(static_cast<uint16_t>(b + 3));
    dl.indices.push_back(b);
    dl.indices.push_back(static_cast<uint16_t>(b + 3));
    dl.indices.push_back(static_cast<uint16_t>(b + 2));
  }
  dl.commands.push_back(std::move(cmd));
}

bool read_member_or_loose(const shift::vfs::VirtualFileSystem& vfs, const shift::vfs::StreamingZipArchive* zip,
                          std::string_view loose_vpath, std::string_view zip_member, std::vector<uint8_t>& out) {
  std::string err;
  if (!loose_vpath.empty() && vfs.exists(loose_vpath) && vfs.read_file(loose_vpath, out, &err)) return true;
  if (zip && zip->is_open() && !zip_member.empty() && zip->has_member(zip_member) &&
      zip->read_member(zip_member, out, &err)) {
    return true;
  }
  return false;
}

}  // namespace

Ui4DirectorHost& ui4_director_host() {
  static Ui4DirectorHost instance;
  return instance;
}

void Ui4DirectorHost::shutdown() {
  clear_pending_gpu_ui4();
  scene_cache_.clear();
  overlay_states_.clear();
  active_overlay_slot_.clear();
  active_renderer_ = nullptr;
  audio_sink_ = nullptr;
  initialized_ = false;
}

void Ui4DirectorHost::init_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view title_id) {
  title_id_ = shift::core::lower_ascii(title_id);
  director_.set_title_id(title_id_);
  vm_.set_title_id(title_id_);
  scene_cache_.clear();

  shift::vfs::StreamingZipArchive ui_zip;
  std::string err;
  const char* ui_zip_path = vfs.exists("media/ui.zip") ? "media/ui.zip" : "ui.zip";
  (void)ui_zip.open(vfs, ui_zip_path, &err);

  std::vector<uint8_t> bytes;
  if (read_member_or_loose(vfs, &ui_zip, "media/ui/respack.xml", "respack.xml", bytes)) {
    const std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (director_.respack().parse_xml(sv, &err)) {
      (void)director_.respack().set_global_package("Global");
    }
  }

  shift::vfs::StreamingZipArchive gm_zip;
  (void)gm_zip.open(vfs, "media/gamemodes.zip", &err);
  if (read_member_or_loose(vfs, &gm_zip, "media/gamemodes/ui_show_screens.xml", "ui_show_screens.xml", bytes)) {
    const std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    (void)director_.show_screens().parse_xml(sv, &err);
  }

  if (read_member_or_loose(vfs, nullptr, "media/audio/ui/ui4audio.xml", {}, bytes)) {
    const std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    (void)director_.audio_config().parse_xml(sv, {}, &err);
  }
  initialized_ = true;
}

std::shared_ptr<const shift::ui::v4::AnarkSceneV4> Ui4DirectorHost::load_scene_v4(
    const shift::vfs::VirtualFileSystem& vfs, std::string_view scene_stem) {
  const std::string key = shift::core::lower_ascii(scene_stem);
  if (key.empty()) return nullptr;
  if (const auto it = scene_cache_.find(key); it != scene_cache_.end()) return it->second;

  shift::vfs::StreamingZipArchive ui_zip;
  std::string err;
  const char* ui_zip_path = vfs.exists("media/ui.zip") ? "media/ui.zip" : "ui.zip";
  (void)ui_zip.open(vfs, ui_zip_path, &err);

  const std::string rel = "scenes/ui4/" + key;
  const std::string loose = "media/ui/" + rel;
  auto scene = std::make_shared<shift::ui::v4::AnarkSceneV4>();
  std::vector<uint8_t> bytes;
  if (read_member_or_loose(vfs, &ui_zip, loose + ".fbf", rel + ".fbf", bytes)) {
    scene->has_fbf = shift::ui::v4::parse_fbf_v4(bytes, scene->fbf, &err);
  }
  if (read_member_or_loose(vfs, &ui_zip, loose + ".bsg", rel + ".bsg", bytes)) {
    scene->has_bsg = shift::ui::v4::parse_bsg_v4(bytes, scene->bsg, &err);
  }
  if (read_member_or_loose(vfs, &ui_zip, loose + ".bgf", rel + ".bgf", bytes)) {
    scene->has_bgf = shift::ui::v4::parse_bgf_v4(bytes, scene->bgf, &err);
  }
  if (!scene->has_fbf && !scene->has_bgf) return nullptr;
  scene_cache_[key] = scene;
  return scene;
}

void Ui4DirectorHost::tick(float dt_sec, float viewport_w, float viewport_h) {
  if (!initialized_) return;
  if (viewport_w > 0.0f && viewport_h > 0.0f) {
    director_.set_viewport(viewport_w, viewport_h);
  }
  director_.tick(std::clamp(dt_sec, 0.0f, 0.1f), &vm_);
  const auto cues = director_.drain_audio_events();
  if (audio_sink_) {
    for (const auto& ev : cues) audio_sink_(ev);
  }
}

bool Ui4DirectorHost::emit_ui_cue(std::string_view scene_name, std::string_view play_name) {
  if (play_name.empty()) return false;
  shift::ui::v4::Ui4AudioEvent ev{};
  ev.scene_name = std::string(scene_name);
  ev.play_name = std::string(play_name);
  if (const auto spec = director_.audio_config().resolve(scene_name, play_name)) {
    ev.fmod_group = spec->group;
    ev.fmod_cue = spec->cue;
    ev.is_looping = spec->is_looping;
    ev.duration_sec = spec->duration_sec;
  }
  if (audio_sink_) audio_sink_(ev);
  return !ev.fmod_cue.empty();
}

void Ui4DirectorHost::build_radial_tach_sweep_draw_list(const RadialTachSweepSpec& spec,
                                                        shift::ui::v4::Ui4DrawList& out) {
  out.clear();
  out.aspect = shift::ui::AspectLayout::compute(spec.viewport_w, spec.viewport_h);
  const float fill_end = std::clamp(spec.rpm_angle_rad, spec.start_angle_rad, spec.end_angle_rad);
  const float red_start = std::clamp(spec.redline_angle_rad, spec.start_angle_rad, spec.end_angle_rad);

  // 1. Push 8-bit hardware stencil mask covering the exact radial dial annulus.
  emit_annulus_sector(out, spec.center_x_px, spec.center_y_px, spec.inner_radius_px, spec.outer_radius_px,
                      spec.start_angle_rad, spec.end_angle_rad, spec.viewport_w, spec.viewport_h,
                      {1.0f, 1.0f, 1.0f, 1.0f}, shift::ui::v4::DrawCmdKind::kClipPushMask,
                      shift::ui::v4::BlendMode::kAlpha, 48);

  // 2. Render clipped RPM sweep sector and rim glow inside the stenciled annulus.
  if (fill_end > spec.start_angle_rad + 0.01f) {
    emit_annulus_sector(out, spec.center_x_px, spec.center_y_px, spec.inner_radius_px - 1.0f,
                        spec.outer_radius_px + 1.0f, spec.start_angle_rad, fill_end, spec.viewport_w, spec.viewport_h,
                        spec.fill_rgba, shift::ui::v4::DrawCmdKind::kMesh, shift::ui::v4::BlendMode::kAlpha, 48);
  }

  // 3. Render clipped redline zone sector inside the stenciled annulus.
  if (spec.end_angle_rad > red_start + 0.01f) {
    emit_annulus_sector(out, spec.center_x_px, spec.center_y_px, spec.inner_radius_px - 1.0f,
                        spec.outer_radius_px + 1.0f, red_start, spec.end_angle_rad, spec.viewport_w, spec.viewport_h,
                        spec.redline_rgba, shift::ui::v4::DrawCmdKind::kMesh, shift::ui::v4::BlendMode::kAlpha, 24);
  }

  // 4. Pop stencil mask cleanly so subsequent UI draws are unmasked.
  emit_annulus_sector(out, spec.center_x_px, spec.center_y_px, spec.inner_radius_px, spec.outer_radius_px,
                      spec.start_angle_rad, spec.end_angle_rad, spec.viewport_w, spec.viewport_h,
                      {1.0f, 1.0f, 1.0f, 1.0f}, shift::ui::v4::DrawCmdKind::kClipPopMask,
                      shift::ui::v4::BlendMode::kAlpha, 48);
  (void)kPi;
}

bool Ui4DirectorHost::submit_radial_tach_sweep(const RadialTachSweepSpec& spec) const {
  if (!active_renderer_) return false;
  shift::ui::v4::Ui4DrawList dl;
  build_radial_tach_sweep_draw_list(spec, dl);
  if (dl.commands.empty()) return false;
  Ui4VkRenderer::set_pending_draw_list(active_renderer_, std::move(dl));
  return true;
}

void Ui4DirectorHost::build_draw_list_from_commands(std::span<const shift::ui::UiDrawCommand> cmds, uint32_t width,
                                                    uint32_t height, shift::ui::v4::Ui4DrawList& out) {
  out.clear();
  const float fw = float(std::max<uint32_t>(1u, width));
  const float fh = float(std::max<uint32_t>(1u, height));
  out.aspect = shift::ui::AspectLayout::compute(fw, fh);
  for (const auto& cmd : cmds) {
    if (cmd.kind == shift::ui::UiDrawKind::kClipPush) {
      shift::ui::v4::Ui4DrawCmd c{};
      c.kind = shift::ui::v4::DrawCmdKind::kClipPushRect;
      c.rect_px = {cmd.bounds[0], cmd.bounds[1], cmd.bounds[2], cmd.bounds[3]};
      out.commands.push_back(std::move(c));
      continue;
    }
    if (cmd.kind == shift::ui::UiDrawKind::kClipPop) {
      shift::ui::v4::Ui4DrawCmd c{};
      c.kind = shift::ui::v4::DrawCmdKind::kClipPopRect;
      out.commands.push_back(std::move(c));
      continue;
    }
    if (cmd.kind != shift::ui::UiDrawKind::kQuad && cmd.kind != shift::ui::UiDrawKind::kPolygon) continue;
    if (cmd.color[3] <= 1e-3f) continue;
    float x0 = cmd.bounds[0], y0 = cmd.bounds[1], x1 = cmd.bounds[2], y1 = cmd.bounds[3];
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    if (x1 <= x0 + 0.5f || y1 <= y0 + 0.5f) continue;

    shift::ui::v4::Ui4DrawCmd dc{};
    dc.kind = shift::ui::v4::DrawCmdKind::kMesh;
    dc.blend_mode = (cmd.blend == shift::ui::UiBlendMode::kAdditive) ? shift::ui::v4::BlendMode::kAdditive
                                                                     : shift::ui::v4::BlendMode::kAlpha;
    dc.first_vertex = static_cast<uint32_t>(out.vertices.size());
    dc.vertex_count = 4u;
    dc.first_index = static_cast<uint32_t>(out.indices.size());
    dc.index_count = 6u;
    dc.textures[0] = cmd.tex0_path;
    dc.textures[1] = cmd.mask_path;

    const std::array<std::array<float, 2>, 4> corners = {{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}};
    const std::array<std::array<float, 2>, 4> uvs = {{{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}}};
    for (size_t i = 0; i < 4u; ++i) {
      out.vertices.push_back({px_to_clip(corners[i][0], corners[i][1], fw, fh), uvs[i], uvs[i], cmd.color});
    }
    out.indices.push_back(0u);
    out.indices.push_back(1u);
    out.indices.push_back(2u);
    out.indices.push_back(0u);
    out.indices.push_back(2u);
    out.indices.push_back(3u);
    out.commands.push_back(std::move(dc));
  }
}

Ui4RttTarget* Ui4DirectorHost::render_commands_to_gpu_rtt(const Renderer* renderer, ::VkCommandBuffer_T* cmd,
                                                          uint32_t group_id, uint32_t width, uint32_t height,
                                                          uint64_t frame_index,
                                                          std::span<const shift::ui::UiDrawCommand> cmds,
                                                          std::string* error) {
  Ui4VkRenderer* vk_ui4 = Ui4VkRenderer::for_renderer(renderer);
  if (!vk_ui4 || !vk_ui4->is_initialized() || cmd == VK_NULL_HANDLE) return nullptr;
  shift::ui::v4::Ui4DrawList dl;
  build_draw_list_from_commands(cmds, width, height, dl);
  if (dl.commands.empty()) return nullptr;
  CompiledUi4Frame compiled;
  compile_ui4_draw_list(dl, width, height, nullptr, 1u, compiled);
  return vk_ui4->record_rtt_pass(cmd, group_id, width, height, frame_index, compiled, error);
}

void Ui4DirectorHost::clear_pending_gpu_ui4() const {
  if (active_renderer_) Ui4VkRenderer::clear_pending_draw_list(active_renderer_);
}

void Ui4DirectorHost::draw_aspect_backdrop(ui::List& out_ui, float fw, float fh, std::string_view title_id,
                                           shift::ui::BackdropOverlayKind kind, float elapsed_sec, bool entering,
                                           float alpha_scale) {
  if (fw <= 0.0f || fh <= 0.0f) return;
  const auto prof = shift::ui::backdrop_blur_profile(title_id, kind);
  const float fade = prof.fade_alpha(std::max(0.0f, elapsed_sec), entering);
  const float a = std::clamp(prof.tint_rgba[3] * fade * alpha_scale, 0.0f, 0.96f);
  if (a <= 1e-3f) return;
  const auto ch = [](float v) -> uint8_t { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  const uint32_t top = ui::rgba(ch(prof.tint_rgba[0]), ch(prof.tint_rgba[1]), ch(prof.tint_rgba[2]), ch(a * 0.85f));
  const uint32_t bot = ui::rgba(ch(prof.tint_rgba[0]), ch(prof.tint_rgba[1]), ch(prof.tint_rgba[2]), ch(a));
  // Full-bleed edge-to-edge coverage across any aspect ratio (16:9, 1.854:1, 21:9, 32:9).
  out_ui.fullscreen_band(0.0f, 0.0f, fw, fh, top, bot);
}

void Ui4DirectorHost::prepare_scene_overlay(ui::List& out_ui, float fw, float fh, std::string_view slot_key,
                                            std::string_view scene_name, shift::ui::BackdropOverlayKind backdrop_kind,
                                            int focus_id, float alpha_scale, float dt_sec) {
  const std::string key(slot_key);
  auto& st = overlay_states_[key];
  const float step = std::clamp(dt_sec, 0.0f, 0.1f);
  if (active_overlay_slot_ != key) {
    active_overlay_slot_ = key;
    st.elapsed_sec = 0.0f;
    st.last_focus = focus_id;
    ui4motion::reset_motion(slot_key);
    if (!scene_name.empty()) {
      const std::string_view open_cue = (backdrop_kind == shift::ui::BackdropOverlayKind::kPause)   ? "Pause"
                                        : (backdrop_kind == shift::ui::BackdropOverlayKind::kPopup) ? "EventPopupOpen"
                                                                                                    : "MenuOpen";
      const std::string_view resolved_open =
          director_.audio_config().resolve(scene_name, open_cue) ? open_cue : std::string_view("INTRO");
      (void)emit_ui_cue(scene_name, resolved_open);
    }
  } else if (focus_id >= 0) {
    if (st.last_focus >= 0 && st.last_focus != focus_id && !scene_name.empty()) {
      const std::string_view nav_cue = director_.audio_config().resolve(scene_name, "Hscroll")
                                           ? std::string_view("Hscroll")
                                           : std::string_view("NAVIGATION");
      (void)emit_ui_cue(scene_name, nav_cue);
    }
    st.last_focus = focus_id;
  }
  st.elapsed_sec += step;
  const auto prof = shift::ui::backdrop_blur_profile(title_id_, backdrop_kind);
  const float fade = prof.fade_alpha(std::max(0.0f, st.elapsed_sec), /*entering=*/true);
  const float radius_px = prof.scaled_radius_px(fh);
  bool gpu_blur_submitted = false;
  if (active_renderer_ && radius_px > 0.25f && fade > 1e-3f) {
    Ui4BackdropBlurRequest req{};
    req.active = true;
    req.alpha = std::clamp(fade * std::max(0.78f, alpha_scale), 0.0f, 1.0f);
    req.radius_px = std::max(radius_px * 2.4f, 10.0f);
    req.desat = prof.desat;
    req.tint = {0.62f, 0.66f, 0.72f};
    Ui4VkRenderer::set_pending_backdrop_blur(active_renderer_, req);
    gpu_blur_submitted = true;
  }
  const float scrim_scale = gpu_blur_submitted ? (alpha_scale * 0.35f) : alpha_scale;
  draw_aspect_backdrop(out_ui, fw, fh, title_id_, backdrop_kind, st.elapsed_sec, /*entering=*/true, scrim_scale);
}

void Ui4DirectorHost::reset_overlay_slot(std::string_view slot_key) {
  const std::string key(slot_key);
  overlay_states_.erase(key);
  ui4motion::reset_motion(slot_key);
  if (active_overlay_slot_ == key) active_overlay_slot_.clear();
}

int Ui4DirectorHost::overlay_focus_for(std::string_view slot_key) const {
  if (const auto it = overlay_states_.find(std::string(slot_key)); it != overlay_states_.end()) {
    return it->second.last_focus;
  }
  return -1;
}

int Ui4DirectorHost::classify_audio_cue_kind(std::string_view play_name) {
  const std::string p = shift::core::lower_ascii(play_name);
  if (p.find("accept") != std::string::npos || p.find("select") != std::string::npos ||
      p.find("confirm") != std::string::npos)
    return 1;
  if (p.find("back") != std::string::npos || p.find("cancel") != std::string::npos ||
      p.find("close") != std::string::npos)
    return 2;
  if (p.find("tab") != std::string::npos || p.find("intro") != std::string::npos ||
      p.find("menuopen") != std::string::npos || p.find("popupopen") != std::string::npos || p == "pause")
    return 3;
  return 0;
}

}  // namespace carview
