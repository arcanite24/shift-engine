#include "ui_music_loader.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "audio/fm3_music_playlist.h"
#include "audio/fsb4.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xma_decode.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"

namespace audio {
namespace {

namespace fs = std::filesystem;

int find_fsb_subsound(const std::vector<FsbSample>& samples, std::string_view needle) {
  const std::string want = shift::core::lower_ascii(needle);
  for (size_t i = 0; i < samples.size(); ++i) {
    if (shift::core::lower_ascii(samples[i].name).find(want) != std::string::npos) return int(i);
  }
  return -1;
}

bool decode_xma_bytes_stereo(const std::vector<uint8_t>& raw, std::vector<float>& out_stereo_f32, int& out_rate) {
  std::vector<float> pcm;
  int ch = 0;
  int rate = 0;
  if (!decode_loose_xma_interleaved(raw, pcm, ch, rate, nullptr) || pcm.empty() || ch <= 0 || rate <= 0) return false;
  const size_t frames = pcm.size() / size_t(ch);
  if (frames == 0u) return false;
  out_rate = rate;
  if (ch == 2) {
    out_stereo_f32 = std::move(pcm);
    return true;
  }
  out_stereo_f32.resize(frames * 2u);
  if (ch == 1) {
    for (size_t i = 0; i < frames; ++i) {
      out_stereo_f32[i * 2u] = pcm[i];
      out_stereo_f32[i * 2u + 1u] = pcm[i];
    }
  } else {
    for (size_t i = 0; i < frames; ++i) {
      out_stereo_f32[i * 2u] = pcm[i * size_t(ch)];
      out_stereo_f32[i * 2u + 1u] = pcm[i * size_t(ch) + 1u];
    }
  }
  return true;
}

}  // namespace

bool resolve_ui_music_source(const fs::path& game_root, fs::path& out_source_path, std::array<int, 6>& out_subsounds) {
  out_source_path.clear();
  out_subsounds.fill(-1);
  if (game_root.empty()) return false;

  // 1. FH1 / FH2 retail UIInGame_Streams.fsb.
  const fs::path streams_fsb =
      cars::mods::resolve(game_root / "media" / "audio" / "UI" / "UIInGame" / "UIInGame_Streams.fsb");
  std::vector<FsbSample> samples;
  if (read_fsb4_file_headers(streams_fsb, samples, nullptr) && !samples.empty()) {
    out_source_path = streams_fsb;
    out_subsounds[1] = find_fsb_subsound(samples, "pressstart_music");
    out_subsounds[2] = find_fsb_subsound(samples, "multiplayer_autoshow_loop");
    out_subsounds[3] = find_fsb_subsound(samples, "01_loadingscreen_band");
    out_subsounds[4] = find_fsb_subsound(samples, "map_ambientbackgroundloop");
    out_subsounds[5] = find_fsb_subsound(samples, "cs_postrace_victory_cutscene");
    return true;
  }

  // 2. FM3 retail UI music playlists (InDefaultUIPlaylist.xml / InUIPlaylist2.xml) + Music/UI_*.xma.
  for (const char* pl_name : {"InDefaultUIPlaylist.xml", "InUIPlaylist2.xml"}) {
    const fs::path pl_path = cars::mods::resolve(game_root / "media" / "audio" / "Music" / pl_name);
    const std::string xml = io_read_text(pl_path);
    if (xml.empty()) continue;
    const auto songs = parse_fm3_playlist_xml(xml);
    size_t valid_count = 0u;
    for (const auto& s : songs) {
      if (io_exists(pl_path.parent_path() / fs::path(s.vfs_path).filename())) ++valid_count;
    }
    if (valid_count > 0u) {
      out_source_path = pl_path;
      for (size_t mode = 1u; mode < out_subsounds.size(); ++mode) {
        out_subsounds[mode] = int((mode - 1u) % songs.size());
      }
      return true;
    }
  }

  // 3. FM3 loose Music/UI_*.xma fallback when playlist XML is absent.
  const fs::path music_dir = game_root / "media" / "audio" / "Music";
  for (const auto& entry : io_list_dir(music_dir)) {
    const std::string fn = shift::core::lower_ascii(entry.filename().string());
    if (fn.rfind("ui_", 0) == 0u && shift::core::iends_with_ascii(fn, ".xma")) {
      out_source_path = entry;
      for (size_t mode = 1u; mode < out_subsounds.size(); ++mode) out_subsounds[mode] = 0;
      return true;
    }
  }

  // 4. UIInGame.fsb fallback (e.g. FM3 UIInGame bank when Music/ is not present).
  const fs::path ui_fsb = cars::mods::resolve(game_root / "media" / "audio" / "UI" / "UIInGame" / "UIInGame.fsb");
  samples.clear();
  if (read_fsb4_file_headers(ui_fsb, samples, nullptr) && !samples.empty()) {
    const int title_sub = find_fsb_subsound(samples, "music");
    const int loop_sub = find_fsb_subsound(samples, "loop");
    const int pick = (title_sub >= 0) ? title_sub : loop_sub;
    if (pick >= 0) {
      out_source_path = ui_fsb;
      for (size_t mode = 1u; mode < out_subsounds.size(); ++mode) out_subsounds[mode] = pick;
      return true;
    }
  }
  return false;
}

bool decode_ui_music_track(const fs::path& source_path, int sub, std::vector<float>& out_stereo_f32, int& out_rate,
                           const fs::path& ffmpeg) {
  if (source_path.empty() || sub < 0) return false;
  const std::string ext = shift::core::lower_ascii(source_path.extension().string());
  if (ext == ".fsb") {
    return decode_fsb_subsound_stereo(source_path, uint32_t(sub), out_stereo_f32, out_rate, ffmpeg, {}) &&
           !out_stereo_f32.empty();
  }
  if (ext == ".xml") {
    const auto songs = parse_fm3_playlist_xml(io_read_text(source_path));
    if (songs.empty()) return false;
    const size_t start = size_t(sub) % songs.size();
    for (size_t step = 0u; step < songs.size(); ++step) {
      const auto& s = songs[(start + step) % songs.size()];
      const fs::path xma_path = source_path.parent_path() / fs::path(s.vfs_path).filename();
      std::vector<uint8_t> raw;
      if (io_read_bytes(xma_path, raw) && decode_xma_bytes_stereo(raw, out_stereo_f32, out_rate)) return true;
    }
    return false;
  }
  if (ext == ".xma") {
    std::vector<uint8_t> raw;
    return io_read_bytes(source_path, raw) && decode_xma_bytes_stereo(raw, out_stereo_f32, out_rate);
  }
  return false;
}

}  // namespace audio
