// Shared title-agnostic Anark UI4 screen/modal stack, single-footer arbitration,
// and real-work-driven loading transition helpers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace carview {

enum class Ui4LayerKind : uint8_t {
  kHud = 0,
  kScreen = 1,
  kModal = 2,
  kLoading = 3,
  kOverlay = 4,
};

struct Ui4ScreenLayer {
  std::string id;
  Ui4LayerKind kind = Ui4LayerKind::kScreen;
  bool blocks_input = true;
  bool owns_footer = true;
  bool suppresses_footer_below = false;
  bool work_ready = true;
  double elapsed_s = 0.0;
  double min_display_s = 0.0;
};

class Ui4ScreenStack {
 public:
  void clear();
  void push(Ui4ScreenLayer layer);
  bool pop();
  bool pop_id(std::string_view id);

  bool empty() const { return layers_.empty(); }
  size_t size() const { return layers_.size(); }
  const Ui4ScreenLayer* top() const;
  Ui4ScreenLayer* find(std::string_view id);
  const Ui4ScreenLayer* find(std::string_view id) const;

  // Input arbitration: topmost layer with blocks_input == true (or nullptr if none).
  const Ui4ScreenLayer* input_owner() const;
  bool is_input_blocked() const { return input_owner() != nullptr; }

  // Single-footer arbitration: only the topmost footer-owning layer renders BUTTON_BAR_SCENE.
  // Any layer below a layer with suppresses_footer_below == true is suppressed.
  const Ui4ScreenLayer* footer_owner() const;
  bool should_draw_footer(std::string_view layer_id) const;

  // Real-work-driven loading layer control: updates work_ready and pops completed loading
  // layers once work_ready && elapsed_s >= min_display_s.
  void set_layer_work_ready(std::string_view id, bool ready);
  std::vector<std::string> advance(double dt_s);
  bool has_active_loading() const;

 private:
  std::vector<Ui4ScreenLayer> layers_;
};

// Lightweight real-work-driven loading transition tracker (minimum display floor + work_ready).
struct Ui4WorkTransition {
  static constexpr double kDefaultMinDisplaySec = 1.0;
  static constexpr uint32_t kMinFirstPaintFrames = 2u;

  bool active = false;
  bool work_executed = false;
  bool work_ready = false;
  uint32_t frames_presented = 0u;
  double elapsed_s = 0.0;
  double min_display_s = kDefaultMinDisplaySec;

  void begin(double min_floor_s = kDefaultMinDisplaySec);
  void reset();
  void mark_work_done();
  bool ready_for_work() const { return active && !work_executed && frames_presented >= kMinFirstPaintFrames; }
  bool step(double dt_s);
};

}  // namespace carview
