#include "ui/ui4_gpu_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

uint32_t pack_rgba_f(const std::array<float, 4>& c) {
  const uint8_t r = uint8_t(std::clamp(c[0] * 255.0f, 0.0f, 255.0f));
  const uint8_t g = uint8_t(std::clamp(c[1] * 255.0f, 0.0f, 255.0f));
  const uint8_t b = uint8_t(std::clamp(c[2] * 255.0f, 0.0f, 255.0f));
  const uint8_t a = uint8_t(std::clamp(c[3] * 255.0f, 0.0f, 255.0f));
  return ui::rgba(r, g, b, a);
}

struct QuadGeom {
  bool is_rotated = false;
  float cx = 0.0f;
  float cy = 0.0f;
  float hw = 0.0f;
  float hh = 0.0f;
  float angle = 0.0f;
};

QuadGeom detect_quad_geom(const shift::ui::UiDrawCommand& cmd, float dst_x, float dst_y, float sx, float sy, float nx0,
                          float ny0, float nx1, float ny1) {
  QuadGeom g{};
  g.cx = 0.5f * (nx0 + nx1);
  g.cy = 0.5f * (ny0 + ny1);
  g.hw = 0.5f * (nx1 - nx0);
  g.hh = 0.5f * (ny1 - ny0);

  std::array<std::array<float, 2>, 4> qc{};
  for (size_t c = 0; c < 4; ++c) {
    qc[c] = {dst_x + cmd.quad_corners[c][0] * sx, dst_y + cmd.quad_corners[c][1] * sy};
  }
  const float ex = qc[1][0] - qc[0][0];
  const float ey = qc[1][1] - qc[0][1];
  const float fx = qc[3][0] - qc[0][0];
  const float fy = qc[3][1] - qc[0][1];
  const float w_edge = std::hypot(ex, ey);
  const float h_edge = std::hypot(fx, fy);
  if (w_edge > 0.5f && h_edge > 0.5f) {
    const float ang = std::atan2(ey, ex);
    if (std::fabs(ang) > 1e-3f) {
      g.is_rotated = true;
      g.cx = 0.25f * (qc[0][0] + qc[1][0] + qc[2][0] + qc[3][0]);
      g.cy = 0.25f * (qc[0][1] + qc[1][1] + qc[2][1] + qc[3][1]);
      g.hw = 0.5f * w_edge;
      g.hh = 0.5f * h_edge;
      g.angle = ang;
    }
  }
  return g;
}

std::array<float, 4> clip_uv_rect(const std::array<float, 4>& uv, float x0, float y0, float x1, float y1, float nx0,
                                  float ny0, float nx1, float ny1) {
  const float inv_w = 1.0f / std::max(1e-4f, x1 - x0);
  const float inv_h = 1.0f / std::max(1e-4f, y1 - y0);
  const float tx0 = std::clamp((nx0 - x0) * inv_w, 0.0f, 1.0f);
  const float tx1 = std::clamp((nx1 - x0) * inv_w, 0.0f, 1.0f);
  const float ty0 = std::clamp((ny0 - y0) * inv_h, 0.0f, 1.0f);
  const float ty1 = std::clamp((ny1 - y0) * inv_h, 0.0f, 1.0f);
  return {
      uv[0] + (uv[2] - uv[0]) * tx0,
      uv[1] + (uv[3] - uv[1]) * ty0,
      uv[0] + (uv[2] - uv[0]) * tx1,
      uv[1] + (uv[3] - uv[1]) * ty1,
  };
}

