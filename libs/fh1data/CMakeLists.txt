add_library(fh1data STATIC
  src/archive.cpp
  src/xmem.cpp
  src/inflate.cpp
  src/xds.cpp
  src/world_texture.cpp
  src/carbin.cpp
  src/carbin_fm4.cpp
  src/pvs_patch.cpp
  src/fm4_sh_probes.cpp
  src/rmb.cpp
  src/members.cpp
  src/pgeo_header.cpp
  src/pgeo_lightmaps.cpp
  src/vegetation_pgeo.cpp
  src/placements.cpp
  src/hex_pvs.cpp
  src/props.cpp
  src/collision.cpp
  src/stringtables.cpp
  src/vfont.cpp
  src/cjk_font.cpp
  src/ui_scene.cpp
  src/ui_overlay.cpp
  src/spa.cpp
  src/native_cache.cpp
  src/layout.cpp
  src/car_recording.cpp
  src/crowd.cpp
  src/db_parity_tables.cpp
  src/db_car_specs.cpp
  src/db_event_specs.cpp
  src/db_new_profile_template.cpp
  src/db_upgrade_catalog.cpp
  src/db_world_livery_catalog.cpp
  src/xml_scan.cpp
  src/xml_surface_physics.cpp
  src/xml_effects.cpp
  src/xml_gamemode_flow.cpp
  src/xml_audio_tuning.cpp
  src/sh_probes.cpp
  src/render_scenarios.cpp)
add_library(shift_forzatech360 ALIAS fh1data)
add_library(shift::forzatech360 ALIAS fh1data)
if(SHIFT_HAVE_X64_ASM)
  target_sources(fh1data PRIVATE src/vfont_avx2.asm)
elseif(SHIFT_HAVE_ARM64_ASM)
  target_sources(fh1data PRIVATE src/vfont_neon.S)
endif()
target_include_directories(fh1data PUBLIC include)
target_link_libraries(fh1data PUBLIC shift_core PRIVATE shift_mspack_lzxd shift_sqlite3)
if(MSVC)
  target_compile_options(fh1data PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4>)
else()
  target_compile_options(fh1data PRIVATE -Wall -Wextra)
endif()
