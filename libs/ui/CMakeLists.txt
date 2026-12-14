add_library(shift_ui STATIC
  src/anark_behaviors.cpp
  src/anark_bgf_parser.cpp
  src/anark_bsg_parser.cpp
  src/anark_contracts.cpp
  src/anark_draw_emit.cpp
  src/anark_evaluator.cpp
  src/anark_fbf_parser.cpp
  src/anark_runtime.cpp
  src/anark_timeline_v4.cpp
  src/aspect_layout.cpp
  src/backdrop_calibration.cpp
  src/loading_defs.cpp
  src/overlay_theme.cpp
  src/prompt_glyphs.cpp
  src/respack_registry.cpp
  src/text_markup.cpp
  src/ui4_director.cpp
)
add_library(shift_ui_anark ALIAS shift_ui)
add_library(shift::ui ALIAS shift_ui)
add_library(shift::ui_anark ALIAS shift_ui)

target_include_directories(shift_ui PUBLIC include)
target_link_libraries(shift_ui PUBLIC shift_forzatech360 shift_vfs shift_core)
set_target_properties(shift_ui PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
if(MSVC)
  target_compile_options(shift_ui PRIVATE /W4)
else()
  target_compile_options(shift_ui PRIVATE -Wall -Wextra)
endif()