void emit_text_cmd(const shift::ui::UiDrawCommand& cmd, float sx, float sy, float nx0, float ny0, float nx1, float ny1,
                   uint32_t col, ui::List& out_list) {
  ui::TextStyle ts{};
  ts.size = std::clamp(cmd.font_size * sy, 9.0f, 64.0f);
  ts.color = col;
  if (!cmd.font_name.empty()) {
    ts.font = ui::resolve_font_name(cmd.font_name);
  } else {
    const std::string nlo = lower_ascii(cmd.node_name);
    const bool is_heading =
        (cmd.font_size >= 26.0f) || (nlo.find("title") != std::string::npos) || (nlo.find("head") != std::string::npos);
    ts.font = is_heading ? ui::Font::kE : ui::Font::kB;
  }
  ts.align = cmd.horz_align == 1 ? ui::Align::kCenter : (cmd.horz_align == 2 ? ui::Align::kRight : ui::Align::kLeft);
  const float tx = cmd.horz_align == 1 ? 0.5f * (nx0 + nx1) : (cmd.horz_align == 2 ? nx1 : nx0);
  const float measured_h = std::max(ts.size, ui::List::measure_height(cmd.text, ts));
  float ty = ny0;
  if (cmd.vert_align == 1) {
    ty = ny0 + 0.5f * ((ny1 - ny0) - measured_h);
  } else if (cmd.vert_align == 2) {
    ty = ny1 - measured_h;
  }

  if (cmd.has_shadow) {
    std::array<float, 4> scol = cmd.shadow_color;
    scol = (scol[3] <= 0.001f) ? std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.72f * cmd.color[3]}
                               : std::array<float, 4>{scol[0], scol[1], scol[2], scol[3] * cmd.color[3]};
    const uint32_t shadow_rgba = pack_rgba_f(scol);
    if ((shadow_rgba >> 24) > 0) {
      const bool has_off = (std::fabs(cmd.shadow_offset[0]) > 1e-4f || std::fabs(cmd.shadow_offset[1]) > 1e-4f);
      const float ox = has_off ? (cmd.shadow_offset[0] * sx) : (1.5f * sx);
      const float oy = has_off ? (cmd.shadow_offset[1] * sy) : (1.5f * sy);
      ui::TextStyle ss = ts;
      ss.color = shadow_rgba;
      out_list.text(tx + ox, ty + oy, cmd.text, ss);
    }
  }
  out_list.text(tx, ty, cmd.text, ts);
}

void draw_rpm_segments(ui::List& list, float bar_x0, float bar_w, float cy_bar, float seg_gap, float sy, float rpm_frac,
                       uint32_t off_col) {
  constexpr int kSegs = 20;
  const float seg_w = (bar_w - float(kSegs - 1) * seg_gap) / float(kSegs);
  for (int i = 0; i < kSegs; ++i) {
    const float f = float(i + 1) / float(kSegs);
    const bool lit = f <= rpm_frac + 0.02f;
    const uint32_t col = !lit ? off_col
                              : (f > 0.85f ? ui::rgba(244, 44, 38, 255)
                                           : (f > 0.65f ? ui::rgba(248, 178, 28, 255) : ui::rgba(46, 224, 108, 255)));
    const float sx = bar_x0 + float(i) * (seg_w + seg_gap);
    const float sh = (14.0f + float(i) * 0.45f) * sy;
    list.rect(sx, cy_bar - sh * 0.5f, sx + seg_w, cy_bar + sh * 0.5f, col, 1.5f * sy);
  }
}

void emit_textured_quad_cmd(const shift::ui::UiDrawCommand& cmd, const QuadGeom& qg, const Ui4AtlasSlot& slot0,
                            const Ui4AtlasSlot& slot1, float x0, float y0, float x1, float y1, float nx0, float ny0,
                            float nx1, float ny1, uint32_t col, uint32_t flags, ui::List& out_list) {
  if (slot1.valid) {
    uint32_t mflags = flags;
    if (cmd.border_transparent) mflags |= ui::kMaskBorderTransparent;
    if (cmd.repeat_uv) mflags |= ui::kMaskRepeat;
    const std::array<float, 4> uv0_xf{cmd.uv_scale[0], cmd.uv_scale[1], cmd.uv_offset[0], cmd.uv_offset[1]};
    if (qg.is_rotated) {
      out_list.image_masked_rotated(qg.cx, qg.cy, qg.hw, qg.hh, qg.angle, slot0.uv, slot1.uv, col, uv0_xf, mflags);
    } else {
      out_list.image_masked(nx0, ny0, nx1, ny1, clip_uv_rect(slot0.uv, x0, y0, x1, y1, nx0, ny0, nx1, ny1),
                            clip_uv_rect(slot1.uv, x0, y0, x1, y1, nx0, ny0, nx1, ny1), col, uv0_xf, mflags);
    }
    return;
  }
  if (qg.is_rotated) {
    out_list.image_rotated(qg.cx, qg.cy, qg.hw, qg.hh, qg.angle, slot0.uv, col, flags);
  } else {
    out_list.image(nx0, ny0, nx1, ny1, clip_uv_rect(slot0.uv, x0, y0, x1, y1, nx0, ny0, nx1, ny1), col, 0.0f, flags);
  }
}

