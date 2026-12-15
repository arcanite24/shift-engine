// Shift Engine Launcher (SDL3 + Vulkan / CPU headless screenshot mode).
#include <SDL3/SDL.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <csignal>
#include <unistd.h>
#endif

#include <fh1data/archive.h>

#include "launcher_brand_icon.h"
#include "launcher_core.h"
#include "launcher_font.h"
#include "launcher_game_context.h"
#include "launcher_state_sync.h"
#include "launcher_ui.h"
#include "renderer.h"
#include "ui.h"

namespace {

bool load_launcher_fh1_fonts_fallback(const std::filesystem::path& game_root) {
  if (game_root.empty()) return false;
  std::error_code ec;
  const std::filesystem::path fonts_zip = game_root / "media" / "ui" / "Fonts.zip";
  if (!std::filesystem::is_regular_file(fonts_zip, ec)) return false;
  std::string why;
  auto zip = fh1::Archive::open(fonts_zip, &why);
  if (!zip) return false;
  return carview::ui::load_fonts_from_zip(*zip);
}

void upload_launcher_ui_atlas(carview::Renderer& renderer, bool full) {
  const auto& a = carview::ui::atlas_pixels();
  if (full) {
    carview::ui::atlas_take_dirty();
    renderer.ui_atlas_put(0, 0, carview::ui::kAtlasSize, carview::ui::kAtlasSize, a);
    return;
  }
  std::vector<uint8_t> rows;
  for (const auto& [x, y, w, h] : carview::ui::atlas_take_dirty()) {
    rows.resize(size_t(w) * h * 4);
    for (uint32_t r = 0; r < h; ++r) {
      std::memcpy(&rows[size_t(r) * w * 4], &a[(size_t(y + r) * carview::ui::kAtlasSize + x) * 4], size_t(w) * 4);
    }
    renderer.ui_atlas_put(x, y, w, h, rows);
  }
}

void print_usage() {
  std::printf(
      "shift-launcher: Shift Engine launcher\n"
      "  shift-launcher [--portable] [--game <dir>] [--scan-dir <dir>] [--tab play|setup|saves|content|mods|radio|controls|updates|android]\n"
      "  shift-launcher --screenshot <out.png> [--game <dir>] [--scan-dir <dir>] [--tab <name>] [--width 1280] [--height 720] [--scale 1.0] [--demo]\n");
}

class LauncherUiAudio {
 public:
  void init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 1;
    spec.freq = 44100;
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) return;
    SDL_ResumeAudioStreamDevice(stream_);
  }

  void shutdown() {
    if (stream_) {
      SDL_DestroyAudioStream(stream_);
      stream_ = nullptr;
    }
  }

  void play_click(bool enabled) {
    if (!enabled || !stream_) return;
    push_tone(880.0f, 0.022f, 0.07f);
  }

  void play_confirm(bool enabled) {
    if (!enabled || !stream_) return;
    push_tone(660.0f, 0.024f, 0.075f);
    push_tone(990.0f, 0.032f, 0.075f);
  }

 private:
  void push_tone(float freq_hz, float duration_s, float gain) {
    constexpr int kRate = 44100;
    const int n = std::max(1, int(duration_s * float(kRate)));
    std::vector<float> pcm(static_cast<size_t>(n));
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i < n; ++i) {
      const float t = float(i) / float(kRate);
      const float env = std::exp(-t * 55.0f) * std::min(1.0f, float(i) / 48.0f);
      pcm[size_t(i)] = std::sin(kTwoPi * freq_hz * t) * gain * env;
    }
    SDL_PutAudioStreamData(stream_, pcm.data(), int(pcm.size() * sizeof(float)));
  }

  SDL_AudioStream* stream_ = nullptr;
};

void open_folder_in_shell(const std::filesystem::path& dir, std::string& notice) {
  if (dir.empty()) {
    notice = "Play folder path is not set.";
    return;
  }
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
#ifdef _WIN32
  ShellExecuteA(nullptr, "open", dir.string().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  notice = "Opened " + dir.string();
#elif defined(__APPLE__)
  std::string err;
  if (launcher::launch_detached_process({"open", dir.string()}, {}, &err)) {
    notice = "Opened " + dir.string();
  } else {
    notice = "Failed to open folder: " + err;
  }
#else
  std::string err;
  if (launcher::launch_detached_process({"xdg-open", dir.string()}, {}, &err)) {
    notice = "Opened " + dir.string();
  } else {
    notice = "Failed to open folder: " + err;
  }
#endif
}

std::string clean_pasted_path(std::string_view raw) {
  size_t a = 0;
  while (a < raw.size() && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
  size_t b = raw.size();
  while (b > a && std::isspace(static_cast<unsigned char>(raw[b - 1]))) --b;
  std::string out(raw.substr(a, b - a));
  if (out.size() >= 2 && ((out.front() == '"' && out.back() == '"') || (out.front() == '\'' && out.back() == '\''))) {
    out = out.substr(1, out.size() - 2);
  }
  out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
  out.erase(std::remove(out.begin(), out.end(), '\n'), out.end());
  return out;
}

void pop_utf8_char(std::string& s) {
  if (s.empty()) return;
  while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0u) == 0x80u) s.pop_back();
  if (!s.empty()) s.pop_back();
}

enum class DialogKind {
  kBrowseIso,
  kBrowseFolder,
  kScanLibrary,
  kBrowseStateRoot,
  kBrowseCompanionFile,
  kBrowseCompanionFolder,
  kBrowseSaveFile,
  kBrowseSaveFolder,
  kBrowsePinyonFolder,
  kBrowsePinyonZip,
  kImportStfs,
  kImportContentFolder,
  kInstallModZip,
  kInstallModFolder,
  kBrowseRadioMusic,
  kBrowseRadioLogo,
};

struct PendingDialogResult {
  DialogKind kind = DialogKind::kBrowseIso;
  std::vector<std::filesystem::path> paths;
  std::string error;
  bool cancelled = false;
};

struct DialogQueue {
  std::mutex mu;
  std::vector<PendingDialogResult> items;
};

struct DialogContext {
  DialogQueue* queue = nullptr;
  DialogKind kind = DialogKind::kBrowseIso;
};

class AsyncRadioRunner {
 public:
  AsyncRadioRunner() = default;
  ~AsyncRadioRunner() { join(); }
  AsyncRadioRunner(const AsyncRadioRunner&) = delete;
  AsyncRadioRunner& operator=(const AsyncRadioRunner&) = delete;

  bool running() const { return running_.load(); }

  bool start(const launcher::RadioBuilderConfig& cfg, const std::filesystem::path& game_root,
             const std::filesystem::path& mods_root, const std::filesystem::path& ffmpeg_bin) {
    if (running_.load()) return false;
    join();
    {
      std::lock_guard<std::mutex> lk(mu_);
      finished_ = false;
      live_status_ = "Building custom radio mod...";
      result_ = {};
    }
    running_.store(true);
    worker_ = std::thread([this, cfg, game_root, mods_root, ffmpeg_bin]() {
      auto r = launcher::build_custom_radio_mod(cfg, game_root, mods_root, ffmpeg_bin,
                                                [this](const std::string& msg) {
                                                  std::lock_guard<std::mutex> lk(mu_);
                                                  live_status_ = msg;
                                                });
      {
        std::lock_guard<std::mutex> lk(mu_);
        result_ = std::move(r);
        finished_ = true;
      }
      running_.store(false);
    });
    return true;
  }

  void poll(bool& out_running, std::string& out_live_status, std::optional<launcher::RadioBuildResult>& out_done) {
    out_running = running_.load();
    out_done.reset();
    std::lock_guard<std::mutex> lk(mu_);
    out_live_status = live_status_;
    if (finished_) {
      out_done = std::move(result_);
      finished_ = false;
    }
  }

  void join() {
    if (worker_.joinable()) worker_.join();
  }

 private:
  mutable std::mutex mu_;
  std::thread worker_;
  std::atomic<bool> running_{false};
  bool finished_ = false;
  std::string live_status_;
  launcher::RadioBuildResult result_;
};

class AsyncUpdateRunner {
 public:
  AsyncUpdateRunner() = default;
  ~AsyncUpdateRunner() { join(); }
  AsyncUpdateRunner(const AsyncUpdateRunner&) = delete;
  AsyncUpdateRunner& operator=(const AsyncUpdateRunner&) = delete;

  bool running() const { return running_.load(); }

  bool start_check(const std::string& current_version, const std::string& channel,
                   const std::string& platform_selector) {
    if (running_.load()) return false;
    join();
    {
      std::lock_guard<std::mutex> lk(mu_);
      mode_ = Mode::kCheck;
      check_finished_ = false;
      check_result_ = {};
    }
    running_.store(true);
    worker_ = std::thread([this, current_version, channel, platform_selector]() {
      auto ur = launcher::check_github_updates(current_version, channel, platform_selector);
      {
        std::lock_guard<std::mutex> lk(mu_);
        check_result_ = std::move(ur);
        check_finished_ = true;
        mode_ = Mode::kIdle;
      }
      running_.store(false);
    });
    return true;
  }

  bool start_stage(const launcher::AvailableUpdate& upd, const std::filesystem::path& install_dir,
                   uint32_t wait_pid, const std::filesystem::path& relaunch_exe) {
    if (running_.load()) return false;
    join();
    {
      std::lock_guard<std::mutex> lk(mu_);
      mode_ = Mode::kStage;
      stage_finished_ = false;
      stage_result_ = {};
    }
    running_.store(true);
    worker_ = std::thread([this, upd, install_dir, wait_pid, relaunch_exe]() {
      auto sr = launcher::stage_github_update(upd, install_dir, wait_pid, relaunch_exe);
      {
        std::lock_guard<std::mutex> lk(mu_);
        stage_result_ = std::move(sr);
        stage_finished_ = true;
        mode_ = Mode::kIdle;
      }
      running_.store(false);
    });
    return true;
  }

  void poll(bool& out_checking, bool& out_staging, std::optional<launcher::UpdateCheckResult>& out_check,
            std::optional<launcher::StagedUpdateApplyResult>& out_stage) {
    out_check.reset();
    out_stage.reset();
    std::lock_guard<std::mutex> lk(mu_);
    const bool busy = running_.load();
    out_checking = busy && mode_ == Mode::kCheck;
    out_staging = busy && mode_ == Mode::kStage;
    if (check_finished_) {
      out_check = std::move(check_result_);
      check_finished_ = false;
    }
    if (stage_finished_) {
      out_stage = std::move(stage_result_);
      stage_finished_ = false;
    }
  }

  void join() {
    if (worker_.joinable()) worker_.join();
  }

 private:
  enum class Mode { kIdle, kCheck, kStage };
  mutable std::mutex mu_;
  std::thread worker_;
  std::atomic<bool> running_{false};
  Mode mode_ = Mode::kIdle;
  bool check_finished_ = false;
  launcher::UpdateCheckResult check_result_;
  bool stage_finished_ = false;
  launcher::StagedUpdateApplyResult stage_result_;
};

void SDLCALL on_file_dialog_complete(void* userdata, const char* const* filelist, int /*filter*/) {
  std::unique_ptr<DialogContext> ctx(static_cast<DialogContext*>(userdata));
  if (!ctx || !ctx->queue) return;
  PendingDialogResult res;
  res.kind = ctx->kind;
  if (!filelist) {
    res.error = SDL_GetError() ? SDL_GetError() : "File dialog failed";
  } else if (!filelist[0]) {
    res.cancelled = true;
  } else {
    for (int i = 0; filelist[i] != nullptr; ++i) {
      if (*filelist[i]) res.paths.emplace_back(filelist[i]);
    }
  }
  std::lock_guard<std::mutex> lk(ctx->queue->mu);
  ctx->queue->items.push_back(std::move(res));
}

DialogContext* alloc_dialog_ctx(DialogQueue* queue, DialogKind kind) {
  return std::make_unique<DialogContext>(DialogContext{queue, kind}).release();
}

void open_file_picker(DialogQueue& q, DialogKind k, SDL_Window* win, const SDL_DialogFileFilter* filters, int nfilters,
                      const char* def_loc = nullptr, bool many = false) {
  SDL_ShowOpenFileDialog(on_file_dialog_complete, alloc_dialog_ctx(&q, k), win, filters, nfilters, def_loc, many);
}

void open_folder_picker(DialogQueue& q, DialogKind k, SDL_Window* win, const char* def_loc = nullptr,
                        bool many = false) {
  SDL_ShowOpenFolderDialog(on_file_dialog_complete, alloc_dialog_ctx(&q, k), win, def_loc, many);
}

