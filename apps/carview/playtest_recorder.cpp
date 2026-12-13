#include "playtest_recorder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#include <stb_image_write.h>

namespace carview {
namespace {

void append_json_double(char* dst, size_t cap, size_t& pos, double v, const char* fmt) {
  if (pos >= cap) return;
  int n = 0;
  if (std::isfinite(v)) {
    n = std::snprintf(dst + pos, cap - pos, fmt, v);
  } else {
    n = std::snprintf(dst + pos, cap - pos, "null");
  }
  if (n > 0) pos += std::min(size_t(n), cap - pos - 1);
}

void write_json_num(std::ostringstream& os, double v, int precision) {
  if (std::isfinite(v)) {
    os << std::fixed << std::setprecision(precision) << v;
  } else {
    os << "null";
  }
}

double wrap_hour_24(double h) {
  if (!std::isfinite(h)) return 12.0;
  double r = std::fmod(h, 24.0);
  if (r < 0.0) r += 24.0;
  return r;
}

}  // namespace

PlaytestRecorder::~PlaytestRecorder() {
  if (active_) finish();
}

bool PlaytestRecorder::is_hitch(double frame_ms) {
  return std::isfinite(frame_ms) && frame_ms > kHitchThresholdMs;
}

const char* PlaytestRecorder::classify_culprit(const PlaytestFrameSample& s) {
  if (s.acquire_timeout) return "acquire_timeout";
  auto pos = [](double v) { return (std::isfinite(v) && v > 0.0) ? v : 0.0; };
  const double sdl = pos(s.sdl_ms), inp = pos(s.input_ms), sim = pos(s.sim_ms), wsync = pos(s.world_sync_ms);
  const double aud = pos(s.audio_ms), hud = pos(s.hud_ms), rec = pos(s.draw_record_ms), fence = pos(s.fence_wait_ms);
  const double acq = pos(s.acquire_ms), qlock = pos(s.queue_lock_ms), sub = pos(s.submit_ms);
  const double pres = pos(s.present_ms), pacer = pos(s.pacer_ms), rcdr = pos(s.recorder_ms);
  const double measured = sdl + inp + sim + wsync + aud + hud + rec + fence + acq + qlock + sub + pres + pacer + rcdr;
  if (measured < 0.05) return "unknown";

  struct PhasePair {
    const char* name;
    double ms;
  };
  const PhasePair phases[] = {
      {"fence_wait", fence},
      {"acquire", acq},
      {"queue_lock", qlock},
      {"submit", sub},
      {"present", pres},
      {"draw_record", rec},
      {s.world_swapped ? "world_swap" : "world_sync", wsync},
      {"audio", aud},
      {"input", inp},
      {s.minimap_updated ? "hud_minimap" : "hud", hud},
      {"sim", sim},
      {"sdl", sdl},
      {"pacer", pacer},
      {"recorder", rcdr},
  };
  const char* best_name = "unknown";
  double best_ms = 0.0;
  for (const auto& p : phases) {
    if (p.ms > best_ms) {
      best_ms = p.ms;
      best_name = p.name;
    }
  }
  const double fms = pos(s.frame_ms);
  const double unaccounted = fms - measured;
  if (unaccounted > best_ms && unaccounted > std::max(4.0, fms * 0.35)) {
    return "os_preempt";
  }
  return best_name;
}

bool PlaytestRecorder::has_non_finite(const PlaytestFrameSample& s) {
  if (!std::isfinite(s.t) || !std::isfinite(s.frame_ms) || !std::isfinite(s.cpu_ms) ||
      !std::isfinite(s.gpu_ms) || !std::isfinite(s.x) || !std::isfinite(s.y) || !std::isfinite(s.z) ||
      !std::isfinite(s.heading) || !std::isfinite(s.speed_kmh) || !std::isfinite(s.rpm) ||
      !std::isfinite(s.tod_hour)) {
    return true;
  }
  if (s.has_road_y && !std::isfinite(s.road_y)) return true;
  return false;
}

bool PlaytestRecorder::is_ground_anomaly(const PlaytestFrameSample& s) {
  if (!std::isfinite(s.y)) return true;
  if (s.has_road_y && !std::isfinite(s.road_y)) return true;
  // Paused / menu / loading / pre-race-grid frames before physics snaps the car
  // onto the road are not live driving ground anomalies.
  if (s.paused) return false;
  if (!s.has_road_y) return true;
  const double dy = s.y - s.road_y;
  return dy < kGroundBelowThresholdM || dy > kGroundAboveThresholdM;
}

double PlaytestRecorder::compute_percentile(const std::vector<double>& sorted_vals, double q) {
  if (sorted_vals.empty()) return 0.0;
  if (sorted_vals.size() == 1) return sorted_vals.front();
  const double clamped = std::clamp(q, 0.0, 1.0);
  const double idx = clamped * double(sorted_vals.size() - 1);
  const size_t lo = size_t(std::floor(idx));
  const size_t hi = std::min(sorted_vals.size() - 1, lo + 1);
  const double frac = idx - double(lo);
  return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * frac;
}

std::string PlaytestRecorder::json_escape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char esc[8];
          std::snprintf(esc, sizeof esc, "\\u%04x", unsigned(c));
          out += esc;
        } else {
          out.push_back(char(c));
        }
        break;
    }
  }
  return out;
}

std::string PlaytestRecorder::utc_timestamp_iso8601() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t tt = std::chrono::system_clock::to_time_t(now);
  std::tm tm_buf{};
#ifdef _WIN32
  gmtime_s(&tm_buf, &tt);
#else
  gmtime_r(&tt, &tm_buf);
#endif
  char buf[32];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02dZ", tm_buf.tm_year + 1900, tm_buf.tm_mon + 1,
                tm_buf.tm_mday, tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
  return buf;
}

