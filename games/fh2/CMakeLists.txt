add_library(shift_game_fh2 STATIC
  src/fh2_module.cpp
  src/fh2_catalog.cpp
  src/fh2_navigation.cpp
  src/fh2_road_trip.cpp
  src/fh2_challenges.cpp
  src/fh2_progression.cpp
  src/fh2_collectibles.cpp
  src/fh2_save.cpp
  src/fh2_profile_export.cpp
  src/fh2_transmission_upgrades.cpp
  src/fh2_live_audio_engine.cpp
  src/fh2_flow_controller.cpp
  src/fh2_session.cpp
  src/fh2_showcases.cpp
)
add_library(shift::game_fh2 ALIAS shift_game_fh2)
target_include_directories(shift_game_fh2 PUBLIC include)
target_link_libraries(shift_game_fh2 PUBLIC
  shift_core
  shift_vfs
  shift_forzatech360
  shift_data
  shift_catalog
  shift_world
  shift_traffic
  shift_freeroam
  shift_race
  shift_garage
  shift_profile
  shift_audio
  shift_cars
  shift_drive
  shift_sqlite3
)
set_target_properties(shift_game_fh2 PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
if(MSVC)
  target_compile_options(shift_game_fh2 PRIVATE /W4)
else()
  target_compile_options(shift_game_fh2 PRIVATE -Wall -Wextra)
endif()
