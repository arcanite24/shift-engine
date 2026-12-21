// Granular Native ForzaTech graphics settings application (ABI v6).
#pragma once

#include <cstddef>
#include <cstdint>

#include "shift/forzatech_render_api.h"

namespace shift::forzatech_render {

int32_t apply_native_graphics_desc(ShiftRenderContext* ctx, const ShiftNativeGraphicsDesc& desc, char* err_buf,
                                   size_t err_cap);

}  // namespace shift::forzatech_render