std::string PlaytestRecorder::format_repro_cmd(const PlaytestFrameSample& s) {
  const std::string car_arg = s.car.empty() ? "VIP_Viper_13" : s.car;
  const bool need_quotes = car_arg.find(' ') != std::string::npos;
  const double sx = std::isfinite(s.x) ? s.x : 0.0;
  const double sy = std::isfinite(s.y) ? s.y : 0.0;
  const double sz = std::isfinite(s.z) ? s.z : 0.0;
  const double sh = std::isfinite(s.heading) ? s.heading : 0.0;
  const double hour = wrap_hour_24(s.tod_hour);
#ifdef _WIN32
  constexpr const char* kBinName = "carview.exe";
#else
  constexpr const char* kBinName = "carview";
#endif
  char buf[512];
  if (need_quotes) {
    std::snprintf(buf, sizeof buf,
                  "%s --drive --car \"%s\" --spawn %.2f %.2f %.2f %.4f --hour %.2f",
                  kBinName, car_arg.c_str(), sx, sy, sz, sh, hour);
  } else {
    std::snprintf(buf, sizeof buf,
                  "%s --drive --car %s --spawn %.2f %.2f %.2f %.4f --hour %.2f",
                  kBinName, car_arg.c_str(), sx, sy, sz, sh, hour);
  }
  return buf;
}

std::string PlaytestRecorder::format_telemetry_line(const PlaytestFrameSample& s, const char* reason,
                                                    uint64_t audio_stall_delta, bool non_finite) {
  const std::string esc_car = json_escape(s.car);
  char buf[2048];
  size_t pos = 0;
  auto emit = [&](const char* str) {
    if (pos >= sizeof(buf)) return;
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos, "%s", str);
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  };

  emit("{\"t\":");
  append_json_double(buf, sizeof(buf), pos, s.t, "%.3f");
  emit(",\"frame_ms\":");
  append_json_double(buf, sizeof(buf), pos, s.frame_ms, "%.3f");
  emit(",\"cpu_ms\":");
  append_json_double(buf, sizeof(buf), pos, s.cpu_ms, "%.3f");
  emit(",\"gpu_ms\":");
  append_json_double(buf, sizeof(buf), pos, s.gpu_ms, "%.3f");
  emit(",\"x\":");
  append_json_double(buf, sizeof(buf), pos, s.x, "%.3f");
  emit(",\"y\":");
  append_json_double(buf, sizeof(buf), pos, s.y, "%.3f");
  emit(",\"z\":");
  append_json_double(buf, sizeof(buf), pos, s.z, "%.3f");
  emit(",\"road_y\":");
  if (s.has_road_y) {
    append_json_double(buf, sizeof(buf), pos, s.road_y, "%.3f");
  } else {
    emit("null");
  }
  emit(",\"heading\":");
  append_json_double(buf, sizeof(buf), pos, s.heading, "%.4f");
  emit(",\"speed_kmh\":");
  append_json_double(buf, sizeof(buf), pos, s.speed_kmh, "%.2f");

  if (pos < sizeof(buf)) {
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos, ",\"gear\":%d,\"rpm\":", s.gear);
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  append_json_double(buf, sizeof(buf), pos, s.rpm, "%.1f");

  if (pos < sizeof(buf)) {
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos, ",\"car\":\"%s\",\"tod_hour\":", esc_car.c_str());
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  append_json_double(buf, sizeof(buf), pos, s.tod_hour, "%.3f");

  if (pos < sizeof(buf)) {
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos,
                                ",\"chunks_loaded\":%u,\"paused\":%s,\"in_race\":%s,\"audio_stalls\":%llu",
                                s.chunks_loaded, s.paused ? "true" : "false", s.in_race ? "true" : "false",
                                static_cast<unsigned long long>(audio_stall_delta));
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  if (s.draws > 0 || s.triangles > 0 || s.upload_queue > 0 || s.streaming || s.vram_mb > 0) {
    if (pos < sizeof(buf)) {
      const int n = std::snprintf(buf + pos, sizeof(buf) - pos,
                                  ",\"draws\":%u,\"culled\":%u,\"triangles\":%u,\"shadow_draws\":%u,"
                                  "\"upload_queue\":%u,\"vram_mb\":%llu,\"streaming\":%s",
                                  s.draws, s.culled, s.triangles, s.shadow_draws, s.upload_queue,
                                  static_cast<unsigned long long>(s.vram_mb), s.streaming ? "true" : "false");
      if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
    }
  }
  if (!s.screen.empty() && pos < sizeof(buf)) {
    const std::string esc_scr = json_escape(s.screen);
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos, ",\"screen\":\"%s\"", esc_scr.c_str());
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  const bool has_phases =
      (s.sdl_ms + s.input_ms + s.sim_ms + s.world_sync_ms + s.audio_ms + s.hud_ms + s.draw_record_ms + s.fence_wait_ms +
       s.acquire_ms + s.queue_lock_ms + s.submit_ms + s.present_ms + s.pacer_ms + s.recorder_ms) > 0.0 ||
      s.acquire_timeout || s.world_swapped || s.minimap_updated || s.substeps > 0;
  if (has_phases && pos < sizeof(buf)) {
    auto fn0 = [](double v) { return std::isfinite(v) ? v : 0.0; };
    const int n = std::snprintf(
        buf + pos, sizeof(buf) - pos,
        ",\"sdl_ms\":%.3f,\"input_ms\":%.3f,\"sim_ms\":%.3f,\"world_sync_ms\":%.3f,\"audio_ms\":%.3f,\"hud_ms\":%.3f,"
        "\"draw_record_ms\":%.3f,\"fence_wait_ms\":%.3f,\"acquire_ms\":%.3f,\"queue_lock_ms\":%.3f,\"submit_ms\":%.3f,"
        "\"present_ms\":%.3f,\"pacer_ms\":%.3f,\"recorder_ms\":%.3f,\"substeps\":%u,\"world_swapped\":%s,"
        "\"minimap_updated\":%s,\"acquire_timeout\":%s,\"culprit\":\"%s\"",
        fn0(s.sdl_ms), fn0(s.input_ms), fn0(s.sim_ms), fn0(s.world_sync_ms), fn0(s.audio_ms), fn0(s.hud_ms),
        fn0(s.draw_record_ms), fn0(s.fence_wait_ms), fn0(s.acquire_ms), fn0(s.queue_lock_ms), fn0(s.submit_ms),
        fn0(s.present_ms), fn0(s.pacer_ms), fn0(s.recorder_ms), s.substeps, s.world_swapped ? "true" : "false",
        s.minimap_updated ? "true" : "false", s.acquire_timeout ? "true" : "false", classify_culprit(s));
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  if (non_finite) emit(",\"non_finite\":true");
  if (pos < sizeof(buf)) {
    const int n = std::snprintf(buf + pos, sizeof(buf) - pos, ",\"reason\":\"%s\"}\n", reason ? reason : "periodic");
    if (n > 0) pos += std::min(size_t(n), sizeof(buf) - pos - 1);
  }
  return std::string(buf, pos);
}

