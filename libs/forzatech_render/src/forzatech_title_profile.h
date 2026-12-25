// Title identity, capability table, and gameplay-phase resolution for shift_forzatech_render.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "shift/forzatech_render_api.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace shift::forzatech_render {

ShiftTitleId parse_title_id_string(std::string_view game_id);
const char* title_id_to_game_id(ShiftTitleId id);
ShiftTitleId resolve_title_id(const shift::vfs::VirtualFileSystem& vfs, uint32_t explicit_title_id,
                              const char* explicit_game_id, const char* world_name);
void fill_title_capabilities(ShiftTitleId id, ShiftTitleCapabilities& out);

// Resolves canonical gameplay phase from ABI v24 gameplay_phase or legacy frame fields.
ShiftGameplayPhase resolve_gameplay_phase(const ShiftFrameDesc& frame, bool context_showroom_mode);

}  // namespace shift::forzatech_render
