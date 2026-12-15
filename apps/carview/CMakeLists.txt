# Shaders: compiled from GLSL when a compiler is found, else the committed
# SPIR-V in shaders/prebuilt (tools/regenerate-shaders.py refreshes it).
set(SHIFT_GLSL_COMPILER "" CACHE FILEPATH "glslangValidator or glslc (optional)")
if(NOT SHIFT_GLSL_COMPILER)
  find_program(SHIFT_GLSL_FOUND NAMES glslc glslangValidator
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
  if(SHIFT_GLSL_FOUND)
    set(SHIFT_GLSL_COMPILER "${SHIFT_GLSL_FOUND}")
  endif()
endif()
find_program(SHIFT_SPIRV_OPT NAMES spirv-opt
  HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

set(shader_dir "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${generated}")
set(shader_headers "")
set(carview_shaders car.vert car.frag showroom.vert showroom.frag showroom_opaque.frag mask.frag world.vert world.frag world_opaque.frag world_gpu.vert world_gpu.frag world_gpu_opaque.frag world_tree_gpu.vert world_cull.comp tree_cull.comp hiz_gen.comp post.vert post.frag bloom_down.frag bloom_up.frag ssao.frag sscs.frag ssr.frag volumetric.frag fxaa.frag upscale.frag motion_vectors.frag mblur_tile.frag temporal_upscale.frag inspector_preview.frag hdr_output.frag shadow.frag ui.vert ui.frag ui_fast.vert ui_fast.frag ui4_mesh.vert ui4_mesh.frag ui_blur.frag sky.vert sky.frag stars.vert stars.frag glow.vert glow.frag particle.vert particle.frag skid.vert skid.frag env_prefilter.frag contact_shadow.vert contact_shadow.frag)
if(SHIFT_ENABLE_RAY_TRACING)
  list(APPEND carview_shaders rt_reflections.comp rt_shadows.comp rt_ao.comp rt_pathtrace.comp rt_svgf_temporal.comp rt_svgf_atrous.comp rt_composite.comp)
endif()
if(EMSCRIPTEN)
  if(DEFINED ENV{EMSDK_PYTHON} AND EXISTS "$ENV{EMSDK_PYTHON}")
    set(SHIFT_WGSL_PYTHON "$ENV{EMSDK_PYTHON}")
  else()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(SHIFT_WGSL_PYTHON "${Python3_EXECUTABLE}")
  endif()
  foreach(shader ${carview_shaders})
    string(REPLACE "." "_" id "${shader}")
    string(SUBSTRING "${id}" 0 1 first)
    string(TOUPPER "${first}" first)
    string(SUBSTRING "${id}" 1 -1 rest)
    set(wgsl "${shader_dir}/prebuilt/wgsl/${shader}.wgsl")
    set(header "${generated}/${id}_spv.h")
    if(EXISTS "${wgsl}")
      set(_wgsl_in "${wgsl}")
      set(_wgsl_dep "${wgsl}")
    else()
      set(_wgsl_in "NONE")
      set(_wgsl_dep "")
    endif()
    add_custom_command(OUTPUT "${header}"
      COMMAND "${SHIFT_WGSL_PYTHON}" "${PROJECT_SOURCE_DIR}/tools/embed-wgsl.py"
              "${_wgsl_in}" "${header}" "k${first}${rest}_spv"
      DEPENDS ${_wgsl_dep} "${PROJECT_SOURCE_DIR}/tools/embed-wgsl.py" VERBATIM)
    list(APPEND shader_headers "${header}")
  endforeach()
  message(STATUS "carview shaders: embedding prebuilt WebGPU WGSL shaders")
else()
  foreach(shader ${carview_shaders})
    string(REPLACE "." "_" id "${shader}")
    string(SUBSTRING "${id}" 0 1 first)
    string(TOUPPER "${first}" first)
    string(SUBSTRING "${id}" 1 -1 rest)
    set(source "${shader_dir}/${shader}")
    set(header "${generated}/${id}_spv.h")
    if(SHIFT_GLSL_COMPILER)
      set(spv "${generated}/${shader}.spv")
      get_filename_component(compiler_name "${SHIFT_GLSL_COMPILER}" NAME_WE)
      if(compiler_name STREQUAL "glslc")
        set(compile_args -O --target-env=vulkan1.3 -o "${spv}" "${source}")
        add_custom_command(OUTPUT "${spv}"
          COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
          DEPENDS "${source}" "${shader_dir}/world_vert.glsl" "${shader_dir}/world_frag.glsl" "${shader_dir}/showroom_frag.glsl" "${shader_dir}/rt_common.glsl" VERBATIM)
      elseif(SHIFT_SPIRV_OPT)
        # Run spirv-opt -O after glslangValidator so large uber-shaders stay compact
        # and avoid Apple M4 AGX MCObjectStreamer codegen faults on MoltenVK/Metal.
        set(compile_args -V --target-env vulkan1.3 -o "${spv}" "${source}")
        add_custom_command(OUTPUT "${spv}"
          COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
          COMMAND "${SHIFT_SPIRV_OPT}" -O "${spv}" -o "${spv}"
          DEPENDS "${source}" "${shader_dir}/world_vert.glsl" "${shader_dir}/world_frag.glsl" "${shader_dir}/showroom_frag.glsl" "${shader_dir}/rt_common.glsl" VERBATIM)
      else()
        set(compile_args -V --target-env vulkan1.3 -o "${spv}" "${source}")
        add_custom_command(OUTPUT "${spv}"
          COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
          DEPENDS "${source}" "${shader_dir}/world_vert.glsl" "${shader_dir}/world_frag.glsl" "${shader_dir}/showroom_frag.glsl" "${shader_dir}/rt_common.glsl" VERBATIM)
      endif()
    else()
      set(spv "${shader_dir}/prebuilt/${shader}.spv")
    endif()
    add_custom_command(OUTPUT "${header}"
      COMMAND "${CMAKE_COMMAND}" -DINPUT=${spv} -DOUTPUT=${header} -DNAME=k${first}${rest}_spv
              -P "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
      DEPENDS "${spv}" "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake" VERBATIM)
    list(APPEND shader_headers "${header}")
  endforeach()
  if(SHIFT_GLSL_COMPILER)
    message(STATUS "carview shaders: compiled with ${SHIFT_GLSL_COMPILER}")
  else()
    message(STATUS "carview shaders: no GLSL compiler found, using shaders/prebuilt")
  endif()
endif()

set(SHIFT_GIT_COMMIT "unknown")
find_package(Git QUIET)
if(GIT_FOUND)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE _shift_git_rev
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(_shift_git_rev)
    set(SHIFT_GIT_COMMIT "${_shift_git_rev}")
  endif()
endif()

add_library(carview_render STATIC
  benchmark.cpp
  renderer_device.cpp
  renderer_resources.cpp
  renderer_modern_setup.cpp
  renderer_modern_record.cpp
  renderer_post.cpp
  renderer_frame.cpp
  renderer_ui.cpp
  renderer_swapchain.cpp
  render/showroom_core.cpp
  titles/fh1/fh1_disc_car_cache.cpp
  titles/fh1/fh1_car_loader.cpp
  showroom_car_material.cpp
  showroom_car_state.cpp
  showroom_pipelines.cpp
  showroom_upload.cpp
  showroom_draw.cpp
  showroom_shadows.cpp
  showroom_env.cpp
  render/showroom_sky_upload.cpp
  render/showroom_sky_draw.cpp
  showroom_lights.cpp
  showroom_world_stream.cpp
  showroom_world_gpu.cpp
  showroom_vfx.cpp
  showroom_actors.cpp
  ui.cpp
  ui4_chrome.cpp
  engine_overlay_ui.cpp
  platform_support.cpp
  gamepad_db.cpp
  touch_controls.cpp
  render/modern_core.cpp
  render/modern_settings.cpp
  windows_perf_policy.cpp
  rt_logic.cpp
  rt_scene.cpp
  render/rt_pipeline_setup.cpp
  render/rt_pipeline_dispatch.cpp
  upscaler.cpp
  frame_inspector.cpp
  hw_telemetry.cpp
  perf_overlay.cpp
  runtime/perf_overlay_host.cpp
  world_gpu_logic.cpp
  world_gpu.cpp
  render_thread.cpp
  rhi_backend_bridge.cpp
  render/cockpit_gauge_quad.cpp
  render/color_grading.cpp
  render/ui4_backdrop_blur.cpp
  render/ui4_rtt_pass.cpp
  render/ui4_vk_pipelines.cpp
  render/ui4_vk_renderer.cpp
  ui/ui4_draw_compiler.cpp
  ui/ui4_bgf_motion.cpp
  ui/ui4_director_host.cpp
  ui/ui4_texture_pool.cpp
  render/render_depth.cpp
  render/scene_host.cpp
  render/scene_host_visual.cpp
  render/showroom_bake_assembly.cpp
  render/showroom_bake_wheels.cpp
  render/showroom_multi_title_hooks.cpp
  render/showroom_studio_lighting.cpp
  render/showroom_vfs_assets.cpp
  render/texture_swizzle.cpp
  render/tod_post_sync.cpp
  render/world_lights.cpp
  render/world_props_overlay.cpp
  ${shader_headers})
set_target_properties(carview_render PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(carview_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${generated}")
target_compile_definitions(carview_render PUBLIC
  SHIFT_GIT_COMMIT="${SHIFT_GIT_COMMIT}"
  SHIFT_BUILD_CONFIG="$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,${CMAKE_BUILD_TYPE}>"
  $<$<BOOL:${SHIFT_ENABLE_RAY_TRACING}>:SHIFT_ENABLE_RAY_TRACING=1>)
target_link_libraries(carview_render PUBLIC fh1data shift_vfs shift_catalog shift_ui shift_cars shift_drive shift_world shift_rhi shift_volk shift_vma SDL3::SDL3-static)
if(EMSCRIPTEN)
  target_sources(carview_render PRIVATE webgpu/vk_wgpu_shim.cpp)
  target_include_directories(carview_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/webgpu")
endif()
if(ANDROID AND CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a" AND TARGET adrenotools)
  target_link_libraries(carview_render PUBLIC adrenotools)
  target_compile_definitions(carview_render PUBLIC SHIFT_HAS_ADRENOTOOLS=1)
endif()
if(WIN32)
  target_link_libraries(carview_render PUBLIC mfplat mfreadwrite mfuuid ole32)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(carview_render PUBLIC Threads::Threads)
  if(APPLE)
    target_sources(carview_render PRIVATE metalfx_bridge.mm)
    set_source_files_properties(metalfx_bridge.mm PROPERTIES
      LANGUAGE CXX
      COMPILE_OPTIONS "-x;objective-c++;-fobjc-arc")
    find_library(SHIFT_METAL_FRAMEWORK Metal REQUIRED)
    find_library(SHIFT_METALFX_FRAMEWORK MetalFX)
    target_link_libraries(carview_render PUBLIC "-framework IOKit" "-framework CoreFoundation" "${SHIFT_METAL_FRAMEWORK}")
    if(SHIFT_METALFX_FRAMEWORK)
      target_link_libraries(carview_render PUBLIC "${SHIFT_METALFX_FRAMEWORK}")
      target_compile_definitions(carview_render PUBLIC SHIFT_HAS_METALFX=1)
    endif()
  endif()
endif()

add_library(carview_hud STATIC
  screens/map/driving_minimap.cpp
  screens/map/map_profile.cpp
  ui/driving_hud_widgets.cpp
  ui/map_cursor.cpp
  game_hud_core.cpp
  game_hud_race.cpp
  game_hud_freeroam.cpp
  ui/world_nameplates.cpp
  game_hud_menus.cpp
  frontend_screens.cpp
  help_bar_screen.cpp
  hud_scene.cpp
  hub_menus.cpp
  car_list_screen.cpp
  options_screen.cpp
  stats_screen.cpp
  hud_screen.cpp
  map_screen.cpp
  pause_screen.cpp
  race_flow.cpp
  race_screens.cpp
  rally_hub.cpp
  scene_screen.cpp
  scene_timeline.cpp
  map_anim.cpp)
set_target_properties(carview_hud PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(carview_hud PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}")
target_link_libraries(carview_hud PUBLIC fh1data shift_freeroam shift_race shift_garage shift_drive shift_audio)

add_subdirectory("${PROJECT_SOURCE_DIR}/games/fh1/gameplay" "${CMAKE_CURRENT_BINARY_DIR}/fh1_gameplay")

add_library(carview_audio STATIC
  audio/audio_config.cpp
  audio/audio_host_car.cpp
  audio/audio_host_core.cpp
  audio/audio_host_radio.cpp
  audio/audio_host_world_sfx.cpp
  titles/fh1/fh1_audio_sources.cpp)
set_target_properties(carview_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(carview_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(carview_audio PUBLIC shift_audio shift_vfs shift_drive shift_cars shift_core SDL3::SDL3-static)

add_library(carview_fmv STATIC
  fmv/fmv_dsp_and_parsers.cpp
  fmv/fmv_mf_backend.cpp
  fmv/fmv_ffmpeg_backend.cpp
  fmv/fmv_player_core.cpp
  titles/fh1/fh1_fmv_catalog.cpp)
set_target_properties(carview_fmv PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(carview_fmv PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(carview_fmv PUBLIC carview_render shift_audio shift_core fh1data)
if(WIN32)
  target_link_libraries(carview_fmv PUBLIC shlwapi)
endif()

add_library(carview_shell STATIC
  screens/shell_tables.cpp
  screens/shell_helpers.cpp
  screens/shell_race_flow.cpp
  screens/shell_state.cpp
  screens/shell_upgrades_livery.cpp
  screens/shell_input_nav.cpp
  screens/shell_input_workshop.cpp
  screens/shell_pointer_nav.cpp
  screens/shell_pointer_workshop.cpp
  screens/shell_render_chrome.cpp
  screens/shell_render_main.cpp
  screens/shell_render_events.cpp
  screens/shell_render_garage.cpp
  screens/shell_render_workshop.cpp
  screens/shell_render_race.cpp
  screens/shell_render_livery.cpp
  screens/shell_render_horizon.cpp
  titles/shared/shell_title_profiles.cpp)
target_include_directories(carview_shell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(carview_shell PUBLIC shift_core shift_drive shift_race shift_cars fh1data)

set(carview_sources
  main.cpp
  car_model.cpp
  hud.cpp
  process_time.cpp
  reference.cpp
  showroom_mode.cpp
  drive_helpers_runtime.cpp
  drive_camera_input.cpp
  drive_cli.cpp
  drive_app.cpp
  drive_world_host.cpp
  drive_session.cpp
  drive_car_lists.cpp
  drive_club.cpp
  drive_simulation.cpp
  drive_world_sync.cpp
  drive_hud_sync.cpp
  drive_map_radio.cpp
  minimap_async.cpp
  drive_map_screen.cpp
  drive_menus_dispatch.cpp
  drive_race_screens.cpp
  drive_rally_post.cpp
  drive_benchmark_runner.cpp
  drive_headless_runner.cpp
  fh1test_profile_export.cpp
  fh1test_runner.cpp
  fh1test_ui_dump.cpp
  focus_audio_state.cpp
  drive_input_world_screens.cpp
  drive_input_hub_screens.cpp
  drive_input_overlay_screens.cpp
  drive_input_settings_media.cpp
  drive_input_loop.cpp
  drive_render_loop.cpp
  drive_frame_render.cpp
  showroom_main.cpp
  contact_log.cpp
  safe_reset.cpp
  traffic_view.cpp
  race_view.cpp
  world_view.cpp
  map_view.cpp
  upgrade_shop.cpp
  autoshow.cpp
  hub_scene.cpp
  hub_room.cpp
  livery_editor.cpp
  settings.cpp
  settings_page.cpp
  camera_editor.cpp
  trainer_overlay.cpp
  photo_mode.cpp
  playtest_recorder.cpp
  autoplay.cpp
  replay_view.cpp
  achievements.cpp
  drive_first_time_career.cpp
  drive_autoplay.cpp
  cutscene_runtime.cpp
  mods_page.cpp
  save_sync_ui.cpp
  ui_widgets.cpp
  display_hdr_win.cpp
  titles/shared/forzatech_ui_codecs.cpp
  titles/shared/forzatech_side_thumbs.cpp
  ui/car_stat_widgets.cpp
  ui/ui4_atlas.cpp
  ui/ui4_map_hud_widgets.cpp
  ui/ui4_scene_emitter.cpp
  ui/ui4_scene_host.cpp
  ui/ui4_overlay_screens.cpp
  ui/ui4_scene_toolkit.cpp
  ui/ui4_grid_layout.cpp
  ui/ui4_screen_stack.cpp
  ui/ui4_hud_widgets.cpp
  ui/ui4_rewind_overlay.cpp
  ui/ui4_retail_vfs_bridge.cpp
  ui/ui4_947_hud_gauge.cpp
  ui/ui4_947_hud_overlays.cpp
  ui/ui4_hud_session_adapter.cpp
  ui/ui4_retail_overlays.cpp
  ui/ui4_race_scenes.cpp
  ui/ui4_shop_scenes.cpp
  screens/map/ui4_map_tiles.cpp
  screens/map/ui4_world_map_scene.cpp
  screens/shared_workshop_host.cpp
  screens/shared_paint_livery_host.cpp
  titles/fh2/fh2_retail_career_scenes.cpp
  titles/fh2/fh2_retail_ui_tiles.cpp
  runtime/open_world_h2h.cpp
  runtime/vfs_workshop_context.cpp
  runtime/vfs_hub_room_host.cpp
  runtime/vfs_livery_assets.cpp
  wave_d_physics_bridge.cpp
  telemetry_hud.cpp
  minimap_hud.cpp
  render/showroom_camera.cpp
  titles/shared/world_backend_render_source.cpp
  render/world_chunk_cache.cpp
  render/scene_host_async_world.cpp
  titles/shared/vfs_carbin_bake.cpp
  titles/shared/vfs_carbin_procedural.cpp
  titles/shared/vfs_scene_assets.cpp
  audio/vfs_audio_host.cpp
  audio/async_radio_decoder.cpp
  audio/vfs_engine_bank_loader.cpp
  radio_stream_decoder.cpp
  audio/fmod_session_adapter.cpp
  runtime/control_mapper.cpp
  runtime/peripheral_host.cpp
  runtime/session_damage.cpp
  runtime/replay_persistence.cpp
  runtime/camera_rig.cpp
  runtime/drive_camera_controller.cpp
  runtime/open_world_traffic_host.cpp
  runtime/open_world_traffic_poses.cpp
  runtime/replay_buffer.cpp
  runtime/replay_director.cpp
  runtime/driving_assists.cpp
  runtime/driving_hud_state.cpp
  runtime/driving_skill_input.cpp
  screens/photo_mode_session.cpp
  titles/fm4/fm4_autovista.cpp
  titles/fm4/fm4_autovista_ui.cpp
  runtime/preset_config.cpp
  runtime/asset_audit.cpp
  titles/shared/forzatech_car_filter.cpp
  fmv/vfs_fmv_runner.cpp
  titles/fh2/fh2_ftue_screens.cpp
  autopilot_pad.cpp
  ftue_script_parser.cpp
  ftue_script_runner.cpp
  ui4_tree_export.cpp
  render/procedural_vfx.cpp
  runtime/session_post.cpp
  runtime/session_hud.cpp
  runtime/open_world_fx.cpp
  runtime/gps_checkpoints.cpp
  runtime/parity_headless.cpp
  titles/fh2/fh2_parity_hooks.cpp
  runtime/game_session_init.cpp
  runtime/game_session_world.cpp
  runtime/game_session_vehicles.cpp
  runtime/game_session_sim.cpp
  runtime/race_trace.cpp
  runtime/race_field.cpp
  runtime/game_session_shell.cpp
  runtime/game_session_render.cpp
  render/driving_line_overlay.cpp
  runtime/game_session_input.cpp
  runtime/game_session_loop.cpp
  runtime/session_settings_applier.cpp
  screens/engine_pause_menu.cpp
  screens/engine_settings_menu.cpp
  runtime/oracle_pad_source.cpp
  runtime/live_telemetry_writer.cpp
  runtime/playtest_session_host.cpp
  titles/shared/title_director_registry.cpp
  titles/fh1/fh1_director.cpp
  titles/demo_arcade/demo_arcade_director.cpp
  titles/fm3/fm3_director.cpp
  titles/fm4/fm4_director.cpp
  titles/fh2/fh2_director_init.cpp
  titles/fh2/fh2_director_world.cpp
  titles/fh2/fh2_director_events.cpp
  titles/fh2/fh2_director_shell.cpp
  titles/fh2/fh2_freeroam_activities.cpp
  titles/fh2/fh2_freeroam_menus.cpp
  titles/fh2/fh2_garage_flow.cpp
  titles/fh2/fh2_director_sim.cpp
  titles/fh2/fh2_director_input.cpp
  titles/fh2/fh2_director_render.cpp)
# Android (M7): libmain.so for SDL's activity (tools/android-apk.py makes the
# APK); SHIFT_ANDROID_EXECUTABLE keeps the executable run over adb.
option(SHIFT_ANDROID_EXECUTABLE "Android: build carview as an executable, not the app's libmain.so" OFF)
if(ANDROID AND NOT SHIFT_ANDROID_EXECUTABLE)
  add_library(carview SHARED ${carview_sources} android/jni/android_setup_jni.cpp)
  set_target_properties(carview PROPERTIES OUTPUT_NAME main)
  target_link_libraries(carview PRIVATE android log shift_setup)
  if(TARGET hook_impl AND TARGET main_hook AND TARGET file_redirect_hook AND TARGET gsl_alloc_hook)
    add_dependencies(carview hook_impl main_hook file_redirect_hook gsl_alloc_hook)
  endif()
elseif(EMSCRIPTEN)
  add_executable(carview ${carview_sources} webgpu/web_bridge.cpp)
  set_target_properties(carview PROPERTIES OUTPUT_NAME "shift_engine" SUFFIX ".js")
  target_link_libraries(carview PRIVATE shift_setup)
  target_link_options(carview PRIVATE
    "-sWASMFS"
    "-sPROXY_TO_PTHREAD=1"
    "-sOFFSCREENCANVAS_SUPPORT=1"
    "-sOFFSCREENCANVASES_TO_PTHREAD=#canvas"
    "-sJSPI=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sINITIAL_MEMORY=256MB"
    "-sMAXIMUM_MEMORY=4GB"
    "-sSTACK_SIZE=4MB"
    "-sDEFAULT_PTHREAD_STACK_SIZE=4MB"
    "-sPTHREAD_POOL_SIZE=12"
    "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/webgpu/opfs_sab_fix.js"
    "-sEXIT_RUNTIME=0"
    "-sENVIRONMENT=web,worker"
    "-sMODULARIZE=1"
    "-sEXPORT_NAME=createShiftEngine"
    "-sEXPORTED_FUNCTIONS=_main,_malloc,_free,_shift_wgpu_set_canvas_size,_shift_wgpu_set_tab_hidden,_shift_wgpu_request_quit,_shift_bridge_cancel"
    "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8,HEAPU32")
else()
  add_executable(carview ${carview_sources})
  if(WIN32)
    target_sources(carview PRIVATE carview.rc carview.manifest)
  endif()
  if(APPLE)
    set_target_properties(carview PROPERTIES
      BUILD_RPATH "@executable_path/../Frameworks"
      INSTALL_RPATH "@executable_path/../Frameworks")
  endif()
endif()
target_link_libraries(carview PRIVATE carview_render carview_hud carview_audio carview_fmv carview_shell shift_core shift_vfs shift_catalog shift_ui shift_game_fh1 shift_game_fh1_gameplay shift_game_fh2 shift_game_fm3 shift_game_fm4 shift_game_demo_arcade shift_drive shift_world shift_audio shift_traffic shift_freeroam shift_race shift_cutscene shift_profile shift_garage shift_stb shift_sqlite3)
if(EXISTS "${PROJECT_SOURCE_DIR}/config/gamecontrollerdb.txt" AND NOT (ANDROID AND NOT SHIFT_ANDROID_EXECUTABLE))
  add_custom_command(TARGET carview POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${PROJECT_SOURCE_DIR}/config/gamecontrollerdb.txt"
      "$<TARGET_FILE_DIR:carview>/gamecontrollerdb.txt")
endif()
