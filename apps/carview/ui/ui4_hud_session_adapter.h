// Title-agnostic TitleHudHooks factory for ForzaTech 360 947_HUD, Anark overlay screens,
// overhead nameplates, speed-trap flash/banners, skill-chain pill, and driving toasts.
#pragma once

#include "runtime/session_hud.h"
#include "ui/ui4_retail_types.h"

namespace carview {

TitleHudHooks make_retail_hud_hooks(const RetailMenuContext* menu_ctx);

}  // namespace carview
