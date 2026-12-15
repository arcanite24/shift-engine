// DirectX 11 ray tracing file.
//
// There is no ray tracing on Feature Level 11_0: no DXR, no ray query, no
// acceleration structures (caps.rt_pipeline / caps.ray_query are false, so
// the engine never issues RT work on this backend). Every RT entry point is
// therefore a stub that reports the lack of support:
//
//   - Device side (query_blas_sizes, query_tlas_sizes, create_blas,
//     create_tlas, destroy_accel_struct, accel_struct_device_address):
//     implemented in rhi_d3d11_device.cpp; queries return false, creation
//     returns an error naming FL 11_0.
//   - Command side (cmd_build_blas, cmd_write_blas_compacted_size,
//     cmd_copy_compact_blas, cmd_build_tlas): no-ops in rhi_d3d11_cmd.cpp.
//
// This file exists only so the backend's file layout mirrors the D3D12
// backend (rhi_d3d12_rt.cpp) and the CMake source list stays symmetric.
#include "rhi_d3d11_internal.h"

namespace shift::rhi::d3d11 {

// No ray tracing implementation on FL 11_0. See the header comment above.

}  // namespace shift::rhi::d3d11
