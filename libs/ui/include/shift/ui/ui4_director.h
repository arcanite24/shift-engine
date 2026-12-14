#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/ui/anark_contracts.h"
#include "shift/ui/anark_evaluator.h"
#include "shift/ui/aspect_layout.h"
#include "shift/ui/backdrop_calibration.h"
#include "shift/ui/prompt_glyphs.h"
#include "shift/ui/respack_registry.h"

namespace shift::ui::v4 {

enum class DirectorLayer : uint8_t {
  kWorldHud = 0,
  kScreenBase = 1,
  kModalOverlay = 2,
  kToastLayer = 3,
  kLoadingCurtain = 4,
  kSystemPrompt = 5,
  kCount = 6,
};

enum class ScreenPhase : uint8_t {
  kIdle = 0,
  kIntro = 1,
  kActive = 2,
  kOutro = 3,
};

struct DirectorScreenSlot {
  DirectorLayer layer = DirectorLayer::kScreenBase;
  std::string screen_id;
  ScreenPhase phase = ScreenPhase::kIdle;
  float phase_elapsed_sec = 0.0f;
  float visible_elapsed_sec = 0.0f;
  float min_slide_sec = 0.0f;
  float transition_sec = 0.0f;
  bool visible = false;
  bool ready_to_dismiss = false;
  int saved_focus_index = 0;
  BackdropOverlayKind backdrop_kind = BackdropOverlayKind::kPause;
  bool use_backdrop_blur = false;
  AnarkSceneInstance instance;
  AnarkContractEngine contracts;
  AnarkBehaviorRunner behaviors;
};

struct PendingTransition {
  bool active = false;
  DirectorLayer layer = DirectorLayer::kScreenBase;
  std::string next_screen_id;
  std::shared_ptr<const AnarkSceneV4> next_asset;
  bool next_use_backdrop_blur = false;
  BackdropOverlayKind next_backdrop_kind = BackdropOverlayKind::kPause;
  bool restore_saved_focus = false;
  int restore_focus_index = 0;
};

// Persistent multi-layer Anark UI4 Scene Director & Transition Stack.
// Title-agnostic (Q015): works identically for FH2, FH1, FM3, FM4, and future Anark UI4 titles.
class Ui4SceneDirector {
 public:
  Ui4SceneDirector() = default;

  void set_title_id(std::string title_id);
  void set_viewport(float width, float height, float safe_zone = 0.0f, float hud_scale = 1.0f, bool lock_16_9 = false);
  void set_hdr_paper_white_nits(float nits);

  ResPackRegistry& respack() { return respack_; }
  UiShowScreensRegistry& show_screens() { return show_screens_; }
  Ui4AudioConfig& audio_config() { return audio_config_; }
  PromptGlyphMapper& prompt_glyphs() { return prompt_glyphs_; }
  const AspectLayout& aspect_layout() const { return aspect_; }

  // Mounts a persistent scene immediately (playing INTRO if present).
  bool mount_layer(DirectorLayer layer, std::string screen_id, std::shared_ptr<const AnarkSceneV4> asset,
                   bool use_backdrop_blur = false, BackdropOverlayKind backdrop_kind = BackdropOverlayKind::kPause);

  // Transitions `layer` cleanly via current OUTRO -> swap -> next INTRO.
  bool transition_layer(DirectorLayer layer, std::string next_screen_id, std::shared_ptr<const AnarkSceneV4> next_asset,
                        bool use_backdrop_blur = false,
                        BackdropOverlayKind backdrop_kind = BackdropOverlayKind::kPause);

  // Pushes a screen onto the navigation stack, preserving focus memory of the previous screen.
  bool push_screen(std::string screen_id, std::shared_ptr<const AnarkSceneV4> asset, bool use_backdrop_blur = false,
                   BackdropOverlayKind backdrop_kind = BackdropOverlayKind::kPause);

  // Pops back to the previous screen (playing OUTRO -> swap -> previous INTRO + restoring focus).
  bool pop_screen();
  size_t screen_stack_depth() const { return stack_.size(); }

  // Dismisses a layer (playing OUTRO if present, then hiding).
  void dismiss_layer(DirectorLayer layer, bool immediate = false);

  // Marks a loading curtain ready to finish once FLOAT_MIN_SECONDS_PER_SLIDE has elapsed.
  void set_loading_ready(bool ready);

  // Advances all active layers, transitions, contracts, behaviors, and audio queues.
  void tick(float dt_sec, const Ui4ViewModel* vm = nullptr);

  // Emits unified draw list across all active layers in Z-stack order.
  void emit_draw_list(const Ui4ViewModel* vm, Ui4DrawList& out) const;

  DirectorScreenSlot* layer_slot(DirectorLayer layer);
  const DirectorScreenSlot* layer_slot(DirectorLayer layer) const;
  std::vector<Ui4AudioEvent> drain_audio_events();

 private:
  struct StackFrame {
    std::string screen_id;
    std::shared_ptr<const AnarkSceneV4> asset;
    int saved_focus = 0;
    bool use_backdrop_blur = false;
    BackdropOverlayKind backdrop_kind = BackdropOverlayKind::kPause;
  };

  void activate_slot(DirectorScreenSlot& slot, std::string screen_id, std::shared_ptr<const AnarkSceneV4> asset,
                     bool use_backdrop_blur, BackdropOverlayKind backdrop_kind, bool restore_focus, int focus_idx);
  void begin_outro(DirectorScreenSlot& slot);
  void finish_transition_if_ready(DirectorLayer layer);

  std::string title_id_ = "shared";
  AspectLayout aspect_ = AspectLayout::compute(1280.0f, 720.0f);
  HdrUiCalibration hdr_cal_{};
  ResPackRegistry respack_;
  UiShowScreensRegistry show_screens_;
  Ui4AudioConfig audio_config_;
  PromptGlyphMapper prompt_glyphs_;
  std::array<DirectorScreenSlot, static_cast<size_t>(DirectorLayer::kCount)> slots_{};
  std::array<PendingTransition, static_cast<size_t>(DirectorLayer::kCount)> pending_{};
  std::vector<StackFrame> stack_;
  std::vector<Ui4AudioEvent> pending_audio_;
};

}  // namespace shift::ui::v4