void format_gear_label(int gear, char (&buf)[8]) {
  if (gear < 0)
    std::snprintf(buf, sizeof(buf), "R");
  else if (gear == 0)
    std::snprintf(buf, sizeof(buf), "N");
  else
    std::snprintf(buf, sizeof(buf), "%d", gear);
}

}  // namespace

void Ui4GpuBridge::emit_to_ui_list(Renderer* renderer, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string_view archive_vpath, std::span<const shift::ui::UiDrawCommand> cmds,
                                   float src_w, float src_h, float dst_x, float dst_y, float dst_w, float dst_h,
                                   ui::List& out_list) {
  const float sx = dst_w / std::max(1.0f, src_w);
  const float sy = dst_h / std::max(1.0f, src_h);
  std::vector<std::array<float, 4>> clip_stack;

  auto resolve_or_lookup = [&](std::string_view path) -> Ui4AtlasSlot {
    if (path.empty()) return {};
    if (vfs) return resolve_texture(renderer, *vfs, archive_vpath, path);
    return lookup_cached_slot(archive_vpath, path);
  };

  for (const auto& cmd : cmds) {
    if (cmd.kind == shift::ui::UiDrawKind::kClipPush) {
      float cx0 = dst_x + cmd.bounds[0] * sx;
      float cy0 = dst_y + cmd.bounds[1] * sy;
      float cx1 = dst_x + cmd.bounds[2] * sx;
      float cy1 = dst_y + cmd.bounds[3] * sy;
      if (cx1 < cx0) std::swap(cx0, cx1);
      if (cy1 < cy0) std::swap(cy0, cy1);
      if (!clip_stack.empty()) {
        const auto& p = clip_stack.back();
        cx0 = std::max(cx0, p[0]);
        cy0 = std::max(cy0, p[1]);
        cx1 = std::min(cx1, p[2]);
        cy1 = std::min(cy1, p[3]);
      }
      clip_stack.push_back({cx0, cy0, cx1, cy1});
      continue;
    }
    if (cmd.kind == shift::ui::UiDrawKind::kClipPop) {
      if (!clip_stack.empty()) clip_stack.pop_back();
      continue;
    }

    const uint32_t col = pack_rgba_f(cmd.color);
    if ((col >> 24) == 0) continue;

    float x0 = dst_x + cmd.bounds[0] * sx;
    float y0 = dst_y + cmd.bounds[1] * sy;
    float x1 = dst_x + cmd.bounds[2] * sx;
    float y1 = dst_y + cmd.bounds[3] * sy;
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    if (x1 <= x0 + 0.5f || y1 <= y0 + 0.5f) continue;

    float nx0 = x0, ny0 = y0, nx1 = x1, ny1 = y1;
    if (!clip_stack.empty()) {
      const auto& cr = clip_stack.back();
      if (cr[2] <= cr[0] + 0.5f || cr[3] <= cr[1] + 0.5f) continue;
      nx0 = std::max(x0, cr[0]);
      ny0 = std::max(y0, cr[1]);
      nx1 = std::min(x1, cr[2]);
      ny1 = std::min(y1, cr[3]);
      if (nx1 <= nx0 + 0.5f || ny1 <= ny0 + 0.5f) continue;
    }

    const uint32_t flags = (cmd.blend == shift::ui::UiBlendMode::kAdditive) ? ui::kUiFlagAdditive : 0u;

    if (cmd.kind == shift::ui::UiDrawKind::kQuad) {
      const QuadGeom qg = detect_quad_geom(cmd, dst_x, dst_y, sx, sy, nx0, ny0, nx1, ny1);
      const Ui4AtlasSlot slot0 = resolve_or_lookup(cmd.tex0_path);
      if (slot0.valid) {
        const Ui4AtlasSlot slot1 = cmd.mask_path.empty() ? Ui4AtlasSlot{} : resolve_or_lookup(cmd.mask_path);
        emit_textured_quad_cmd(cmd, qg, slot0, slot1, x0, y0, x1, y1, nx0, ny0, nx1, ny1, col, flags, out_list);
        continue;
      }

      if (!cmd.tex0_path.empty()) continue;

      const float qw = qg.is_rotated ? (2.0f * qg.hw) : (nx1 - nx0);
      const float qh = qg.is_rotated ? (2.0f * qg.hh) : (ny1 - ny0);
      const bool covers_canvas = (qw >= dst_w * 0.80f && qh >= dst_h * 0.80f);
      const float cmax = std::max({cmd.color[0], cmd.color[1], cmd.color[2]});
      const float cmin = std::min({cmd.color[0], cmd.color[1], cmd.color[2]});
      if (covers_canvas && (cmax - cmin) <= 0.12f && cmd.color[3] >= 0.75f) continue;

      if (qg.is_rotated) {
        out_list.turn(qg.cx, qg.cy, qg.angle);
        out_list.rect(qg.cx - qg.hw, qg.cy - qg.hh, qg.cx + qg.hw, qg.cy + qg.hh, col);
        out_list.unturn();
      } else {
        out_list.rect(nx0, ny0, nx1, ny1, col);
      }
    } else if (cmd.kind == shift::ui::UiDrawKind::kPolygon && !cmd.tex0_path.empty()) {
      const Ui4AtlasSlot slot0 = resolve_or_lookup(cmd.tex0_path);
      if (slot0.valid) {
        out_list.image(nx0, ny0, nx1, ny1, clip_uv_rect(slot0.uv, x0, y0, x1, y1, nx0, ny0, nx1, ny1), col, 0.0f,
                       flags);
      }
    } else if (cmd.kind == shift::ui::UiDrawKind::kText && !cmd.text.empty()) {
      emit_text_cmd(cmd, sx, sy, nx0, ny0, nx1, ny1, col, out_list);
    }
  }
}

