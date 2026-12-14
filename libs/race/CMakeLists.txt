add_library(shift_race STATIC
  src/owt.cpp
  src/route.cpp
  src/event.cpp
  src/difficulty.cpp
  src/race_line.cpp
  src/session.cpp
  src/dls.cpp
  src/reset_rules.cpp
  src/rewards.cpp
  src/showcase.cpp
  src/street_line.cpp
  src/rally.cpp
  src/rally_championship.cpp
  src/rally_codriver.cpp
  src/rally_dialogue.cpp
  src/rivals.cpp
  src/career.cpp
  src/campaign_flow.cpp
  src/campaign_tables.cpp
  src/first_time_career.cpp
  src/festival_arrival.cpp
  src/series_progress.cpp
  src/open_world_activities.cpp
  src/driving_tutor.cpp
  src/racing_line_provider.cpp
  src/race_director.cpp
  src/spline_ai_path.cpp
  src/opponent_recovery.cpp
  src/player_recovery.cpp
  src/route_grid_builder.cpp)
target_include_directories(shift_race PUBLIC include)
target_link_libraries(shift_race PUBLIC shift_drive shift_traffic shift_data fh1data shift_cars PRIVATE shift_sqlite3 shift_audio shift_vfs)
if(MSVC)
  target_compile_options(shift_race PRIVATE /W4)
else()
  target_compile_options(shift_race PRIVATE -Wall -Wextra)
endif()