std::string PlaytestRecorder::format_bug_json(const PlaytestBugEntry& entry, const std::string& utc_iso) {
  const auto& s = entry.snapshot;
  std::ostringstream os;
  os << "{\n";
  os << "  \"bug_index\": " << entry.index << ",\n";
  os << "  \"timestamp_utc\": \"" << json_escape(utc_iso) << "\",\n";
  os << "  \"t\": ";
  write_json_num(os, entry.t, 3);
  os << ",\n";
  os << "  \"screenshot\": \"" << json_escape(entry.png_file) << "\",\n";
  os << "  \"screenshot_saved\": " << (entry.screenshot_saved ? "true" : "false") << ",\n";
  os << "  \"repro_cmd\": \"" << json_escape(entry.repro_cmd) << "\",\n";
  os << "  \"state\": {\n";
  os << "    \"t\": "; write_json_num(os, s.t, 3); os << ",\n";
  os << "    \"frame_ms\": "; write_json_num(os, s.frame_ms, 3); os << ",\n";
  os << "    \"cpu_ms\": "; write_json_num(os, s.cpu_ms, 3); os << ",\n";
  os << "    \"gpu_ms\": "; write_json_num(os, s.gpu_ms, 3); os << ",\n";
  os << "    \"x\": "; write_json_num(os, s.x, 3); os << ",\n";
  os << "    \"y\": "; write_json_num(os, s.y, 3); os << ",\n";
  os << "    \"z\": "; write_json_num(os, s.z, 3); os << ",\n";
  os << "    \"road_y\": ";
  if (s.has_road_y) write_json_num(os, s.road_y, 3);
  else os << "null";
  os << ",\n";
  os << "    \"y_minus_road_y\": ";
  if (s.has_road_y && std::isfinite(s.y) && std::isfinite(s.road_y)) write_json_num(os, s.y - s.road_y, 3);
  else os << "null";
  os << ",\n";
  os << "    \"heading\": "; write_json_num(os, s.heading, 4); os << ",\n";
  os << "    \"speed_kmh\": "; write_json_num(os, s.speed_kmh, 2); os << ",\n";
  os << "    \"gear\": " << s.gear << ",\n";
  os << "    \"rpm\": "; write_json_num(os, s.rpm, 1); os << ",\n";
  os << "    \"car\": \"" << json_escape(s.car) << "\",\n";
  os << "    \"tod_hour\": "; write_json_num(os, s.tod_hour, 3); os << ",\n";
  os << "    \"chunks_loaded\": " << s.chunks_loaded << ",\n";
  os << "    \"paused\": " << (s.paused ? "true" : "false") << ",\n";
  os << "    \"in_race\": " << (s.in_race ? "true" : "false") << ",\n";
  os << "    \"audio_stalls\": " << s.audio_stalls << ",\n";
  os << "    \"camera_mode\": \"" << json_escape(s.camera_mode) << "\",\n";
  os << "    \"draws\": " << s.draws << ",\n";
  os << "    \"culled\": " << s.culled << ",\n";
  os << "    \"triangles\": " << s.triangles << ",\n";
  os << "    \"shadow_draws\": " << s.shadow_draws << ",\n";
  os << "    \"upload_queue\": " << s.upload_queue << ",\n";
  os << "    \"vram_mb\": " << s.vram_mb << ",\n";
  os << "    \"streaming\": " << (s.streaming ? "true" : "false") << ",\n";
  os << "    \"screen\": \"" << json_escape(s.screen) << "\"\n";
  os << "  }\n";
  os << "}\n";
  return os.str();
}

