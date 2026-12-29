add_library(shift_forzatech_audio SHARED
  src/forzatech_audio_context.cpp
  src/forzatech_audio_mount.cpp
  src/forzatech_audio_session.cpp
)

target_include_directories(shift_forzatech_audio
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_definitions(shift_forzatech_audio PRIVATE
  SHIFT_FORZATECH_AUDIO_EXPORTS=1
)

target_link_libraries(shift_forzatech_audio PRIVATE
  shift_audio
  shift_vfs
  shift_core
)

set_target_properties(shift_forzatech_audio PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
)