void load_synced_settings(launcher::LauncherUiState& st) {
  st.wheel_cfg = launcher::load_wheel_settings(st.paths.settings_file);
  st.selected_resolution = launcher::load_resolution_setting(st.paths.settings_file);
  st.launch_fullscreen = launcher::load_fullscreen_setting(st.paths.settings_file);
  st.selected_vsync = launcher::vsync_index_for_name(launcher::load_vsync_setting(st.paths.settings_file));
  st.selected_fps_cap = launcher::fps_cap_index_for_name(launcher::load_fps_cap_setting(st.paths.settings_file));
  st.selected_retina = (launcher::load_retina_mode_setting(st.paths.settings_file) == "full") ? 1 : 0;
  st.launcher_sounds_enabled = launcher::load_launcher_sounds_setting(st.paths.settings_file);
  {
    const std::string be = launcher::load_graphics_backend_setting(st.paths.settings_file);
    const auto choices = launcher::available_backend_choices();
    st.selected_backend = 0;
    for (int i = 0; i < int(choices.size()); ++i) {
      if (be == choices[size_t(i)].id) {
        st.selected_backend = i;
        break;
      }
    }
  }
  {
    const std::string gpu = launcher::load_graphics_gpu_setting(st.paths.settings_file);
    const auto choices = launcher::available_gpu_choices();
    st.selected_gpu = 0;
    for (int i = 0; i < int(choices.size()); ++i) {
      if (gpu == choices[size_t(i)].id) {
        st.selected_gpu = i;
        break;
      }
    }
  }
  st.save_profiles = launcher::scan_save_profiles(st.paths);
  if (st.selected_save_profile >= int(st.save_profiles.size())) {
    st.selected_save_profile = std::max(0, int(st.save_profiles.size()) - 1);
  }
}

void refresh_all(launcher::LauncherUiState& st, const std::vector<std::filesystem::path>& extra_pinyon_roots = {}) {
  launcher::read_play_config(st.paths.play_dir, st.play_cfg);
  if (!st.play_cfg.game_root.empty() && st.disc_path_input.empty()) {
    st.disc_path_input = st.play_cfg.game_root.string();
  }
  const auto saved_state = launcher::load_state_root_setting(st.paths.settings_file);
  if (!saved_state.empty()) {
    st.paths.state_dir = saved_state;
  } else if (!st.play_cfg.state_root.empty()) {
    st.paths.state_dir = st.play_cfg.state_root;
  } else if (!st.paths.data_root.empty()) {
    st.paths.state_dir = st.paths.data_root / "state";
  }
  if (st.state_path_input.empty() && !st.paths.state_dir.empty()) {
    st.state_path_input = st.paths.state_dir.string();
  }
  const auto extract_dir = launcher::resolve_iso_extract_dir(st.paths, st.paths.play_dir, st.paths.state_dir);
  st.disc_check = launcher::verify_disc_folder(st.disc_path_input, extract_dir);
  st.content_status = launcher::scan_content_packages(st.paths.state_dir, st.paths.mods_dir, st.paths.play_dir);
  st.mods = launcher::scan_mods(st.paths.mods_dir);
  st.save_iso = launcher::evaluate_save_isolation(st.mods);
  if (st.selected_mod >= int(st.mods.size())) st.selected_mod = std::max(0, int(st.mods.size()) - 1);
  load_synced_settings(st);
  st.pinyon_sources = launcher::scan_pinyon_save_sources(extra_pinyon_roots);
  if (st.selected_pinyon_source >= int(st.pinyon_sources.size())) {
    st.selected_pinyon_source = std::max(0, int(st.pinyon_sources.size()) - 1);
  }
  st.game_library.init_defaults(st.paths);
  if (!st.paths.data_root.empty()) {
    (void)st.game_library.load(st.paths.data_root / "games_library.ini");
  }
  if (auto* fh1 = st.game_library.find("fh1")) {
    if (fh1->disc1_path.empty() && st.play_cfg.game_root_valid && !st.play_cfg.game_root.empty()) {
      fh1->disc1_path = st.play_cfg.game_root;
      fh1->installed = true;
    }
    if (fh1->tu_path.empty() && st.content_status.has_v4 && !st.paths.state_dir.empty()) {
      std::error_code tec;
      const auto v4_dir = st.paths.state_dir / "title-update-v4";
      if (std::filesystem::exists(v4_dir, tec)) fh1->tu_path = v4_dir;
    }
    if (fh1->dlc_dir.empty() && st.content_status.dlc_installed_count > 0 && !st.paths.state_dir.empty()) {
      fh1->dlc_dir = st.paths.state_dir;
    }
  }
  st.game_library.refresh_profile_import_statuses(st.paths, st.save_profiles);
  launcher::sync_ui_state_for_active_game(st);
  const auto ips = launcher::discover_local_lan_ips();
  if (!ips.empty()) st.sync_lan_ip = ips.front();
  st.sync_manifest = launcher::build_wifi_sync_manifest(
      st.paths, st.sync_include_play, st.sync_include_dlc, st.sync_include_mods, st.sync_include_radio);
  st.sync_qr = launcher::generate_qr_matrix(
      "http://" + st.sync_lan_ip + ":" + std::to_string(st.sync_port) + "/" + st.sync_manifest.token);
}

bool launch_carview(const launcher::LauncherUiState& st, std::string& notice, bool diagnostic_log = false,
                    std::string_view game_id_override = {},
                    launcher::LaunchMode launch_mode = launcher::LaunchMode::kQuickRace) {
  if (st.paths.carview_bin.empty()) {
    notice = "carview binary not found beside shift-launcher.";
    return false;
  }

  const launcher::GameLibraryEntry* lib_entry =
      game_id_override.empty() ? st.game_library.active_entry() : st.game_library.find(game_id_override);
  launcher::GameEntry target;
  if (lib_entry) {
    target = lib_entry->to_game_entry();
  } else {
    target.id = "fh1";
    target.badge = "FH1";
    target.display_name = "Forza Horizon";
    target.disc1_path = st.play_cfg.game_root;
    target.state_root = st.paths.state_dir;
    target.installed = st.play_cfg.is_ready();
  }
  if (target.id == "fh1" && target.disc1_path.empty() && st.play_cfg.game_root_valid) {
    target.disc1_path = st.play_cfg.game_root;
  }

  launcher::GameLaunchOptions lopts;
  lopts.mode = launch_mode;
  // Leave lopts.preset empty so carview respects the player's saved in-game preset in SHIFT_SETTINGS.
  std::filesystem::path session_dir;
  std::filesystem::path console_log_file;
  if (diagnostic_log) {
    std::string derr;
    session_dir = launcher::create_diagnostic_session_dir(st.paths.logs_dir, &derr);
    if (session_dir.empty()) {
      notice = derr.empty() ? "Failed to create diagnostic log folder." : derr;
      return false;
    }
    lopts.diagnostic_session_dir = session_dir;
    console_log_file = session_dir / "console.log";
  }

  const auto& res =
      launcher::kResolutionPresets[std::clamp(st.selected_resolution, 0, launcher::kResolutionPresetCount - 1)];
  lopts.width = res.width;
  lopts.height = res.height;
  lopts.fullscreen = st.launch_fullscreen;
  lopts.explicit_window_mode = true;
  lopts.vsync = launcher::vsync_name_for_index(st.selected_vsync);
  lopts.fps_cap = launcher::fps_cap_name_for_index(st.selected_fps_cap);
#if defined(__APPLE__)
  lopts.retina_mode = st.selected_retina == 1 ? "full" : "ui-only";
#endif
  {
    const auto backends = launcher::available_backend_choices();
    if (!backends.empty()) {
      const auto& choice = backends[size_t(std::clamp(st.selected_backend, 0, int(backends.size()) - 1))];
      lopts.backend = choice.id;
    }
  }
  {
    const auto gpus = launcher::available_gpu_choices();
    if (!gpus.empty()) {
      const auto& choice = gpus[size_t(std::clamp(st.selected_gpu, 0, int(gpus.size()) - 1))];
      lopts.gpu = choice.id;
    }
  }
  {
    std::string active_profile;
    for (const auto& p : st.save_profiles) {
      if (p.active) {
        active_profile = p.name;
        break;
      }
    }
    if (active_profile.empty()) active_profile = launcher::load_profile_setting(st.paths.settings_file);
    lopts.profile_name = active_profile;
  }
  if (!st.save_import_path.empty()) {
    lopts.save_import_path = std::filesystem::path(st.save_import_path);
  }
  if (launch_mode == launcher::LaunchMode::kQuickRace && target.id == "fh1" && !st.launch_car.empty()) {
    lopts.car_override = st.launch_car;
  }
  lopts.extra_args = st.extra_args;

  const std::vector<std::string> args = launcher::build_game_launch_args(st.paths, target, lopts);

  std::vector<std::pair<std::string, std::string>> env;
  if (!st.paths.settings_file.empty()) {
    env.emplace_back("SHIFT_SETTINGS", st.paths.settings_file.string());
  }
  const std::string cleaned_state = clean_pasted_path(st.state_path_input);
  std::filesystem::path effective_state =
      !cleaned_state.empty() ? std::filesystem::path(cleaned_state) : st.paths.state_dir;
  if (target.id != "fh1" && !target.state_root.empty()) {
    effective_state = target.state_root;
  }
  if (!effective_state.empty()) {
    env.emplace_back("SHIFT_STATE_ROOT", effective_state.string());
  }

  std::string err;
  if (!launcher::launch_detached_process(args, env, &err, console_log_file)) {
    notice = err.empty() ? "Failed to launch carview." : err;
    return false;
  }
  if (diagnostic_log && !session_dir.empty()) {
#if defined(__APPLE__)
    notice = "Logging frame drops & bugs to " + session_dir.filename().string() +
             " (Cmd+Shift+B / F11 / Back+RB to bookmark bugs).";
#else
    notice = "Logging frame drops & bugs to " + session_dir.filename().string() +
             " (F11 / Back+RB to bookmark bugs).";
#endif
  } else {
    const char* mode_lbl = (launch_mode == launcher::LaunchMode::kCareerMenu) ? "Career Menu" : "Quick Race";
    notice = "Launched " + (target.display_name.empty() ? target.id : target.display_name) + " (" + mode_lbl + ").";
  }
  return true;
}

void scroll_active_tab(launcher::LauncherUiState& st, int delta) {
  if (delta == 0) return;
  switch (st.active_tab) {
    case launcher::LauncherTab::kSetup:
      st.setup_log_scroll = std::max(0, st.setup_log_scroll + delta);
      break;
    case launcher::LauncherTab::kSaves:
      st.save_profiles_scroll = std::max(0, st.save_profiles_scroll - delta);
      break;
    case launcher::LauncherTab::kDlc:
      st.content_scroll = std::max(0, st.content_scroll - delta);
      break;
    case launcher::LauncherTab::kMods:
      st.mods_scroll = std::max(0, st.mods_scroll - delta);
      break;
    case launcher::LauncherTab::kRadio:
      st.radio_scroll = std::max(0, st.radio_scroll - delta);
      break;
    case launcher::LauncherTab::kWheel:
      st.devices_scroll = std::max(0, st.devices_scroll - delta);
      break;
    case launcher::LauncherTab::kAndroid:
      st.sync_log_scroll = std::max(0, st.sync_log_scroll + delta);
      break;
    default: break;
  }
}

void cycle_focus(launcher::LauncherUiState& st, const std::vector<launcher::HitBox>& hitboxes, int dir) {
  std::vector<std::string> ids;
  ids.reserve(hitboxes.size());
  for (const auto& hb : hitboxes) {
    if (hb.focusable && !hb.id.empty()) ids.push_back(hb.id);
  }
  if (ids.empty()) {
    st.focused_id.clear();
    return;
  }
  auto it = std::find(ids.begin(), ids.end(), st.focused_id);
  if (it == ids.end()) {
    st.focused_id = dir >= 0 ? ids.front() : ids.back();
  } else {
    const int cur = int(it - ids.begin());
    const int next = (cur + dir + int(ids.size())) % int(ids.size());
    st.focused_id = ids[size_t(next)];
  }
}

}  // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
  std::signal(SIGPIPE, SIG_IGN);