namespace {

void append_kv_num(std::ostringstream& os, const char* k, double v, bool first = false) {
  os << (first ? "" : ", ") << "\"" << k << "\": ";
  write_json_num(os, v, 3);
}

void append_top_hitches_json(std::ostringstream& os, const std::vector<PlaytestHitchEntry>& top_hitches) {
  os << "  \"top_hitches\": [";
  if (!top_hitches.empty()) os << "\n";
  for (size_t i = 0; i < top_hitches.size(); ++i) {
    const auto& h = top_hitches[i];
    os << "    {";
    append_kv_num(os, "t", h.t, true);
    append_kv_num(os, "frame_ms", h.frame_ms);
    append_kv_num(os, "cpu_ms", h.cpu_ms);
    append_kv_num(os, "gpu_ms", h.gpu_ms);
    os << ", \"culprit\": \"" << PlaytestRecorder::json_escape(h.culprit) << "\"";
    append_kv_num(os, "sdl_ms", h.sdl_ms);
    append_kv_num(os, "input_ms", h.input_ms);
    append_kv_num(os, "sim_ms", h.sim_ms);
    append_kv_num(os, "world_sync_ms", h.world_sync_ms);
    append_kv_num(os, "audio_ms", h.audio_ms);
    append_kv_num(os, "hud_ms", h.hud_ms);
    append_kv_num(os, "draw_record_ms", h.draw_record_ms);
    append_kv_num(os, "fence_wait_ms", h.fence_wait_ms);
    append_kv_num(os, "acquire_ms", h.acquire_ms);
    append_kv_num(os, "queue_lock_ms", h.queue_lock_ms);
    append_kv_num(os, "submit_ms", h.submit_ms);
    append_kv_num(os, "present_ms", h.present_ms);
    append_kv_num(os, "pacer_ms", h.pacer_ms);
    append_kv_num(os, "recorder_ms", h.recorder_ms);
    os << ", \"substeps\": " << h.substeps << ", \"world_swapped\": " << (h.world_swapped ? "true" : "false")
       << ", \"minimap_updated\": " << (h.minimap_updated ? "true" : "false")
       << ", \"acquire_timeout\": " << (h.acquire_timeout ? "true" : "false") << ", \"x\": ";
    write_json_num(os, h.x, 2);
    os << ", \"y\": ";
    write_json_num(os, h.y, 2);
    os << ", \"z\": ";
    write_json_num(os, h.z, 2);
    os << ", \"speed_kmh\": ";
    write_json_num(os, h.speed_kmh, 1);
    os << ", \"car\": \"" << PlaytestRecorder::json_escape(h.car) << "\", \"chunks_loaded\": " << h.chunks_loaded
       << ", \"draws\": " << h.draws << ", \"culled\": " << h.culled << ", \"triangles\": " << h.triangles
       << ", \"shadow_draws\": " << h.shadow_draws << ", \"upload_queue\": " << h.upload_queue
       << ", \"vram_mb\": " << h.vram_mb << ", \"streaming\": " << (h.streaming ? "true" : "false")
       << ", \"screen\": \"" << PlaytestRecorder::json_escape(h.screen)
       << "\", \"paused\": " << (h.paused ? "true" : "false") << ", \"in_race\": " << (h.in_race ? "true" : "false")
       << "}" << (i + 1 < top_hitches.size() ? ",\n" : "\n");
  }
  os << (top_hitches.empty() ? "],\n" : "  ],\n");
}

}  // namespace

std::string PlaytestRecorder::format_summary_json(const PlaytestSummary& summary, const std::filesystem::path& dir,
                                                  const std::string& started_utc, const std::string& finished_utc) {
  std::ostringstream os;
  os << "{\n";
  os << "  \"session_dir\": \"" << json_escape(dir.string()) << "\",\n";
  os << "  \"started_utc\": \"" << json_escape(started_utc) << "\",\n";
  os << "  \"finished_utc\": \"" << json_escape(finished_utc) << "\",\n";
  os << "  \"meta\": {\n";
  os << "    \"build\": \"" << json_escape(summary.meta.build) << "\",\n";
  os << "    \"platform\": \"" << json_escape(summary.meta.platform) << "\",\n";
  os << "    \"backend\": \"" << json_escape(summary.meta.backend) << "\",\n";
  os << "    \"gpu_device\": \"" << json_escape(summary.meta.gpu_device) << "\",\n";
  os << "    \"preset\": \"" << json_escape(summary.meta.preset) << "\",\n";
  os << "    \"vsync\": \"" << json_escape(summary.meta.vsync) << "\",\n";
  os << "    \"resolution\": \"" << json_escape(summary.meta.resolution) << "\",\n";
  os << "    \"render_resolution\": \"" << json_escape(summary.meta.render_resolution) << "\",\n";
  os << "    \"fps_cap\": " << summary.meta.fps_cap << ",\n";
  os << "    \"msaa\": " << summary.meta.msaa << ",\n";
  os << "    \"pixel_density\": "; write_json_num(os, summary.meta.pixel_density, 2); os << "\n";
  os << "  },\n";
  os << "  \"total_frames\": " << summary.total_frames << ",\n";
  os << "  \"duration_s\": "; write_json_num(os, summary.duration_s, 3); os << ",\n";
  os << "  \"avg_ms\": "; write_json_num(os, summary.avg_ms, 3); os << ",\n";
  os << "  \"fps_avg\": "; write_json_num(os, summary.fps_avg, 2); os << ",\n";
  os << "  \"fps_1pct_low\": "; write_json_num(os, summary.fps_1pct_low, 2); os << ",\n";
  os << "  \"p50_ms\": "; write_json_num(os, summary.p50_ms, 3); os << ",\n";
  os << "  \"p95_ms\": "; write_json_num(os, summary.p95_ms, 3); os << ",\n";
  os << "  \"p99_ms\": "; write_json_num(os, summary.p99_ms, 3); os << ",\n";
  os << "  \"max_ms\": "; write_json_num(os, summary.max_ms, 3); os << ",\n";
  os << "  \"hitch_threshold_ms\": "; write_json_num(os, summary.hitch_threshold_ms, 1); os << ",\n";
  os << "  \"hitch_count\": " << summary.hitch_count << ",\n";
  os << "  \"severe_hitch_count\": " << summary.severe_hitch_count << ",\n";
  os << "  \"hitches_by_culprit\": {";
  if (!summary.hitches_by_culprit.empty()) {
    bool first_c = true;
    for (const auto& [k, v] : summary.hitches_by_culprit) {
      if (!first_c) os << ", ";
      first_c = false;
      os << "\"" << json_escape(k) << "\": " << v;
    }
  }
  os << "},\n";
  os << "  \"phase_max_ms\": {";
  append_kv_num(os, "sdl", summary.phase_max_ms.sdl, true);
  append_kv_num(os, "input", summary.phase_max_ms.input);
  append_kv_num(os, "sim", summary.phase_max_ms.sim);
  append_kv_num(os, "world_sync", summary.phase_max_ms.world_sync);
  append_kv_num(os, "audio", summary.phase_max_ms.audio);
  append_kv_num(os, "hud", summary.phase_max_ms.hud);
  append_kv_num(os, "draw_record", summary.phase_max_ms.draw_record);
  append_kv_num(os, "fence_wait", summary.phase_max_ms.fence_wait);
  append_kv_num(os, "acquire", summary.phase_max_ms.acquire);
  append_kv_num(os, "queue_lock", summary.phase_max_ms.queue_lock);
  append_kv_num(os, "submit", summary.phase_max_ms.submit);
  append_kv_num(os, "present", summary.phase_max_ms.present);
  append_kv_num(os, "pacer", summary.phase_max_ms.pacer);
  append_kv_num(os, "recorder", summary.phase_max_ms.recorder);
  os << "},\n";
  append_top_hitches_json(os, summary.top_hitches);
  os << "  \"ground_anomaly_count\": " << summary.ground_anomaly_count << ",\n";
  os << "  \"non_finite_count\": " << summary.non_finite_count << ",\n";
  os << "  \"audio_glitch_count\": " << summary.audio_glitch_count << ",\n";
  os << "  \"validation_error_count\": " << summary.validation_error_count << ",\n";
  os << "  \"telemetry_file\": \"telemetry.jsonl\",\n";
  os << "  \"telemetry_lines_written\": " << summary.telemetry_lines_written << ",\n";
  os << "  \"events\": [";
  if (!summary.events.empty()) os << "\n";
  for (size_t i = 0; i < summary.events.size(); ++i) {
    const auto& ev = summary.events[i];
    os << "    {\"t\": "; write_json_num(os, ev.t, 3);
    os << ", \"category\": \"" << json_escape(ev.category) << "\"";
    os << ", \"message\": \"" << json_escape(ev.message) << "\"";
    os << "}" << (i + 1 < summary.events.size() ? ",\n" : "\n");
  }
  os << (summary.events.empty() ? "],\n" : "  ],\n");
  os << "  \"bugs\": [";
  if (!summary.bugs.empty()) os << "\n";
  for (size_t i = 0; i < summary.bugs.size(); ++i) {
    const auto& b = summary.bugs[i];
    os << "    {\"index\": " << b.index;
    os << ", \"t\": "; write_json_num(os, b.t, 3);
    os << ", \"png\": \"" << json_escape(b.png_file) << "\"";
    os << ", \"json\": \"" << json_escape(b.json_file) << "\"";
    os << ", \"screenshot_saved\": " << (b.screenshot_saved ? "true" : "false");
    os << ", \"repro_cmd\": \"" << json_escape(b.repro_cmd) << "\"";
    os << "}" << (i + 1 < summary.bugs.size() ? ",\n" : "\n");
  }
  os << (summary.bugs.empty() ? "]\n" : "  ]\n");
  os << "}\n";
  return os.str();
}

