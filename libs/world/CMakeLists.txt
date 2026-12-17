add_library(shift_world STATIC
  src/world.cpp
  src/stream.cpp
  src/road_follow.cpp
  src/collision.cpp
  src/tod.cpp
  src/vfx.cpp
  src/smashables.cpp
  src/world_anim.cpp
  src/airwalker_anim.cpp
  src/world_pvs.cpp
  src/cell_streamer.cpp
  src/world_backend.cpp
  src/mesh_collision_world.cpp
  src/collision_trace.cpp
  src/world_backend_lod.cpp
  src/world_collision_filter.cpp
  src/open_world_async_streamer.cpp
  src/pgeo_anim_bridge.cpp
  src/fh2_pgeo_billboards.cpp
  src/sky_lighting.cpp
  src/material_profile.cpp
  src/streaming_policy.cpp
  src/world_demand.cpp
  src/collision_residency.cpp
  src/world_bundle_textures.cpp)
if(SHIFT_HAVE_X64_ASM)
  target_sources(shift_world PRIVATE src/spectator_skin_avx2.asm)
elseif(SHIFT_HAVE_ARM64_ASM)
  target_sources(shift_world PRIVATE src/spectator_skin_neon.S)
endif()
target_include_directories(shift_world PUBLIC include)
target_link_libraries(shift_world PUBLIC shift_core fh1data shift_drive shift_vfs)
if(MSVC)
  target_compile_options(shift_world PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4>)
else()
  target_compile_options(shift_world PRIVATE -Wall -Wextra)
endif()