bool DigitalGaugeRttHost::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view preferred_dash,
                                        std::string* error) {
  loaded_ = false;
  archive_vpath_.clear();
  scene_stem_.clear();

  std::string chosen_zip;
  if (!preferred_dash.empty()) {
    const std::string cand = "media/digitalgauges/" + lower_ascii(preferred_dash) + ".zip";
    if (vfs.exists(cand)) chosen_zip = cand;
  }
  if (chosen_zip.empty()) {
    for (const auto& f : vfs.list_files("media/digitalgauges")) {
      if (iends_with_ascii(f, ".zip")) {
        chosen_zip = f;
        break;
      }
    }
  }
  if (chosen_zip.empty()) {
    if (error) *error = "no media/digitalgauges/*.zip found in VFS";
    return false;
  }

  std::vector<uint8_t> zip_bytes;
  if (!vfs.read_file(chosen_zip, zip_bytes, error)) return false;

  std::vector<shift::vfs::ZipMemberInfo> members;
  if (!shift::vfs::list_zip_members_from_bytes(zip_bytes, members, error)) return false;

  std::string stem;
  for (const auto& m : members) {
    if (iends_with_ascii(m.name, ".fbf")) {
      stem = m.name.substr(0, m.name.size() - 4);
      break;
    }
  }
  if (stem.empty()) {
    if (error) *error = "no .fbf scene found inside " + chosen_zip;
    return false;
  }

  if (!runtime_.load_scene_from_vfs(vfs, chosen_zip, stem, error)) return false;
  archive_vpath_ = chosen_zip;
  scene_stem_ = stem;
  rtt_rgba_.assign(size_t(kRttWidth) * size_t(kRttHeight) * 4u, 0);
  loaded_ = true;
  return true;
}

