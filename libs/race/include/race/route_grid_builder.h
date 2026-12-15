// Shared TrackRoute XML + OWT starting-grid, start-line, and checkpoint builder
// for FH1/FH2 open-world circuit and sprint races (derived from FH1 RaceView).
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <vector>

#include "race/owt.h"
#include "race/race_director.h"
#include "race/route.h"

namespace traffic {
class Roads;
}

namespace race {

// Ground height sampler callback: returns true and writes ground Y when valid.
using GroundHeightSampler = std::function<bool(double x, double z, double& out_y)>;

// Grounds an OWT AI line against terrain collision and validates basic integrity.
bool validate_and_ground_owt(const GroundHeightSampler& sampler, double ref_x, double ref_z, AiLineFile& line,
                             double max_start_dist_m);

// Builds the starting grid along the authored row centres, keeping the stagger and centring the columns.
// Places player (index 0) at `player_slot_index` (0-based from pole; e.g. 7 for P8 on an 8-car grid)
// and AI racers (indices 1..N-1) in the remaining slots in pole-to-back order.
// Returns empty vector if `route` has fewer than 2 authored start slots.
std::vector<GridSlotPose> build_grid_from_route_slots(const Route& route, size_t total_cars, size_t player_slot_index);
// Grid position measured from the road centre in fractions of the half width.
double grid_lane_bias(const GridSlotPose& slot, const AiLineFile& line);
void align_racing_line_to_route(const Route& route, AiLineFile& line, const traffic::Roads* roads = nullptr);
std::vector<std::array<double, 2>> load_route_polyline_xz(const shift::vfs::VirtualFileSystem& vfs, int route_id,
                                                          std::string_view world, std::string_view ribbon);
// The ordered waypoint flags include the finish on authored courses.
std::vector<CheckpointGate> route_checkpoint_gates(const Route& route, double width_scale);
// Projects checkpoint gates onto the racing-line spline (monotonic, heading-aware) and widens
// authored gates that are narrower than the local OWT road corridor across bends.
void fit_checkpoint_gates_to_spline(const std::vector<AiLinePoint>& points, const std::vector<double>& cum_s,
                                    bool closed, std::vector<CheckpointGate>& gates, std::vector<double>& out_gate_s);
void align_finish_checkpoint(const Route& route, CheckpointGate& gate);

// Extracts the authored start/finish line position and unit forward direction from `route`
// (`finish_line` or `start_gantry_cannon_00` / `route_waypoint_00`).
bool extract_route_start_line(const Route& route, std::array<double, 2>& out_pos_xz, std::array<double, 2>& out_dir_xz);

// Returns true when moving from `prev_xz` to `cur_xz` crosses the start/finish line plane forward
// within `half_width_m` lateral distance.
bool crossed_start_line_forward(const std::array<double, 2>& line_pos_xz, const std::array<double, 2>& line_dir_xz,
                                const std::array<double, 2>& prev_xz, const std::array<double, 2>& cur_xz,
                                double half_width_m = 24.0);

// Grounds a list of grid slot poses using the provided height sampler (leaving Y untouched on miss).
void ground_grid_poses(std::vector<GridSlotPose>& grid, const GroundHeightSampler& sampler);

}  // namespace race
