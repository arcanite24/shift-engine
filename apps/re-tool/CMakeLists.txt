# The launcher itself is optional. Reuse its standalone streaming SHA-256 implementation.
add_executable(shift-re-tool main.cpp asset_query.cpp "${PROJECT_SOURCE_DIR}/apps/launcher/sha256.cpp")
target_include_directories(shift-re-tool PRIVATE "${PROJECT_SOURCE_DIR}/apps/launcher")
target_link_libraries(shift-re-tool PRIVATE
  shift_game_fh2
  shift_core
  shift_vfs
  shift_forzatech360
  shift_setup
  shift_catalog
  shift_audio
)
set_target_properties(shift-re-tool PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
