#pragma once

#include "drive/vehicle.h"

namespace drive {

// Optional observer on the simulation thread. Reports the actual suspension
// query after face rejection and travel limits, without issuing a second ray.
using WheelProbeObserver = void (*)(const Vehicle*, int, const Vec3&, const Vec3&, double, const Hit&, bool, bool);
inline thread_local WheelProbeObserver wheel_probe_observer = nullptr;

}  // namespace drive