Ui4AtlasSlot DigitalGaugeRttHost::update_rtt(Renderer* renderer, Ui4GpuBridge& bridge,
                                             const shift::ui::DigitalGaugeTelemetry& tel, float dt_seconds) {
  if (loaded_) {
    runtime_.bind_digital_gauge(tel);
    runtime_.step(dt_seconds);
    shift::ui::UiCanvasFrame frame{};
    frame.width = float(kRttWidth);
    frame.height = float(kRttHeight);
    last_cmds_.clear();
    runtime_.emit_draw_list(frame, last_cmds_);
  }

  if (rtt_rgba_.size() != size_t(kRttWidth) * size_t(kRttHeight) * 4u) {
    rtt_rgba_.assign(size_t(kRttWidth) * size_t(kRttHeight) * 4u, 0);
  }
  for (size_t i = 0; i < size_t(kRttWidth) * size_t(kRttHeight); ++i) {
    rtt_rgba_[i * 4u + 0u] = 10;
    rtt_rgba_[i * 4u + 1u] = 14;
    rtt_rgba_[i * 4u + 2u] = 20;
    rtt_rgba_[i * 4u + 3u] = 236;
  }

  ui::List rtt_list;
  if (loaded_ && !last_cmds_.empty()) {
    // Render real mounted DigitalGauges Anark UI4 scene commands into the RTT surface first.
    bridge.emit_to_ui_list(nullptr, nullptr, archive_vpath_, last_cmds_, float(kRttWidth), float(kRttHeight), 0.0f,
                           0.0f, float(kRttWidth), float(kRttHeight), rtt_list);
  }
  rtt_list.frame(2.0f, 2.0f, float(kRttWidth) - 2.0f, float(kRttHeight) - 2.0f, ui::rgba(70, 82, 98, 220), 2.0f, 6.0f);
  rtt_list.rect(8.0f, 8.0f, float(kRttWidth) - 8.0f, 12.0f, ui::rgba(220, 44, 40, 255), 2.0f);

  const float rpm_frac = std::clamp(tel.rpm / std::max(1000.0f, tel.redline_rpm), 0.0f, 1.0f);
  draw_rpm_segments(rtt_list, 12.0f, float(kRttWidth) - 24.0f, 36.0f, 2.0f, 1.0f, rpm_frac, ui::rgba(32, 38, 46, 200));

  rtt_list.rect(14.0f, 52.0f, 64.0f, 104.0f, ui::rgba(24, 30, 40, 240), 5.0f);
  rtt_list.frame(14.0f, 52.0f, 64.0f, 104.0f, ui::rgba(230, 56, 48, 255), 1.5f, 5.0f);
  char gbuf[8];
  format_gear_label(tel.gear, gbuf);
  ui::TextStyle gstyle{};
  gstyle.font = ui::Font::kStroke;
  gstyle.size = 34.0f;
  gstyle.color = ui::rgba(255, 255, 255, 255);
  gstyle.align = ui::Align::kCenter;
  rtt_list.text(39.0f, 61.0f, gbuf, gstyle);

  const float spd = tel.metric_units ? tel.speed_kmh : (tel.speed_kmh * 0.621371f);
  char sbuf[32];
  std::snprintf(sbuf, sizeof(sbuf), "%.0f", spd);
  ui::TextStyle sstyle{};
  sstyle.font = ui::Font::kStroke;
  sstyle.size = 32.0f;
  sstyle.color = ui::rgba(245, 248, 252, 255);
  sstyle.align = ui::Align::kRight;
  rtt_list.text(192.0f, 56.0f, sbuf, sstyle);

  ui::TextStyle ustyle{};
  ustyle.font = ui::Font::kStroke;
  ustyle.size = 11.0f;
  ustyle.color = ui::rgba(165, 178, 195, 255);
  rtt_list.text(198.0f, 74.0f, tel.metric_units ? "KMH" : "MPH", ustyle);

  char bbuf[64];
  std::snprintf(bbuf, sizeof(bbuf), "%.0f RPM  LAP %d/%d", tel.rpm, tel.lap, tel.total_laps);
  ui::TextStyle bstyle{};
  bstyle.font = ui::Font::kStroke;
  bstyle.size = 10.0f;
  bstyle.color = ui::rgba(142, 212, 255, 240);
  rtt_list.text(74.0f, 96.0f, bbuf, bstyle);

  ui::rasterize(rtt_list.items(), rtt_rgba_, kRttWidth, kRttHeight);
  rtt_slot_ = bridge.upload_rgba(renderer, "__digital_gauge_rtt__", kRttWidth, kRttHeight, rtt_rgba_, true);
  return rtt_slot_;
}

