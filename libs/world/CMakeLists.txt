add_library(shift_world STATIC
  src/world.cpp
  src/world_material_constants.cpp
  src/stream.cpp
  src/road_follow.cpp
  src/collision.cpp
  src/tod.cpp
  src/tod_posteffects.cpp
  src/vfx.cpp
  src/vfx_xml_ext.cpp
  src/vfx_composites.cpp
  src/vfx_vfs_loader.cpp
  src/smashables.cpp
  src/smashables_external.cpp
  src/world_anim.cpp
  src/world_anim_vfs_loader.cpp
  src/world_crowd_skinning.cpp
  src/world_crowd_builder.cpp
  src/crowd_anim_decoder.cpp
  src/pgeo_anim_parser.cpp
  src/gr2_parser.cpp
  src/gr2_curve_eval.cpp
  src/airwalker_anim.cpp
  src/world_pvs.cpp
  src/hex_pvs_active_zone.cpp
  src/cell_streamer.cpp
  src/world_backend.cpp
  src/mesh_collision_world.cpp
  src/collision_trace.cpp
  src/world_backend_lod.cpp
  src/world_collision_filter.cpp
  src/open_world_async_streamer.cpp
  src/pgeo_anim_bridge.cpp
  src/fh2_pgeo_billboards.cpp
  src/pgeo_vegetation_collector.cpp
  src/sky_lighting.cpp
  src/material_profile.cpp
  src/streaming_policy.cpp
  src/world_demand.cpp
  src/collision_residency.cpp
  src/world_bundle_textures.cpp
  src/world_texture_batch_io.cpp
  src/fm3_stx_bundle.cpp
  src/fm3_material_resolve.cpp
  src/fh2_material_resolve.cpp
  src/fm4_circuit_manifest.cpp
  src/fm4_material_resolve.cpp)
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
