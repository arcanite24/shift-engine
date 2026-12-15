add_library(shift_game_fm4 STATIC
  src/fm4_module.cpp
  src/fm4_career.cpp
  src/fm4_career_data.cpp
  src/fm4_lighting.cpp
)
add_library(shift::game_fm4 ALIAS shift_game_fm4)
target_include_directories(shift_game_fm4 PUBLIC include)
target_link_libraries(shift_game_fm4 PUBLIC
  shift_core
  shift_vfs
  shift_catalog
  shift_forzatech360
  shift_data
  shift_world
  shift_drive
  shift_race
  shift_garage
  shift_profile
  shift_audio
  shift_sqlite3
)
set_target_properties(shift_game_fm4 PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
if(MSVC)
  target_compile_options(shift_game_fm4 PRIVATE /W4)
else()
  target_compile_options(shift_game_fm4 PRIVATE -Wall -Wextra)
endif()
