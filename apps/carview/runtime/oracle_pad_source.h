// Shared-memory XInput bridge (`Local\<TITLE>OraclePad`) for live oracle-vs-Shift parity runs.
// Reads the exact 16-byte PadFileState struct shared with an external XInput shim
// and translates it into genuine SDL3 gamepad events + continuous driving inputs.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/control_mapper.h"

namespace carview {

// Exact 16-byte binary layout matching the shared-memory XInput shim (`<IHBBhhhh`).
struct OraclePadShmState {
  uint32_t seq = 0;
  uint16_t buttons = 0;
  uint8_t lt = 0;
  uint8_t rt = 0;
  int16_t lx = 0;
  int16_t ly = 0;
  int16_t rx = 0;
  int16_t ry = 0;
};
static_assert(sizeof(OraclePadShmState) == 16, "OraclePadShmState must match xinput_shim.cpp PadFileState (16 bytes)");

class OraclePadSource {
 public:
  OraclePadSource() = default;
  ~OraclePadSource();

  OraclePadSource(const OraclePadSource&) = delete;
  OraclePadSource& operator=(const OraclePadSource&) = delete;

  // Enables the shared-memory bridge when SHIFT_ORACLE_PAD is set ("1"/"true" -> default_shm_name,
  // or a custom mapping name). Returns true if enabled.
  bool init_from_env(std::string_view default_shm_name = "Local\\ShiftOraclePad");
  bool init(std::string_view shm_name);
  void shutdown();

  bool enabled() const { return enabled_; }
  bool attached() const { return shm_view_ != nullptr; }
  const OraclePadShmState& last_state() const { return cur_; }

  // Polls the shared-memory segment (lazily attaching if created after launch) and appends
  // synthesized SDL3 gamepad button/axis events for every state transition since the previous tick.
  void poll_events(std::vector<SDL_Event>& out_events);

  // Pure in-memory state transition entrypoint (shared by poll_events and unit tests).
  void feed_state(const OraclePadShmState& next, std::vector<SDL_Event>& out_events);

  // Applies continuous analog triggers, sticks, and held buttons to live MultiGameControlActions.
  void apply_continuous(double vehicle_speed_mps, int steering_mode, MultiGameControlActions& actions,
                        const drive::ControlDeadzones& dz = drive::ControlDeadzones{}) const;

 private:
  bool try_attach();

  bool enabled_ = false;
  std::string shm_name_;
  void* shm_view_ = nullptr;
  OraclePadShmState cur_{};
  uint16_t prev_buttons_ = 0;
  int16_t prev_lx_ = 0;
  int16_t prev_ly_ = 0;
};

}  // namespace carview
