// ForzaTech XDS / CAFF vfont / CJK bitmap codec adapter injected into ShiftFixedFuncUiExecutor (Q015-clean).
#pragma once

#include "render/ui4_ff_vfont_gpu.h"

namespace carview {

// Builds ForzaTech XDS (.xds) and Fonts.zip CAFF (.dt) decoders for ShiftFixedFuncUiExecutor.
Ui4AssetCodecs make_forzatech_ui4_asset_codecs();

}  // namespace carview
