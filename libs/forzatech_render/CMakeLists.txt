include(ShiftShaders)
shift_ensure_carview_shaders(_ft_shader_gen _ft_shader_headers)

set(_cv "${PROJECT_SOURCE_DIR}/apps/carview")

add_library(shift_forzatech_render SHARED
  src/borrowed_renderer.cpp
  src/borrowed_renderer_pipeline_vram.cpp
  src/borrowed_ui_pass.cpp
  src/forzatech_render_context.cpp
  src/forzatech_render_mount.cpp
  src/forzatech_car_bridge.cpp
  src/forzatech_title_profile.cpp
  src/forzatech_native_graphics.cpp
  src/forzatech_parity_dump.cpp
  src/forzatech_preload_and_stats.cpp
  src/forzatech_session_ledger.cpp
  src/forzatech_livery_bridge.cpp
  src/forzatech_fmv_bridge.cpp
  src/forzatech_ui4_custom_bridge.cpp
  src/forzatech_custom_map.cpp
  src/forzatech_thumbnail_math.cpp
  src/forzatech_thumbnail_renderer.cpp
  src/forzatech_hud.cpp
  src/forzatech_hud_auth.cpp
  src/forzatech_hud_fh1.cpp
  src/forzatech_hud_fh2.cpp
  src/forzatech_hud_fm3.cpp
  src/forzatech_hud_fm4.cpp
  src/forzatech_hud_retail.cpp
  src/forzatech_hud_nametags.cpp
  src/forzatech_hud_popularity_math.cpp
  src/forzatech_hud_popularity.cpp
  src/forzatech_hud_retail_notifications.cpp
  src/forzatech_hud_retail_overlays.cpp
  src/forzatech_race_helpers.cpp
  src/forzatech_sh_scenarios.cpp
  src/forzatech_auth_lighting.cpp
  src/forzatech_auth_lighting_fm4.cpp
  src/forzatech_pgeo_reconcile.cpp
  src/forzatech_crowd_reconcile.cpp
  src/forzatech_skid_reconcile.cpp
  src/forzatech_particle_reconcile.cpp
  src/forzatech_world_anim_worker.cpp
  src/forzatech_crowd_flashes.cpp
  src/forzatech_world_life.cpp
  src/forzatech_world_life_fm4.cpp
  src/forzatech_vfx_surface.cpp
  src/forzatech_guest_smashables.cpp
  "${_cv}/ui.cpp"
  "${_cv}/ui4_chrome.cpp"
  "${_cv}/hud_scene.cpp"
  "${_cv}/scene_screen.cpp"
  "${_cv}/scene_timeline.cpp"
  "${_cv}/ui/ui4_map_hud_widgets.cpp"
  "${_cv}/screens/map/driving_minimap.cpp"
  "${_cv}/screens/map/map_profile.cpp"
  "${_cv}/fmv/fmv_dsp_and_parsers.cpp"
  "${_cv}/fmv/fmv_mf_backend.cpp"
  "${_cv}/fmv/fmv_ffmpeg_backend.cpp"
  "${_cv}/fmv/fmv_player_core.cpp"
  "${_cv}/titles/fh1/fh1_fmv_catalog.cpp"
  "${_cv}/render/borrowed_queue_hooks.cpp"
  "${_cv}/render/procedural_vfx.cpp"
  "${_cv}/renderer_resources.cpp"
  "${_cv}/renderer_modern_setup.cpp"
  "${_cv}/renderer_modern_record.cpp"
  "${_cv}/renderer_post.cpp"
  "${_cv}/renderer_frame.cpp"
  "${_cv}/render/modern_core.cpp"
  "${_cv}/render/modern_settings.cpp"
  "${_cv}/render/nextgen_settings.cpp"
  "${_cv}/render/nextgen_frame_sync.cpp"
  "${_cv}/render/xb1_tod_curves.cpp"
  "${_cv}/render/xb1_sky_pass.cpp"
  "${_cv}/render/xb1_ssr_pass.cpp"
  "${_cv}/render/xb1_rain_vfx_pass.cpp"
  "${_cv}/render/weather_state.cpp"
  "${_cv}/render/weather_vfx.cpp"
  "${_cv}/render/headlight_shadow_gpu.cpp"
  "${_cv}/render/xb1_shadow_pass.cpp"
  "${_cv}/render/xb1_forward_plus.cpp"
  "${_cv}/render/player_motion_pass.cpp"
  "${_cv}/render/tonemap_msaa_pass.cpp"
  "${_cv}/render/xb1_bloom_pass.cpp"
  "${_cv}/render/xb1_lut8_grading_pass.cpp"
  "${_cv}/render/showroom_core.cpp"
  "${_cv}/showroom_car_material.cpp"
  "${_cv}/showroom_car_state.cpp"
  "${_cv}/showroom_pipelines.cpp"
  "${_cv}/render/showroom_precompile.cpp"
  "${_cv}/showroom_upload.cpp"
  "${_cv}/showroom_draw.cpp"
  "${_cv}/showroom_shadows.cpp"
  "${_cv}/showroom_env.cpp"
  "${_cv}/render/showroom_mirror_pipes.cpp"
  "${_cv}/render/showroom_sky_upload.cpp"
  "${_cv}/render/showroom_sky_draw.cpp"
  "${_cv}/showroom_lights.cpp"
  "${_cv}/showroom_world_stream.cpp"
  "${_cv}/render/world_mesh_parallel_build.cpp"
  "${_cv}/showroom_world_gpu.cpp"
  "${_cv}/showroom_vfx.cpp"
  "${_cv}/showroom_actors.cpp"
  "${_cv}/rt_logic.cpp"
  "${_cv}/rt_scene.cpp"
  "${_cv}/render/rt_pipeline_setup.cpp"
  "${_cv}/render/rt_pipeline_dispatch.cpp"
  "${_cv}/upscaler.cpp"
  "${_cv}/world_gpu_logic.cpp"
  "${_cv}/world_gpu.cpp"
  "${_cv}/render/cockpit_gauge_quad.cpp"
  "${_cv}/render/color_grading.cpp"
  "${_cv}/render/render_depth.cpp"
  "${_cv}/render/mobile_circuit_budget.cpp"
  "${_cv}/render/scene_host.cpp"
  "${_cv}/render/scene_host_car_lru.cpp"
  "${_cv}/render/scene_host_guest_cloner.cpp"
  "${_cv}/render/scene_host_visual.cpp"
  "${_cv}/render/scene_host_async_world.cpp"
  "${_cv}/render/showroom_autovista_bones.cpp"
  "${_cv}/render/world_chunk_cache.cpp"
  "${_cv}/render/showroom_bake_assembly.cpp"
  "${_cv}/render/showroom_bake_wheels.cpp"
  "${_cv}/render/showroom_damage_deform.cpp"
  "${_cv}/render/showroom_driver_variants.cpp"
  "${_cv}/render/showroom_multi_title_hooks.cpp"
  "${_cv}/render/showroom_skinned_pgeo.cpp"
  "${_cv}/titles/shared/pgeo_tex_resolve.cpp"
  "${_cv}/render/showroom_world_materials.cpp"
  "${_cv}/render/world_material_ssbo.cpp"
  "${_cv}/render/world_cubemap_upload.cpp"
  "${_cv}/render/post_luminance.cpp"
  "${_cv}/render/world_pvs_gpu.cpp"
  "${_cv}/render/showroom_studio_lighting.cpp"
  "${_cv}/render/showroom_vfs_assets.cpp"
  "${_cv}/render/showroom_vfs_lamps.cpp"
  "${_cv}/render/showroom_digital_gauge.cpp"
  "${_cv}/render/showroom_livery_upload.cpp"
  "${_cv}/render/texture_swizzle.cpp"
  "${_cv}/render/tod_post_sync.cpp"
  "${_cv}/render/world_draw_grid.cpp"
  "${_cv}/render/world_lights.cpp"
  "${_cv}/render/world_markers_overlay.cpp"
  "${_cv}/render/world_props_overlay.cpp"
  "${_cv}/render/ui4_rtt_pass.cpp"
  "${_cv}/render/ui4_ff_math.cpp"
  "${_cv}/render/ui4_ff_vfont_gpu.cpp"
  "${_cv}/render/ui4_ff_exec_cache.cpp"
  "${_cv}/render/ui4_ff_executor_pipelines.cpp"
  "${_cv}/render/ui4_ff_executor_io.cpp"
  "${_cv}/render/ui4_ff_xds_upload.cpp"
  "${_cv}/render/ui4_xds_async_decoder.cpp"
  "${_cv}/render/ui4_ff_map_pass.cpp"
  "${_cv}/render/ui4_ff_executor_draws.cpp"
  "${_cv}/render/ui4_ff_executor.cpp"
  "${_cv}/titles/shared/ui4_ff_forzatech_codecs.cpp"
  "${_cv}/render/particle_native_textures.cpp"
  "${_cv}/render/particle_gpu_pool.cpp"
  "${_cv}/titles/shared/world_backend_render_source.cpp"
  "${_cv}/titles/shared/vfs_car_shared_cache.cpp"
  "${_cv}/titles/shared/vfs_carbin_bake.cpp"
  "${_cv}/titles/shared/vfs_carbin_procedural.cpp"
  "${_cv}/titles/shared/vfs_scene_assets.cpp"
  "${_cv}/titles/shared/forzatech_car_filter.cpp"
  "${_cv}/runtime/asset_audit.cpp"
  ${_ft_shader_headers})

