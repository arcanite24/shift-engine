// Title-agnostic playtest session & bug-bookmark host for GameSession.
// Enables --record-session <dir> / SHIFT_RECORD_SESSION=<dir> with zero-hitch
// telemetry + hitch attribution, F11 / Back+RB bug screenshot + JSON repro,
// non-intrusive HUD REC/toast badge, and exit summary.json across all titles.
#pragma once

#include <cstdint>
#include <string>

#include "playtest_recorder.h"

namespace carview {

namespace ui {
class List;
}  // namespace ui

struct GameSession;

struct PlaytestFrameTimings {
  double elapsed_s = 0.0;
  double work_ms = 0.0;
  double paced_frame_ms = 0.0;
  double input_ms = 0.0;
  double sim_ms = 0.0;
  double stream_ms = 0.0;
  double audio_ms = 0.0;
  double hud_ms = 0.0;
  bool sim_paused = false;
  bool world_swapped = false;
};

class PlaytestSessionHost {
 public:
  void start(GameSession& s);
  bool active() const { return recorder_.active(); }

  void prepare_and_poll_bug_mark(GameSession& s, double elapsed_s, bool sim_paused);
  void append_hud_badge(ui::List& out_ui, uint32_t vw, uint32_t vh, double elapsed_s) const;
  void record_frame_and_capture(GameSession& s, const PlaytestFrameTimings& t);
  void finish();

 private:
  PlaytestFrameSample build_sample(const GameSession& s, double elapsed_s, bool sim_paused) const;
  static bool poll_bug_bookmark_chord();

  PlaytestRecorder recorder_;
  PlaytestFrameSample pending_sample_{};
  PlaytestFrameSample bug_sample_{};
  bool have_pending_sample_ = false;
  bool bug_chord_prev_ = false;
  bool bug_capture_waiting_ = false;
  int bug_capture_retries_ = 0;
  double prev_recorder_ms_ = 0.0;
  std::string banner_text_;
  double banner_until_s_ = 0.0;
};

}  // namespace carview
