// Race route switching and 1:1 chevron driving-line ribbon builder for shift_forzatech_render.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "shift/forzatech_render_api.h"
#include "world/vfx.h"

struct ShiftRenderContext;

namespace shift::forzatech_render {

// Resolves FH1 route ID from guest track_id + game_mode and switches OpenWorldBackend,
// SmashableWorld, and SceneHost async world streaming whenever the active route changes.
void sync_active_route(ShiftRenderContext& ctx, uint32_t track_id, uint32_t game_mode, double focus_x, double focus_z,
                       bool wait_prerace_route_stream = false);

// Parses optional "@<track_id>:<game_mode>" suffix from a prime_spawn world name and
// pre-applies the target race route before synchronous spawn streaming.
void apply_prime_route(ShiftRenderContext& ctx, std::string& want_world);

// Builds a cambered 3D driving-line triangle strip matching Showroom::set_world_overlay()
// Path A contract (uv0 = {-1/+1, arc_length_m}) for world_frag.glsl procedural chevrons.
void build_driving_line_ribbon(const ShiftDrivingLineVertex* verts, uint32_t count,
                               std::vector<world::SkidVertex>& out);

}  // namespace shift::forzatech_render