add_dependencies(shift_forzatech_render shift_carview_shaders_gen)
set_target_properties(shift_forzatech_render PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)

target_include_directories(shift_forzatech_render
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${_cv}" "${_ft_shader_gen}")

target_compile_definitions(shift_forzatech_render PRIVATE
  SHIFT_FORZATECH_RENDER_EXPORTS=1
  $<$<BOOL:${SHIFT_ENABLE_RAY_TRACING}>:SHIFT_ENABLE_RAY_TRACING=1>)

target_link_libraries(shift_forzatech_render PRIVATE
  shift_core
  fh1data
  shift_vfs
  shift_data
  shift_catalog
  shift_cars
  shift_drive
  shift_world
  shift_freeroam
  shift_garage
  shift_race
  shift_traffic
  shift_audio
  shift_rhi
  shift_volk
  shift_vma)

if(WIN32)
  target_link_libraries(shift_forzatech_render PRIVATE shlwapi)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(shift_forzatech_render PRIVATE Threads::Threads)
  if(TARGET shift_ffmpeg_avformat)
    target_link_libraries(shift_forzatech_render PRIVATE shift_ffmpeg_avformat shift_ffmpeg_avcodec shift_ffmpeg_avutil)
    target_compile_definitions(shift_forzatech_render PRIVATE SHIFT_HAVE_FFMPEG_FMV=1)
  endif()
endif()