bool PlaytestRecorder::start(const std::filesystem::path& dir, std::string* error) {
  if (active_) finish();
  if (dir.empty()) {
    if (error) *error = "empty playtest session directory";
    return false;
  }
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) {
    if (error) *error = "cannot create playtest directory " + dir.string() + ": " + ec.message();
    return false;
  }
  const auto telemetry_path = dir / "telemetry.jsonl";
  std::FILE* fp = std::fopen(telemetry_path.string().c_str(), "wb");
  if (!fp) {
    if (error) *error = "cannot open " + telemetry_path.string() + " for writing";
    return false;
  }
  std::setvbuf(fp, nullptr, _IOFBF, 65536);

  dir_ = dir;
  started_utc_ = utc_timestamp_iso8601();
  start_tp_ = std::chrono::steady_clock::now();
  telemetry_file_ = fp;

  active_buf_.clear();
  active_buf_.reserve(kFlushBytesThreshold * 2);
  write_queue_.clear();
  png_queue_.clear();
  stop_writer_ = false;
  writer_busy_ = false;

  total_frames_ = 0;
  first_sample_t_ = 0.0;
  last_sample_t_ = 0.0;
  have_sample_t_ = false;
  last_periodic_t_ = -1e9;
  have_audio_stalls_ = false;
  last_audio_stalls_ = 0;
  have_valid_road_y_ = false;
  last_valid_road_y_ = 0.0;
  last_valid_x_ = 0.0;
  last_valid_z_ = 0.0;
  last_valid_t_ = 0.0;

  frame_ms_samples_.clear();
  frame_ms_samples_.reserve(16384);
  active_frame_ms_samples_.clear();
  active_frame_ms_samples_.reserve(16384);
  hitch_count_ = 0;
  severe_hitch_count_ = 0;
  hitches_by_culprit_.clear();
  phase_max_ms_ = {};
  top_hitches_.clear();
  top_hitches_.reserve(kTopHitchesMax + 1);
  ground_anomaly_count_ = 0;
  non_finite_count_ = 0;
  audio_glitch_count_ = 0;
  have_validation_msgs_ = false;
  last_validation_msgs_ = 0;
  validation_error_count_ = 0;
  telemetry_lines_written_ = 0;
  events_.clear();

  bug_counter_ = 0;
  last_bug_mark_t_ = -1e9;
  bugs_.clear();
  last_summary_ = PlaytestSummary{};

  active_ = true;
  writer_thread_ = std::thread(&PlaytestRecorder::writer_main, this);
  return true;
}

void PlaytestRecorder::set_metadata(const PlaytestSessionMeta& meta) {
  meta_ = meta;
}

void PlaytestRecorder::set_hitch_threshold_ms(double ms) {
  if (std::isfinite(ms) && ms >= 4.0) hitch_threshold_ms_ = ms;
}

void PlaytestRecorder::record_event(const std::string& category, const std::string& message, double t) {
  if (!active_) return;
  const double ev_t = (t >= 0.0 && std::isfinite(t)) ? t : elapsed_seconds();
  if (events_.size() < kEventsMax) {
    events_.push_back({ev_t, category, message});
  }
  std::ostringstream os;
  os << "{\"t\":";
  write_json_num(os, ev_t, 3);
  os << ",\"category\":\"" << json_escape(category) << "\",\"message\":\"" << json_escape(message)
     << "\",\"reason\":\"event\"}\n";
  append_line(os.str());
}

