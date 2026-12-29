// Internal helpers for playtest session missing/fallback recording in shift_forzatech_render.
#pragma once

#include <cstdint>
#include <string_view>

#include "shift/forzatech_session_api.h"

struct ShiftFrameDesc;
struct ShiftRenderContext;

namespace shift::forzatech_render {

void record_render_session_event(ShiftMissingCategory cat, std::string_view key, std::string_view detail);
void record_render_frame_session_fallbacks(const ShiftRenderContext& ctx, const ShiftFrameDesc& frame);

}  // namespace shift::forzatech_render
