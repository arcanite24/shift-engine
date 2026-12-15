// Exports REAL rendered UI4 / ui::List runtime draw items into semantic
// `Fh1UiTextNode` trees (replacing hardcoded synthetic anchor forgery).
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "runtime/parity_script_io.h"
#include "ui.h"

namespace carview {

// Extracts real, measured bounding boxes and text/widget semantic nodes from
// the actual rendered `ui::List` draw instances (zero hardcoded coordinates).
void export_real_ui4_nodes(std::span<const ui::Instance> items, std::string_view scene_name, uint32_t fb_w,
                           uint32_t fb_h, std::vector<Fh1UiTextNode>& out_nodes);

}  // namespace carview