double PlaytestRecorder::elapsed_seconds() const {
  if (!active_) return 0.0;
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_tp_).count();
}

void PlaytestRecorder::record_hitch(const PlaytestFrameSample& s) {
  ++hitch_count_;
  if (s.frame_ms > kSevereHitchThresholdMs) ++severe_hitch_count_;
  const char* culprit = classify_culprit(s);
  ++hitches_by_culprit_[culprit];
  PlaytestHitchEntry e;
  e.t = std::isfinite(s.t) ? s.t : 0.0;
  e.frame_ms = s.frame_ms;
  e.cpu_ms = std::isfinite(s.cpu_ms) ? s.cpu_ms : 0.0;
  e.gpu_ms = std::isfinite(s.gpu_ms) ? s.gpu_ms : -1.0;
  e.x = std::isfinite(s.x) ? s.x : 0.0;
  e.y = std::isfinite(s.y) ? s.y : 0.0;
  e.z = std::isfinite(s.z) ? s.z : 0.0;
  e.speed_kmh = std::isfinite(s.speed_kmh) ? s.speed_kmh : 0.0;
  e.car = s.car;
  e.chunks_loaded = s.chunks_loaded;
  e.paused = s.paused;
  e.in_race = s.in_race;
  e.draws = s.draws;
  e.culled = s.culled;
  e.triangles = s.triangles;
  e.shadow_draws = s.shadow_draws;
  e.upload_queue = s.upload_queue;
  e.vram_mb = s.vram_mb;
  e.streaming = s.streaming;
  e.screen = s.screen;
  auto fin0 = [](double v) { return (std::isfinite(v) && v > 0.0) ? v : 0.0; };
  e.sdl_ms = fin0(s.sdl_ms), e.input_ms = fin0(s.input_ms), e.sim_ms = fin0(s.sim_ms);
  e.world_sync_ms = fin0(s.world_sync_ms), e.audio_ms = fin0(s.audio_ms), e.hud_ms = fin0(s.hud_ms);
  e.draw_record_ms = fin0(s.draw_record_ms), e.fence_wait_ms = fin0(s.fence_wait_ms), e.acquire_ms = fin0(s.acquire_ms);
  e.queue_lock_ms = fin0(s.queue_lock_ms), e.submit_ms = fin0(s.submit_ms), e.present_ms = fin0(s.present_ms);
  e.pacer_ms = fin0(s.pacer_ms), e.recorder_ms = fin0(s.recorder_ms);
  e.substeps = s.substeps;
  e.world_swapped = s.world_swapped;
  e.minimap_updated = s.minimap_updated;
  e.acquire_timeout = s.acquire_timeout;
  e.culprit = culprit;

  if (top_hitches_.size() < kTopHitchesMax) {
    top_hitches_.push_back(std::move(e));
    std::sort(top_hitches_.begin(), top_hitches_.end(),
              [](const PlaytestHitchEntry& a, const PlaytestHitchEntry& b) { return a.frame_ms > b.frame_ms; });
  } else if (e.frame_ms > top_hitches_.back().frame_ms) {
    top_hitches_.back() = std::move(e);
    std::sort(top_hitches_.begin(), top_hitches_.end(),
              [](const PlaytestHitchEntry& a, const PlaytestHitchEntry& b) { return a.frame_ms > b.frame_ms; });
  }
}