void DigitalGaugeRttHost::append_hud_widget(Renderer* renderer, Ui4GpuBridge& bridge,
                                            const shift::ui::DigitalGaugeTelemetry& tel, float x, float y, float w,
                                            float h, ui::List& ui_list) {
  (void)update_rtt(renderer, bridge, tel, 1.0f / 60.0f);
  if (loaded_ && rtt_slot_.valid) {
    ui_list.shadow(x, y, x + w, y + h, ui::rgba(0, 0, 0, 155), 6.0f, 10.0f);
    ui_list.image(x, y, x + w, y + h, rtt_slot_.uv, ui::rgba(255, 255, 255, 255));
    return;
  }

  const float sx = w / float(kRttWidth);
  const float sy = h / float(kRttHeight);
  ui_list.shadow(x, y, x + w, y + h, ui::rgba(0, 0, 0, 155), 8.0f * sy, 12.0f * sy);
  ui_list.rect(x, y, x + w, y + h, ui::rgba(12, 16, 24, 228), 7.0f * sy, ui::rgba(16, 22, 32, 236));
  ui_list.frame(x, y, x + w, y + h, ui::rgba(92, 108, 128, 210), 1.5f * sy, 7.0f * sy);
  ui_list.rect(x + 8.0f * sx, y + 7.0f * sy, x + w - 8.0f * sx, y + 11.0f * sy, ui::rgba(224, 46, 42, 245), 2.0f * sy);

  const float rpm_frac = std::clamp(tel.rpm / std::max(1000.0f, tel.redline_rpm), 0.0f, 1.0f);
  draw_rpm_segments(ui_list, x + 12.0f * sx, w - 24.0f * sx, y + 34.0f * sy, 2.0f * sx, sy, rpm_frac,
                    ui::rgba(34, 42, 52, 200));

  const float gx0 = x + 14.0f * sx;
  const float gy0 = y + 52.0f * sy;
  const float gx1 = x + 64.0f * sx;
  const float gy1 = y + 106.0f * sy;
  ui_list.rect(gx0, gy0, gx1, gy1, ui::rgba(22, 28, 38, 240), 5.0f * sy);
  ui_list.frame(gx0, gy0, gx1, gy1, ui::rgba(232, 56, 48, 255), 1.6f * sy, 5.0f * sy);

  char gbuf[8];
  format_gear_label(tel.gear, gbuf);
  ui::TextStyle gstyle{};
  gstyle.font = ui::Font::kE;
  gstyle.size = 34.0f * sy;
  gstyle.color = ui::rgba(255, 255, 255, 255);
  gstyle.align = ui::Align::kCenter;
  ui_list.text(0.5f * (gx0 + gx1), gy0 + 8.0f * sy, gbuf, gstyle);

  const float spd = tel.metric_units ? tel.speed_kmh : (tel.speed_kmh * 0.621371f);
  char sbuf[32];
  std::snprintf(sbuf, sizeof(sbuf), "%.0f", spd);
  ui::TextStyle sstyle{};
  sstyle.font = ui::Font::kD;
  sstyle.size = 36.0f * sy;
  sstyle.color = ui::rgba(248, 250, 255, 255);
  sstyle.align = ui::Align::kRight;
  ui_list.text(x + 194.0f * sx, y + 52.0f * sy, sbuf, sstyle);

  ui::TextStyle ustyle{};
  ustyle.font = ui::Font::kB;
  ustyle.size = 12.5f * sy;
  ustyle.color = ui::rgba(176, 190, 210, 240);
  ui_list.text(x + 200.0f * sx, y + 71.0f * sy, tel.metric_units ? "KM/H" : "MPH", ustyle);

  char bbuf[64];
  std::snprintf(bbuf, sizeof(bbuf), "%.0f RPM  LAP %d/%d", tel.rpm, tel.lap, tel.total_laps);
  ui::TextStyle bstyle{};
  bstyle.font = ui::Font::kB;
  bstyle.size = 11.5f * sy;
  bstyle.color = ui::rgba(148, 216, 255, 245);
  ui_list.text(x + 74.0f * sx, y + 95.0f * sy, bbuf, bstyle);
}

}  // namespace carview
