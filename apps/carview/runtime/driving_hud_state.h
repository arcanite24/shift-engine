#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

struct RadioHudDelays {
  double freeroam_s = 2.0;
  double race_s = 4.0;
};

RadioHudDelays read_radio_hud_delays(std::string_view system_xml);

struct RadioHudMetadata {
  std::string station;
  std::string track;
  std::string artist;
  bool off = false;
};

class DrivingRadioHudState {
 public:
  RadioHudMetadata track;
  RadioHudDelays delays;

  void load_delays(const shift::vfs::VirtualFileSystem& vfs);

  void update(std::string_view label, bool eligible, bool in_race, float dt_sec) {
    eligible_ = eligible;
    if (!eligible || label.empty()) return;
    if (label_ == label) {
      age_s_ += std::max(0.0f, dt_sec);
      return;
    }

    const auto station_end = label.find(" - ");
    RadioHudMetadata next;
    next.station = label.substr(0, station_end);
    next.off = next.station == "Radio Off";
    if (station_end != std::string_view::npos && !next.off) {
      const auto description = label.substr(station_end + 3);
      const auto artist_end = description.find(" - ");
      if (artist_end != std::string_view::npos) next.artist = description.substr(0, artist_end);
      next.track = description.substr(artist_end == std::string_view::npos ? 0 : artist_end + 3);
    }

    show_station_ = label_.empty() || track.station != next.station || track.off != next.off;
    delay_s_ = in_race ? delays.race_s : delays.freeroam_s;
    track = std::move(next);
    label_ = label;
    age_s_ = 0.0;
  }

  bool show_track() const { return !track.off && !track.track.empty() && age_s_ + 1e-5 >= delay_s_; }

  float alpha() const {
    if (!eligible_ || label_.empty()) return 0.0f;
    if (show_track()) return fade(delay_s_ + 3.5 - age_s_);
    return show_station_ ? fade((track.off || track.track.empty() ? 3.5 : delay_s_ + 0.45) - age_s_) : 0.0f;
  }

 private:
  static float fade(double remaining_s) { return float(std::clamp(remaining_s / 0.45, 0.0, 1.0)); }

  std::string label_;
  bool eligible_ = false;
  bool show_station_ = false;
  bool delays_loaded_ = false;
  double age_s_ = 0.0;
  double delay_s_ = 0.0;
};

}  // namespace carview