#endif
  bool force_portable = false;
  bool demo_mode = false;
  std::filesystem::path screenshot_out;
  std::filesystem::path game_root_override;
  std::filesystem::path scan_dir_override;
  launcher::LauncherTab start_tab = launcher::LauncherTab::kPlay;
  uint32_t width = 1280;
  uint32_t height = 720;
  float headless_scale = 1.0f;

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--help" || a == "-h") {
      print_usage();
      return 0;
    } else if (a == "--portable") {
      force_portable = true;
    } else if (a == "--demo") {
      demo_mode = true;
    } else if (a == "--game" && i + 1 < argc) {
      game_root_override = argv[++i];
    } else if (a == "--scan-dir" && i + 1 < argc) {
      scan_dir_override = argv[++i];
    } else if (a == "--screenshot" && i + 1 < argc) {
      screenshot_out = argv[++i];
    } else if (a == "--tab" && i + 1 < argc) {
      launcher::parse_tab_name(argv[++i], start_tab);
    } else if (a == "--width" && i + 1 < argc) {
      width = uint32_t(std::max(640, std::atoi(argv[++i])));
    } else if (a == "--height" && i + 1 < argc) {
      height = uint32_t(std::max(360, std::atoi(argv[++i])));
    } else if (a == "--scale" && i + 1 < argc) {
      headless_scale = std::clamp(float(std::atof(argv[++i])), 0.75f, 3.0f);
    }
  }

  std::filesystem::path exe_path;
  std::filesystem::path exe_dir;
  if (argc > 0 && argv[0]) {
    std::error_code ec;
    exe_path = std::filesystem::weakly_canonical(std::filesystem::path(argv[0]), ec);
    if (exe_path.empty()) exe_path = std::filesystem::path(argv[0]);
    exe_dir = exe_path.parent_path();
  }

  launcher::LauncherUiState state;
  state.active_tab = start_tab;
  state.paths = launcher::resolve_launcher_paths(exe_dir, force_portable);
  state.hw_info = launcher::probe_hardware(60);
  state.hw_rec = launcher::recommend_preset(state.hw_info);
  refresh_all(state);
  if (demo_mode) launcher::populate_demo_state(state);
  if (!scan_dir_override.empty()) {
    const auto rep = state.game_library.discover_in_folder(scan_dir_override);
    state.game_library.refresh_profile_import_statuses(state.paths, state.save_profiles);
    if (!demo_mode && !state.paths.data_root.empty()) {
      (void)state.game_library.save(state.paths.data_root / "games_library.ini");
    }
    state.banner_notice = rep.summary;
  }
  if (!game_root_override.empty()) {
    std::error_code goc;
    const std::string arg_str = game_root_override.string();
    if (!std::filesystem::exists(game_root_override, goc) && state.game_library.select_game(arg_str)) {
      launcher::sync_ui_state_for_active_game(state);
    } else {
      launcher::handle_disc_source_selected(state, game_root_override, false);
    }
  }

  // Initialize native system TrueType fonts first; fall back to FH1 Fonts.zip if unavailable.
  if (!launcher::init_launcher_fonts()) {
    std::vector<std::filesystem::path> candidates;
    if (!game_root_override.empty()) candidates.push_back(game_root_override);
    if (!state.play_cfg.game_root.empty()) candidates.push_back(state.play_cfg.game_root);
    if (!state.disc_path_input.empty()) candidates.push_back(state.disc_path_input);
    if (const char* env_root = std::getenv("SHIFT_GAME_ROOT"); env_root && *env_root) {
      candidates.emplace_back(env_root);
    }
    for (const auto& root : candidates) {
      if (load_launcher_fh1_fonts_fallback(root)) break;
    }
  }

  // Headless verification screenshot mode (no window or display server needed).
  if (!screenshot_out.empty()) {
    carview::ui::List ui_list;
    std::vector<launcher::HitBox> hitboxes;
    launcher::build_launcher_ui(ui_list, state, float(width), float(height), hitboxes, headless_scale);
    std::vector<uint8_t> rgba(size_t(width) * size_t(height) * 4u, 255);
    carview::ui::rasterize(ui_list.items(), rgba, width, height);
    for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
    std::error_code ec;
    if (screenshot_out.has_parent_path()) std::filesystem::create_directories(screenshot_out.parent_path(), ec);
    if (!stbi_write_png(screenshot_out.string().c_str(), int(width), int(height), 4, rgba.data(), int(width * 4))) {
      std::fprintf(stderr, "shift-launcher: failed to write %s\n", screenshot_out.string().c_str());
      return 1;
    }
    std::printf("shift-launcher: rendered %s (%ux%u, scale=%.2f, tab=%s, %zu shapes)\n",
                screenshot_out.string().c_str(), width, height, double(headless_scale),
                launcher::tab_name(state.active_tab), ui_list.items().size());
    return 0;
  }

  auto show_startup_error = [](const std::string& detail, SDL_Window* parent = nullptr) {
    std::fprintf(stderr, "shift-launcher: %s\n", detail.c_str());
    const std::string msg =
        "Shift Engine Launcher failed to start:\n\n" + detail +
        "\n\nMake sure your GPU driver supports Vulkan 1.3 and is up to date.";
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Shift Engine - Startup Error", msg.c_str(), parent)) {
#ifdef _WIN32
      MessageBoxA(nullptr, msg.c_str(), "Shift Engine - Startup Error", MB_OK | MB_ICONERROR);
#endif
    }
  };

  // Interactive SDL3 + Vulkan window loop.
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD)) {
    show_startup_error(std::string("SDL_Init failed: ") + SDL_GetError());
    return 1;
  }

  // Query display refresh rate and HiDPI content scale so 4K / high-DPI monitors
  // open at a comfortable physical size with crisp scaled typography.
  float init_content_scale = 1.0f;
  int init_win_w = int(width);
  int init_win_h = int(height);
  if (SDL_DisplayID disp = SDL_GetPrimaryDisplay()) {
    if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(disp); mode && mode->refresh_rate > 0) {
      state.hw_info.refresh_hz = int(mode->refresh_rate + 0.5f);
      state.hw_rec = launcher::recommend_preset(state.hw_info);
    }
    const float cs = SDL_GetDisplayContentScale(disp);
    if (cs > 1.0f) init_content_scale = std::clamp(cs, 1.0f, 3.0f);
#if !defined(__APPLE__)
    SDL_Rect usable{};
    const bool has_usable = SDL_GetDisplayUsableBounds(disp, &usable) && usable.w > 0 && usable.h > 0;
    float win_scale = init_content_scale;
    if (has_usable && win_scale <= 1.01f && usable.w >= 2560 && usable.h >= 1440) {
      win_scale = std::clamp(std::min(float(usable.w) / 1920.0f, float(usable.h) / 1080.0f), 1.0f, 2.5f);
    }
    if (win_scale > 1.0f) {
      init_win_w = int(std::lround(float(width) * win_scale));
      init_win_h = int(std::lround(float(height) * win_scale));
    }
    if (has_usable) {
      init_win_w = std::min(init_win_w, std::max(960, usable.w - 64));
      init_win_h = std::min(init_win_h, std::max(600, usable.h - 64));
    }