void PlaytestRecorder::record_frame(const PlaytestFrameSample& sample) {
  if (!active_) return;
  ++total_frames_;

  if (std::isfinite(sample.t)) {
    if (!have_sample_t_) {
      first_sample_t_ = sample.t;
      have_sample_t_ = true;
    }
    if (sample.t > last_sample_t_) last_sample_t_ = sample.t;
  }

  if (std::isfinite(sample.frame_ms) && sample.frame_ms >= 0.0) {
    frame_ms_samples_.push_back(sample.frame_ms);
    if (!sample.paused) {
      active_frame_ms_samples_.push_back(sample.frame_ms);
    }
  }
  auto bump_max = [](double& dst, double v) {
    if (std::isfinite(v) && v > dst) dst = v;
  };
  bump_max(phase_max_ms_.sdl, sample.sdl_ms);
  bump_max(phase_max_ms_.input, sample.input_ms);
  bump_max(phase_max_ms_.sim, sample.sim_ms);
  bump_max(phase_max_ms_.world_sync, sample.world_sync_ms);
  bump_max(phase_max_ms_.audio, sample.audio_ms);
  bump_max(phase_max_ms_.hud, sample.hud_ms);
  bump_max(phase_max_ms_.draw_record, sample.draw_record_ms);
  bump_max(phase_max_ms_.fence_wait, sample.fence_wait_ms);
  bump_max(phase_max_ms_.acquire, sample.acquire_ms);
  bump_max(phase_max_ms_.queue_lock, sample.queue_lock_ms);
  bump_max(phase_max_ms_.submit, sample.submit_ms);
  bump_max(phase_max_ms_.present, sample.present_ms);
  bump_max(phase_max_ms_.pacer, sample.pacer_ms);
  bump_max(phase_max_ms_.recorder, sample.recorder_ms);

  uint64_t stall_delta = 0;
  if (!have_audio_stalls_) {
    have_audio_stalls_ = true;
    last_audio_stalls_ = sample.audio_stalls;
  } else if (sample.audio_stalls > last_audio_stalls_) {
    stall_delta = sample.audio_stalls - last_audio_stalls_;
    last_audio_stalls_ = sample.audio_stalls;
  }
  const bool audio_glitch = sample.audio_underrun || stall_delta > 0;
  if (audio_glitch) ++audio_glitch_count_;

  uint32_t validation_delta = 0;
  if (!have_validation_msgs_) {
    have_validation_msgs_ = true;
    last_validation_msgs_ = sample.validation_msgs;
  } else if (sample.validation_msgs > last_validation_msgs_) {
    validation_delta = sample.validation_msgs - last_validation_msgs_;
    last_validation_msgs_ = sample.validation_msgs;
    validation_error_count_ += validation_delta;
  }
  const bool validation_err = validation_delta > 0;

  const bool non_finite = has_non_finite(sample);
  if (non_finite) ++non_finite_count_;

  const bool hitch = std::isfinite(sample.frame_ms) && sample.frame_ms > hitch_threshold_ms_;
  if (hitch) record_hitch(sample);

  const double sample_t = std::isfinite(sample.t) ? sample.t : last_sample_t_;

  bool ground_anom = is_ground_anomaly(sample);
  const bool finite_pos = std::isfinite(sample.x) && std::isfinite(sample.y) && std::isfinite(sample.z);
  if (have_valid_road_y_ && finite_pos) {
    const double dx = sample.x - last_valid_x_;
    const double dz = sample.z - last_valid_z_;
    if (dx * dx + dz * dz > 25.0 * 25.0 || (sample_t - last_valid_t_) > 2.0 || sample_t < last_valid_t_) {
      have_valid_road_y_ = false;
    }
  }

  bool overhead_probe_hit = false;
  if (ground_anom && !sample.paused && finite_pos && sample.has_road_y && std::isfinite(sample.road_y)) {
    const double dy = sample.y - sample.road_y;
    // Detect overhead roof / bridge beam / leaning wall hit by the +2.2 m downward probe:
    // road_y jumps sharply upward (> 1.0 m above the continuous road surface) into the
    // probe headroom while the car itself stays at/above the continuous road.
    if (dy < kGroundBelowThresholdM && have_valid_road_y_ &&
        sample.road_y > last_valid_road_y_ + 1.0 &&
        sample.y >= last_valid_road_y_ + kGroundBelowThresholdM &&
        sample.road_y <= sample.y + 2.35) {
      ground_anom = false;
      overhead_probe_hit = true;
      last_valid_x_ = sample.x;
      last_valid_z_ = sample.z;
      last_valid_t_ = sample_t;
    }
  }

  if (!ground_anom && !overhead_probe_hit && !sample.paused && finite_pos && sample.has_road_y &&
      std::isfinite(sample.road_y)) {
    have_valid_road_y_ = true;
    last_valid_road_y_ = sample.road_y;
    last_valid_x_ = sample.x;
    last_valid_z_ = sample.z;
    last_valid_t_ = sample_t;
  }

  if (ground_anom) ++ground_anomaly_count_;

  const bool periodic = (last_periodic_t_ < -1e8) || ((sample_t - last_periodic_t_) >= kPeriodicIntervalSec - 1e-6);

  if (!hitch && !ground_anom && !non_finite && !audio_glitch && !validation_err && !periodic) return;

  if (periodic) last_periodic_t_ = sample_t;

  const char* reason = "periodic";
  if (ground_anom || non_finite) reason = "ground_anomaly";
  else if (validation_err) reason = "validation_error";
  else if (hitch) reason = "hitch";
  else if (audio_glitch) reason = "audio_glitch";

  append_line(format_telemetry_line(sample, reason, stall_delta, non_finite));
}

bool PlaytestRecorder::can_trigger_bug_mark(double now_s) const {
  if (!active_) return false;
  if (!std::isfinite(now_s)) return true;
  return (now_s - last_bug_mark_t_) >= kBugDebounceSec;
}

std::string PlaytestRecorder::save_bug_bookmark(const PlaytestFrameSample& sample, std::vector<uint8_t> rgba,
                                                uint32_t width, uint32_t height) {
  if (!active_) return {};
  const double mark_t = std::isfinite(sample.t) ? sample.t : elapsed_seconds();
  if (!can_trigger_bug_mark(mark_t)) return {};

  last_bug_mark_t_ = mark_t;
  const uint32_t idx = ++bug_counter_;

  char png_name[32], json_name[32];
  std::snprintf(png_name, sizeof png_name, "bug_%03u.png", idx);
  std::snprintf(json_name, sizeof json_name, "bug_%03u.json", idx);

  const bool has_pixels = !rgba.empty() && width > 0 && height > 0 &&
                          rgba.size() >= size_t(width) * size_t(height) * 4;

  PlaytestBugEntry entry;
  entry.index = idx;
  entry.t = mark_t;
  entry.png_file = png_name;
  entry.json_file = json_name;
  entry.screenshot_saved = has_pixels;
  entry.repro_cmd = format_repro_cmd(sample);
  entry.snapshot = sample;

  // Write bug_00N.json immediately so state + repro_cmd survive even an abrupt crash.
  {
    const auto json_path = dir_ / json_name;
    std::ofstream out(json_path, std::ios::binary);
    if (out) {
      out << format_bug_json(entry, utc_timestamp_iso8601());
    }
  }

  // Queue PNG encoding on the background writer thread to avoid a main-thread zlib hitch.
  if (has_pixels) {
    PendingPngJob job;
    job.path = dir_ / png_name;
    job.rgba = std::move(rgba);
    job.width = width;
    job.height = height;
    {
      std::lock_guard<std::mutex> lk(io_mu_);
      png_queue_.push_back(std::move(job));
    }
    io_cv_.notify_one();
  }

  // Record a `user_mark` row in telemetry.jsonl and push buffered lines out.
  append_line(format_telemetry_line(sample, "user_mark", 0, has_non_finite(sample)));
  enqueue_active_buf(false);

  bugs_.push_back(std::move(entry));

  char banner[96];
  std::snprintf(banner, sizeof banner, "BUG #%u SAVED -> %s", idx, has_pixels ? png_name : json_name);
  return banner;
}

void PlaytestRecorder::append_line(const std::string& line) {
  active_buf_.append(line);
  ++telemetry_lines_written_;
  if (active_buf_.size() >= kFlushBytesThreshold) {
    enqueue_active_buf(false);
  }
}

