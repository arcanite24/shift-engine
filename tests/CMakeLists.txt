# carview's reference reader and metric are plain C++ with no Vulkan.
add_executable(fh1data_tests fh1data_tests.cpp ../apps/carview/reference.cpp)
target_include_directories(fh1data_tests PRIVATE ../apps/carview)
target_link_libraries(fh1data_tests PRIVATE fh1data shift_cars)
add_test(NAME fh1data_tests COMMAND fh1data_tests)

add_executable(vegetation_pgeo_tests vegetation_pgeo_tests.cpp)
target_link_libraries(vegetation_pgeo_tests PRIVATE fh1data)
add_test(NAME vegetation_pgeo_tests COMMAND vegetation_pgeo_tests)

add_executable(db_parity_tables_tests db_parity_tables_tests.cpp)
target_link_libraries(db_parity_tables_tests PRIVATE fh1data shift_sqlite3)
if(MSVC)
  target_compile_options(db_parity_tables_tests PRIVATE /W4)
else()
  target_compile_options(db_parity_tables_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME db_parity_tables_tests COMMAND db_parity_tables_tests)

# The title update's UI files over the disc's (fh1data/ui_overlay.h); the
# corpus run needs SHIFT_GAME_ROOT and SHIFT_STATE_ROOT (exit 77 without).
add_executable(ui_overlay_tests ui_overlay_tests.cpp)
target_link_libraries(ui_overlay_tests PRIVATE fh1data)
add_test(NAME ui_overlay_tests COMMAND ui_overlay_tests)
add_test(NAME ui_overlay_corpus COMMAND ui_overlay_tests --corpus)
set_tests_properties(ui_overlay_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(drive_tests drive_tests.cpp)
target_link_libraries(drive_tests PRIVATE shift_drive)
add_test(NAME drive_tests COMMAND drive_tests)

add_executable(rewind_tests rewind_tests.cpp)
target_link_libraries(rewind_tests PRIVATE shift_drive)
add_test(NAME rewind_tests COMMAND rewind_tests)

add_executable(driving_line_tests driving_line_tests.cpp)
target_link_libraries(driving_line_tests PRIVATE shift_drive)
add_test(NAME driving_line_tests COMMAND driving_line_tests)

# SPEC-ENGINE-SOUND: the rule checks, the reader and the player; with
# SHIFT_GAME_ROOT also the R34's loops over the player's files.
add_executable(audio_tests audio_tests.cpp)
target_link_libraries(audio_tests PRIVATE shift_audio)
add_test(NAME audio_tests COMMAND audio_tests)

# The cutscene reader and player on synthetic documents; the corpus test
# parses every free-roam cutscene on the disc (skipped, exit 77, without
# SHIFT_GAME_ROOT).
add_executable(cutscene_tests cutscene_tests.cpp)
target_link_libraries(cutscene_tests PRIVATE shift_cutscene)
add_test(NAME cutscene_tests COMMAND cutscene_tests)
add_executable(cutscene_corpus_tests cutscene_corpus_tests.cpp)
target_link_libraries(cutscene_corpus_tests PRIVATE shift_cutscene shift_race shift_audio fh1data)
add_test(NAME cutscene_corpus_tests COMMAND cutscene_corpus_tests)
set_tests_properties(cutscene_corpus_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

# The first-time career's stage order, stepped headless.
add_executable(first_time_career_tests first_time_career_tests.cpp)
target_link_libraries(first_time_career_tests PRIVATE shift_race)
add_test(NAME first_time_career_tests COMMAND first_time_career_tests)

# Audio parity with FH1: the synthetic rule checks, and with --corpus the
# checks over the player's files (SHIFT_GAME_ROOT; exit 77 without).
add_executable(audio_parity_tests audio_parity_tests.cpp)
target_link_libraries(audio_parity_tests PRIVATE shift_audio shift_traffic)
add_test(NAME audio_parity_tests COMMAND audio_parity_tests)
add_test(NAME audio_parity_corpus COMMAND audio_parity_tests --corpus)
set_tests_properties(audio_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS corpus)

add_executable(data_tests data_tests.cpp)
target_link_libraries(data_tests PRIVATE shift_data)
add_test(NAME data_tests COMMAND data_tests)

# Counts over the player's own files (FORMAT-CARS Tests). Skipped (exit 77)
# unless SHIFT_GAME_ROOT names the disc and, for the DLC counts,
# SHIFT_STATE_ROOT the launcher state root with the installed packages.
add_test(NAME car_corpus_counts COMMAND car-corpus --check)
set_tests_properties(car_corpus_counts PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1800 LABELS corpus)

# The stand-in world over the player's Colorado (skipped, exit 77, without
# SHIFT_GAME_ROOT). The first run builds a model index in the temp folder.
add_executable(world_tests world_tests.cpp)
target_link_libraries(world_tests PRIVATE shift_world)
add_test(NAME world_tests COMMAND world_tests)
set_tests_properties(world_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS corpus)

# Colorado's collision census (COLLISION.md Tests) over the player's files
# (skipped, exit 77, without SHIFT_GAME_ROOT).
add_executable(collision_tests collision_tests.cpp)
target_link_libraries(collision_tests PRIVATE shift_world)
add_test(NAME collision_tests COMMAND collision_tests)
set_tests_properties(collision_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS corpus)

# SPEC-CAR-PHYSICS on the R34's rows: unit checks and scenarios A, B and the
# turn circle on the analytic ground (skipped, exit 77, without
# SHIFT_GAME_ROOT).
add_executable(physics_tests physics_tests.cpp)
target_link_libraries(physics_tests PRIVATE shift_drive)
add_test(NAME physics_tests COMMAND physics_tests)
set_tests_properties(physics_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# SPEC-CAMERAS: the five driving cameras of two cars parked, from the
# player's files (skipped, exit 77, without SHIFT_GAME_ROOT).
add_executable(camera_tests camera_tests.cpp)
target_link_libraries(camera_tests PRIVATE shift_drive)
add_test(NAME camera_tests COMMAND camera_tests)
set_tests_properties(camera_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(rumble_tests rumble_tests.cpp)
target_link_libraries(rumble_tests PRIVATE shift_drive)
add_test(NAME rumble_tests COMMAND rumble_tests)

add_executable(controls_tests controls_tests.cpp)
target_link_libraries(controls_tests PRIVATE shift_drive)
add_test(NAME controls_tests COMMAND controls_tests)

add_executable(wheel_dualsense_tests wheel_dualsense_tests.cpp ../apps/carview/ui.cpp ../apps/carview/ui4_chrome.cpp)
target_include_directories(wheel_dualsense_tests PRIVATE ../apps/carview)
target_link_libraries(wheel_dualsense_tests PRIVATE shift_drive fh1data)
add_test(NAME wheel_dualsense_tests COMMAND wheel_dualsense_tests)

add_executable(camera_telemetry_tests camera_telemetry_tests.cpp ../apps/carview/camera_editor.cpp
               ../apps/carview/engine_overlay_ui.cpp
               ../apps/carview/ui.cpp ../apps/carview/ui4_chrome.cpp)
target_include_directories(camera_telemetry_tests PRIVATE ../apps/carview)
target_link_libraries(camera_telemetry_tests PRIVATE shift_drive fh1data shift_ui)
add_test(NAME camera_telemetry_tests COMMAND camera_telemetry_tests)

add_executable(trainer_pacing_tests trainer_pacing_tests.cpp
               ../apps/carview/trainer_overlay.cpp
               ../apps/carview/camera_editor.cpp
               ../apps/carview/autoshow.cpp
               ../apps/carview/upgrade_shop.cpp
               ../apps/carview/hub_scene.cpp)
target_include_directories(trainer_pacing_tests PRIVATE ../apps/carview)
target_link_libraries(trainer_pacing_tests PRIVATE carview_render carview_hud shift_cutscene shift_race shift_freeroam shift_garage shift_drive
                      shift_cars shift_stb shift_sqlite3)
add_test(NAME trainer_pacing_tests COMMAND trainer_pacing_tests)

# SPEC-TRAFFIC: the road map, the settings and the time-of-day factor over
# the player's files (skipped, exit 77, without SHIFT_GAME_ROOT).
add_executable(traffic_tests traffic_tests.cpp)
target_link_libraries(traffic_tests PRIVATE shift_traffic)
add_test(NAME traffic_tests COMMAND traffic_tests)
set_tests_properties(traffic_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# carview's windowed start-up: SDL with video, gamepad and audio under the
# dummy drivers (a build without SDL audio failed only at a player's start).
add_executable(sdl_init_tests sdl_init_tests.cpp)
target_link_libraries(sdl_init_tests PRIVATE SDL3::SDL3-static)
add_test(NAME sdl_init_tests COMMAND sdl_init_tests)

add_executable(handbrake_tests handbrake_tests.cpp)
target_link_libraries(handbrake_tests PRIVATE shift_drive)
add_test(NAME handbrake_tests COMMAND handbrake_tests)
set_tests_properties(handbrake_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

add_executable(freeroam_tests freeroam_tests.cpp)
target_link_libraries(freeroam_tests PRIVATE shift_freeroam)
add_test(NAME freeroam_tests COMMAND freeroam_tests)

# Free-roam (co-op) sponsor challenges (PROG-11) on synthetic XML; the corpus
# run reads FreeRoamChallenges.xml/.str from the disc (exit 77 without
# SHIFT_GAME_ROOT, a failure when it is set and the data does not load).
add_executable(freeroam_challenges_tests freeroam_challenges_tests.cpp)
target_link_libraries(freeroam_challenges_tests PRIVATE shift_freeroam shift_drive fh1data)
add_test(NAME freeroam_challenges_tests COMMAND freeroam_challenges_tests)
add_test(NAME freeroam_challenges_corpus COMMAND freeroam_challenges_tests --corpus)
set_tests_properties(freeroam_challenges_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

add_executable(club_tests club_tests.cpp)
target_link_libraries(club_tests PRIVATE shift_freeroam fh1data shift_drive)
add_test(NAME club_tests COMMAND club_tests)

add_executable(radio_tests radio_tests.cpp)
target_link_libraries(radio_tests PRIVATE shift_audio)
add_test(NAME radio_tests COMMAND radio_tests)

add_executable(runtime_radio_tests runtime_radio_tests.cpp)
target_link_libraries(runtime_radio_tests PRIVATE shift_audio)
if(MSVC)
  target_compile_options(runtime_radio_tests PRIVATE /W4)
else()
  target_compile_options(runtime_radio_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME runtime_radio_tests COMMAND runtime_radio_tests)

add_executable(race_tests race_tests.cpp)
target_link_libraries(race_tests PRIVATE shift_race)
add_test(NAME race_tests COMMAND race_tests)

add_executable(reset_rules_corpus_tests reset_rules_corpus_tests.cpp)
target_link_libraries(reset_rules_corpus_tests PRIVATE shift_race)
add_test(NAME reset_rules_corpus_tests COMMAND reset_rules_corpus_tests)
set_tests_properties(reset_rules_corpus_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

add_executable(rally_tests rally_tests.cpp)
target_link_libraries(rally_tests PRIVATE shift_race shift_garage shift_audio shift_data shift_drive)
add_test(NAME rally_tests COMMAND rally_tests)

# Every string-table lookup the sources make by name resolves in the
# player's tables; the corpus run needs SHIFT_GAME_ROOT and SHIFT_STATE_ROOT
# (exit 77 without).
add_executable(string_refs_tests string_refs_tests.cpp)
target_compile_definitions(string_refs_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(string_refs_tests PRIVATE shift_race shift_cars fh1data)
add_test(NAME string_refs_tests COMMAND string_refs_tests)
add_test(NAME string_refs_corpus COMMAND string_refs_tests --corpus)
set_tests_properties(string_refs_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# The Pinyon Shift reference save's counts (FORMAT-PROFILE Tests) over the
# plaintext exports in out/profile (skipped, exit 77, without them).
add_test(NAME profile_import_counts COMMAND profile-import --check ${CMAKE_SOURCE_DIR}/out/profile)
set_tests_properties(profile_import_counts PROPERTIES SKIP_RETURN_CODE 77 LABELS corpus)

add_executable(garage_tests garage_tests.cpp)
target_link_libraries(garage_tests PRIVATE shift_garage)
add_test(NAME garage_tests COMMAND garage_tests)

# The pause menu's settings page (plain C++).
add_executable(settings_tests settings_tests.cpp ../apps/carview/settings_page.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(settings_tests PRIVATE ../apps/carview)
target_link_libraries(settings_tests PRIVATE shift_drive shift_race shift_core)
add_test(NAME settings_tests COMMAND settings_tests)

add_executable(ui_tests ui_tests.cpp ../apps/carview/ui.cpp ../apps/carview/ui4_chrome.cpp
               ../games/fh1/gameplay/events_page.cpp ../apps/carview/hud.cpp)
target_include_directories(ui_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
target_link_libraries(ui_tests PRIVATE carview_hud shift_stb fh1data shift_race shift_garage shift_freeroam)
add_test(NAME ui_tests COMMAND ui_tests)

add_executable(race_flow_tests race_flow_tests.cpp)
target_include_directories(race_flow_tests PRIVATE ../apps/carview)
target_link_libraries(race_flow_tests PRIVATE carview_hud)
add_test(NAME race_flow_tests COMMAND race_flow_tests)

add_executable(event_skill_xp_tests event_skill_xp_tests.cpp)
target_link_libraries(event_skill_xp_tests PRIVATE shift_race shift_vfs)
add_test(NAME event_skill_xp_tests COMMAND event_skill_xp_tests)

add_executable(nextgen_xb1_graphics_tests nextgen_xb1_graphics_tests.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp
               ../apps/carview/render/nextgen_settings.cpp ../apps/carview/render/nextgen_frame_sync.cpp
               ../apps/carview/render/xb1_tod_curves.cpp
               ../apps/carview/render/weather_state.cpp ../apps/carview/render/weather_vfx.cpp
               ../apps/carview/rt_logic.cpp)
target_include_directories(nextgen_xb1_graphics_tests PRIVATE ../apps/carview ../libs/forzatech_render/include ../libs/world/include ../libs/fh1data/include ../libs/drive/include)
target_link_libraries(nextgen_xb1_graphics_tests PRIVATE shift_core)
add_test(NAME nextgen_xb1_graphics_tests COMMAND nextgen_xb1_graphics_tests)

# Slice 11: render scale / HUD / HDR / upscaler fallbacks / .cube reader / frame stats (no Vulkan).
add_executable(render_modern_tests render_modern_tests.cpp ../apps/carview/render/modern_core.cpp
               ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp
               ../apps/carview/perf_overlay.cpp ../apps/carview/engine_overlay_ui.cpp ../apps/carview/frame_inspector.cpp
               ../apps/carview/upscaler.cpp ../apps/carview/ui.cpp
               ../apps/carview/platform_support.cpp)
target_include_directories(render_modern_tests PRIVATE ../apps/carview)
target_link_libraries(render_modern_tests PRIVATE shift_stb fh1data shift_ui shift_core SDL3::SDL3-static)
add_test(NAME render_modern_tests COMMAND render_modern_tests)
add_executable(windows_perf_policy_tests windows_perf_policy_tests.cpp ../apps/carview/windows_perf_policy.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(windows_perf_policy_tests PRIVATE ../apps/carview)
target_link_libraries(windows_perf_policy_tests PRIVATE shift_core)
add_test(NAME windows_perf_policy_tests COMMAND windows_perf_policy_tests)
add_executable(benchmark_tests benchmark_tests.cpp ../apps/carview/benchmark.cpp
               ../apps/carview/perf_overlay.cpp ../apps/carview/engine_overlay_ui.cpp ../apps/carview/ui.cpp)
target_include_directories(benchmark_tests PRIVATE ../apps/carview)
target_link_libraries(benchmark_tests PRIVATE shift_stb fh1data shift_ui)
add_test(NAME benchmark_tests COMMAND benchmark_tests)

add_executable(playtest_recorder_tests playtest_recorder_tests.cpp ../apps/carview/playtest_recorder.cpp)
target_include_directories(playtest_recorder_tests PRIVATE ../apps/carview)
target_link_libraries(playtest_recorder_tests PRIVATE shift_stb)
add_test(NAME playtest_recorder_tests COMMAND playtest_recorder_tests)
# Slice 11: the GPU-driven world's arena allocator, resident set, draw table and culling rule (no Vulkan).
add_executable(world_gpu_tests world_gpu_tests.cpp ../apps/carview/world_gpu_logic.cpp)
target_include_directories(world_gpu_tests PRIVATE ../apps/carview)
add_test(NAME world_gpu_tests COMMAND world_gpu_tests)

# Hardware Ray Tracing & Path Tracing capability negotiation, tier clamping, BVH masks, BLAS LRU & settings (no Vulkan).
add_executable(rt_logic_tests rt_logic_tests.cpp ../apps/carview/rt_logic.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp
               ../apps/carview/settings_page.cpp)
target_include_directories(rt_logic_tests PRIVATE ../apps/carview)
target_link_libraries(rt_logic_tests PRIVATE shift_drive shift_race shift_core)
add_test(NAME rt_logic_tests COMMAND rt_logic_tests)

add_executable(career_tests career_tests.cpp)
target_link_libraries(career_tests PRIVATE shift_race shift_freeroam shift_drive shift_data)
add_test(NAME career_tests COMMAND career_tests)
# PostRaceOptions mileage rules over the player's files (exit 77 without SHIFT_GAME_ROOT).
add_test(NAME post_race_options_corpus COMMAND career_tests --corpus)
set_tests_properties(post_race_options_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

add_executable(carview_drive_tests carview_drive_tests.cpp)
target_include_directories(carview_drive_tests PRIVATE ../apps/carview)
target_link_libraries(carview_drive_tests PRIVATE shift_world shift_drive shift_audio)
add_test(NAME carview_drive_tests COMMAND carview_drive_tests)

add_executable(world_texture_lru_tests world_texture_lru_tests.cpp)
target_include_directories(world_texture_lru_tests PRIVATE ../apps/carview)
add_test(NAME world_texture_lru_tests COMMAND world_texture_lru_tests)

add_executable(tod_tests tod_tests.cpp)
target_link_libraries(tod_tests PRIVATE shift_world)
add_test(NAME tod_tests COMMAND tod_tests)

add_executable(vfx_tests vfx_tests.cpp)
target_link_libraries(vfx_tests PRIVATE shift_world)
add_test(NAME vfx_tests COMMAND vfx_tests)

add_executable(smashables_tests smashables_tests.cpp)
target_link_libraries(smashables_tests PRIVATE shift_world)
add_test(NAME smashables_tests COMMAND smashables_tests)

add_executable(world_polish_tests world_polish_tests.cpp ../apps/carview/settings_page.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(world_polish_tests PRIVATE ../apps/carview)
target_link_libraries(world_polish_tests PRIVATE shift_world shift_drive shift_race shift_core)
add_test(NAME world_polish_tests COMMAND world_polish_tests)

add_executable(world_collision_filter_tests world_collision_filter_tests.cpp)
target_include_directories(world_collision_filter_tests PRIVATE ../libs/world/src)
target_link_libraries(world_collision_filter_tests PRIVATE shift_world)
add_test(NAME world_collision_filter_tests COMMAND world_collision_filter_tests)

add_executable(lamps_tests lamps_tests.cpp)
target_link_libraries(lamps_tests PRIVATE shift_drive fh1data)
add_test(NAME lamps_tests COMMAND lamps_tests)

add_executable(sh_probes_tests sh_probes_tests.cpp)
target_link_libraries(sh_probes_tests PRIVATE fh1data)
add_test(NAME sh_probes_tests COMMAND sh_probes_tests)

add_executable(gps_tests gps_tests.cpp ../apps/carview/settings_page.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(gps_tests PRIVATE ../apps/carview)
target_link_libraries(gps_tests PRIVATE shift_traffic shift_audio shift_drive shift_race shift_core)
add_test(NAME gps_tests COMMAND gps_tests)

add_executable(road_discovery_tests road_discovery_tests.cpp ../apps/carview/map_view.cpp ../apps/carview/map_anim.cpp
               ../apps/carview/settings_page.cpp ../apps/carview/render/modern_core.cpp
               ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(road_discovery_tests PRIVATE ../apps/carview)
target_link_libraries(road_discovery_tests PRIVATE shift_freeroam shift_traffic shift_profile shift_drive fh1data shift_audio shift_race shift_core)
add_test(NAME road_discovery_tests COMMAND road_discovery_tests)

add_executable(outpost_tests outpost_tests.cpp)
target_link_libraries(outpost_tests PRIVATE shift_freeroam shift_drive fh1data shift_audio)
add_test(NAME outpost_tests COMMAND outpost_tests)

add_executable(pi_tuning_tests pi_tuning_tests.cpp)
target_include_directories(pi_tuning_tests PRIVATE ../libs/race/include)
target_link_libraries(pi_tuning_tests PRIVATE shift_garage shift_drive shift_cars shift_sqlite3)
add_test(NAME pi_tuning_tests COMMAND pi_tuning_tests)

add_executable(visual_upgrades_tests visual_upgrades_tests.cpp)
target_link_libraries(visual_upgrades_tests PRIVATE shift_cars)
add_test(NAME visual_upgrades_tests COMMAND visual_upgrades_tests)

add_executable(cars_visual_parity_tests ../libs/cars/tests/cars_visual_parity_tests.cpp)
target_link_libraries(cars_visual_parity_tests PRIVATE shift_cars)
add_test(NAME cars_visual_parity_tests COMMAND cars_visual_parity_tests)

add_executable(hub_shop_tests hub_shop_tests.cpp
  ../apps/carview/autoshow.cpp
  ../apps/carview/upgrade_shop.cpp
  ../apps/carview/hub_scene.cpp)
target_include_directories(hub_shop_tests PRIVATE ../apps/carview)
target_link_libraries(hub_shop_tests PRIVATE carview_render carview_hud shift_cutscene shift_freeroam shift_garage shift_race shift_drive shift_cars shift_sqlite3)
add_test(NAME hub_shop_tests COMMAND hub_shop_tests)

add_executable(livery_damage_tests livery_damage_tests.cpp
  ../apps/carview/autoshow.cpp
  ../apps/carview/upgrade_shop.cpp
  ../apps/carview/hub_scene.cpp
  ../apps/carview/livery_editor.cpp
  ../apps/carview/settings_page.cpp)
target_include_directories(livery_damage_tests PRIVATE ../apps/carview)
target_link_libraries(livery_damage_tests PRIVATE carview_render carview_hud shift_cutscene shift_freeroam shift_garage shift_race shift_drive shift_cars shift_sqlite3 shift_stb)
add_test(NAME livery_damage_tests COMMAND livery_damage_tests)

add_executable(acoustics_vo_radio_tests acoustics_vo_radio_tests.cpp)
target_link_libraries(acoustics_vo_radio_tests PRIVATE shift_audio fh1data)
add_test(NAME acoustics_vo_radio_tests COMMAND acoustics_vo_radio_tests)

# Slice 13A: the modding platform (a sample native mod for the plugin test).
add_library(shift_test_mod_plugin MODULE mod_plugin_sample.c)
target_include_directories(shift_test_mod_plugin PRIVATE ../libs/cars/include)
add_executable(mods_tests mods_tests.cpp)
target_link_libraries(mods_tests PRIVATE shift_cars shift_sqlite3 fh1data)
if(TARGET shift_stb)
  target_link_libraries(mods_tests PRIVATE shift_stb)
endif()
add_dependencies(mods_tests shift_test_mod_plugin)
target_compile_definitions(mods_tests PRIVATE SHIFT_TEST_PLUGIN="$<TARGET_FILE:shift_test_mod_plugin>")
add_test(NAME mods_tests COMMAND mods_tests)
set_tests_properties(mods_tests PROPERTIES TIMEOUT 300)

add_executable(save_ecosystem_tests save_ecosystem_tests.cpp)
target_link_libraries(save_ecosystem_tests PRIVATE shift_profile shift_drive shift_garage fh1data shift_sqlite3)
add_test(NAME save_ecosystem_tests COMMAND save_ecosystem_tests)

# Importing an original profile resumes where it was (PROG-13/14/15):
# synthetic always; the two reference saves with SHIFT_GAME_ROOT and
# SHIFT_STATE_ROOT (exports from SHIFT_PROFILE_EXPORTS, else
# <SHIFT_STATE_ROOT>/../profile; skipped, exit 77, without them).
add_executable(save_import_tests save_import_tests.cpp)
target_link_libraries(save_import_tests PRIVATE shift_profile shift_race shift_freeroam shift_drive shift_garage
                      shift_sqlite3)
add_test(NAME save_import_tests COMMAND save_import_tests)
add_executable(save_import_corpus_tests save_import_corpus_tests.cpp)
target_link_libraries(save_import_corpus_tests PRIVATE shift_profile shift_race shift_freeroam shift_drive
                      shift_garage)
add_test(NAME save_import_corpus_tests COMMAND save_import_corpus_tests)
set_tests_properties(save_import_corpus_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS corpus)

if(SHIFT_BUILD_CARVIEW)
  add_executable(mods_saves_ui_tests mods_saves_ui_tests.cpp
    ../apps/carview/mods_page.cpp
    ../apps/carview/save_sync_ui.cpp
    ../apps/carview/ui_widgets.cpp
    ../games/fh1/gameplay/events_page.cpp
    ../apps/carview/settings_page.cpp)
  target_include_directories(mods_saves_ui_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(mods_saves_ui_tests PRIVATE carview_render carview_hud shift_cars shift_profile shift_freeroam shift_race
                        shift_garage shift_drive shift_stb fh1data shift_sqlite3)
  add_test(NAME mods_saves_ui_tests COMMAND mods_saves_ui_tests)
endif()

if(SHIFT_BUILD_CARVIEW)
  add_executable(fmv_story_tests fmv_story_tests.cpp
    ../games/fh1/gameplay/story_intro.cpp
    ../apps/carview/settings.cpp
    ../apps/carview/settings_page.cpp)
  target_include_directories(fmv_story_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(fmv_story_tests PRIVATE carview_render carview_fmv shift_audio shift_drive shift_race)
  add_test(NAME fmv_story_tests COMMAND fmv_story_tests)

  # The radio DJ's gameplay triggers (audio/radio_dj.h); the corpus run checks
  # every name against the player's RadioSystem.xml (skipped, exit 77,
  # without SHIFT_GAME_ROOT).
  add_executable(radio_dj_tests radio_dj_tests.cpp
    ../games/fh1/gameplay/story_intro.cpp
    ../apps/carview/settings.cpp
    ../apps/carview/settings_page.cpp)
  target_include_directories(radio_dj_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(radio_dj_tests PRIVATE carview_render carview_fmv shift_audio shift_drive shift_race shift_freeroam)
  add_test(NAME radio_dj_tests COMMAND radio_dj_tests)
  add_test(NAME radio_dj_corpus COMMAND radio_dj_tests --corpus)
  set_tests_properties(radio_dj_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

  add_executable(campaign_flow_tests campaign_flow_tests.cpp
    ../games/fh1/gameplay/campaign_director.cpp
    ../apps/carview/cutscene_runtime.cpp
    ../games/fh1/gameplay/first_time_career_ui.cpp
    ../games/fh1/gameplay/campaign_ui.cpp)
  target_include_directories(campaign_flow_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(campaign_flow_tests PRIVATE carview_render carview_hud carview_audio carview_fmv shift_race shift_cutscene shift_audio shift_drive
                        shift_cars)
  add_test(NAME campaign_flow_tests COMMAND campaign_flow_tests)

  add_executable(ui4_cjk_l10n_tests ui4_cjk_l10n_tests.cpp
    ../apps/carview/ui_widgets.cpp
    ../games/fh1/gameplay/events_page.cpp
    ../apps/carview/settings_page.cpp
    ../games/fh1/gameplay/story_intro.cpp)
  target_include_directories(ui4_cjk_l10n_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(ui4_cjk_l10n_tests PRIVATE carview_render carview_hud carview_fmv shift_freeroam shift_race shift_garage shift_drive
                        shift_cars shift_audio shift_stb)
  add_test(NAME ui4_cjk_l10n_tests COMMAND ui4_cjk_l10n_tests)

  add_executable(ui4_parity_tests ui4_parity_tests.cpp
    ../apps/carview/ui_widgets.cpp
    ../apps/carview/map_view.cpp
    ../games/fh1/gameplay/events_page.cpp
    ../apps/carview/autoshow.cpp
    ../apps/carview/upgrade_shop.cpp
    ../apps/carview/hub_scene.cpp
    ../apps/carview/livery_editor.cpp
    ../apps/carview/photo_mode.cpp
    ../apps/carview/replay_view.cpp
    ../apps/carview/achievements.cpp
    ../apps/carview/mods_page.cpp
    ../apps/carview/save_sync_ui.cpp
    ../games/fh1/gameplay/club_view.cpp
    ../apps/carview/camera_editor.cpp
    ../apps/carview/trainer_overlay.cpp
    ../apps/carview/settings_page.cpp)
  target_include_directories(ui4_parity_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(ui4_parity_tests PRIVATE carview_render carview_hud shift_cutscene shift_freeroam shift_traffic shift_race shift_garage
                        shift_drive shift_cars shift_audio shift_profile shift_stb shift_sqlite3)
  add_test(NAME ui4_parity_tests COMMAND ui4_parity_tests)

  # Scene-driven screens (docs/UI_SCENE_SCREENS.md) against the game files.
  add_executable(scene_screen_tests scene_screen_tests.cpp
    ../apps/carview/ui_widgets.cpp
    ../games/fh1/gameplay/events_page.cpp
    ../apps/carview/settings_page.cpp
    ../games/fh1/gameplay/story_intro.cpp)
  target_include_directories(scene_screen_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(scene_screen_tests PRIVATE carview_render carview_hud carview_fmv shift_freeroam shift_race shift_garage
                        shift_drive shift_cars shift_audio shift_stb)
  add_test(NAME scene_screen_tests COMMAND scene_screen_tests)
  set_tests_properties(scene_screen_tests PROPERTIES LABELS corpus SKIP_RETURN_CODE 77)

  # The title update's 1000 Club and Horizon Rally screens and rules.
  foreach(t club_rally_tests club_rally_corpus_tests)
    add_executable(${t} ${t}.cpp
      ../apps/carview/ui_widgets.cpp
      ../games/fh1/gameplay/events_page.cpp
      ../games/fh1/gameplay/club_menu.cpp
      ../games/fh1/gameplay/club_screens.cpp
      ../apps/carview/settings_page.cpp
      ../games/fh1/gameplay/story_intro.cpp)
    target_include_directories(${t} PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
    target_link_libraries(${t} PRIVATE carview_render carview_hud carview_fmv shift_freeroam shift_race shift_garage
                          shift_drive shift_cars shift_audio shift_stb)
    add_test(NAME ${t} COMMAND ${t})
  endforeach()
  set_tests_properties(club_rally_corpus_tests PROPERTIES LABELS corpus SKIP_RETURN_CODE 77)
endif()

add_executable(photo_mode_tests photo_mode_tests.cpp ../apps/carview/photo_mode.cpp ../apps/carview/screens/photo_mode_session.cpp
               ../apps/carview/ui.cpp ../apps/carview/ui4_chrome.cpp ../apps/carview/settings_page.cpp
               ../apps/carview/render/modern_core.cpp ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp ../apps/carview/rt_logic.cpp)
target_include_directories(photo_mode_tests PRIVATE ../apps/carview)
target_link_libraries(photo_mode_tests PRIVATE carview_hud shift_drive shift_stb fh1data shift_volk shift_rhi shift_race shift_core)
add_test(NAME photo_mode_tests COMMAND photo_mode_tests)

add_executable(replay_tests replay_tests.cpp ../apps/carview/replay_view.cpp ../apps/carview/ui.cpp
               ../apps/carview/ui4_chrome.cpp)
target_include_directories(replay_tests PRIVATE ../apps/carview)
target_link_libraries(replay_tests PRIVATE carview_hud shift_drive fh1data)
add_test(NAME replay_tests COMMAND replay_tests)

add_executable(achievements_tests achievements_tests.cpp ../apps/carview/achievements.cpp ../apps/carview/ui.cpp
               ../apps/carview/ui4_chrome.cpp)
target_include_directories(achievements_tests PRIVATE ../apps/carview)
target_link_libraries(achievements_tests PRIVATE carview_hud fh1data shift_drive shift_freeroam shift_stb shift_race shift_garage)
add_test(NAME achievements_tests COMMAND achievements_tests)
# The title's 70-entry achievement table from the content packages' spa.bin
# under SHIFT_STATE_ROOT (or SHIFT_SPA_ROOT); exit 77 with neither set.
add_test(NAME achievements_corpus COMMAND achievements_tests --corpus)
set_tests_properties(achievements_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

if(SHIFT_BUILD_CARVIEW)
  add_executable(showroom_vram_tests showroom_vram_tests.cpp)
  target_link_libraries(showroom_vram_tests PRIVATE carview_render)
  add_test(NAME showroom_vram_tests COMMAND showroom_vram_tests)
  set_tests_properties(showroom_vram_tests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(platform_touch_tests platform_touch_tests.cpp)
  target_link_libraries(platform_touch_tests PRIVATE carview_render)
  add_test(NAME platform_touch_tests COMMAND platform_touch_tests)

  add_executable(playability_fixes_tests playability_fixes_tests.cpp)
  target_link_libraries(playability_fixes_tests PRIVATE carview_render shift_drive shift_world)
  add_test(NAME playability_fixes_tests COMMAND playability_fixes_tests)

  add_executable(carview_modern_runtime_tests carview_modern_runtime_tests.cpp)
  target_link_libraries(carview_modern_runtime_tests PRIVATE carview_render shift_rhi shift_world shift_drive fh1data)
  if(MSVC)
    target_compile_options(carview_modern_runtime_tests PRIVATE /W4)
  else()
    target_compile_options(carview_modern_runtime_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME carview_modern_runtime_tests COMMAND carview_modern_runtime_tests)
  set_tests_properties(carview_modern_runtime_tests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(rhi_shader_compat_tests rhi_shader_compat_tests.cpp)
  target_link_libraries(rhi_shader_compat_tests PRIVATE carview_render)
  target_compile_definitions(rhi_shader_compat_tests PRIVATE SHIFT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME rhi_shader_compat_tests COMMAND rhi_shader_compat_tests)

  add_executable(platform_hardening_tests platform_hardening_tests.cpp ../apps/carview/display_hdr_win.cpp)
  target_include_directories(platform_hardening_tests PRIVATE ../apps/carview)
  target_link_libraries(platform_hardening_tests PRIVATE carview_render fh1data shift_rhi)
  if(MSVC)
    target_compile_options(platform_hardening_tests PRIVATE /W4)
  else()
    target_compile_options(platform_hardening_tests PRIVATE -Wall -Wextra)
  endif()
  target_compile_definitions(platform_hardening_tests PRIVATE SHIFT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME platform_hardening_tests COMMAND platform_hardening_tests)
endif()

if(SHIFT_BUILD_LAUNCHER)
  add_executable(launcher_tests launcher_tests.cpp)
  target_link_libraries(launcher_tests PRIVATE shift_launcher_core)
  add_test(NAME launcher_tests COMMAND launcher_tests)

  add_executable(launcher_game_context_tests launcher_game_context_tests.cpp
    ../apps/launcher/launcher_state_sync.cpp)
  target_include_directories(launcher_game_context_tests PRIVATE ../apps/carview)
  target_link_libraries(launcher_game_context_tests PRIVATE shift_launcher_core)
  if(MSVC)
    target_compile_options(launcher_game_context_tests PRIVATE /W4)
  else()
    target_compile_options(launcher_game_context_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME launcher_game_context_tests COMMAND launcher_game_context_tests)
endif()

add_executable(rhi_tests rhi_tests.cpp)
target_link_libraries(rhi_tests PRIVATE shift_rhi)
if(MSVC)
  target_compile_options(rhi_tests PRIVATE /W4)
else()
  target_compile_options(rhi_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_tests COMMAND rhi_tests)

add_executable(rhi_parity_tests rhi_parity_tests.cpp)
target_link_libraries(rhi_parity_tests PRIVATE shift_rhi)
if(MSVC)
  target_compile_options(rhi_parity_tests PRIVATE /W4)
else()
  target_compile_options(rhi_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_parity_tests COMMAND rhi_parity_tests)

add_executable(rhi_render_graph_tests rhi_render_graph_tests.cpp)
target_link_libraries(rhi_render_graph_tests PRIVATE shift_rhi fh1data)
if(MSVC)
  target_compile_options(rhi_render_graph_tests PRIVATE /W4)
else()
  target_compile_options(rhi_render_graph_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_render_graph_tests COMMAND rhi_render_graph_tests)

add_executable(rhi_vis_buffer_tests rhi_vis_buffer_tests.cpp)
target_link_libraries(rhi_vis_buffer_tests PRIVATE shift_rhi)
if(MSVC)
  target_compile_options(rhi_vis_buffer_tests PRIVATE /W4)
else()
  target_compile_options(rhi_vis_buffer_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_vis_buffer_tests COMMAND rhi_vis_buffer_tests)

add_executable(rhi_xenos_detile_tests rhi_xenos_detile_tests.cpp)
target_link_libraries(rhi_xenos_detile_tests PRIVATE shift_rhi fh1data)
if(MSVC)
  target_compile_options(rhi_xenos_detile_tests PRIVATE /W4)
else()
  target_compile_options(rhi_xenos_detile_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_xenos_detile_tests COMMAND rhi_xenos_detile_tests)
set_tests_properties(rhi_xenos_detile_tests PROPERTIES SKIP_RETURN_CODE 77)

add_executable(rhi_modern_pipeline_tests rhi_modern_pipeline_tests.cpp)
target_link_libraries(rhi_modern_pipeline_tests PRIVATE shift_rhi)
if(MSVC)
  target_compile_options(rhi_modern_pipeline_tests PRIVATE /W4)
else()
  target_compile_options(rhi_modern_pipeline_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rhi_modern_pipeline_tests COMMAND rhi_modern_pipeline_tests)
set_tests_properties(rhi_modern_pipeline_tests PROPERTIES SKIP_RETURN_CODE 77)

add_executable(native_cache_streaming_tests native_cache_streaming_tests.cpp)
target_link_libraries(native_cache_streaming_tests PRIVATE shift_world shift_drive fh1data)
if(MSVC)
  target_compile_options(native_cache_streaming_tests PRIVATE /W4)
else()
  target_compile_options(native_cache_streaming_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME native_cache_streaming_tests COMMAND native_cache_streaming_tests)

add_executable(android_standalone_tests android_standalone_tests.cpp)
target_link_libraries(android_standalone_tests PRIVATE shift_setup)
add_test(NAME android_standalone_tests COMMAND android_standalone_tests)

if(WIN32)
  add_executable(rhi_dx12_tests rhi_dx12_tests.cpp)
  target_link_libraries(rhi_dx12_tests PRIVATE shift_rhi)
  if(MSVC)
    target_compile_options(rhi_dx12_tests PRIVATE /W4)
  else()
    target_compile_options(rhi_dx12_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME rhi_dx12_tests COMMAND rhi_dx12_tests)
endif()

# Progression rules from the game's data (PROG-02/07/08/10/12): synthetic
# checks, and the disc's tables with --corpus (exit 77 without
# SHIFT_GAME_ROOT, a failure when it is set and the data does not load).
add_executable(progression_tests progression_tests.cpp)
target_link_libraries(progression_tests PRIVATE shift_race shift_freeroam shift_garage shift_cars)
add_test(NAME progression_tests COMMAND progression_tests)
add_test(NAME progression_corpus COMMAND progression_tests --corpus)
set_tests_properties(progression_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(asm_kernels_tests asm_kernels_tests.cpp)
target_link_libraries(asm_kernels_tests PRIVATE fh1data shift_audio shift_drive shift_cars shift_world)
if(MSVC)
  target_compile_options(asm_kernels_tests PRIVATE /W4)
else()
  target_compile_options(asm_kernels_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME asm_kernels_tests COMMAND asm_kernels_tests)

# Multi-game Phase 1 (MG-1) architecture tests: synthetic CI + optional multi-disc --corpus.
add_executable(multi_game_arch_tests multi_game_arch_tests.cpp)
target_link_libraries(multi_game_arch_tests PRIVATE shift_core shift_vfs shift_catalog shift_setup shift_data fh1data shift_audio shift_race shift_drive shift_world shift_profile shift_cars shift_game_fh1 shift_game_fh2 shift_game_fm3 shift_game_demo_arcade shift_sqlite3)
if(MSVC)
  target_compile_options(multi_game_arch_tests PRIVATE /W4)
else()
  target_compile_options(multi_game_arch_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME multi_game_arch_tests COMMAND multi_game_arch_tests)
add_test(NAME multi_game_arch_corpus COMMAND multi_game_arch_tests --corpus)
set_tests_properties(multi_game_arch_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# Pillar 2 (MG-2): headless shift_ui / AnarkUiRuntime tests + multi-title --corpus.
add_executable(ui_runtime_tests ui_runtime_tests.cpp)
target_link_libraries(ui_runtime_tests PRIVATE shift_ui shift_vfs shift_forzatech360)
if(MSVC)
  target_compile_options(ui_runtime_tests PRIVATE /W4)
else()
  target_compile_options(ui_runtime_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ui_runtime_tests COMMAND ui_runtime_tests)
add_test(NAME ui_runtime_corpus COMMAND ui_runtime_tests --corpus)
set_tests_properties(ui_runtime_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# Pillar 2A: synthetic real-time multi-title audio mixer tests (lock-free RT DSP + music + VO ducking).
add_executable(multi_game_audio_tests multi_game_audio_tests.cpp)
target_link_libraries(multi_game_audio_tests PRIVATE shift_audio)
if(MSVC)
  target_compile_options(multi_game_audio_tests PRIVATE /W4)
else()
  target_compile_options(multi_game_audio_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME multi_game_audio_tests COMMAND multi_game_audio_tests)

# Pillar 2B + 4A: synthetic multi-game controls, 6-camera rig, 3D cockpit DigitalGauge, active aero,
# multi-car rewind, replay director/TV cameras, driving assists, 3D racing line & pit-stop helpers.
if(SHIFT_BUILD_CARVIEW)
  add_executable(multi_game_camera_controls_tests multi_game_camera_controls_tests.cpp
    ../apps/carview/runtime/control_mapper.cpp
    ../apps/carview/gamepad_db.cpp
    ../apps/carview/runtime/camera_rig.cpp
    ../apps/carview/runtime/replay_buffer.cpp
    ../apps/carview/runtime/replay_director.cpp
    ../apps/carview/runtime/driving_assists.cpp)
  target_include_directories(multi_game_camera_controls_tests PRIVATE ../apps/carview)
  target_link_libraries(multi_game_camera_controls_tests PRIVATE shift_core shift_drive shift_race SDL3::SDL3)
  if(MSVC)
    target_compile_options(multi_game_camera_controls_tests PRIVATE /W4)
  else()
    target_compile_options(multi_game_camera_controls_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME multi_game_camera_controls_tests COMMAND multi_game_camera_controls_tests)
endif()

add_executable(fh2_gameplay_tests fh2_gameplay_tests.cpp)
target_link_libraries(fh2_gameplay_tests PRIVATE shift_game_fh2)
if(MSVC)
  target_compile_options(fh2_gameplay_tests PRIVATE /W4)
else()
  target_compile_options(fh2_gameplay_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_gameplay_tests COMMAND fh2_gameplay_tests)
add_test(NAME fh2_gameplay_corpus COMMAND fh2_gameplay_tests --corpus)
set_tests_properties(fh2_gameplay_corpus PROPERTIES SKIP_RETURN_CODE 77 LABELS corpus)

add_executable(fh2_profile_parity_tests fh2_profile_parity_tests.cpp)
target_link_libraries(fh2_profile_parity_tests PRIVATE shift_game_fh2)
if(MSVC)
  target_compile_options(fh2_profile_parity_tests PRIVATE /W4)
else()
  target_compile_options(fh2_profile_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_profile_parity_tests COMMAND fh2_profile_parity_tests)

add_executable(fm3_gameplay_tests fm3_gameplay_tests.cpp)
target_link_libraries(fm3_gameplay_tests PRIVATE shift_game_fm3)
if(MSVC)
  target_compile_options(fm3_gameplay_tests PRIVATE /W4)
else()
  target_compile_options(fm3_gameplay_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm3_gameplay_tests COMMAND fm3_gameplay_tests)
add_test(NAME fm3_gameplay_corpus COMMAND fm3_gameplay_tests --corpus)
set_tests_properties(fm3_gameplay_corpus PROPERTIES SKIP_RETURN_CODE 77 LABELS corpus)

if(SHIFT_BUILD_CARVIEW)
  add_executable(multi_game_ui4_tests multi_game_ui4_tests.cpp
    ../apps/carview/titles/shared/forzatech_ui_codecs.cpp
    ../apps/carview/ui/ui4_atlas.cpp
    ../apps/carview/ui/ui4_scene_emitter.cpp
    ../apps/carview/ui/ui4_scene_host.cpp
    ../apps/carview/ui/ui4_overlay_screens.cpp
    ../apps/carview/runtime/control_mapper.cpp
    ../apps/carview/gamepad_db.cpp)
  target_include_directories(multi_game_ui4_tests PRIVATE ../apps/carview)
  target_link_libraries(multi_game_ui4_tests PRIVATE carview_render shift_ui shift_vfs shift_forzatech360 shift_game_fh2)
  if(MSVC)
    target_compile_options(multi_game_ui4_tests PRIVATE /W4)
  else()
    target_compile_options(multi_game_ui4_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME multi_game_ui4_tests COMMAND multi_game_ui4_tests)
  add_test(NAME multi_game_ui4_corpus COMMAND multi_game_ui4_tests --corpus)
  set_tests_properties(multi_game_ui4_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

  add_executable(post_race_decision_tests post_race_decision_tests.cpp ../apps/carview/ui.cpp
                 ../apps/carview/ui4_chrome.cpp ../games/fh1/gameplay/events_page.cpp ../apps/carview/hud.cpp)
  target_include_directories(post_race_decision_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(post_race_decision_tests PRIVATE carview_shell carview_hud shift_stb shift_garage shift_freeroam)
  add_test(NAME post_race_decision_tests COMMAND post_race_decision_tests)

  add_executable(multi_game_shell_tests multi_game_shell_tests.cpp
    ../apps/carview/ui.cpp)
  target_include_directories(multi_game_shell_tests PRIVATE ../apps/carview)
  target_link_libraries(multi_game_shell_tests PRIVATE carview_shell shift_drive shift_race shift_cars fh1data)
  if(MSVC)
    target_compile_options(multi_game_shell_tests PRIVATE /W4)
  else()
    target_compile_options(multi_game_shell_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME multi_game_shell_tests COMMAND multi_game_shell_tests)

  add_executable(ui4_phase3_tests ui4_phase3_tests.cpp
    ../apps/carview/ui/ui4_screen_stack.cpp
    ../apps/carview/ui/ui4_scene_toolkit.cpp
    ../apps/carview/ui/ui4_hud_widgets.cpp
    ../apps/carview/screens/map/world_map_ux.cpp)
  target_include_directories(ui4_phase3_tests PRIVATE ../apps/carview "${PROJECT_SOURCE_DIR}")
  target_link_libraries(ui4_phase3_tests PRIVATE carview_render carview_hud shift_ui shift_catalog shift_core)
  if(MSVC)
    target_compile_options(ui4_phase3_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_phase3_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_phase3_tests COMMAND ui4_phase3_tests)
endif()

add_executable(fm4_gameplay_tests fm4_gameplay_tests.cpp)
target_link_libraries(fm4_gameplay_tests PRIVATE shift::game_fm4)
if(MSVC)
  target_compile_options(fm4_gameplay_tests PRIVATE /W4)
else()
  target_compile_options(fm4_gameplay_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_gameplay_tests COMMAND fm4_gameplay_tests)
add_test(NAME fm4_gameplay_corpus COMMAND fm4_gameplay_tests --corpus)
set_tests_properties(fm4_gameplay_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(multi_game_localization_tests multi_game_localization_tests.cpp)
target_link_libraries(multi_game_localization_tests PRIVATE shift_catalog shift_vfs fh1data)
if(MSVC)
  target_compile_options(multi_game_localization_tests PRIVATE /W4)
else()
  target_compile_options(multi_game_localization_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME multi_game_localization_tests COMMAND multi_game_localization_tests)
add_test(NAME multi_game_localization_corpus COMMAND multi_game_localization_tests --corpus)
set_tests_properties(multi_game_localization_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

# Wave D: Real gamedb.slt physics/upgrades/swaps, VFS CarParams & OBB contacts,
# full RaceDirector/AI tiers/checkpoints, assists & step-back Rewind, and FH2 road gameplay.
add_executable(catalog_physics_upgrades_test catalog_physics_upgrades_test.cpp)
target_link_libraries(catalog_physics_upgrades_test PRIVATE shift_catalog shift_sqlite3)
if(MSVC)
  target_compile_options(catalog_physics_upgrades_test PRIVATE /W4)
else()
  target_compile_options(catalog_physics_upgrades_test PRIVATE -Wall -Wextra)
endif()
add_test(NAME catalog_physics_upgrades_test COMMAND catalog_physics_upgrades_test)

add_executable(drive_from_physics_vfs_test drive_from_physics_vfs_test.cpp)
target_link_libraries(drive_from_physics_vfs_test PRIVATE shift_drive)
if(MSVC)
  target_compile_options(drive_from_physics_vfs_test PRIVATE /W4)
else()
  target_compile_options(drive_from_physics_vfs_test PRIVATE -Wall -Wextra)
endif()
add_test(NAME drive_from_physics_vfs_test COMMAND drive_from_physics_vfs_test)

add_executable(vehicle_parity_tests vehicle_parity_tests.cpp)
target_link_libraries(vehicle_parity_tests PRIVATE shift_drive shift_cars)
if(MSVC)
  target_compile_options(vehicle_parity_tests PRIVATE /W4)
else()
  target_compile_options(vehicle_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME vehicle_parity_tests COMMAND vehicle_parity_tests)

add_executable(gearbox_parity_tests gearbox_parity_tests.cpp)
target_link_libraries(gearbox_parity_tests PRIVATE shift_drive shift_cars)
if(MSVC)
  target_compile_options(gearbox_parity_tests PRIVATE /W4)
else()
  target_compile_options(gearbox_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME gearbox_parity_tests COMMAND gearbox_parity_tests)

add_executable(steering_handling_parity_tests steering_handling_parity_tests.cpp
               ../apps/carview/runtime/driving_assists.cpp)
target_include_directories(steering_handling_parity_tests PRIVATE ../apps/carview)
target_link_libraries(steering_handling_parity_tests PRIVATE shift_drive shift_cars shift_race shift_catalog shift_core)
add_test(NAME steering_handling_parity_tests COMMAND steering_handling_parity_tests)

add_executable(pause_settings_menu_tests pause_settings_menu_tests.cpp
               ../apps/carview/screens/engine_pause_menu.cpp
               ../apps/carview/screens/engine_settings_menu.cpp
               ../apps/carview/engine_overlay_ui.cpp
               ../apps/carview/ui.cpp
               ../apps/carview/settings_page.cpp
               ../apps/carview/render/modern_core.cpp
               ../apps/carview/render/modern_settings.cpp ../apps/carview/render/nextgen_settings.cpp
               ../apps/carview/rt_logic.cpp)
target_include_directories(pause_settings_menu_tests PRIVATE ../apps/carview)
target_link_libraries(pause_settings_menu_tests PRIVATE shift_audio shift_drive shift_race shift_ui shift_core fh1data)
add_test(NAME pause_settings_menu_tests COMMAND pause_settings_menu_tests)

add_executable(fh1_contracts_tests fh1_contracts_tests.cpp)
target_link_libraries(fh1_contracts_tests PRIVATE shift_audio shift_drive shift_cutscene shift_world fh1data)
if(MSVC)
  target_compile_options(fh1_contracts_tests PRIVATE /W4)
else()
  target_compile_options(fh1_contracts_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh1_contracts_tests COMMAND fh1_contracts_tests)

add_executable(race_director_wave_d_test race_director_wave_d_test.cpp)
target_link_libraries(race_director_wave_d_test PRIVATE shift_race)
if(MSVC)
  target_compile_options(race_director_wave_d_test PRIVATE /W4)
else()
  target_compile_options(race_director_wave_d_test PRIVATE -Wall -Wextra)
endif()
add_test(NAME race_director_wave_d_test COMMAND race_director_wave_d_test)

add_executable(opponent_recovery_tests opponent_recovery_tests.cpp)
target_link_libraries(opponent_recovery_tests PRIVATE shift_race)
add_test(NAME opponent_recovery_tests COMMAND opponent_recovery_tests)

if(SHIFT_BUILD_CARVIEW)
  add_executable(carview_wave_d_assists_rewind_test carview_wave_d_assists_rewind_test.cpp
    ../apps/carview/runtime/control_mapper.cpp
    ../apps/carview/gamepad_db.cpp
    ../apps/carview/runtime/replay_buffer.cpp
    ../apps/carview/runtime/replay_director.cpp
    ../apps/carview/runtime/driving_assists.cpp
    ../apps/carview/ui.cpp)
  target_include_directories(carview_wave_d_assists_rewind_test PRIVATE ../apps/carview)
  target_link_libraries(carview_wave_d_assists_rewind_test PRIVATE carview_shell shift_drive shift_race shift_cars fh1data SDL3::SDL3)
  if(MSVC)
    target_compile_options(carview_wave_d_assists_rewind_test PRIVATE /W4)
  else()
    target_compile_options(carview_wave_d_assists_rewind_test PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME carview_wave_d_assists_rewind_test COMMAND carview_wave_d_assists_rewind_test)

  add_executable(fh2_road_gameplay_test fh2_road_gameplay_test.cpp
    ../apps/carview/runtime/open_world_traffic_host.cpp
    ../apps/carview/runtime/open_world_traffic_poses.cpp
    ../apps/carview/runtime/open_world_h2h.cpp)
  target_include_directories(fh2_road_gameplay_test PRIVATE ../apps/carview)
  target_link_libraries(fh2_road_gameplay_test PRIVATE shift_drive shift_race shift_traffic shift_freeroam shift_world shift_core)
  if(MSVC)
    target_compile_options(fh2_road_gameplay_test PRIVATE /W4)
  else()
    target_compile_options(fh2_road_gameplay_test PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_road_gameplay_test COMMAND fh2_road_gameplay_test)

  add_executable(parity_v2_tooling_tests parity_v2_tooling_tests.cpp
    ../apps/carview/runtime/preset_config.cpp
    ../apps/carview/runtime/asset_audit.cpp
    ../apps/carview/runtime/control_mapper.cpp
    ../apps/carview/gamepad_db.cpp
    ../apps/carview/runtime/oracle_pad_source.cpp
    ../apps/carview/runtime/live_telemetry_writer.cpp
    ../apps/carview/render/scene_host_async_world.cpp
    ../apps/carview/render/world_chunk_cache.cpp
    ../apps/carview/titles/shared/world_backend_render_source.cpp
    ../apps/carview/titles/shared/forzatech_car_filter.cpp
    ../apps/carview/render/render_depth.cpp
    ../apps/carview/radio_stream_decoder.cpp
    ../apps/carview/ui/ui4_screen_stack.cpp
    ../apps/carview/ui4_tree_export.cpp)
  target_include_directories(parity_v2_tooling_tests PRIVATE ../apps/carview)
  target_link_libraries(parity_v2_tooling_tests PRIVATE carview_render carview_hud shift_core shift_ui shift_world shift_catalog shift_game_fh2)
  if(MSVC)
    target_compile_options(parity_v2_tooling_tests PRIVATE /W4)
  else()
    target_compile_options(parity_v2_tooling_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME parity_v2_tooling_tests COMMAND parity_v2_tooling_tests)

  add_executable(fh2_flow_controller_tests fh2_flow_controller_tests.cpp)
  target_link_libraries(fh2_flow_controller_tests PRIVATE shift_game_fh2 shift_core)
  if(MSVC)
    target_compile_options(fh2_flow_controller_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_flow_controller_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_flow_controller_tests COMMAND fh2_flow_controller_tests)

  add_executable(fh2_slice2_save_flow_tests fh2_slice2_save_flow_tests.cpp)
  target_link_libraries(fh2_slice2_save_flow_tests PRIVATE shift_game_fh2 shift_vfs shift_core)
  if(MSVC)
    target_compile_options(fh2_slice2_save_flow_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_slice2_save_flow_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_slice2_save_flow_tests COMMAND fh2_slice2_save_flow_tests)

  add_executable(fh2_slice3_championship_tests fh2_slice3_championship_tests.cpp)
  target_link_libraries(fh2_slice3_championship_tests PRIVATE shift_game_fh2 shift_race shift_drive shift_vfs shift_core shift_sqlite3)
  if(MSVC)
    target_compile_options(fh2_slice3_championship_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_slice3_championship_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_slice3_championship_tests COMMAND fh2_slice3_championship_tests)

  add_executable(fh2_slice4_freeroam_tests fh2_slice4_freeroam_tests.cpp)
  target_include_directories(fh2_slice4_freeroam_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/fh2/src)
  target_link_libraries(fh2_slice4_freeroam_tests PRIVATE shift_game_fh2 shift_freeroam shift_garage shift_drive shift_vfs shift_core)
  if(MSVC)
    target_compile_options(fh2_slice4_freeroam_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_slice4_freeroam_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_slice4_freeroam_tests COMMAND fh2_slice4_freeroam_tests)

  add_executable(fh2_slice5_garage_tests fh2_slice5_garage_tests.cpp)
  target_link_libraries(fh2_slice5_garage_tests PRIVATE shift_game_fh2 shift_catalog shift_garage shift_vfs shift_core shift_sqlite3)
  if(MSVC)
    target_compile_options(fh2_slice5_garage_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_slice5_garage_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_slice5_garage_tests COMMAND fh2_slice5_garage_tests)

  add_executable(fh2_slice6_activities_rewind_tests fh2_slice6_activities_rewind_tests.cpp
    ../apps/carview/runtime/replay_buffer.cpp)
  target_include_directories(fh2_slice6_activities_rewind_tests PRIVATE ../apps/carview ../games/fh2/src)
  target_link_libraries(fh2_slice6_activities_rewind_tests PRIVATE shift_game_fh2 shift_drive shift_freeroam shift_traffic shift_vfs shift_core)
  if(MSVC)
    target_compile_options(fh2_slice6_activities_rewind_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_slice6_activities_rewind_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_slice6_activities_rewind_tests COMMAND fh2_slice6_activities_rewind_tests)

  add_executable(fh2_m4_career_tests fh2_m4_career_tests.cpp)
  target_link_libraries(fh2_m4_career_tests PRIVATE shift_game_fh2 shift_race shift_vfs shift_core shift_sqlite3)
  if(MSVC)
    target_compile_options(fh2_m4_career_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_m4_career_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_m4_career_tests COMMAND fh2_m4_career_tests)

  add_executable(fh2_m4_soak_tests fh2_m4_soak_tests.cpp)
  target_link_libraries(fh2_m4_soak_tests PRIVATE shift_game_fh2 shift_race shift_vfs shift_core shift_sqlite3)
  if(MSVC)
    target_compile_options(fh2_m4_soak_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_m4_soak_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_m4_soak_tests COMMAND fh2_m4_soak_tests)

  add_executable(fh2_ftue_runner_tests fh2_ftue_runner_tests.cpp
    ../apps/carview/autopilot_pad.cpp
    ../apps/carview/ftue_script_parser.cpp)
  target_include_directories(fh2_ftue_runner_tests PRIVATE ../apps/carview)
  target_link_libraries(fh2_ftue_runner_tests PRIVATE carview_render carview_hud shift_core shift_vfs shift_ui shift_world shift_catalog shift_game_fh2)
  if(MSVC)
    target_compile_options(fh2_ftue_runner_tests PRIVATE /W4)
  else()
    target_compile_options(fh2_ftue_runner_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME fh2_ftue_runner_tests COMMAND fh2_ftue_runner_tests)

  add_executable(driving_shared_core_tests driving_shared_core_tests.cpp
    ../apps/carview/runtime/drive_camera_controller.cpp
    ../apps/carview/runtime/driving_assists.cpp
    ../apps/carview/runtime/oracle_pad_source.cpp
    ../apps/carview/runtime/control_mapper.cpp
    ../apps/carview/gamepad_db.cpp
    ../apps/carview/wave_d_physics_bridge.cpp
    ../apps/carview/ui.cpp)
  target_include_directories(driving_shared_core_tests PRIVATE ../apps/carview)
  target_link_libraries(driving_shared_core_tests PRIVATE carview_shell shift_drive shift_cars shift_catalog shift_vfs shift_race shift_traffic shift_freeroam shift_world shift_core SDL3::SDL3)
  if(MSVC)
    target_compile_options(driving_shared_core_tests PRIVATE /W4)
  else()
    target_compile_options(driving_shared_core_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME driving_shared_core_tests COMMAND driving_shared_core_tests)

  add_executable(graphics_shared_core_tests graphics_shared_core_tests.cpp
    ../apps/carview/runtime/asset_audit.cpp
    ../apps/carview/runtime/session_post.cpp
    ../apps/carview/titles/shared/world_backend_render_source.cpp)
  target_include_directories(graphics_shared_core_tests PRIVATE ../apps/carview ../libs/world/src)
  target_link_libraries(graphics_shared_core_tests PRIVATE carview_render carview_hud shift_core shift_vfs shift_world shift_catalog shift_race shift_audio)
  if(MSVC)
    target_compile_options(graphics_shared_core_tests PRIVATE /W4)
  else()
    target_compile_options(graphics_shared_core_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME graphics_shared_core_tests COMMAND graphics_shared_core_tests)

  add_executable(open_world_traffic_host_tests open_world_traffic_host_tests.cpp
    ../apps/carview/runtime/open_world_traffic_host.cpp
    ../apps/carview/runtime/open_world_traffic_poses.cpp)
  target_include_directories(open_world_traffic_host_tests PRIVATE ../apps/carview)
  target_link_libraries(open_world_traffic_host_tests PRIVATE shift_freeroam shift_traffic shift_drive shift_core)
  if(MSVC)
    target_compile_options(open_world_traffic_host_tests PRIVATE /W4)
  else()
    target_compile_options(open_world_traffic_host_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME open_world_traffic_host_tests COMMAND open_world_traffic_host_tests)

  add_executable(world_streaming_tests world_streaming_tests.cpp)
  target_include_directories(world_streaming_tests PRIVATE ${CMAKE_SOURCE_DIR}/libs/world/src)
  target_link_libraries(world_streaming_tests PRIVATE shift_world shift_drive shift_core)
  if(MSVC)
    target_compile_options(world_streaming_tests PRIVATE /W4)
  else()
    target_compile_options(world_streaming_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME world_streaming_tests COMMAND world_streaming_tests)

  add_executable(ultra_preload_policy_tests ultra_preload_policy_tests.cpp ../apps/carview/render/modern_core.cpp)
  target_include_directories(ultra_preload_policy_tests PRIVATE ../apps/carview ../libs/forzatech_render/include
                                                                ../libs/forzatech_render/src)
  target_link_libraries(ultra_preload_policy_tests PRIVATE shift_world shift_core fh1data)
  if(MSVC)
    target_compile_options(ultra_preload_policy_tests PRIVATE /W4)
  else()
    target_compile_options(ultra_preload_policy_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ultra_preload_policy_tests COMMAND ultra_preload_policy_tests)

  add_executable(start_finish_perf_tests start_finish_perf_tests.cpp)
  target_include_directories(start_finish_perf_tests PRIVATE ../apps/carview ../libs/forzatech_render/include
                                                             ../libs/forzatech_render/src)
  if(MSVC)
    target_compile_options(start_finish_perf_tests PRIVATE /W4)
  else()
    target_compile_options(start_finish_perf_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME start_finish_perf_tests COMMAND start_finish_perf_tests)

  add_executable(vfs_streaming_tests vfs_streaming_tests.cpp)
  target_link_libraries(vfs_streaming_tests PRIVATE shift_vfs fh1data)
  if(MSVC)
    target_compile_options(vfs_streaming_tests PRIVATE /W4)
  else()
    target_compile_options(vfs_streaming_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME vfs_streaming_tests COMMAND vfs_streaming_tests)

  add_executable(ui4_corpus_audit_tests ui4_corpus_audit_tests.cpp)
  target_link_libraries(ui4_corpus_audit_tests PRIVATE shift_ui shift_vfs shift_core fh1data)
  if(MSVC)
    target_compile_options(ui4_corpus_audit_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_corpus_audit_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_corpus_audit_tests COMMAND ui4_corpus_audit_tests)
  add_test(NAME ui4_corpus_audit_corpus COMMAND ui4_corpus_audit_tests --corpus)
  set_tests_properties(ui4_corpus_audit_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

  add_executable(ui4_parser_v4_tests ui4_parser_v4_tests.cpp)
  target_link_libraries(ui4_parser_v4_tests PRIVATE shift_ui shift_vfs shift_core)
  if(MSVC)
    target_compile_options(ui4_parser_v4_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_parser_v4_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_parser_v4_tests COMMAND ui4_parser_v4_tests)
  add_test(NAME ui4_parser_v4_corpus COMMAND ui4_parser_v4_tests --corpus)
  set_tests_properties(ui4_parser_v4_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

  add_executable(ui4_director_tests ui4_director_tests.cpp)
  target_link_libraries(ui4_director_tests PRIVATE shift_ui shift_core)
  if(MSVC)
    target_compile_options(ui4_director_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_director_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_director_tests COMMAND ui4_director_tests)

  add_executable(ui4_vulkan_pass_tests ui4_vulkan_pass_tests.cpp)
  target_include_directories(ui4_vulkan_pass_tests PRIVATE ../apps/carview)
  target_link_libraries(ui4_vulkan_pass_tests PRIVATE carview_render shift_ui shift_core)
  if(MSVC)
    target_compile_options(ui4_vulkan_pass_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_vulkan_pass_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_vulkan_pass_tests COMMAND ui4_vulkan_pass_tests)

  add_executable(ui4_m54_flow_tests ui4_m54_flow_tests.cpp)
  target_include_directories(ui4_m54_flow_tests PRIVATE ../apps/carview)
  target_link_libraries(ui4_m54_flow_tests PRIVATE carview_render shift_ui shift_vfs shift_core)
  if(MSVC)
    target_compile_options(ui4_m54_flow_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_m54_flow_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_m54_flow_tests COMMAND ui4_m54_flow_tests)

  add_executable(ui4_m55_career_screens_tests ui4_m55_career_screens_tests.cpp)
  target_include_directories(ui4_m55_career_screens_tests PRIVATE ../apps/carview)
  target_link_libraries(ui4_m55_career_screens_tests PRIVATE carview_render shift_ui shift_vfs shift_core)
  if(MSVC)
    target_compile_options(ui4_m55_career_screens_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_m55_career_screens_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_m55_career_screens_tests COMMAND ui4_m55_career_screens_tests)

  add_executable(ui4_m56_multigame_tests ui4_m56_multigame_tests.cpp
                 ../apps/carview/ui/ui4_atlas.cpp
                 ../apps/carview/ui/ui4_map_hud_widgets.cpp
                 ../apps/carview/titles/shared/forzatech_ui_codecs.cpp)
  target_include_directories(ui4_m56_multigame_tests PRIVATE ../apps/carview)
  target_link_libraries(ui4_m56_multigame_tests PRIVATE carview_render carview_hud shift_ui shift_vfs shift_core)
  if(MSVC)
    target_compile_options(ui4_m56_multigame_tests PRIVATE /W4)
  else()
    target_compile_options(ui4_m56_multigame_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ui4_m56_multigame_tests COMMAND ui4_m56_multigame_tests)
endif()

add_executable(vfs_fmod_audio_tests vfs_fmod_audio_tests.cpp)
target_link_libraries(vfs_fmod_audio_tests PRIVATE shift_audio shift_vfs shift_core)
if(MSVC)
  target_compile_options(vfs_fmod_audio_tests PRIVATE /W4)
else()
  target_compile_options(vfs_fmod_audio_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME vfs_fmod_audio_tests COMMAND vfs_fmod_audio_tests)
add_test(NAME vfs_fmod_audio_corpus COMMAND vfs_fmod_audio_tests --corpus)
set_tests_properties(vfs_fmod_audio_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(m62_shared_subsystems_tests m62_shared_subsystems_tests.cpp
               ../apps/carview/runtime/session_damage.cpp
               ../apps/carview/runtime/replay_buffer.cpp
               ../apps/carview/runtime/replay_director.cpp
               ../apps/carview/runtime/replay_persistence.cpp
               ../apps/carview/screens/photo_mode_session.cpp
               ../apps/carview/frame_inspector.cpp
               ../apps/carview/perf_overlay.cpp
               ../apps/carview/engine_overlay_ui.cpp
               ../apps/carview/ui.cpp
               ../apps/carview/ui4_chrome.cpp)
target_include_directories(m62_shared_subsystems_tests PRIVATE ../apps/carview)
target_link_libraries(m62_shared_subsystems_tests PRIVATE shift_drive shift_race shift_cutscene shift_traffic shift_world shift_vfs shift_ui shift_core fh1data)
if(MSVC)
  target_compile_options(m62_shared_subsystems_tests PRIVATE /W4)
else()
  target_compile_options(m62_shared_subsystems_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME m62_shared_subsystems_tests COMMAND m62_shared_subsystems_tests)

if(SHIFT_BUILD_CARVIEW)
  add_executable(shared_workshop_livery_tests shared_workshop_livery_tests.cpp
                 ../apps/carview/runtime/vfs_workshop_context.cpp
                 ../apps/carview/runtime/vfs_livery_assets.cpp
                 ../apps/carview/runtime/open_world_fx.cpp
                 ../apps/carview/runtime/open_world_h2h.cpp
                 ../apps/carview/runtime/open_world_traffic_host.cpp
                 ../apps/carview/runtime/open_world_traffic_poses.cpp
                 ../apps/carview/runtime/driving_skill_input.cpp
                 ../apps/carview/runtime/gps_checkpoints.cpp
                 ../apps/carview/screens/shared_workshop_host.cpp
                 ../apps/carview/screens/shared_paint_livery_host.cpp)
  target_include_directories(shared_workshop_livery_tests PRIVATE ../apps/carview)
  target_link_libraries(shared_workshop_livery_tests PRIVATE shift_garage shift_cars shift_drive shift_race shift_traffic shift_freeroam shift_world shift_catalog shift_vfs shift_core shift_stb shift_sqlite3 fh1data)
  if(MSVC)
    target_compile_options(shared_workshop_livery_tests PRIVATE /W4)
  else()
    target_compile_options(shared_workshop_livery_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME shared_workshop_livery_tests COMMAND shared_workshop_livery_tests)
endif()

if(SHIFT_BUILD_FORZATECH_RENDER AND NOT EMSCRIPTEN)
  add_executable(forzatech_render_borrowed_tests forzatech_render_borrowed_tests.cpp)
  target_link_libraries(forzatech_render_borrowed_tests PRIVATE shift_forzatech_render shift_volk)
  if(WIN32)
    add_custom_command(TARGET forzatech_render_borrowed_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:shift_forzatech_render>
        $<TARGET_FILE_DIR:forzatech_render_borrowed_tests>)
  endif()
  add_test(NAME forzatech_render_borrowed_tests COMMAND forzatech_render_borrowed_tests)
  set_tests_properties(forzatech_render_borrowed_tests PROPERTIES SKIP_RETURN_CODE 77)
endif()

add_executable(crowd_anim_tests crowd_anim_tests.cpp)
target_include_directories(crowd_anim_tests PRIVATE ../libs/world/src)
target_link_libraries(crowd_anim_tests PRIVATE shift_world fh1data)
if(MSVC)
  target_compile_options(crowd_anim_tests PRIVATE /W4)
else()
  target_compile_options(crowd_anim_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME crowd_anim_tests COMMAND crowd_anim_tests)

add_executable(world_material_constants_tests world_material_constants_tests.cpp
               ../apps/carview/render/world_material_ssbo.cpp)
target_include_directories(world_material_constants_tests PRIVATE ../apps/carview)
target_link_libraries(world_material_constants_tests PRIVATE shift_world)
if(MSVC)
  target_compile_options(world_material_constants_tests PRIVATE /W4)
else()
  target_compile_options(world_material_constants_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME world_material_constants_tests COMMAND world_material_constants_tests)

add_executable(emissive_reflection_parity_tests emissive_reflection_parity_tests.cpp
               ../apps/carview/render/modern_core.cpp)
target_include_directories(emissive_reflection_parity_tests PRIVATE ../apps/carview)
target_link_libraries(emissive_reflection_parity_tests PRIVATE shift_world shift_core)
add_test(NAME emissive_reflection_parity_tests COMMAND emissive_reflection_parity_tests)

add_executable(world_pvs_lod_tests world_pvs_lod_tests.cpp)
target_link_libraries(world_pvs_lod_tests PRIVATE shift_world fh1data)
if(MSVC)
  target_compile_options(world_pvs_lod_tests PRIVATE /W4)
else()
  target_compile_options(world_pvs_lod_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME world_pvs_lod_tests COMMAND world_pvs_lod_tests)

add_executable(tree_billboard_wind_tests tree_billboard_wind_tests.cpp)
target_include_directories(tree_billboard_wind_tests PRIVATE ../libs/world/src)
target_link_libraries(tree_billboard_wind_tests PRIVATE shift_world fh1data)
if(MSVC)
  target_compile_options(tree_billboard_wind_tests PRIVATE /W4)
else()
  target_compile_options(tree_billboard_wind_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME tree_billboard_wind_tests COMMAND tree_billboard_wind_tests)

add_executable(gr2_curve_eval_tests gr2_curve_eval_tests.cpp)
target_link_libraries(gr2_curve_eval_tests PRIVATE shift_world)
if(MSVC)
  target_compile_options(gr2_curve_eval_tests PRIVATE /W4)
else()
  target_compile_options(gr2_curve_eval_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME gr2_curve_eval_tests COMMAND gr2_curve_eval_tests)

add_executable(pgeo_anim_ownership_tests pgeo_anim_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_pgeo_reconcile.cpp)
target_include_directories(pgeo_anim_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src)
target_link_libraries(pgeo_anim_ownership_tests PRIVATE shift_world shift_drive fh1data shift_core)
if(MSVC)
  target_compile_options(pgeo_anim_ownership_tests PRIVATE /W4)
else()
  target_compile_options(pgeo_anim_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME pgeo_anim_ownership_tests COMMAND pgeo_anim_ownership_tests)

add_executable(crowd_ownership_tests crowd_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_crowd_reconcile.cpp
               ../libs/forzatech_render/src/forzatech_crowd_flashes.cpp)
target_include_directories(crowd_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src
                           ../libs/world/src)
target_link_libraries(crowd_ownership_tests PRIVATE shift_world shift_drive fh1data shift_core)
if(MSVC)
  target_compile_options(crowd_ownership_tests PRIVATE /W4)
else()
  target_compile_options(crowd_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME crowd_ownership_tests COMMAND crowd_ownership_tests)

add_executable(skidmark_ownership_tests skidmark_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_skid_reconcile.cpp)
target_include_directories(skidmark_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src)
target_link_libraries(skidmark_ownership_tests PRIVATE shift_world fh1data shift_core)
if(MSVC)
  target_compile_options(skidmark_ownership_tests PRIVATE /W4)
else()
  target_compile_options(skidmark_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME skidmark_ownership_tests COMMAND skidmark_ownership_tests)

add_executable(particles_ownership_tests particles_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_particle_reconcile.cpp
               ../apps/carview/render/particle_native_textures.cpp)
target_include_directories(particles_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src
                           ../apps/carview)
target_link_libraries(particles_ownership_tests PRIVATE shift_world fh1data shift_vfs shift_core)
if(MSVC)
  target_compile_options(particles_ownership_tests PRIVATE /W4)
else()
  target_compile_options(particles_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME particles_ownership_tests COMMAND particles_ownership_tests)

add_executable(world_visibility_ownership_tests world_visibility_ownership_tests.cpp)
target_include_directories(world_visibility_ownership_tests PRIVATE ../libs/world/src ../apps/carview)
target_link_libraries(world_visibility_ownership_tests PRIVATE shift_world fh1data shift_core)
if(MSVC)
  target_compile_options(world_visibility_ownership_tests PRIVATE /W4)
else()
  target_compile_options(world_visibility_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME world_visibility_ownership_tests COMMAND world_visibility_ownership_tests)

add_executable(lighting_auth_ownership_tests lighting_auth_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_auth_lighting.cpp)
target_compile_definitions(lighting_auth_ownership_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(lighting_auth_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src
                           ../apps/carview)
target_link_libraries(lighting_auth_ownership_tests PRIVATE shift_world shift_core)
if(MSVC)
  target_compile_options(lighting_auth_ownership_tests PRIVATE /W4)
else()
  target_compile_options(lighting_auth_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME lighting_auth_ownership_tests COMMAND lighting_auth_ownership_tests)

add_executable(rmb_zero_fallback_tests rmb_zero_fallback_tests.cpp)
target_compile_definitions(rmb_zero_fallback_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(rmb_zero_fallback_tests PRIVATE shift_world fh1data shift_core)
if(MSVC)
  target_compile_options(rmb_zero_fallback_tests PRIVATE /W4)
else()
  target_compile_options(rmb_zero_fallback_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME rmb_zero_fallback_tests COMMAND rmb_zero_fallback_tests)

add_executable(hud_auth_ownership_tests hud_auth_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_hud_auth.cpp)
target_compile_definitions(hud_auth_ownership_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(hud_auth_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src)
if(MSVC)
  target_compile_options(hud_auth_ownership_tests PRIVATE /W4)
else()
  target_compile_options(hud_auth_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME hud_auth_ownership_tests COMMAND hud_auth_ownership_tests)

add_executable(hud_popularity_tests hud_popularity_tests.cpp
               ../libs/forzatech_render/src/forzatech_hud_popularity_math.cpp)
target_include_directories(hud_popularity_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src)
if(MSVC)
  target_compile_options(hud_popularity_tests PRIVATE /W4)
else()
  target_compile_options(hud_popularity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME hud_popularity_tests COMMAND hud_popularity_tests)

add_executable(oid_visibility_ownership_tests oid_visibility_ownership_tests.cpp
               ../apps/carview/world_gpu_logic.cpp)
target_compile_definitions(oid_visibility_ownership_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(oid_visibility_ownership_tests PRIVATE ../apps/carview)
if(MSVC)
  target_compile_options(oid_visibility_ownership_tests PRIVATE /W4)
else()
  target_compile_options(oid_visibility_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME oid_visibility_ownership_tests COMMAND oid_visibility_ownership_tests)

add_executable(cockpit_shader_family_tests cockpit_shader_family_tests.cpp)
target_compile_definitions(cockpit_shader_family_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(cockpit_shader_family_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(cockpit_shader_family_tests PRIVATE /W4)
else()
  target_compile_options(cockpit_shader_family_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME cockpit_shader_family_tests COMMAND cockpit_shader_family_tests)

add_executable(audio_mix_auth_ownership_tests audio_mix_auth_ownership_tests.cpp)
target_compile_definitions(audio_mix_auth_ownership_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(audio_mix_auth_ownership_tests PRIVATE ../libs/forzatech_audio/include)
target_link_libraries(audio_mix_auth_ownership_tests PRIVATE shift_audio shift_core)
if(MSVC)
  target_compile_options(audio_mix_auth_ownership_tests PRIVATE /W4)
else()
  target_compile_options(audio_mix_auth_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME audio_mix_auth_ownership_tests COMMAND audio_mix_auth_ownership_tests)

add_executable(tire_audio_ownership_tests tire_audio_ownership_tests.cpp)
target_link_libraries(tire_audio_ownership_tests PRIVATE shift_audio shift_core)
if(MSVC)
  target_compile_options(tire_audio_ownership_tests PRIVATE /W4)
else()
  target_compile_options(tire_audio_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME tire_audio_ownership_tests COMMAND tire_audio_ownership_tests)

add_executable(race_start_perf_ownership_tests race_start_perf_ownership_tests.cpp
               ../libs/forzatech_render/src/forzatech_pgeo_reconcile.cpp)
target_compile_definitions(race_start_perf_ownership_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(race_start_perf_ownership_tests PRIVATE
                           ../libs/forzatech_render/include
                           ../libs/forzatech_render/src)
target_link_libraries(race_start_perf_ownership_tests PRIVATE shift_world shift_core)
if(MSVC)
  target_compile_options(race_start_perf_ownership_tests PRIVATE /W4)
else()
  target_compile_options(race_start_perf_ownership_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME race_start_perf_ownership_tests COMMAND race_start_perf_ownership_tests)

add_executable(world_stream_swap_perf_tests world_stream_swap_perf_tests.cpp
               ../apps/carview/world_gpu_logic.cpp)
target_compile_definitions(world_stream_swap_perf_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(world_stream_swap_perf_tests PRIVATE ../apps/carview)
target_link_libraries(world_stream_swap_perf_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(world_stream_swap_perf_tests PRIVATE /W4)
else()
  target_compile_options(world_stream_swap_perf_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME world_stream_swap_perf_tests COMMAND world_stream_swap_perf_tests)

add_executable(vk_record_tree_grid_tests vk_record_tree_grid_tests.cpp)
target_compile_definitions(vk_record_tree_grid_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(vk_record_tree_grid_tests PRIVATE ../apps/carview)
target_link_libraries(vk_record_tree_grid_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(vk_record_tree_grid_tests PRIVATE /W4)
else()
  target_compile_options(vk_record_tree_grid_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME vk_record_tree_grid_tests COMMAND vk_record_tree_grid_tests)

add_executable(car_streamer_upload_policy_tests car_streamer_upload_policy_tests.cpp)
target_compile_definitions(car_streamer_upload_policy_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
if(MSVC)
  target_compile_options(car_streamer_upload_policy_tests PRIVATE /W4)
else()
  target_compile_options(car_streamer_upload_policy_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME car_streamer_upload_policy_tests COMMAND car_streamer_upload_policy_tests)

add_executable(vk_record_pgeo_async_tests vk_record_pgeo_async_tests.cpp)
target_compile_definitions(vk_record_pgeo_async_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(vk_record_pgeo_async_tests PRIVATE ../apps/carview)
target_link_libraries(vk_record_pgeo_async_tests PRIVATE shift_cars shift_core)
if(MSVC)
  target_compile_options(vk_record_pgeo_async_tests PRIVATE /W4)
else()
  target_compile_options(vk_record_pgeo_async_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME vk_record_pgeo_async_tests COMMAND vk_record_pgeo_async_tests)

add_executable(festival_hub_perf_tests festival_hub_perf_tests.cpp)
target_compile_definitions(festival_hub_perf_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(festival_hub_perf_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(festival_hub_perf_tests PRIVATE /W4)
else()
  target_compile_options(festival_hub_perf_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME festival_hub_perf_tests COMMAND festival_hub_perf_tests)

add_executable(parity_dump_manifest_tests parity_dump_manifest_tests.cpp)
target_include_directories(parity_dump_manifest_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
if(MSVC)
  target_compile_options(parity_dump_manifest_tests PRIVATE /W4)
else()
  target_compile_options(parity_dump_manifest_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME parity_dump_manifest_tests COMMAND parity_dump_manifest_tests)

add_executable(forzatech_render_multititle_tests forzatech_render_multititle_tests.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting_fm4.cpp
  ../libs/forzatech_render/src/forzatech_title_profile.cpp)
target_compile_definitions(forzatech_render_multititle_tests PRIVATE
  SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_RENDER_STATIC=1)
target_include_directories(forzatech_render_multititle_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(forzatech_render_multititle_tests PRIVATE
  shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(forzatech_render_multititle_tests PRIVATE /W4)
else()
  target_compile_options(forzatech_render_multititle_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME forzatech_render_multititle_tests COMMAND forzatech_render_multititle_tests)

add_executable(forzatech_audio_multititle_tests forzatech_audio_multititle_tests.cpp
  ../libs/forzatech_audio/src/forzatech_audio_context.cpp
  ../libs/forzatech_audio/src/forzatech_audio_mount.cpp
  ../libs/forzatech_audio/src/forzatech_audio_session.cpp)
target_compile_definitions(forzatech_audio_multititle_tests PRIVATE
  SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_AUDIO_STATIC=1)
target_include_directories(forzatech_audio_multititle_tests PRIVATE
  ../libs/forzatech_audio/include
  ../libs/forzatech_audio/src)
target_link_libraries(forzatech_audio_multititle_tests PRIVATE
  shift_audio shift_vfs shift_core)
if(MSVC)
  target_compile_options(forzatech_audio_multititle_tests PRIVATE /W4)
else()
  target_compile_options(forzatech_audio_multititle_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME forzatech_audio_multititle_tests COMMAND forzatech_audio_multititle_tests)

add_executable(fh2_world_static_parity_tests fh2_world_static_parity_tests.cpp)
target_link_libraries(fh2_world_static_parity_tests PRIVATE shift_world shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fh2_world_static_parity_tests PRIVATE /W4)
else()
  target_compile_options(fh2_world_static_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_world_static_parity_tests COMMAND fh2_world_static_parity_tests)
add_test(NAME fh2_world_static_parity_corpus COMMAND fh2_world_static_parity_tests --corpus)
set_tests_properties(fh2_world_static_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(fh2_r1b_road_markings_tests fh2_r1b_road_markings_tests.cpp)
target_include_directories(fh2_r1b_road_markings_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/libs/forzatech_render/include
  ${CMAKE_SOURCE_DIR}/libs/forzatech_render/src)
target_link_libraries(fh2_r1b_road_markings_tests PRIVATE shift_world shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fh2_r1b_road_markings_tests PRIVATE /W4)
else()
  target_compile_options(fh2_r1b_road_markings_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_r1b_road_markings_tests COMMAND fh2_r1b_road_markings_tests)

add_executable(fh2_car_static_parity_tests fh2_car_static_parity_tests.cpp)
target_link_libraries(fh2_car_static_parity_tests PRIVATE shift_cars shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fh2_car_static_parity_tests PRIVATE /W4)
else()
  target_compile_options(fh2_car_static_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_car_static_parity_tests COMMAND fh2_car_static_parity_tests)
add_test(NAME fh2_car_static_parity_corpus COMMAND fh2_car_static_parity_tests --corpus)
set_tests_properties(fh2_car_static_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(fm3_track_static_parity_tests fm3_track_static_parity_tests.cpp)
target_include_directories(fm3_track_static_parity_tests PRIVATE ../libs/forzatech_render/src)
target_link_libraries(fm3_track_static_parity_tests PRIVATE shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm3_track_static_parity_tests PRIVATE /W4)
else()
  target_compile_options(fm3_track_static_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm3_track_static_parity_tests COMMAND fm3_track_static_parity_tests)
add_test(NAME fm3_track_static_parity_corpus COMMAND fm3_track_static_parity_tests --corpus)
set_tests_properties(fm3_track_static_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS corpus)

add_executable(fm3_car_static_parity_tests fm3_car_static_parity_tests.cpp)
target_include_directories(fm3_car_static_parity_tests PRIVATE ../libs/forzatech_render/src ../apps/carview)
target_link_libraries(fm3_car_static_parity_tests PRIVATE shift_cars shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm3_car_static_parity_tests PRIVATE /W4)
else()
  target_compile_options(fm3_car_static_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm3_car_static_parity_tests COMMAND fm3_car_static_parity_tests)
add_test(NAME fm3_car_static_parity_corpus COMMAND fm3_car_static_parity_tests --corpus)
set_tests_properties(fm3_car_static_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(fm4_track_corpus_tests fm4_track_corpus_tests.cpp)
target_include_directories(fm4_track_corpus_tests PRIVATE ../libs/forzatech_render/src ../libs/world/src)
target_link_libraries(fm4_track_corpus_tests PRIVATE shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_track_corpus_tests PRIVATE /W4)
else()
  target_compile_options(fm4_track_corpus_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_track_corpus_tests COMMAND fm4_track_corpus_tests)
add_test(NAME fm4_track_corpus_corpus COMMAND fm4_track_corpus_tests --corpus)
set_tests_properties(fm4_track_corpus_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS corpus)

add_executable(fm4_w2_shader_parity_tests
  fm4_w2_shader_parity_tests.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting_fm4.cpp)
target_include_directories(fm4_w2_shader_parity_tests PRIVATE
  ../libs/fh1data/src
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../libs/world/src)
target_link_libraries(fm4_w2_shader_parity_tests PRIVATE shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_w2_shader_parity_tests PRIVATE /W4)
else()
  target_compile_options(fm4_w2_shader_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_w2_shader_parity_tests COMMAND fm4_w2_shader_parity_tests)

add_executable(fm4_car_corpus_tests fm4_car_corpus_tests.cpp)
target_include_directories(fm4_car_corpus_tests PRIVATE ../libs/forzatech_render/src)
target_link_libraries(fm4_car_corpus_tests PRIVATE shift_cars shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_car_corpus_tests PRIVATE /W4)
else()
  target_compile_options(fm4_car_corpus_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_car_corpus_tests COMMAND fm4_car_corpus_tests)
add_test(NAME fm4_car_corpus_corpus COMMAND fm4_car_corpus_tests --corpus)
set_tests_properties(fm4_car_corpus_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS corpus)

add_executable(fm4_geometry_integrity_tests
  fm4_geometry_integrity_tests.cpp
  ../apps/carview/titles/shared/vfs_car_shared_cache.cpp)
target_include_directories(fm4_geometry_integrity_tests PRIVATE
  ../libs/forzatech_render/src)
target_link_libraries(fm4_geometry_integrity_tests PRIVATE carview_render shift_cars shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_geometry_integrity_tests PRIVATE /W4)
else()
  target_compile_options(fm4_geometry_integrity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_geometry_integrity_tests COMMAND fm4_geometry_integrity_tests)
add_test(NAME fm4_geometry_integrity_corpus COMMAND fm4_geometry_integrity_tests --corpus)
set_tests_properties(fm4_geometry_integrity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS corpus)

add_executable(fm4_auth_lighting_engine_tests
  fm4_auth_lighting_engine_tests.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting.cpp
  ../libs/forzatech_render/src/forzatech_auth_lighting_fm4.cpp)
target_include_directories(fm4_auth_lighting_engine_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(fm4_auth_lighting_engine_tests PRIVATE shift_world shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_auth_lighting_engine_tests PRIVATE /W4)
else()
  target_compile_options(fm4_auth_lighting_engine_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_auth_lighting_engine_tests COMMAND fm4_auth_lighting_engine_tests)

add_executable(fm4_world_oids_engine_tests
  fm4_world_oids_engine_tests.cpp
  ../apps/carview/world_gpu_logic.cpp)
target_include_directories(fm4_world_oids_engine_tests PRIVATE ../apps/carview)
target_compile_definitions(fm4_world_oids_engine_tests PRIVATE SHIFT_SOURCE_ROOT="${PROJECT_SOURCE_DIR}")
target_link_libraries(fm4_world_oids_engine_tests PRIVATE fh1data shift_world shift_core)
if(MSVC)
  target_compile_options(fm4_world_oids_engine_tests PRIVATE /W4)
else()
  target_compile_options(fm4_world_oids_engine_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_world_oids_engine_tests COMMAND fm4_world_oids_engine_tests)

add_executable(fm4_wave3_m4_m5_engine_tests
  fm4_wave3_m4_m5_engine_tests.cpp
  ../libs/forzatech_render/src/forzatech_particle_reconcile.cpp
  ../apps/carview/render/showroom_autovista_bones.cpp)
target_include_directories(fm4_wave3_m4_m5_engine_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../apps/carview)
target_compile_definitions(fm4_wave3_m4_m5_engine_tests PRIVATE
  SHIFT_SOURCE_ROOT="${PROJECT_SOURCE_DIR}"
  SHIFT_AUTOVISTA_BONES_NO_SHOWROOM=1)
target_link_libraries(fm4_wave3_m4_m5_engine_tests PRIVATE shift_world shift_drive shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_wave3_m4_m5_engine_tests PRIVATE /W4)
else()
  target_compile_options(fm4_wave3_m4_m5_engine_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_wave3_m4_m5_engine_tests COMMAND fm4_wave3_m4_m5_engine_tests)

add_executable(fm4_hud_m6_engine_tests
  fm4_hud_m6_engine_tests.cpp
  ../libs/forzatech_render/src/forzatech_hud_auth.cpp
  ../libs/forzatech_render/src/forzatech_hud_fh1.cpp
  ../libs/forzatech_render/src/forzatech_hud_fh2.cpp
  ../libs/forzatech_render/src/forzatech_hud_fm3.cpp
  ../libs/forzatech_render/src/forzatech_hud_fm4.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail_notifications.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp
  ../libs/forzatech_render/src/forzatech_hud_nametags.cpp
  ../libs/forzatech_render/src/forzatech_hud_popularity.cpp
  ../libs/forzatech_render/src/forzatech_hud_popularity_math.cpp
  ../apps/carview/ui.cpp
  ../apps/carview/ui4_chrome.cpp
  ../apps/carview/hud_scene.cpp
  ../apps/carview/scene_screen.cpp
  ../apps/carview/scene_timeline.cpp)
target_compile_definitions(fm4_hud_m6_engine_tests PRIVATE
  SHIFT_SOURCE_ROOT="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_RENDER_STATIC=1)
target_include_directories(fm4_hud_m6_engine_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(fm4_hud_m6_engine_tests PRIVATE
  shift_cars shift_garage shift_world shift_audio shift_ui shift_race shift_freeroam shift_catalog shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_hud_m6_engine_tests PRIVATE /W4)
else()
  target_compile_options(fm4_hud_m6_engine_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_hud_m6_engine_tests COMMAND fm4_hud_m6_engine_tests)

add_executable(fm4_audio_m7_engine_tests fm4_audio_m7_engine_tests.cpp)
target_compile_definitions(fm4_audio_m7_engine_tests PRIVATE
  SHIFT_SOURCE_ROOT="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_AUDIO_STATIC=1)
target_include_directories(fm4_audio_m7_engine_tests PRIVATE
  ../libs/forzatech_audio/include
  ../libs/forzatech_audio/src)
target_link_libraries(fm4_audio_m7_engine_tests PRIVATE shift_audio shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(fm4_audio_m7_engine_tests PRIVATE /W4)
else()
  target_compile_options(fm4_audio_m7_engine_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_audio_m7_engine_tests COMMAND fm4_audio_m7_engine_tests)

add_executable(fm4_android_circuit_budget_tests
  fm4_android_circuit_budget_tests.cpp
  ../apps/carview/render/mobile_circuit_budget.cpp)
target_compile_definitions(fm4_android_circuit_budget_tests PRIVATE SHIFT_SOURCE_ROOT="${PROJECT_SOURCE_DIR}")
target_include_directories(fm4_android_circuit_budget_tests PRIVATE ../apps/carview)
target_link_libraries(fm4_android_circuit_budget_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(fm4_android_circuit_budget_tests PRIVATE /W4)
else()
  target_compile_options(fm4_android_circuit_budget_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm4_android_circuit_budget_tests COMMAND fm4_android_circuit_budget_tests)

add_executable(wave3_cockpit_vfs_l5_tests wave3_cockpit_vfs_l5_tests.cpp)
target_include_directories(wave3_cockpit_vfs_l5_tests PRIVATE ../libs/world/src ../apps/carview)
target_link_libraries(wave3_cockpit_vfs_l5_tests PRIVATE shift_cars shift_world shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(wave3_cockpit_vfs_l5_tests PRIVATE /W4)
else()
  target_compile_options(wave3_cockpit_vfs_l5_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave3_cockpit_vfs_l5_tests COMMAND wave3_cockpit_vfs_l5_tests)
add_test(NAME wave3_cockpit_vfs_l5_corpus COMMAND wave3_cockpit_vfs_l5_tests --corpus)
set_tests_properties(wave3_cockpit_vfs_l5_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(wave4_hud_audio_parity_tests wave4_hud_audio_parity_tests.cpp
  ../libs/forzatech_render/src/forzatech_hud_auth.cpp
  ../libs/forzatech_render/src/forzatech_hud_fh1.cpp
  ../libs/forzatech_render/src/forzatech_hud_fh2.cpp
  ../libs/forzatech_render/src/forzatech_hud_fm3.cpp
  ../libs/forzatech_render/src/forzatech_hud_fm4.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail_notifications.cpp
  ../libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp
  ../libs/forzatech_render/src/forzatech_hud_nametags.cpp
  ../libs/forzatech_render/src/forzatech_hud_popularity.cpp
  ../libs/forzatech_render/src/forzatech_hud_popularity_math.cpp
  ../libs/forzatech_audio/src/forzatech_audio_context.cpp
  ../libs/forzatech_audio/src/forzatech_audio_mount.cpp
  ../libs/forzatech_audio/src/forzatech_audio_session.cpp
  ../apps/carview/ui.cpp
  ../apps/carview/ui4_chrome.cpp
  ../apps/carview/hud_scene.cpp
  ../apps/carview/scene_screen.cpp
  ../apps/carview/scene_timeline.cpp)
target_compile_definitions(wave4_hud_audio_parity_tests PRIVATE
  SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_RENDER_STATIC=1
  SHIFT_FORZATECH_AUDIO_STATIC=1)
target_include_directories(wave4_hud_audio_parity_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../libs/forzatech_audio/include
  ../libs/forzatech_audio/src)
target_link_libraries(wave4_hud_audio_parity_tests PRIVATE
  shift_cars shift_garage shift_world shift_audio shift_ui shift_race shift_freeroam shift_catalog shift_vfs shift_core fh1data)
if(MSVC)
  target_compile_options(wave4_hud_audio_parity_tests PRIVATE /W4)
else()
  target_compile_options(wave4_hud_audio_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave4_hud_audio_parity_tests COMMAND wave4_hud_audio_parity_tests)
add_test(NAME wave4_hud_audio_parity_corpus COMMAND wave4_hud_audio_parity_tests --corpus)
set_tests_properties(wave4_hud_audio_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(wave_r2_1_parity_tests
               wave_r2_1_parity_tests.cpp
               ../libs/forzatech_render/src/forzatech_auth_lighting.cpp)
target_compile_definitions(wave_r2_1_parity_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(wave_r2_1_parity_tests PRIVATE ../libs/forzatech_render/include ../libs/forzatech_render/src)
target_link_libraries(wave_r2_1_parity_tests PRIVATE shift_cars shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(wave_r2_1_parity_tests PRIVATE /W4)
else()
  target_compile_options(wave_r2_1_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave_r2_1_parity_tests COMMAND wave_r2_1_parity_tests)
add_test(NAME wave_r2_1_parity_corpus COMMAND wave_r2_1_parity_tests --corpus)
set_tests_properties(wave_r2_1_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(wave_r2_2_3_4_parity_tests
               wave_r2_2_3_4_parity_tests.cpp
               ../apps/carview/showroom_car_material.cpp
               ../libs/forzatech_render/src/forzatech_particle_reconcile.cpp
               ../libs/forzatech_render/src/forzatech_hud_auth.cpp
               ../libs/forzatech_render/src/forzatech_hud_fh1.cpp
               ../libs/forzatech_render/src/forzatech_hud_fh2.cpp
               ../libs/forzatech_render/src/forzatech_hud_fm3.cpp
               ../libs/forzatech_render/src/forzatech_hud_fm4.cpp
               ../libs/forzatech_render/src/forzatech_hud_retail.cpp
               ../libs/forzatech_render/src/forzatech_hud_retail_notifications.cpp
               ../libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp
               ../libs/forzatech_render/src/forzatech_hud_nametags.cpp
               ../libs/forzatech_render/src/forzatech_hud_popularity.cpp
               ../libs/forzatech_render/src/forzatech_hud_popularity_math.cpp
               ../apps/carview/ui.cpp
               ../apps/carview/ui4_chrome.cpp
               ../apps/carview/hud_scene.cpp
               ../apps/carview/scene_screen.cpp
               ../apps/carview/scene_timeline.cpp)
target_compile_definitions(wave_r2_2_3_4_parity_tests PRIVATE
  SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_RENDER_STATIC=1)
target_include_directories(wave_r2_2_3_4_parity_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(wave_r2_2_3_4_parity_tests PRIVATE
  shift_cars shift_garage shift_drive shift_world shift_audio shift_ui shift_race shift_freeroam shift_catalog shift_vfs shift_core fh1data shift_rhi shift_volk shift_vma SDL3::SDL3-static)
if(MSVC)
  target_compile_options(wave_r2_2_3_4_parity_tests PRIVATE /W4)
else()
  target_compile_options(wave_r2_2_3_4_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave_r2_2_3_4_parity_tests COMMAND wave_r2_2_3_4_parity_tests)
add_test(NAME wave_r2_2_3_4_parity_corpus COMMAND wave_r2_2_3_4_parity_tests --corpus)
set_tests_properties(wave_r2_2_3_4_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(wave_r5_r6_parity_tests
               wave_r5_r6_parity_tests.cpp
               ../apps/carview/showroom_car_material.cpp)
target_compile_definitions(wave_r5_r6_parity_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(wave_r5_r6_parity_tests PRIVATE ../apps/carview ../libs/world/src ../libs/forzatech_render/include)
target_link_libraries(wave_r5_r6_parity_tests PRIVATE
  shift_world shift_cars shift_garage shift_drive shift_audio shift_ui shift_race shift_freeroam shift_catalog shift_vfs shift_core fh1data shift_rhi shift_volk shift_vma SDL3::SDL3-static)
if(MSVC)
  target_compile_options(wave_r5_r6_parity_tests PRIVATE /W4)
else()
  target_compile_options(wave_r5_r6_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave_r5_r6_parity_tests COMMAND wave_r5_r6_parity_tests)

add_executable(static_audio_bank_parity_tests static_audio_bank_parity_tests.cpp)
target_include_directories(static_audio_bank_parity_tests PRIVATE ../libs/forzatech_render/src)
target_link_libraries(static_audio_bank_parity_tests PRIVATE shift_audio shift_world shift_vfs shift_catalog shift_core fh1data)
if(MSVC)
  target_compile_options(static_audio_bank_parity_tests PRIVATE /W4)
else()
  target_compile_options(static_audio_bank_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME static_audio_bank_parity_tests COMMAND static_audio_bank_parity_tests)
add_test(NAME static_audio_bank_parity_corpus COMMAND static_audio_bank_parity_tests --corpus)
set_tests_properties(static_audio_bank_parity_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS corpus)

add_executable(fm3_r2_cockpit_mirror_tests
               fm3_r2_cockpit_mirror_tests.cpp
               ../apps/carview/render/world_draw_grid.cpp)
target_include_directories(fm3_r2_cockpit_mirror_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(fm3_r2_cockpit_mirror_tests PRIVATE
  shift_world shift_cars shift_catalog shift_vfs shift_core fh1data shift_rhi shift_volk shift_vma SDL3::SDL3-static)
if(MSVC)
  target_compile_options(fm3_r2_cockpit_mirror_tests PRIVATE /W4)
else()
  target_compile_options(fm3_r2_cockpit_mirror_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm3_r2_cockpit_mirror_tests COMMAND fm3_r2_cockpit_mirror_tests)
add_test(NAME fm3_r2_cockpit_mirror_corpus COMMAND fm3_r2_cockpit_mirror_tests --corpus)
set_tests_properties(fm3_r2_cockpit_mirror_corpus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS corpus)

add_executable(fm3_r3_color_road_hud_tests
               fm3_r3_color_road_hud_tests.cpp
               ../apps/carview/showroom_car_material.cpp
               ../apps/carview/titles/shared/vfs_car_shared_cache.cpp
               ../apps/carview/titles/shared/vfs_carbin_bake.cpp
               ../apps/carview/titles/shared/forzatech_car_filter.cpp
               ../apps/carview/runtime/asset_audit.cpp)
target_compile_definitions(fm3_r3_color_road_hud_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(fm3_r3_color_road_hud_tests PRIVATE
  ../apps/carview
  ../libs/world/src
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(fm3_r3_color_road_hud_tests PRIVATE
  carview_render shift_world shift_cars shift_drive shift_catalog shift_vfs shift_core fh1data shift_rhi shift_volk shift_vma SDL3::SDL3-static)
if(MSVC)
  target_compile_options(fm3_r3_color_road_hud_tests PRIVATE /W4)
else()
  target_compile_options(fm3_r3_color_road_hud_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fm3_r3_color_road_hud_tests COMMAND fm3_r3_color_road_hud_tests)

add_executable(ui4_ff_executor_tests ui4_ff_executor_tests.cpp)
target_compile_definitions(ui4_ff_executor_tests PRIVATE
  SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  SHIFT_FORZATECH_RENDER_STATIC=1)
target_include_directories(ui4_ff_executor_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include)
target_link_libraries(ui4_ff_executor_tests PRIVATE
  carview_render shift_ui shift_vfs shift_core fh1data shift_volk shift_vma)
if(MSVC)
  target_compile_options(ui4_ff_executor_tests PRIVATE /W4)
else()
  target_compile_options(ui4_ff_executor_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ui4_ff_executor_tests COMMAND ui4_ff_executor_tests)

add_executable(fh2_r3b_r5b_parity_tests fh2_r3b_r5b_parity_tests.cpp)
target_compile_definitions(fh2_r3b_r5b_parity_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(fh2_r3b_r5b_parity_tests PRIVATE ../apps/carview)
target_link_libraries(fh2_r3b_r5b_parity_tests PRIVATE
  carview_render shift_world shift_cars shift_core fh1data shift_volk shift_vma)
if(MSVC)
  target_compile_options(fh2_r3b_r5b_parity_tests PRIVATE /W4)
else()
  target_compile_options(fh2_r3b_r5b_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME fh2_r3b_r5b_parity_tests COMMAND fh2_r3b_r5b_parity_tests)

add_executable(custom_map_parity_tests
               custom_map_parity_tests.cpp
               ../libs/forzatech_render/src/forzatech_custom_map.cpp
               ../apps/carview/screens/map/driving_minimap.cpp
               ../apps/carview/screens/map/map_profile.cpp
               ../apps/carview/ui.cpp)
target_compile_definitions(custom_map_parity_tests PRIVATE SHIFT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(custom_map_parity_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/src)
target_link_libraries(custom_map_parity_tests PRIVATE
  shift_traffic shift_race shift_audio shift_ui shift_vfs shift_core fh1data shift_stb)
if(MSVC)
  target_compile_options(custom_map_parity_tests PRIVATE /W4)
else()
  target_compile_options(custom_map_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME custom_map_parity_tests COMMAND custom_map_parity_tests)

add_executable(session_recorder_tests
               session_recorder_tests.cpp
               ../libs/forzatech_render/src/forzatech_session_ledger.cpp
               ../libs/forzatech_audio/src/forzatech_audio_context.cpp
               ../libs/forzatech_audio/src/forzatech_audio_mount.cpp
               ../libs/forzatech_audio/src/forzatech_audio_session.cpp)
target_compile_definitions(session_recorder_tests PRIVATE
  SHIFT_FORZATECH_RENDER_STATIC=1
  SHIFT_FORZATECH_AUDIO_STATIC=1)
target_include_directories(session_recorder_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../libs/forzatech_audio/include
  ../libs/forzatech_audio/src)
target_link_libraries(session_recorder_tests PRIVATE
  carview_render shift_audio shift_vfs shift_core shift_world shift_drive shift_cars shift_catalog shift_rhi shift_volk shift_vma fh1data)
if(MSVC)
  target_compile_options(session_recorder_tests PRIVATE /W4)
else()
  target_compile_options(session_recorder_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME session_recorder_tests COMMAND session_recorder_tests)

add_executable(forzatech_thumbnail_renderer_tests
               forzatech_thumbnail_renderer_tests.cpp
               ../libs/forzatech_render/src/forzatech_thumbnail_math.cpp)
target_include_directories(forzatech_thumbnail_renderer_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../libs/world/include
  ../libs/catalog/include
  ../libs/data/include
  ../libs/vfs/include
  ../libs/core/include)
target_link_libraries(forzatech_thumbnail_renderer_tests PRIVATE
  shift_world shift_catalog shift_data shift_vfs shift_core)
if(MSVC)
  target_compile_options(forzatech_thumbnail_renderer_tests PRIVATE /W4)
else()
  target_compile_options(forzatech_thumbnail_renderer_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME forzatech_thumbnail_renderer_tests COMMAND forzatech_thumbnail_renderer_tests)

add_executable(motion_blur_parity_tests motion_blur_parity_tests.cpp)
target_include_directories(motion_blur_parity_tests PRIVATE
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src
  ../apps/carview)
target_link_libraries(motion_blur_parity_tests PRIVATE
  carview_render shift_world shift_core shift_rhi shift_volk shift_vma fh1data)
if(MSVC)
  target_compile_options(motion_blur_parity_tests PRIVATE /W4)
else()
  target_compile_options(motion_blur_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME motion_blur_parity_tests COMMAND motion_blur_parity_tests)

add_executable(shadow_stability_parity_tests shadow_stability_parity_tests.cpp)
target_include_directories(shadow_stability_parity_tests PRIVATE
  ../apps/carview)
target_link_libraries(shadow_stability_parity_tests PRIVATE shift_core)
if(MSVC)
  target_compile_options(shadow_stability_parity_tests PRIVATE /W4)
else()
  target_compile_options(shadow_stability_parity_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME shadow_stability_parity_tests COMMAND shadow_stability_parity_tests)

add_executable(wave2_parity_perf_tests wave2_parity_perf_tests.cpp
  ../apps/carview/render/showroom_autovista_bones.cpp)
target_compile_definitions(wave2_parity_perf_tests PRIVATE
  SHIFT_AUTOVISTA_BONES_NO_SHOWROOM
  SHIFT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_include_directories(wave2_parity_perf_tests PRIVATE
  ../apps/carview
  ../libs/forzatech_render/include
  ../libs/forzatech_render/src)
target_link_libraries(wave2_parity_perf_tests PRIVATE shift_world shift_vfs shift_core)
if(MSVC)
  target_compile_options(wave2_parity_perf_tests PRIVATE /W4)
else()
  target_compile_options(wave2_parity_perf_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME wave2_parity_perf_tests COMMAND wave2_parity_perf_tests)

if(SHIFT_BUILD_CARVIEW AND SHIFT_BUILD_FORZATECH_RENDER AND NOT EMSCRIPTEN)
  add_executable(xb1_shader_probe_tests xb1_shader_probe_tests.cpp xb1_slice1_post_probes.cpp xb1_slice2_sky_probes.cpp
                                        xb1_slice3_weather_probes.cpp xb1_slice4_pbr_probes.cpp
                                        xb1_slice5_shadow_probes.cpp xb1_slice5_cull_probes.cpp
                                        xb1_slice6_foliage_water_probes.cpp xb1_slice7_multititle_probes.cpp
                                        xb1_slice7_sky_bloom_probes.cpp)
  target_include_directories(xb1_shader_probe_tests PRIVATE
    ${CMAKE_BINARY_DIR}/generated/carview_shaders
    ../apps/carview
    ../libs/forzatech_render/include
    ../libs/forzatech_render/src)
  target_link_libraries(xb1_shader_probe_tests PRIVATE
    carview_render shift_forzatech_render shift_core shift_volk shift_vma)
  if(WIN32)
    add_custom_command(TARGET xb1_shader_probe_tests POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:shift_forzatech_render>
        $<TARGET_FILE_DIR:xb1_shader_probe_tests>)
  endif()
  if(MSVC)
    target_compile_options(xb1_shader_probe_tests PRIVATE /W4)
  else()
    target_compile_options(xb1_shader_probe_tests PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME xb1_shader_probe_tests COMMAND xb1_shader_probe_tests)
  set_tests_properties(xb1_shader_probe_tests PROPERTIES SKIP_RETURN_CODE 77)
endif()