#endif
  }

  carview::Renderer::preload_sdl_vulkan_library();
  SDL_Window* window = SDL_CreateWindow("Shift Engine", init_win_w, init_win_h,
                                        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) {
    show_startup_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    SDL_Quit();
    return 1;
  }
  {
    int iw = 0, ih = 0, ich = 0;
    if (stbi_uc* pixels = stbi_load_from_memory(launcher::kBrandIconPng, int(launcher::kBrandIconPngSize), &iw, &ih,
                                                &ich, 4)) {
      if (SDL_Surface* icon = SDL_CreateSurfaceFrom(iw, ih, SDL_PIXELFORMAT_RGBA32, pixels, iw * 4)) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
      }
      stbi_image_free(pixels);
    }
  }
  const float min_scale = (SDL_GetWindowPixelDensity(window) <= 1.01f) ? std::max(1.0f, init_content_scale) : 1.0f;
  SDL_SetWindowMinimumSize(window, std::min(init_win_w, int(std::lround(960.0f * min_scale))),
                           std::min(init_win_h, int(std::lround(600.0f * min_scale))));

  carview::Renderer renderer;
  carview::Renderer::Options ropts;
  ropts.window = window;
  ropts.msaa = 1;
  std::string rerr;
  if (!renderer.init(ropts, rerr)) {
    show_startup_error("Vulkan renderer init failed: " + rerr, window);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  // Open connected SDL3 joysticks / wheels for live axis preview.
  std::vector<SDL_Joystick*> open_joys;
  auto rescan_joys = [&]() {
    for (SDL_Joystick* j : open_joys) SDL_CloseJoystick(j);
    open_joys.clear();
    state.devices.clear();
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetJoysticks(&count)) {
      for (int i = 0; i < count; ++i) {
        if (SDL_Joystick* j = SDL_OpenJoystick(ids[i])) {
          open_joys.push_back(j);
          launcher::WheelDeviceInfo info;
          info.instance_id = int(ids[i]);
          info.name = SDL_GetJoystickName(j) ? SDL_GetJoystickName(j) : "USB Controller";
          info.num_axes = SDL_GetNumJoystickAxes(j);
          info.num_buttons = SDL_GetNumJoystickButtons(j);
          info.is_gamepad = SDL_IsGamepad(ids[i]);
          info.has_ffb = info.num_axes >= 2;
          state.devices.push_back(std::move(info));
        }
      }
      SDL_free(ids);
    }
  };
  rescan_joys();

  LauncherUiAudio ui_audio;
  ui_audio.init();

  launcher::SetupRunner setup_runner;
  launcher::ContentInstallRunner content_runner;
  launcher::WifiSyncServer wifi_server;
  AsyncRadioRunner radio_async;
  AsyncUpdateRunner updater_async;
  std::vector<float> wheel_bind_baseline_axes;
  std::vector<bool> wheel_bind_baseline_btns;
  DialogQueue dialog_queue;
  std::vector<std::filesystem::path> extra_pinyon_roots;
  bool was_setup_running = false;
  bool was_content_running = false;
  bool text_input_active = false;
  bool quit_for_update = false;
  carview::ui::List ui_list;
  std::vector<launcher::HitBox> hitboxes;

  // Lightweight file-mtime tracking for bidirectional settings.txt & profiles.txt reload on focus gain.
  std::filesystem::file_time_type last_settings_mtime{};
  std::filesystem::file_time_type last_profiles_mtime{};
  bool has_settings_mtime = false;
  bool has_profiles_mtime = false;

  auto query_mtime = [](const std::filesystem::path& p, std::filesystem::file_time_type& out) -> bool {
    if (p.empty()) return false;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(p, ec);
    if (ec) return false;
    out = t;
    return true;
  };
  auto record_sync_mtimes = [&]() {
    has_settings_mtime = query_mtime(state.paths.settings_file, last_settings_mtime);
    has_profiles_mtime = query_mtime(state.paths.data_root / "profiles.txt", last_profiles_mtime);
  };
  auto sync_external_settings_if_changed = [&]() -> bool {
    std::filesystem::file_time_type cur_st{}, cur_pr{};
    const bool cur_has_st = query_mtime(state.paths.settings_file, cur_st);
    const bool cur_has_pr = query_mtime(state.paths.data_root / "profiles.txt", cur_pr);
    const bool st_changed = (cur_has_st != has_settings_mtime) || (cur_has_st && cur_st != last_settings_mtime);
    const bool pr_changed = (cur_has_pr != has_profiles_mtime) || (cur_has_pr && cur_pr != last_profiles_mtime);
    if (!st_changed && !pr_changed) return false;
    has_settings_mtime = cur_has_st;
    last_settings_mtime = cur_st;
    has_profiles_mtime = cur_has_pr;
    last_profiles_mtime = cur_pr;
    load_synced_settings(state);
    return true;
  };
  record_sync_mtimes();

  auto active_text_field = [&]() -> std::string* {
    if (state.active_tab == launcher::LauncherTab::kSetup) {
      if (state.focused_id == "setup:path") return &state.disc_path_input;
      if (state.focused_id == "setup:state_path") return &state.state_path_input;
      if (state.focused_id == "setup:companion_path") return &state.companion_path_input;
      if (state.focused_id == "setup:save_path") return &state.save_import_path;
    } else if (state.active_tab == launcher::LauncherTab::kSaves) {
      if (state.focused_id == "saves:new_tag") return &state.new_profile_gamertag;
    } else if (state.active_tab == launcher::LauncherTab::kRadio) {
      if (state.focused_id == "radio:station_name") return &state.radio_cfg.custom_station_name;
    }
    return nullptr;
  };

  auto sync_text_input = [&]() {
    const bool want = active_text_field() != nullptr;
    if (want && !text_input_active) {
      SDL_StartTextInput(window);
      text_input_active = true;
    } else if (!want && text_input_active) {
      SDL_StopTextInput(window);
      text_input_active = false;
    }
  };

  auto apply_disc_source = [&](const std::filesystem::path& p) {
    launcher::handle_disc_source_selected(state, p, /*switch_to_setup=*/true);
  };

  auto apply_state_root = [&](const std::filesystem::path& p, bool switch_to_setup = true) {
    launcher::handle_state_root_selected(state, p, switch_to_setup);
    record_sync_mtimes();
  };

  auto apply_companion_path = [&](const std::filesystem::path& p) {
    launcher::handle_companion_path_selected(state, p, /*switch_to_setup=*/true);
  };

  auto apply_save_import_path = [&](const std::filesystem::path& p) {
    state.save_import_path = clean_pasted_path(p.string());
    if (state.save_import_path.empty()) {
      state.banner_notice = "Cleared save import path.";
    } else {
      std::error_code ec;
      const std::filesystem::path sp(state.save_import_path);
      if (std::filesystem::is_directory(sp, ec)) {
        state.banner_notice = "Save profile export folder selected: " + sp.filename().string();
      } else if (std::filesystem::is_regular_file(sp, ec)) {
        state.banner_notice = "Save file selected: " + sp.filename().string();
      } else {
        state.banner_notice = "Save import path set (verify path exists before Play): " + state.save_import_path;
      }
    }
    state.active_tab = launcher::LauncherTab::kSetup;
  };

  auto start_content_import = [&](const std::vector<std::filesystem::path>& items) {
    if (items.empty()) return;
    state.active_tab = launcher::LauncherTab::kDlc;
    if (!content_runner.start(items, state.paths.state_dir, state.paths.mods_dir, state.paths.play_dir)) {
      state.banner_notice = "Content installation is already running.";
    } else {
      state.banner_notice = "Installing " + std::to_string(items.size()) + " content package(s)...";
    }
  };

  static constexpr SDL_DialogFileFilter kIsoFilters[2] = {
      {"Xbox 360 ISO Images", "iso;xiso"},
      {"All Files", "*"},
  };
  static constexpr SDL_DialogFileFilter kStfsFilters[1] = {
      {"Xbox 360 STFS Packages", "*"},
  };
  static constexpr SDL_DialogFileFilter kSaveFilters[2] = {
      {"Save / Profile Files", "bin;sav;dat;profile"},
      {"All Files", "*"},
  };
  static constexpr SDL_DialogFileFilter kModZipFilters[2] = {
      {"Mod ZIP Archives", "zip"},
      {"All Files", "*"},
  };
  static constexpr SDL_DialogFileFilter kPngFilters[2] = {
      {"PNG Images", "png"},
      {"All Files", "*"},
  };

  auto handle_click = [&](const std::string& id) {
    const bool is_primary_act = (id == "act:play" || id == "act:play_log" || id == "setup:run" || id == "wheel:save" ||
                                 id == "radio:build" || id == "upd:apply" || id.rfind("game_career:", 0) == 0 ||
                                 id.rfind("game_race:", 0) == 0);
    if (id != "setup:toggle_sounds") {
      if (is_primary_act) ui_audio.play_confirm(state.launcher_sounds_enabled);
      else ui_audio.play_click(state.launcher_sounds_enabled);
    }

    if (id.rfind("tab:", 0) == 0) {
      launcher::LauncherTab t;
      if (launcher::parse_tab_name(id.substr(4), t)) {
        state.active_tab = t;
        state.focused_id.clear();
        state.pending_delete_profile.clear();
        state.wheel_bind_target.clear();
      }
    } else if (id.rfind("res:", 0) == 0) {
      state.selected_resolution = std::clamp(std::atoi(id.c_str() + 4), 0, launcher::kResolutionPresetCount - 1);
      launcher::save_resolution_setting(state.paths.settings_file, state.selected_resolution);
      record_sync_mtimes();
      state.banner_notice = std::string("Resolution set to ") +
                            launcher::kResolutionPresets[state.selected_resolution].label + ".";
    } else if (id.rfind("backend:", 0) == 0) {
      const auto backends = launcher::available_backend_choices();
      if (!backends.empty()) {
        state.selected_backend = std::clamp(std::atoi(id.c_str() + 8), 0, int(backends.size()) - 1);
        const auto& choice = backends[size_t(state.selected_backend)];
        launcher::save_graphics_backend_setting(state.paths.settings_file, choice.id);
        record_sync_mtimes();
        state.banner_notice = std::string("Graphics backend set to ") + choice.label + ".";
      }
    } else if (id.rfind("gpu:", 0) == 0) {
      const auto gpus = launcher::available_gpu_choices();
      if (!gpus.empty()) {
        state.selected_gpu = std::clamp(std::atoi(id.c_str() + 4), 0, int(gpus.size()) - 1);
        const auto& choice = gpus[size_t(state.selected_gpu)];
        launcher::save_graphics_gpu_setting(state.paths.settings_file, choice.id);
        record_sync_mtimes();
        state.banner_notice = std::string("GPU set to ") + choice.label + ".";
      }
    } else if (id.rfind("game_career:", 0) == 0) {
      const std::string gid = id.substr(12);
      if (state.game_library.select_game(gid)) {
        launcher::sync_ui_state_for_active_game(state);
        if (!state.paths.data_root.empty()) {
          (void)state.game_library.save(state.paths.data_root / "games_library.ini");
        }
        launch_carview(state, state.banner_notice, false, gid, launcher::LaunchMode::kCareerMenu);
      }
    } else if (id.rfind("game_race:", 0) == 0) {
      const std::string gid = id.substr(10);
      if (state.game_library.select_game(gid)) {
        launcher::sync_ui_state_for_active_game(state);
        if (!state.paths.data_root.empty()) {
          (void)state.game_library.save(state.paths.data_root / "games_library.ini");
        }
        launch_carview(state, state.banner_notice, false, gid, launcher::LaunchMode::kQuickRace);
      }
    } else if (id.rfind("game:", 0) == 0) {
      const std::string gid = id.substr(5);
      if (state.game_library.select_game(gid)) {
        launcher::sync_ui_state_for_active_game(state);
        if (const auto* ge = state.game_library.active_entry()) {
          state.banner_notice = "Active game: " + ge->display_name + " (" + ge->world_mode_label + ").";
        }
        if (!state.paths.data_root.empty()) {
          (void)state.game_library.save(state.paths.data_root / "games_library.ini");
        }
      }
    } else if (id == "act:scan_library") {
      open_folder_picker(dialog_queue, DialogKind::kScanLibrary, window);
    } else if (id.rfind("vsync:", 0) == 0) {
      state.selected_vsync = std::clamp(std::atoi(id.c_str() + 6), 0, launcher::kVsyncChoiceCount - 1);
      const auto& vc = launcher::kVsyncChoices[state.selected_vsync];
      launcher::save_vsync_setting(state.paths.settings_file, vc.id);
      record_sync_mtimes();
      state.banner_notice = std::string("VSync set to ") + vc.label + ".";
    } else if (id.rfind("fps:", 0) == 0) {
      state.selected_fps_cap = std::clamp(std::atoi(id.c_str() + 4), 0, launcher::kFpsCapChoiceCount - 1);
      const auto& fc = launcher::kFpsCapChoices[state.selected_fps_cap];
      launcher::save_fps_cap_setting(state.paths.settings_file, fc.id);
      record_sync_mtimes();
      state.banner_notice = std::string("FPS cap set to ") + fc.label + ".";
    } else if (id.rfind("retina:", 0) == 0) {
      state.selected_retina = std::clamp(std::atoi(id.c_str() + 7), 0, 1);
      launcher::save_retina_mode_setting(state.paths.settings_file, state.selected_retina == 1 ? "full" : "ui-only");
      record_sync_mtimes();
      state.banner_notice = state.selected_retina == 1 ? "Retina rendering set to Full (3D + UI)."
                                                       : "Retina rendering set to UI Only (default).";
    } else if (id == "act:fullscreen") {
      state.launch_fullscreen = !state.launch_fullscreen;
      launcher::save_fullscreen_setting(state.paths.settings_file, state.launch_fullscreen);
      record_sync_mtimes();
      state.banner_notice = state.launch_fullscreen ? "Window mode set to Fullscreen." : "Window mode set to Windowed.";
    } else if (id == "act:play") {
      launch_carview(state, state.banner_notice, false);
    } else if (id == "act:play_log") {
      launch_carview(state, state.banner_notice, true);
    } else if (id == "act:open_play") {
      open_folder_in_shell(state.paths.play_dir, state.banner_notice);
    } else if (id == "act:open_logs") {
      std::error_code lec;
      if (!state.paths.logs_dir.empty()) std::filesystem::create_directories(state.paths.logs_dir, lec);
      open_folder_in_shell(state.paths.logs_dir, state.banner_notice);
    } else if (id == "act:steam") {
      const auto r = launcher::add_to_steam(state.paths);
      state.banner_notice = r.message;
    } else if (id == "act:portable") {
      std::error_code ec;
      std::filesystem::path portable_anchor = state.paths.launcher_dir;
#if defined(__APPLE__)
      if (portable_anchor.filename() == "MacOS" && portable_anchor.parent_path().filename() == "Contents") {
        portable_anchor = portable_anchor.parent_path().parent_path().parent_path();
      }
#endif
      const auto marker = portable_anchor / "portable.txt";
      const auto alt_marker = state.paths.launcher_dir / "portable.txt";
      bool switched = false;
      if (state.paths.portable) {
        if (std::filesystem::exists(marker, ec)) std::filesystem::remove(marker, ec);
        std::error_code alt_ec;
        if (alt_marker != marker && std::filesystem::exists(alt_marker, alt_ec)) {
          std::filesystem::remove(alt_marker, alt_ec);
        }
        std::error_code chk_ec;
        const bool still_there =
            std::filesystem::exists(marker, chk_ec) ||
            (alt_marker != marker && std::filesystem::exists(alt_marker, chk_ec));
        if (ec || alt_ec || still_there) {
          state.banner_notice = "Could not remove portable.txt (folder may be read-only).";
        } else {
          state.paths = launcher::resolve_launcher_paths(exe_dir, false);
          state.banner_notice = "Switched to standard user folder.";
          switched = true;
        }
      } else {
        bool wrote_ok = false;
        {
          std::ofstream f(marker, std::ios::binary | std::ios::trunc);
          if (f) {
            f << "portable\n";
            f.flush();
            wrote_ok = bool(f);
          }
        }
        std::error_code chk_ec;
        if (!wrote_ok || !std::filesystem::is_regular_file(marker, chk_ec)) {
          state.banner_notice = "Could not write portable.txt (folder may be read-only).";
        } else {
          state.paths = launcher::resolve_launcher_paths(exe_dir, false);
          state.banner_notice = "Portable mode enabled.";
          switched = true;
        }
      }
      if (switched) {
        state.pending_delete_profile.clear();
        state.disc_path_input.clear();
        state.state_path_input.clear();
        refresh_all(state, extra_pinyon_roots);
        record_sync_mtimes();
      }
    } else if (id == "saves:new_tag") {
      state.focused_id = id;
    } else if (id.rfind("saves:prof:", 0) == 0) {
      const int idx = std::atoi(id.c_str() + 11);
      if (idx >= 0 && idx < int(state.save_profiles.size())) {
        if (state.selected_save_profile != idx) state.pending_delete_profile.clear();
        state.selected_save_profile = idx;
      }
    } else if (id.rfind("saves:src:", 0) == 0) {
      const int idx = std::atoi(id.c_str() + 10);
      if (idx >= 0 && idx < int(state.pinyon_sources.size())) state.selected_pinyon_source = idx;
    } else if (id == "saves:set_active") {
      state.pending_delete_profile.clear();
      if (state.selected_save_profile >= 0 && size_t(state.selected_save_profile) < state.save_profiles.size()) {
        const std::string target = state.save_profiles[size_t(state.selected_save_profile)].name;
        std::string err;
        if (launcher::set_active_save_profile(state.paths, target, &err)) {
          state.save_profiles = launcher::scan_save_profiles(state.paths);
          record_sync_mtimes();
          state.saves_status = "Active profile switched to '" + target + "'.";
          state.banner_notice = state.saves_status;
        } else {
          state.saves_status = err.empty() ? "Could not switch active profile." : err;
          state.banner_notice = state.saves_status;
        }
      }
    } else if (id == "saves:new") {
      state.pending_delete_profile.clear();
      std::string tag = clean_pasted_path(state.new_profile_gamertag);
      if (tag.empty()) tag = "Driver " + std::to_string(state.save_profiles.size() + 1);
      std::string created_name, err;
      if (launcher::create_save_profile(state.paths, tag, &created_name, &err)) {
        state.new_profile_gamertag.clear();
        state.save_profiles = launcher::scan_save_profiles(state.paths);
        for (int i = 0; i < int(state.save_profiles.size()); ++i) {
          if (state.save_profiles[size_t(i)].name == created_name) state.selected_save_profile = i;
        }
        record_sync_mtimes();
        state.saves_status = "Created profile '" + created_name + "' (" + tag + ").";
        state.banner_notice = state.saves_status;
      } else {
        state.saves_status = err.empty() ? "Could not create profile." : err;
        state.banner_notice = state.saves_status;
      }
    } else if (id == "saves:duplicate") {
      state.pending_delete_profile.clear();
      if (state.selected_save_profile >= 0 && size_t(state.selected_save_profile) < state.save_profiles.size()) {
        const std::string src_name = state.save_profiles[size_t(state.selected_save_profile)].name;
        std::string dup_name, err;
        if (launcher::duplicate_save_profile(state.paths, src_name, &dup_name, &err)) {
          state.save_profiles = launcher::scan_save_profiles(state.paths);
          for (int i = 0; i < int(state.save_profiles.size()); ++i) {
            if (state.save_profiles[size_t(i)].name == dup_name) state.selected_save_profile = i;
          }
          record_sync_mtimes();
          state.saves_status = "Duplicated '" + src_name + "' -> '" + dup_name + "'.";
          state.banner_notice = state.saves_status;
        } else {
          state.saves_status = err.empty() ? "Could not duplicate profile." : err;
          state.banner_notice = state.saves_status;
        }
      }
    } else if (id == "saves:backup") {
      state.pending_delete_profile.clear();
      if (state.selected_save_profile >= 0 && size_t(state.selected_save_profile) < state.save_profiles.size()) {
        const std::string target = state.save_profiles[size_t(state.selected_save_profile)].name;
        std::string label, err;
        if (launcher::backup_save_profile(state.paths, target, &label, &err)) {
          state.save_profiles = launcher::scan_save_profiles(state.paths);
          state.saves_status = "Backed up '" + target + "' (" + label + ").";
          state.banner_notice = state.saves_status;
        } else {
          state.saves_status = err.empty() ? "Backup skipped." : err;
          state.banner_notice = state.saves_status;
        }
      }
    } else if (id == "saves:delete_cancel") {
      state.pending_delete_profile.clear();
      state.saves_status = "Profile deletion cancelled.";
      state.banner_notice = state.saves_status;
    } else if (id == "saves:delete") {
      if (state.selected_save_profile >= 0 && size_t(state.selected_save_profile) < state.save_profiles.size()) {
        const auto& sel_prof = state.save_profiles[size_t(state.selected_save_profile)];
        const std::string target = sel_prof.name;
        if (target == "default" || sel_prof.active) {
          state.pending_delete_profile.clear();
          state.saves_status = "Cannot delete the default or currently active profile.";
          state.banner_notice = state.saves_status;
        } else if (state.pending_delete_profile != target) {
          state.pending_delete_profile = target;
          state.saves_status =
              "Click 'Confirm Delete?' again to permanently remove '" + target + "' (or Cancel).";
          state.banner_notice = state.saves_status;
        } else {
          state.pending_delete_profile.clear();
          std::string err;
          if (launcher::delete_save_profile(state.paths, target, &err)) {
            state.save_profiles = launcher::scan_save_profiles(state.paths);
            if (state.selected_save_profile >= int(state.save_profiles.size())) {
              state.selected_save_profile = std::max(0, int(state.save_profiles.size()) - 1);
            }
            record_sync_mtimes();
            state.saves_status = "Removed profile '" + target + "' (files moved aside safely).";
            state.banner_notice = state.saves_status;
          } else {
            state.saves_status = err.empty() ? "Cannot delete profile." : err;
            state.banner_notice = state.saves_status;
          }
        }
      }
    } else if (id == "saves:open_folder") {
      if (state.selected_save_profile >= 0 && size_t(state.selected_save_profile) < state.save_profiles.size()) {
        open_folder_in_shell(state.save_profiles[size_t(state.selected_save_profile)].save_dir, state.banner_notice);
      } else {
        open_folder_in_shell(state.paths.drive_dir, state.banner_notice);
      }
    } else if (id == "saves:rescan") {
      state.pinyon_sources = launcher::scan_pinyon_save_sources(extra_pinyon_roots);
      if (state.selected_pinyon_source >= int(state.pinyon_sources.size())) {
        state.selected_pinyon_source = std::max(0, int(state.pinyon_sources.size()) - 1);
      }
      state.saves_status = "Found " + std::to_string(state.pinyon_sources.size()) + " PinyonShift save source(s).";
      state.banner_notice = state.saves_status;
    } else if (id == "saves:browse_folder") {
      open_folder_picker(dialog_queue, DialogKind::kBrowsePinyonFolder, window);
    } else if (id == "saves:browse_zip") {
      open_file_picker(dialog_queue, DialogKind::kBrowsePinyonZip, window, kModZipFilters, 2);
    } else if (id == "saves:import_sel" || id == "saves:import_new") {
      state.pending_delete_profile.clear();
      if (state.selected_pinyon_source < 0 || size_t(state.selected_pinyon_source) >= state.pinyon_sources.size()) {
        state.saves_status = "Select a PinyonShift save source first.";
        state.banner_notice = state.saves_status;
      } else {
        const auto& src = state.pinyon_sources[size_t(state.selected_pinyon_source)];
        const bool as_new = (id == "saves:import_new");
        std::string target_name;
        if (!as_new && state.selected_save_profile >= 0 &&
            size_t(state.selected_save_profile) < state.save_profiles.size()) {
          target_name = state.save_profiles[size_t(state.selected_save_profile)].name;
        } else if (as_new) {
          target_name = clean_pasted_path(state.new_profile_gamertag);
        }
        std::string summary, err;
        if (launcher::import_pinyon_save(state.paths, src.path, target_name, as_new, !as_new, &summary, &err)) {
          state.save_profiles = launcher::scan_save_profiles(state.paths);
          state.game_library.refresh_profile_import_statuses(state.paths, state.save_profiles);
          if (!state.paths.data_root.empty()) {
            (void)state.game_library.save(state.paths.data_root / "games_library.ini");
          }
          record_sync_mtimes();
          state.saves_status = summary;
          state.banner_notice = summary;
        } else {
          state.saves_status = err.empty() ? "Import failed." : err;
          state.banner_notice = state.saves_status;
        }
      }
    } else if (id == "setup:path" || id == "setup:state_path" || id == "setup:companion_path" ||
               id == "setup:save_path") {
      state.focused_id = id;
    } else if (id == "setup:browse_iso") {
      open_file_picker(dialog_queue, DialogKind::kBrowseIso, window, kIsoFilters, 2);
    } else if (id == "setup:browse_folder") {
      open_folder_picker(dialog_queue, DialogKind::kBrowseFolder, window);
    } else if (id == "setup:browse_state") {
#ifdef _WIN32
      // SDL3's Win32 SHBrowseForFolderW passes default_location as UTF-8 char* to
      // SendMessageW(BFFM_SETSELECTIONW); pass nullptr so the picker opens cleanly.
      const char* def_loc = nullptr;
#else
      std::error_code dec;
      const char* def_loc =
          (!state.state_path_input.empty() && std::filesystem::is_directory(state.state_path_input, dec))
              ? state.state_path_input.c_str()
              : nullptr;
#endif
      open_folder_picker(dialog_queue, DialogKind::kBrowseStateRoot, window, def_loc);
    } else if (id == "setup:browse_companion_file") {
      open_file_picker(dialog_queue, DialogKind::kBrowseCompanionFile, window, kIsoFilters, 2);
    } else if (id == "setup:browse_companion_folder") {
      open_folder_picker(dialog_queue, DialogKind::kBrowseCompanionFolder, window);
    } else if (id == "setup:browse_save_file") {
      const char* def_loc = state.save_import_path.empty() ? nullptr : state.save_import_path.c_str();
      open_file_picker(dialog_queue, DialogKind::kBrowseSaveFile, window, kSaveFilters, 2, def_loc);
    } else if (id == "setup:browse_save_folder") {
      const char* def_loc = state.save_import_path.empty() ? nullptr : state.save_import_path.c_str();
      open_folder_picker(dialog_queue, DialogKind::kBrowseSaveFolder, window, def_loc);
    } else if (id == "setup:verify") {
      launcher::handle_setup_verify(state);
    } else if (id == "setup:toggle_sounds") {
      state.launcher_sounds_enabled = !state.launcher_sounds_enabled;
      launcher::save_launcher_sounds_setting(state.paths.settings_file, state.launcher_sounds_enabled);
      record_sync_mtimes();
      if (state.launcher_sounds_enabled) {
        ui_audio.play_confirm(true);
        state.banner_notice = "Launcher UI sounds enabled.";
      } else {
        state.banner_notice = "Launcher UI sounds muted.";
      }
    } else if (id == "setup:toggle_index") {
      state.setup_build_index = !state.setup_build_index;
    } else if (id == "setup:toggle_log") {
      state.setup_log_expanded = !state.setup_log_expanded;
    } else if (id == "setup:cancel") {
      setup_runner.cancel();
      state.banner_notice = "Cancelling setup...";
    } else if (id == "setup:run") {
      if (launcher::handle_setup_run(state, setup_runner)) was_setup_running = true;
    } else if (id == "dlc:open_state") {
      open_folder_in_shell(
          state.state_path_input.empty() ? state.paths.state_dir : std::filesystem::path(state.state_path_input),
          state.banner_notice);
    } else if (id == "dlc:rescan") {
      state.content_status = launcher::scan_game_content_status(state.game_library.active_entry(), state.paths);
      state.banner_notice = "Rescanned content packages.";
    } else if (id == "dlc:import") {
      open_file_picker(dialog_queue, DialogKind::kImportStfs, window, kStfsFilters, 1, nullptr, true);
    } else if (id == "dlc:import_folder") {
      open_folder_picker(dialog_queue, DialogKind::kImportContentFolder, window, nullptr, true);
    } else if (id == "dlc:cancel") {
      content_runner.cancel();
      state.banner_notice = "Cancelling content installation...";
    } else if (id == "mods:rescan") {
      state.mods = launcher::scan_mods(launcher::active_mods_dir(state));
      state.save_iso = launcher::evaluate_save_isolation(state.mods);
    } else if (id == "mods:install") {
      open_file_picker(dialog_queue, DialogKind::kInstallModZip, window, kModZipFilters, 2, nullptr, true);
    } else if (id == "mods:install_folder") {
      open_folder_picker(dialog_queue, DialogKind::kInstallModFolder, window, nullptr, true);
    } else if (id.rfind("mod:sel:", 0) == 0) {
      state.selected_mod = std::atoi(id.c_str() + 8);
    } else if (id.rfind("mod:tog:", 0) == 0) {
      const size_t idx = size_t(std::atoi(id.c_str() + 8));
      launcher::toggle_mod_enabled(state.mods, idx);
      state.save_iso = launcher::evaluate_save_isolation(state.mods);
    } else if (id == "mod:up") {
      if (state.selected_mod > 0 && launcher::move_mod_order(state.mods, size_t(state.selected_mod), -1))
        --state.selected_mod;
    } else if (id == "mod:down") {
      if (state.selected_mod + 1 < int(state.mods.size()) &&
          launcher::move_mod_order(state.mods, size_t(state.selected_mod), +1))
        ++state.selected_mod;
    } else if (id.rfind("mod:opt:", 0) == 0) {
      const size_t oi = size_t(std::atoi(id.c_str() + 8));
      if (state.selected_mod >= 0 && size_t(state.selected_mod) < state.mods.size()) {
        auto& mod = state.mods[size_t(state.selected_mod)];
        if (oi < mod.options.size() && !mod.options[oi].choices.empty()) {
          auto& opt = mod.options[oi];
          size_t cur = 0;
          for (size_t ci = 0; ci < opt.choices.size(); ++ci) {
            if (opt.choices[ci].value == opt.value) cur = ci;
          }
          const auto& nxt = opt.choices[(cur + 1) % opt.choices.size()];
          launcher::set_mod_option_value(mod, opt.key, nxt.value);
        }
      }
    } else if (id.rfind("radio:slot:", 0) == 0) {
      state.radio_cfg.station_slot = id.substr(11);
    } else if (id == "radio:mode:replace") {
      state.radio_cfg.replace_playlist = true;
    } else if (id == "radio:mode:extend") {
      state.radio_cfg.replace_playlist = false;
    } else if (id == "radio:station_name") {
      state.focused_id = id;
    } else if (id == "radio:browse_music") {
      open_folder_picker(dialog_queue, DialogKind::kBrowseRadioMusic, window);
    } else if (id == "radio:browse_logo") {
      open_file_picker(dialog_queue, DialogKind::kBrowseRadioLogo, window, kPngFilters, 2);
    } else if (id == "radio:build") {
      if (state.game_library.active_game_id() != "fh1") {
        state.radio_status = "Custom Radio Builder currently targets Forza Horizon (FH1) banks.";
        state.banner_notice = state.radio_status;
      } else if (radio_async.start(state.radio_cfg, state.play_cfg.game_root, state.paths.mods_dir,
                                   state.paths.ffmpeg_bin)) {
        state.radio_building = true;
        state.radio_status = "Building custom radio mod...";
        state.banner_notice = state.radio_status;
      } else {
        state.radio_status = "Radio build is already running.";
        state.banner_notice = state.radio_status;
      }
    } else if (id.rfind("wheel:dev:", 0) == 0) {
      state.selected_device = std::atoi(id.c_str() + 10);
      state.wheel_bind_target.clear();
    } else if (id.rfind("wheel:bind:", 0) == 0) {
      const std::string slot = id.substr(11);
      if (state.wheel_bind_target == slot) {
        state.wheel_bind_target.clear();
        state.wheel_status = "Axis binding cancelled.";
      } else if (state.selected_device < 0 || size_t(state.selected_device) >= open_joys.size()) {
        state.wheel_bind_target.clear();
        state.wheel_status = "Connect a controller or wheel to bind axes.";
      } else {
        SDL_Joystick* j = open_joys[size_t(state.selected_device)];
        const int n_ax = SDL_GetNumJoystickAxes(j);
        wheel_bind_baseline_axes.assign(size_t(std::max(0, n_ax)), 0.0f);
        for (int a = 0; a < n_ax; ++a) {
          wheel_bind_baseline_axes[size_t(a)] = float(SDL_GetJoystickAxis(j, a)) / 32767.0f;
        }
        state.wheel_bind_target = slot;
        state.wheel_status = "Move an axis on your device to bind " + slot + " (Esc to cancel)...";
      }
    } else if (id.rfind("wheel:gear:", 0) == 0) {
      const int g = std::atoi(id.c_str() + 11);
      if (g >= 0 && g < 7) {
        const std::string key = "gear:" + std::to_string(g);
        static constexpr const char* kGearNames[7] = {"Reverse", "1st", "2nd", "3rd", "4th", "5th", "6th"};
        if (state.wheel_bind_target == key) {
          state.wheel_bind_target.clear();
          state.wheel_status = "Shifter binding cancelled.";
        } else if (state.selected_device < 0 || size_t(state.selected_device) >= open_joys.size()) {
          state.wheel_bind_target.clear();
          state.wheel_status = "Connect a controller or wheel to bind shifter buttons.";
        } else {
          SDL_Joystick* j = open_joys[size_t(state.selected_device)];
          const int n_btn = SDL_GetNumJoystickButtons(j);
          wheel_bind_baseline_btns.assign(size_t(std::max(0, n_btn)), false);
          for (int b = 0; b < n_btn; ++b) {
            wheel_bind_baseline_btns[size_t(b)] = SDL_GetJoystickButton(j, b);
          }
          state.wheel_bind_target = key;
          state.wheel_status = std::string("Press a button on your device for ") + kGearNames[g] +
                               " gear (Esc to cancel)...";
        }
      }
    } else if (id == "wheel:separate") {
      state.wheel_cfg.separate_devices = !state.wheel_cfg.separate_devices;
    } else if (id == "wheel:degrees") {
      static constexpr int kDegs[4] = {270, 540, 900, 1080};
      int next = 900;
      for (int i = 0; i < 4; ++i)
        if (kDegs[i] == state.wheel_cfg.steering_degrees) next = kDegs[(i + 1) % 4];
      state.wheel_cfg.steering_degrees = next;
    } else if (id == "wheel:ffb_minus") {
      state.wheel_cfg.ffb_gain = std::max(0.0f, state.wheel_cfg.ffb_gain - 0.05f);
    } else if (id == "wheel:ffb_plus") {
      state.wheel_cfg.ffb_gain = std::min(1.0f, state.wheel_cfg.ffb_gain + 0.05f);
    } else if (id == "wheel:ffb_invert") {
      state.wheel_cfg.ffb_invert = !state.wheel_cfg.ffb_invert;
    } else if (id == "wheel:ffb_test") {
      if (state.selected_device >= 0 && size_t(state.selected_device) < open_joys.size()) {
        const uint16_t amp = uint16_t(std::clamp(state.wheel_cfg.ffb_gain, 0.1f, 1.0f) * 45000.0f);
        SDL_RumbleJoystick(open_joys[size_t(state.selected_device)], amp, amp, 350);
        state.wheel_status = "Sent 350 ms rumble test pulse.";
      } else {
        state.wheel_status = "Connect a controller or wheel to test.";
      }
    } else if (id == "wheel:dz_down") {
      state.wheel_cfg.steer.deadzone_in = std::max(0.0f, state.wheel_cfg.steer.deadzone_in - 0.01f);
    } else if (id == "wheel:dz_up") {
      state.wheel_cfg.steer.deadzone_in = std::min(0.30f, state.wheel_cfg.steer.deadzone_in + 0.01f);
    } else if (id == "wheel:save") {
      std::string err;
      if (launcher::save_wheel_settings(state.paths.settings_file, state.wheel_cfg, &err)) {
        record_sync_mtimes();
        state.wheel_status = "Saved settings to " + state.paths.settings_file.filename().string();
      } else {
        state.wheel_status = err;
      }
    } else if (id == "upd:ch:stable") {
      state.update_channel = "stable";
    } else if (id == "upd:ch:preview") {
      state.update_channel = "preview";
    } else if (id == "upd:channel") {
      state.update_channel = (state.update_channel == "stable") ? "preview" : "stable";
    } else if (id == "upd:check") {
#ifdef _WIN32
      constexpr const char* kPlatformSelector = "windows";
#elif defined(__APPLE__)
      constexpr const char* kPlatformSelector = "macos";
#else
      constexpr const char* kPlatformSelector = "linux";
#endif
      if (updater_async.start_check(state.current_version, state.update_channel, kPlatformSelector)) {
        state.update_checking = true;
        state.update_status = "Checking GitHub Releases...";
        state.banner_notice = state.update_status;
      } else {
        state.update_status = "An update operation is already running.";
        state.banner_notice = state.update_status;
      }
    } else if (id == "upd:stage") {
      if (!state.available_update) {
        state.update_status = "No update selected. Check for updates first.";
        state.banner_notice = state.update_status;
      } else {
#ifdef _WIN32
        const uint32_t self_pid = uint32_t(GetCurrentProcessId());
#else
        const uint32_t self_pid = uint32_t(getpid());
#endif
        if (updater_async.start_stage(*state.available_update, state.paths.launcher_dir, self_pid, exe_path)) {
          state.update_staging = true;
          state.update_status = "Downloading and verifying update...";
          state.banner_notice = state.update_status;
        } else {
          state.update_status = "An update operation is already running.";
          state.banner_notice = state.update_status;
        }
      }
    } else if (id == "upd:apply") {
      if (state.staged_apply_script.empty()) {
        state.update_status = "Stage and verify an update before applying.";
        state.banner_notice = state.update_status;
      } else {
        std::string aerr;
        if (launcher::launch_staged_update_script(state.staged_apply_script, &aerr)) {
          state.update_status = "Applying staged update and restarting launcher...";
          state.banner_notice = state.update_status;
          quit_for_update = true;
        } else {
          state.update_status = "Could not start staged update: " + aerr;
          state.banner_notice = state.update_status;
        }
      }
    } else if (id == "sync:play") {
      state.sync_include_play = !state.sync_include_play;
    } else if (id == "sync:dlc") {
      state.sync_include_dlc = !state.sync_include_dlc;
    } else if (id == "sync:mods") {
      state.sync_include_mods = !state.sync_include_mods;
    } else if (id == "sync:radio") {
      state.sync_include_radio = !state.sync_include_radio;
    } else if (id == "sync:toggle") {
      if (wifi_server.running()) {
        wifi_server.stop();
        state.sync_active = false;
      } else {
        const auto apk_path = launcher::find_android_apk(state.paths);
        state.sync_manifest = launcher::build_wifi_sync_manifest(
            state.paths, state.sync_include_play, state.sync_include_dlc, state.sync_include_mods,
            state.sync_include_radio, apk_path);
        if (wifi_server.start(state.sync_manifest)) {
          state.sync_active = true;
          state.sync_port = wifi_server.port();
          state.sync_qr = launcher::generate_qr_matrix(wifi_server.download_url(state.sync_lan_ip));
        } else {
          state.banner_notice = "Could not bind Wi-Fi Sync server socket.";
        }
      }
    }
  };

  auto current_pixel_scale = [&]() -> std::pair<float, float> {
    int win_w = int(width), win_h = int(height);
    int px_w = int(width), px_h = int(height);
    SDL_GetWindowSize(window, &win_w, &win_h);
    SDL_GetWindowSizeInPixels(window, &px_w, &px_h);
    const float sx = win_w > 0 ? float(px_w) / float(win_w) : 1.0f;
    const float sy = win_h > 0 ? float(px_h) / float(win_h) : 1.0f;
    return {sx, sy};
  };

  auto add_pinyon_source_path = [&](const std::filesystem::path& p) {
    extra_pinyon_roots.push_back(p);
    state.pinyon_sources = launcher::scan_pinyon_save_sources(extra_pinyon_roots);
    std::error_code ec;
    const auto want = std::filesystem::weakly_canonical(p, ec);
    for (int i = 0; i < int(state.pinyon_sources.size()); ++i) {
      const auto cand = std::filesystem::weakly_canonical(state.pinyon_sources[size_t(i)].path, ec);
      if (cand == want || state.pinyon_sources[size_t(i)].path == p) {
        state.selected_pinyon_source = i;
        break;
      }
    }
    state.active_tab = launcher::LauncherTab::kSaves;
    if (state.selected_pinyon_source >= 0 && size_t(state.selected_pinyon_source) < state.pinyon_sources.size()) {
      const auto& s = state.pinyon_sources[size_t(state.selected_pinyon_source)];
      state.saves_status = s.importable ? ("Ready to import: " + s.label) : s.detail;
    } else {
      state.saves_status = "No PinyonShift save export found at " + p.filename().string();
    }
    state.banner_notice = state.saves_status;
  };

  float user_zoom = 1.0f;
  bool running = true;
  bool window_focused = true;
  bool window_minimized = false;
  bool window_occluded = false;
  bool dirty = true;
  bool atlas_synced = false;
  size_t last_setup_logs = 0;
  float last_setup_frac = -1.0f;
  std::string last_setup_stage;
  float last_content_frac = -1.0f;
  std::string last_content_stage;
  size_t last_sync_activity_count = 0;
  float last_live_steer = 0.0f;
  float last_live_throttle = 0.0f;
  float last_live_brake = 0.0f;
  float last_live_clutch = 0.0f;
  float last_live_handbrake = 0.0f;
  int last_live_gear = 0;
  std::string last_radio_live_status;

  auto process_event = [&](const SDL_Event& e, float scale_x, float scale_y) {
    if (e.type == SDL_EVENT_QUIT) {
      if (state.focused_id == "setup:state_path" || state.focused_id == "setup:companion_path") {
        launcher::commit_dirty_setup_fields(state);
      }
      running = false;
    } else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
      window_focused = true;
      window_minimized = false;
      window_occluded = false;
      renderer.set_window_focused(true);
      sync_external_settings_if_changed();
      dirty = true;
    } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      window_focused = false;
      renderer.set_window_focused(false);
      state.hovered_id.clear();
      state.pressed_id.clear();
      dirty = true;
    } else if (e.type == SDL_EVENT_WINDOW_MINIMIZED) {
      window_minimized = true;
      window_focused = false;
      renderer.set_window_focused(false);
    } else if (e.type == SDL_EVENT_WINDOW_OCCLUDED) {
      window_occluded = true;
    } else if (e.type == SDL_EVENT_WINDOW_RESTORED || e.type == SDL_EVENT_WINDOW_EXPOSED) {
      window_minimized = false;
      window_occluded = false;
      dirty = true;
    } else if (e.type == SDL_EVENT_WINDOW_RESIZED || e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
               e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
      dirty = true;
    } else if (e.type == SDL_EVENT_TEXT_INPUT) {
      if (std::string* field = active_text_field(); field && e.text.text) {
        for (const char* p = e.text.text; *p; ++p) {
          if (*p != '\r' && *p != '\n') field->push_back(*p);
        }
        dirty = true;
      }
    } else if (e.type == SDL_EVENT_KEY_DOWN) {
      const bool shift = (e.key.mod & SDL_KMOD_SHIFT) != 0;
      const bool ctrl = (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
      std::string* editing_field = active_text_field();
      if (ctrl && (e.key.key == SDLK_EQUALS || e.key.key == SDLK_PLUS || e.key.key == SDLK_KP_PLUS)) {
        user_zoom = std::clamp(user_zoom + 0.15f, 0.75f, 2.0f);
        state.banner_notice = "UI zoom: " + std::to_string(int(std::lround(user_zoom * 100.0f))) + "%";
      } else if (ctrl && (e.key.key == SDLK_MINUS || e.key.key == SDLK_KP_MINUS)) {
        user_zoom = std::clamp(user_zoom - 0.15f, 0.75f, 2.0f);
        state.banner_notice = "UI zoom: " + std::to_string(int(std::lround(user_zoom * 100.0f))) + "%";
      } else if (ctrl && (e.key.key == SDLK_0 || e.key.key == SDLK_KP_0)) {
        user_zoom = 1.0f;
        state.banner_notice = "UI zoom reset (100%).";
      } else if (ctrl && e.key.key == SDLK_V && state.active_tab == launcher::LauncherTab::kSetup) {
        if (char* clip = SDL_GetClipboardText()) {
          const std::string pasted = clean_pasted_path(clip);
          SDL_free(clip);
          if (!pasted.empty()) {
            if (state.focused_id == "setup:state_path") apply_state_root(pasted);
            else if (state.focused_id == "setup:companion_path")
              apply_companion_path(pasted);
            else if (state.focused_id == "setup:save_path") apply_save_import_path(pasted);
            else apply_disc_source(pasted);
          }
        }
      } else if (ctrl && e.key.key == SDLK_V && editing_field && state.active_tab != launcher::LauncherTab::kSetup) {
        if (char* clip = SDL_GetClipboardText()) {
          for (const char* p = clip; *p; ++p) {
            if (*p != '\r' && *p != '\n') editing_field->push_back(*p);
          }
          SDL_free(clip);
        }
      } else if (editing_field) {
        if (e.key.key == SDLK_ESCAPE) {
          state.focused_id.clear();
        } else if (e.key.key == SDLK_BACKSPACE) {
          if (ctrl) editing_field->clear();
          else pop_utf8_char(*editing_field);
        } else if (e.key.key == SDLK_DELETE) {
          editing_field->clear();
        } else if (e.key.key == SDLK_RETURN) {
          if (state.focused_id == "saves:new_tag") {
            handle_click("saves:new");
          } else if (state.focused_id == "radio:station_name") {
            state.radio_status = state.radio_cfg.custom_station_name.empty()
                                     ? "Station display name cleared (using stock name)."
                                     : ("Station display name set to '" + state.radio_cfg.custom_station_name + "'.");
          } else if (state.focused_id == "setup:state_path") {
            apply_state_root(state.state_path_input);
          } else if (state.focused_id == "setup:companion_path") {
            apply_companion_path(state.companion_path_input);
          } else if (state.focused_id == "setup:save_path") {
            apply_save_import_path(state.save_import_path);
          } else {
            apply_disc_source(state.disc_path_input);
          }
          state.focused_id.clear();
        } else if (e.key.key == SDLK_TAB) {
          if (state.focused_id == "setup:state_path" || state.focused_id == "setup:companion_path") {
            launcher::commit_dirty_setup_fields(state);
          }
          cycle_focus(state, hitboxes, shift ? -1 : 1);
        }
      } else if (e.key.key == SDLK_ESCAPE) {
        if (!state.wheel_bind_target.empty()) {
          state.wheel_bind_target.clear();
          state.wheel_status = "Input binding cancelled.";
        } else if (!state.pending_delete_profile.empty()) {
          state.pending_delete_profile.clear();
          state.saves_status = "Profile deletion cancelled.";
        } else if (!state.focused_id.empty()) {
          state.focused_id.clear();
        } else {
          running = false;
        }
      } else if (e.key.key >= SDLK_1 && e.key.key <= SDLK_9) {
        const int idx = int(e.key.key - SDLK_1);
        if (idx < int(launcher::LauncherTab::kCount)) {
          state.active_tab = launcher::LauncherTab(idx);
          state.focused_id.clear();
          state.pending_delete_profile.clear();
          state.wheel_bind_target.clear();
        }
      } else if (e.key.key == SDLK_TAB) {
        if (ctrl) {
          const int n = int(launcher::LauncherTab::kCount);
          state.active_tab = launcher::LauncherTab((int(state.active_tab) + (shift ? n - 1 : 1)) % n);
          state.focused_id.clear();
          state.pending_delete_profile.clear();
          state.wheel_bind_target.clear();
        } else {
          cycle_focus(state, hitboxes, shift ? -1 : 1);
        }
      } else if (e.key.key == SDLK_UP) {
        if (state.active_tab == launcher::LauncherTab::kSaves && !state.save_profiles.empty()) {
          const int next_sel = std::max(0, state.selected_save_profile - 1);
          if (next_sel != state.selected_save_profile) state.pending_delete_profile.clear();
          state.selected_save_profile = next_sel;
        } else if (state.active_tab == launcher::LauncherTab::kMods && !state.mods.empty()) {
          state.selected_mod = std::max(0, state.selected_mod - 1);
        } else if (state.active_tab == launcher::LauncherTab::kWheel && !state.devices.empty()) {
          const int next_dev = std::max(0, state.selected_device - 1);
          if (next_dev != state.selected_device) state.wheel_bind_target.clear();
          state.selected_device = next_dev;
        } else {
          const int n = int(launcher::LauncherTab::kCount);
          state.active_tab = launcher::LauncherTab((int(state.active_tab) + n - 1) % n);
          state.pending_delete_profile.clear();
          state.wheel_bind_target.clear();
        }
      } else if (e.key.key == SDLK_DOWN) {
        if (state.active_tab == launcher::LauncherTab::kSaves && !state.save_profiles.empty()) {
          const int next_sel = std::min(int(state.save_profiles.size()) - 1, state.selected_save_profile + 1);
          if (next_sel != state.selected_save_profile) state.pending_delete_profile.clear();
          state.selected_save_profile = next_sel;
        } else if (state.active_tab == launcher::LauncherTab::kMods && !state.mods.empty()) {
          state.selected_mod = std::min(int(state.mods.size()) - 1, state.selected_mod + 1);
        } else if (state.active_tab == launcher::LauncherTab::kWheel && !state.devices.empty()) {
          const int next_dev = std::min(int(state.devices.size()) - 1, state.selected_device + 1);
          if (next_dev != state.selected_device) state.wheel_bind_target.clear();
          state.selected_device = next_dev;
        } else {
          const int n = int(launcher::LauncherTab::kCount);
          state.active_tab = launcher::LauncherTab((int(state.active_tab) + 1) % n);
          state.pending_delete_profile.clear();
          state.wheel_bind_target.clear();
        }
      } else if (e.key.key == SDLK_PAGEUP) {
        scroll_active_tab(state, 3);
      } else if (e.key.key == SDLK_PAGEDOWN) {
        scroll_active_tab(state, -3);
      } else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_SPACE) {
        if (!state.focused_id.empty()) {
          handle_click(state.focused_id);
        } else if (e.key.key == SDLK_RETURN && state.active_tab == launcher::LauncherTab::kPlay) {
          launch_carview(state, state.banner_notice);
        }
      }
      dirty = true;
    } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
      state.mouse_x = e.motion.x * scale_x;
      state.mouse_y = e.motion.y * scale_y;
      std::string next_hover;
      for (const auto& hb : hitboxes) {
        if (hb.contains(state.mouse_x, state.mouse_y)) next_hover = hb.id;
      }
      if (next_hover != state.hovered_id) {
        state.hovered_id = std::move(next_hover);
        dirty = true;
      }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
      const float px = e.button.x * scale_x;
      const float py = e.button.y * scale_y;
      const std::string prev_focus = state.focused_id;
      state.pressed_id.clear();
      bool hit_any = false;
      for (const auto& hb : hitboxes) {
        if (hb.contains(px, py)) {
          state.pressed_id = hb.id;
          state.focused_id = hb.id;
          hit_any = true;
          break;
        }
      }
      if (!hit_any) state.focused_id.clear();
      if ((prev_focus == "setup:state_path" && state.focused_id != "setup:state_path") ||
          (prev_focus == "setup:companion_path" && state.focused_id != "setup:companion_path")) {
        launcher::commit_dirty_setup_fields(state);
      }
      dirty = true;
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
      const float px = e.button.x * scale_x;
      const float py = e.button.y * scale_y;
      const std::string pressed = state.pressed_id;
      state.pressed_id.clear();
      if (!pressed.empty()) {
        for (const auto& hb : hitboxes) {
          if (hb.id == pressed && hb.contains(px, py)) {
            handle_click(hb.id);
            break;
          }
        }
      }
      dirty = true;
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      if (e.wheel.y > 0.0f) scroll_active_tab(state, 2);
      else if (e.wheel.y < 0.0f) scroll_active_tab(state, -2);
      dirty = true;
    } else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
      const std::filesystem::path dropped(e.drop.data);
      std::error_code drop_ec;
      const bool is_file = std::filesystem::is_regular_file(dropped, drop_ec);
      if (state.active_tab == launcher::LauncherTab::kSaves) {
        add_pinyon_source_path(dropped);
      } else if (is_file && launcher::is_stfs_package_file(dropped)) {
        start_content_import({dropped});
      } else if (is_file && launcher::is_iso_image_path(dropped)) {
        apply_disc_source(dropped);
      } else if (state.active_tab == launcher::LauncherTab::kMods) {
        const auto mdir = launcher::active_mods_dir(state);
        launcher::install_mod_source(dropped, mdir, state.banner_notice);
        state.mods = launcher::scan_mods(mdir);
        state.save_iso = launcher::evaluate_save_isolation(state.mods);
      } else if (state.active_tab == launcher::LauncherTab::kDlc) {
        start_content_import({dropped});
      } else if (state.active_tab == launcher::LauncherTab::kRadio) {
        if (dropped.extension() == ".png" || dropped.extension() == ".PNG") {
          state.radio_cfg.logo_png_path = dropped;
          state.radio_logo_check = launcher::validate_station_logo_png(dropped);
        } else {
          state.radio_cfg.music_folder = dropped;
          state.radio_tracks = launcher::scan_radio_music_folder(dropped);
        }
      } else {
        apply_disc_source(dropped);
      }
      dirty = true;
    } else if (e.type == SDL_EVENT_JOYSTICK_ADDED || e.type == SDL_EVENT_JOYSTICK_REMOVED) {
      rescan_joys();
      state.wheel_bind_target.clear();
      if (state.selected_device >= int(open_joys.size())) {
        state.selected_device = std::max(0, int(open_joys.size()) - 1);
      }
      dirty = true;
    }
  };

  while (running && !quit_for_update) {
    const auto [scale_x, scale_y] = current_pixel_scale();
    const bool backgrounded = window_minimized || window_occluded;
    const bool live_wheel_poll = (state.active_tab == launcher::LauncherTab::kWheel && !open_joys.empty());
    const bool active_anim = state.setup_progress.running || state.content_install.running || state.radio_building ||
                             state.update_checking || state.update_staging || live_wheel_poll;

    SDL_Event e;
    if (dirty && !backgrounded) {
      while (SDL_PollEvent(&e)) process_event(e, scale_x, scale_y);
    } else {
      const int wait_ms = backgrounded ? 100 : (active_anim ? 16 : 100);
      if (SDL_WaitEventTimeout(&e, wait_ms)) {
        process_event(e, scale_x, scale_y);
        while (SDL_PollEvent(&e)) process_event(e, scale_x, scale_y);
      }
    }

    sync_text_input();

    // Drain native OS file/folder picker callbacks safely on the main thread
    std::vector<PendingDialogResult> dialog_results;
    {
      std::lock_guard<std::mutex> lk(dialog_queue.mu);
      dialog_results.swap(dialog_queue.items);
    }
    if (!dialog_results.empty()) dirty = true;
    for (const auto& dr : dialog_results) {
      if (!dr.error.empty()) {
        state.banner_notice = "File picker unavailable (" + dr.error + ") - drag and drop or paste path (Ctrl+V).";
        continue;
      }
      if (dr.cancelled || dr.paths.empty()) continue;
      if (dr.kind == DialogKind::kBrowseIso || dr.kind == DialogKind::kBrowseFolder) {
        apply_disc_source(dr.paths.front());
      } else if (dr.kind == DialogKind::kScanLibrary) {
        const auto rep = state.game_library.discover_in_folder(dr.paths.front());
        state.game_library.refresh_profile_import_statuses(state.paths, state.save_profiles);
        if (!state.paths.data_root.empty()) {
          (void)state.game_library.save(state.paths.data_root / "games_library.ini");
        }
        launcher::sync_ui_state_for_active_game(state);
        state.banner_notice = rep.summary;
      } else if (dr.kind == DialogKind::kBrowseStateRoot) {
        apply_state_root(dr.paths.front());
      } else if (dr.kind == DialogKind::kBrowseCompanionFile || dr.kind == DialogKind::kBrowseCompanionFolder) {
        apply_companion_path(dr.paths.front());
      } else if (dr.kind == DialogKind::kBrowseSaveFile || dr.kind == DialogKind::kBrowseSaveFolder) {
        apply_save_import_path(dr.paths.front());
      } else if (dr.kind == DialogKind::kBrowsePinyonFolder || dr.kind == DialogKind::kBrowsePinyonZip) {
        add_pinyon_source_path(dr.paths.front());
      } else if (dr.kind == DialogKind::kImportStfs || dr.kind == DialogKind::kImportContentFolder) {
        start_content_import(dr.paths);
      } else if (dr.kind == DialogKind::kInstallModZip || dr.kind == DialogKind::kInstallModFolder) {
        const auto mdir = launcher::active_mods_dir(state);
        for (const auto& mp : dr.paths) {
          launcher::install_mod_source(mp, mdir, state.banner_notice);
        }
        state.mods = launcher::scan_mods(mdir);
        state.save_iso = launcher::evaluate_save_isolation(state.mods);
        state.active_tab = launcher::LauncherTab::kMods;
      } else if (dr.kind == DialogKind::kBrowseRadioMusic) {
        state.radio_cfg.music_folder = dr.paths.front();
        state.radio_tracks = launcher::scan_radio_music_folder(dr.paths.front());
        state.radio_status = std::to_string(state.radio_tracks.size()) + " audio track(s) found.";
        state.banner_notice = state.radio_status;
      } else if (dr.kind == DialogKind::kBrowseRadioLogo) {
        state.radio_cfg.logo_png_path = dr.paths.front();
        state.radio_logo_check = launcher::validate_station_logo_png(dr.paths.front());
        state.banner_notice = state.radio_logo_check.message;
      }
    }

    // Poll async setup runner, content STFS installer & Wi-Fi sync activity + live wheel axes
    const auto setup_snap = setup_runner.snapshot();
    if (setup_snap.running || was_setup_running) {
      state.setup_progress = setup_snap;
    }
    if (state.setup_progress.running || state.setup_progress.log_lines.size() != last_setup_logs ||
        state.setup_progress.fraction != last_setup_frac || state.setup_progress.stage_label != last_setup_stage) {
      last_setup_logs = state.setup_progress.log_lines.size();
      last_setup_frac = state.setup_progress.fraction;
      last_setup_stage = state.setup_progress.stage_label;
      dirty = true;
    }
    if (was_setup_running && !setup_snap.running && setup_snap.finished) {
      if (setup_snap.success) {
        launcher::read_play_config(state.paths.play_dir, state.play_cfg);
        if (!state.play_cfg.game_root.empty()) {
          state.game_library.configure_source("fh1", state.play_cfg.game_root);
          if (!state.paths.data_root.empty()) {
            (void)state.game_library.save(state.paths.data_root / "games_library.ini");
          }
        }
        state.content_status = launcher::scan_game_content_status(state.game_library.active_entry(), state.paths);
        state.banner_notice = "Setup complete.";
      } else if (!setup_snap.error_text.empty()) {
        state.banner_notice = setup_snap.error_text;
      }
      dirty = true;
    }
    was_setup_running = setup_snap.running;

    state.content_install = content_runner.snapshot();
    if (state.content_install.running || state.content_install.fraction != last_content_frac ||
        state.content_install.status_label != last_content_stage) {
      last_content_frac = state.content_install.fraction;
      last_content_stage = state.content_install.status_label;
      dirty = true;
    }
    if (was_content_running && !state.content_install.running && state.content_install.finished) {
      state.content_status = launcher::scan_game_content_status(state.game_library.active_entry(), state.paths);
      if (!state.content_install.summary.empty()) state.banner_notice = state.content_install.summary;
      dirty = true;
    }
    was_content_running = state.content_install.running;

    if (wifi_server.running()) {
      auto act = wifi_server.recent_activity();
      if (act.size() != last_sync_activity_count) {
        last_sync_activity_count = act.size();
        state.sync_activity = std::move(act);
        dirty = true;
      }
    }

    // Poll async radio transcoding worker
    {
      bool radio_running = false;
      std::string radio_live;
      std::optional<launcher::RadioBuildResult> radio_done;
      radio_async.poll(radio_running, radio_live, radio_done);
      if (radio_running != state.radio_building) {
        state.radio_building = radio_running;
        dirty = true;
      }
      if (radio_running && !radio_live.empty() && radio_live != last_radio_live_status) {
        last_radio_live_status = radio_live;
        state.radio_status = radio_live;
        dirty = true;
      }
      if (radio_done) {
        state.radio_building = false;
        last_radio_live_status.clear();
        state.radio_status = radio_done->message;
        state.banner_notice = radio_done->message;
        if (radio_done->ok) {
          state.mods = launcher::scan_mods(state.paths.mods_dir);
          state.save_iso = launcher::evaluate_save_isolation(state.mods);
        }
        dirty = true;
      }
    }

    // Poll async GitHub updater worker (check & stage)
    {
      bool upd_checking = false;
      bool upd_staging = false;
      std::optional<launcher::UpdateCheckResult> check_done;
      std::optional<launcher::StagedUpdateApplyResult> stage_done;
      updater_async.poll(upd_checking, upd_staging, check_done, stage_done);
      if (upd_checking != state.update_checking || upd_staging != state.update_staging) {
        state.update_checking = upd_checking;
        state.update_staging = upd_staging;
        dirty = true;
      }
      if (check_done) {
        state.update_checking = false;
        state.available_update = check_done->update;
        state.staged_apply_script.clear();
        state.staged_file_count = 0;
        state.update_status = check_done->status;
        state.banner_notice = check_done->status;
        dirty = true;
      }
      if (stage_done) {
        state.update_staging = false;
        if (stage_done->ok) {
          state.staged_apply_script = stage_done->apply_script_path;
          state.staged_file_count = int(stage_done->plan.moves.size());
        } else {
          state.staged_apply_script.clear();
          state.staged_file_count = 0;
        }
        state.update_status = stage_done->status;
        state.banner_notice = stage_done->status;
        dirty = true;
      }
    }

    if (live_wheel_poll && state.selected_device >= 0 && size_t(state.selected_device) < open_joys.size()) {
      SDL_Joystick* j = open_joys[size_t(state.selected_device)];
      const int num_axes = SDL_GetNumJoystickAxes(j);
      const int num_btns = SDL_GetNumJoystickButtons(j);

      // Interactive axis / H-shifter button capture (supports Axis 0 and all axes/buttons)
      if (!state.wheel_bind_target.empty()) {
        if (state.wheel_bind_target.rfind("gear:", 0) == 0) {
          const int g = std::atoi(state.wheel_bind_target.c_str() + 5);
          static constexpr const char* kGearNames[7] = {"Reverse", "1st", "2nd", "3rd", "4th", "5th", "6th"};
          for (int b = 0; b < num_btns; ++b) {
            const bool down = SDL_GetJoystickButton(j, b);
            const bool was_down = (size_t(b) < wheel_bind_baseline_btns.size()) ? wheel_bind_baseline_btns[size_t(b)] : false;
            if (down && !was_down && g >= 0 && g < 7) {
              state.wheel_cfg.h_shifter_gears[g] = b;
              state.wheel_bind_target.clear();
              state.wheel_status = std::string("Bound ") + kGearNames[g] + " gear to Button " + std::to_string(b) + ".";
              dirty = true;
              break;
            }
            if (!down && size_t(b) < wheel_bind_baseline_btns.size()) {
              wheel_bind_baseline_btns[size_t(b)] = false;
            }
          }
        } else {
          int best_axis = -1;
          float best_delta = 0.35f;
          for (int a = 0; a < num_axes; ++a) {
            const float cur = float(SDL_GetJoystickAxis(j, a)) / 32767.0f;
            const float base = (size_t(a) < wheel_bind_baseline_axes.size()) ? wheel_bind_baseline_axes[size_t(a)] : 0.0f;
            const float delta = std::fabs(cur - base);
            if (delta > best_delta) {
              best_delta = delta;
              best_axis = a;
            }
          }
          if (best_axis >= 0) {
            launcher::WheelAxisBinding* target_binding = nullptr;
            if (state.wheel_bind_target == "steer") target_binding = &state.wheel_cfg.steer;
            else if (state.wheel_bind_target == "throttle") target_binding = &state.wheel_cfg.throttle;
            else if (state.wheel_bind_target == "brake") target_binding = &state.wheel_cfg.brake;
            else if (state.wheel_bind_target == "clutch") target_binding = &state.wheel_cfg.clutch;
            else if (state.wheel_bind_target == "handbrake") target_binding = &state.wheel_cfg.handbrake;
            if (target_binding) {
              target_binding->axis_index = best_axis;
              if (size_t(state.selected_device) < state.devices.size()) {
                target_binding->device_name = state.devices[size_t(state.selected_device)].name;
              }
              state.wheel_status = "Bound " + state.wheel_bind_target + " to Axis " + std::to_string(best_axis) + ".";
            }
            state.wheel_bind_target.clear();
            dirty = true;
          }
        }
      }

      auto read_steer = [&](const launcher::WheelAxisBinding& b, int fallback) {
        const int idx = b.axis_index >= 0 ? b.axis_index : fallback;
        if (idx < 0 || idx >= num_axes) return 0.0f;
        const float v = float(SDL_GetJoystickAxis(j, idx)) / 32767.0f;
        return b.inverted ? -v : v;
      };
      auto read_pedal = [&](const launcher::WheelAxisBinding& b, int fallback) {
        const int idx = b.axis_index >= 0 ? b.axis_index : fallback;
        if (idx < 0 || idx >= num_axes) return 0.0f;
        const float v = std::clamp((float(SDL_GetJoystickAxis(j, idx)) / 32767.0f + 1.0f) * 0.5f, 0.0f, 1.0f);
        return b.inverted ? (1.0f - v) : v;
      };
      state.live_steer = read_steer(state.wheel_cfg.steer, 0);
      state.live_throttle = read_pedal(state.wheel_cfg.throttle, 1);
      state.live_brake = read_pedal(state.wheel_cfg.brake, 2);
      state.live_clutch = read_pedal(state.wheel_cfg.clutch, 3);
      state.live_handbrake = read_pedal(state.wheel_cfg.handbrake, 4);

      int detected_gear = 0;
      for (int g = 0; g < 7; ++g) {
        const int btn = state.wheel_cfg.h_shifter_gears[g];
        if (btn >= 0 && btn < num_btns && SDL_GetJoystickButton(j, btn)) {
          detected_gear = (g == 0) ? -1 : g;
          break;
        }
      }
      state.live_gear = detected_gear;

      if (std::fabs(state.live_steer - last_live_steer) > 0.004f ||
          std::fabs(state.live_throttle - last_live_throttle) > 0.004f ||
          std::fabs(state.live_brake - last_live_brake) > 0.004f ||
          std::fabs(state.live_clutch - last_live_clutch) > 0.004f ||
          std::fabs(state.live_handbrake - last_live_handbrake) > 0.004f ||
          state.live_gear != last_live_gear) {
        last_live_steer = state.live_steer;
        last_live_throttle = state.live_throttle;
        last_live_brake = state.live_brake;
        last_live_clutch = state.live_clutch;
        last_live_handbrake = state.live_handbrake;
        last_live_gear = state.live_gear;
        dirty = true;
      }
    }

    // Skip rendering completely while minimized/occluded or clean so MoltenVK / DXGI never blocks while backgrounded.
    if (window_minimized || window_occluded || !dirty) {
      continue;
    }

    int win_w = int(width), win_h = int(height);
    int px_w = int(width), px_h = int(height);
    SDL_GetWindowSize(window, &win_w, &win_h);
    SDL_GetWindowSizeInPixels(window, &px_w, &px_h);
    if (px_w <= 0 || px_h <= 0) continue;

    const float pixel_density = win_w > 0 ? float(px_w) / float(win_w) : 1.0f;
    const float display_scale = std::max(1.0f, SDL_GetWindowDisplayScale(window));
    const float size_scale = std::min(float(px_w) / 1920.0f, float(px_h) / 1080.0f);
    const float dpi = std::clamp(std::max({pixel_density, display_scale, size_scale}) * user_zoom, 0.75f, 3.0f);
    launcher::build_launcher_ui(ui_list, state, float(px_w), float(px_h), hitboxes, dpi);
    upload_launcher_ui_atlas(renderer, !atlas_synced);
    atlas_synced = true;
    renderer.set_ui(ui_list.items());
    std::string ferr;
    if (!renderer.draw_frame(carview::FrameConstants{}, ferr)) break;
    dirty = false;
  }

  ui_audio.shutdown();
  setup_runner.cancel();
  content_runner.cancel();
  wifi_server.stop();
  radio_async.join();
  updater_async.join();
  for (SDL_Joystick* j : open_joys) SDL_CloseJoystick(j);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