void PlaytestRecorder::enqueue_active_buf(bool allow_blocking) {
  if (active_buf_.empty()) return;
  if (allow_blocking) {
    std::lock_guard<std::mutex> lk(io_mu_);
    write_queue_.push_back(std::move(active_buf_));
    active_buf_.clear();
    active_buf_.reserve(kFlushBytesThreshold * 2);
    io_cv_.notify_one();
  } else {
    std::unique_lock<std::mutex> lk(io_mu_, std::try_to_lock);
    if (lk.owns_lock()) {
      write_queue_.push_back(std::move(active_buf_));
      active_buf_.clear();
      active_buf_.reserve(kFlushBytesThreshold * 2);
      lk.unlock();
      io_cv_.notify_one();
    }
  }
}

void PlaytestRecorder::writer_main() {
  for (;;) {
    std::string chunk;
    PendingPngJob png_job;
    bool has_chunk = false;
    bool has_png = false;
    {
      std::unique_lock<std::mutex> lk(io_mu_);
      io_cv_.wait(lk, [&]() { return stop_writer_ || !write_queue_.empty() || !png_queue_.empty(); });
      if (!write_queue_.empty()) {
        chunk = std::move(write_queue_.front());
        write_queue_.pop_front();
        has_chunk = true;
        writer_busy_ = true;
      } else if (!png_queue_.empty()) {
        png_job = std::move(png_queue_.front());
        png_queue_.pop_front();
        has_png = true;
        writer_busy_ = true;
      } else if (stop_writer_) {
        break;
      }
    }

    if (has_chunk && telemetry_file_ && !chunk.empty()) {
      std::fwrite(chunk.data(), 1, chunk.size(), telemetry_file_);
    }
    if (has_png && !png_job.rgba.empty() && png_job.width > 0 && png_job.height > 0) {
      stbi_write_png(png_job.path.string().c_str(), int(png_job.width), int(png_job.height), 4, png_job.rgba.data(),
                     int(png_job.width) * 4);
    }

    {
      std::lock_guard<std::mutex> lk(io_mu_);
      writer_busy_ = false;
      if (write_queue_.empty() && png_queue_.empty()) {
        if (telemetry_file_) std::fflush(telemetry_file_);
        flush_cv_.notify_all();
      }
    }
  }
}

void PlaytestRecorder::flush() {
  if (!active_) return;
  enqueue_active_buf(true);
  std::unique_lock<std::mutex> lk(io_mu_);
  flush_cv_.wait(lk, [&]() { return write_queue_.empty() && png_queue_.empty() && !writer_busy_; });
}

PlaytestSummary PlaytestRecorder::compute_summary() const {
  PlaytestSummary s;
  s.meta = meta_;
  s.total_frames = total_frames_;
  if (have_sample_t_ && last_sample_t_ >= first_sample_t_) {
    s.duration_s = last_sample_t_ - first_sample_t_;
  } else {
    s.duration_s = elapsed_seconds();
  }
  if (!frame_ms_samples_.empty()) {
    double sum_ms = 0.0;
    for (double v : frame_ms_samples_) sum_ms += v;
    s.avg_ms = sum_ms / double(frame_ms_samples_.size());
    s.fps_avg = s.avg_ms > 1e-6 ? (1000.0 / s.avg_ms) : 0.0;
    std::vector<double> sorted = frame_ms_samples_;
    std::sort(sorted.begin(), sorted.end());
    s.p50_ms = compute_percentile(sorted, 0.50);
    s.p95_ms = compute_percentile(sorted, 0.95);
    s.p99_ms = compute_percentile(sorted, 0.99);
    s.max_ms = sorted.back();
    // True 1% low FPS: 1000 / mean(worst 1% of non-paused frames).
    // Falls back to all frames only if every frame in the session was paused.
    const std::vector<double>& low_src =
        !active_frame_ms_samples_.empty() ? active_frame_ms_samples_ : frame_ms_samples_;
    std::vector<double> low_sorted = low_src;
    std::sort(low_sorted.begin(), low_sorted.end(), [](double a, double b) { return a > b; });
    const size_t n_worst =
        std::max<size_t>(1, std::min(low_sorted.size(), size_t(std::ceil(double(low_sorted.size()) * 0.01))));
    double worst_sum = 0.0;
    for (size_t i = 0; i < n_worst; ++i) worst_sum += low_sorted[i];
    const double worst_avg_ms = worst_sum / double(n_worst);
    s.fps_1pct_low = worst_avg_ms > 1e-6 ? (1000.0 / worst_avg_ms) : 0.0;
  }
  s.hitch_threshold_ms = hitch_threshold_ms_;
  s.hitch_count = hitch_count_;
  s.severe_hitch_count = severe_hitch_count_;
  s.hitches_by_culprit = hitches_by_culprit_;
  s.phase_max_ms = phase_max_ms_;
  s.top_hitches = top_hitches_;
  s.ground_anomaly_count = ground_anomaly_count_;
  s.non_finite_count = non_finite_count_;
  s.audio_glitch_count = audio_glitch_count_;
  s.validation_error_count = validation_error_count_;
  s.telemetry_lines_written = telemetry_lines_written_;
  s.events = events_;
  s.bugs = bugs_;
  return s;
}

bool PlaytestRecorder::finish() {
  if (!active_) return false;
  enqueue_active_buf(true);
  {
    std::lock_guard<std::mutex> lk(io_mu_);
    stop_writer_ = true;
  }
  io_cv_.notify_all();
  if (writer_thread_.joinable()) writer_thread_.join();

  if (telemetry_file_) {
    std::fflush(telemetry_file_);
    std::fclose(telemetry_file_);
    telemetry_file_ = nullptr;
  }

  last_summary_ = compute_summary();
  active_ = false;

  const auto summary_path = dir_ / "summary.json";
  std::ofstream out(summary_path, std::ios::binary);
  if (!out) return false;
  out << format_summary_json(last_summary_, dir_, started_utc_, utc_timestamp_iso8601());
  out.flush();
  return bool(out);
}

}  // namespace carview
