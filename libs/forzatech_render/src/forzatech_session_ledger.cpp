// Playtest session missing/fallback ledger C ABI exports for shift_forzatech_render.
#include "forzatech_session_ledger.h"

#include <cstring>
#include <vector>

#include "shift/core/session_ledger.h"

namespace shift::forzatech_render {

void record_render_session_event(ShiftMissingCategory cat, std::string_view key, std::string_view detail) {
  auto& ledger = shift::core::render_session_ledger();
  if (!ledger.enabled()) return;
  ledger.record_in_context(static_cast<uint32_t>(cat), key, detail);
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_SESSION_API void shift_render_set_session_recording(ShiftRenderContext* ctx, uint8_t enabled) {
  if (!ctx) return;
  auto& ledger = shift::core::render_session_ledger();
  if (enabled != 0u && !ledger.enabled()) ledger.clear();
  ledger.set_enabled(enabled != 0u);
}

SHIFT_SESSION_API uint32_t shift_render_drain_missing_events(ShiftRenderContext* ctx, ShiftMissingEvent* out_events,
                                                             uint32_t max_events) {
  if (!ctx || !out_events || max_events == 0u) return 0u;
  std::vector<shift::core::SessionLedgerEntry> drained;
  const size_t n = shift::core::render_session_ledger().drain(drained, max_events);
  for (size_t i = 0; i < n; ++i) {
    const auto& src = drained[i];
    auto& dst = out_events[i];
    dst = {};
    dst.category = src.category;
    dst.count = src.count;
    dst.first_frame = src.first_frame;
    dst.last_frame = src.last_frame;
    dst.car_id = src.car_id;
    dst.world_pos[0] = src.world_pos[0];
    dst.world_pos[1] = src.world_pos[1];
    dst.world_pos[2] = src.world_pos[2];
    std::memcpy(dst.key, src.key, sizeof(dst.key));
    std::memcpy(dst.detail, src.detail, sizeof(dst.detail));
  }
  return static_cast<uint32_t>(n);
}

}  // extern "C"
