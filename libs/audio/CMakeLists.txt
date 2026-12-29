add_library(shift_audio STATIC
  src/xml.cpp
  src/vfs_audio_bridge.cpp
  src/audio_title_descriptor.cpp
  src/fmod_session_engine.cpp
  src/fmod_session_multititle.cpp
  src/fmod_session_radio.cpp
  src/engine_sound.cpp
  src/fsb4.cpp
  src/sources.cpp
  src/engine_focus_dsp.cpp
  src/engine_player.cpp
  src/bake.cpp
  src/radio.cpp
  src/radio_dj.cpp
  src/runtime_radio.cpp
  src/stream.cpp
  src/user_music.cpp
  src/mixer.cpp
  src/snapshots.cpp
  src/snapshot_auth.cpp
  src/snapshot_routing.cpp
  src/fm4_audio_contract.cpp
  src/pcm_tap_clock.cpp
  src/fev.cpp
  src/fh1_bank_catalog.cpp
  src/event_configs.cpp
  src/sfx/sfx_async_loader.cpp
  src/sfx/sfx_fallbacks.cpp
  src/sfx/sfx_impacts_and_ui.cpp
  src/sfx/sfx_io_and_core.cpp
  src/sfx/sfx_load_banks.cpp
  src/sfx/sfx_load_fev.cpp
  src/sfx/sfx_mix_voices.cpp
  src/sfx/sfx_render_chassis.cpp
  src/sfx/sfx_render_other_cars.cpp
  src/sfx/sfx_render_powertrain.cpp
  src/sfx/sfx_render_world.cpp
  src/sfx/sfx_ui_triggers.cpp
  src/ui_audio.cpp
  src/satnav_vo.cpp
  src/codriver_vo.cpp
  src/vo_player.cpp
  src/world_acoustics.cpp
  src/multititle_acoustics_loader.cpp
  src/ui_music_loader.cpp
  src/xma_decode.cpp
  src/audio_engine.cpp
  src/multi_title_audio.cpp
  src/live_multi_title_mixer.cpp
  src/video_decoder.cpp)
if(SHIFT_HAVE_X64_ASM)
  target_sources(shift_audio PRIVATE src/audio_dsp_avx2.asm)
elseif(SHIFT_HAVE_ARM64_ASM)
  target_sources(shift_audio PRIVATE src/audio_dsp_neon.S)
endif()
target_include_directories(shift_audio PUBLIC include PRIVATE src)
target_link_libraries(shift_audio PUBLIC shift_core shift_cars shift_vfs fh1data PRIVATE shift_dr_libs)
if(SHIFT_EMBED_XMA2)
  target_link_libraries(shift_audio PRIVATE shift_ffmpeg_avcodec)
  target_compile_definitions(shift_audio PRIVATE SHIFT_HAVE_INPROCESS_XMA2=1)
endif()
if(MSVC)
  target_compile_options(shift_audio PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4>)
else()
  target_compile_options(shift_audio PRIVATE -Wall -Wextra)
endif()
