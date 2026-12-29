# In-process LGPL-2.1 XMA2 / WMA Pro audio (+ non-Windows ASF/WMV3/VC-1 FMV) decoder built from FFmpeg 4.4
# (libavutil + minimal libavcodec [+ minimal libavformat on non-Windows], zero external CLI tools).
option(SHIFT_EMBED_XMA2 "Build in-process LGPL FFmpeg XMA2 audio decoder" ON)
option(SHIFT_EMBED_FMV_WMV "Build in-process LGPL FFmpeg ASF + WMV3/VC-1 FMV decoder on non-Windows" ON)

if(SHIFT_EMBED_XMA2)
  set(_shift_embed_fmv FALSE)
  if(SHIFT_EMBED_FMV_WMV AND NOT WIN32)
    set(_shift_embed_fmv TRUE)
  endif()
  FetchContent_Declare(ffmpeg_xma2
    GIT_REPOSITORY https://github.com/wmarti/FFmpeg.git
    GIT_TAG 0604b464c7
    SOURCE_SUBDIR _no_cmake_)
  FetchContent_MakeAvailable(ffmpeg_xma2)

  set(SHIFT_FFMPEG_DIR "${ffmpeg_xma2_SOURCE_DIR}")
  # Binutils 2.41+ rejects negative immediate operands for x86 shift instructions
  # (FFmpeg commit effadce6c756): constrain NEG_SSR32/NEG_USR32 shift count to %cl.
  set(_shift_ff_x86_mathops "${SHIFT_FFMPEG_DIR}/libavcodec/x86/mathops.h")
  if(EXISTS "${_shift_ff_x86_mathops}")
    file(READ "${_shift_ff_x86_mathops}" _shift_ff_mathops_src)
    string(REPLACE "\"ic\" ((uint8_t)(-s))" "\"c\" ((uint8_t)(-s))"
           _shift_ff_mathops_patched "${_shift_ff_mathops_src}")
    if(NOT _shift_ff_mathops_patched STREQUAL _shift_ff_mathops_src)
      file(WRITE "${_shift_ff_x86_mathops}" "${_shift_ff_mathops_patched}")
    endif()
  endif()
  # lld ThinLTO rejects R_AARCH64_CONDBR19 branches to global symbols across >1 MiB shared libraries:
  # branch to a local label inside ff_prefetch_aarch64 instead of the exported symbol.
  set(_shift_ff_arm64_videodsp "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/videodsp.S")
  if(EXISTS "${_shift_ff_arm64_videodsp}")
    file(READ "${_shift_ff_arm64_videodsp}" _shift_ff_vdsp_src)
    string(REPLACE "function ff_prefetch_aarch64, export=1\n        subs"
                   "function ff_prefetch_aarch64, export=1\n1:\n        subs"
                   _shift_ff_vdsp_patched "${_shift_ff_vdsp_src}")
    string(REPLACE "function ff_prefetch_aarch64, export=1\r\n        subs"
                   "function ff_prefetch_aarch64, export=1\r\n1:\r\n        subs"
                   _shift_ff_vdsp_patched "${_shift_ff_vdsp_patched}")
    string(REPLACE "b.gt            X(ff_prefetch_aarch64)"
                   "b.gt            1b"
                   _shift_ff_vdsp_patched "${_shift_ff_vdsp_patched}")
    if(NOT _shift_ff_vdsp_patched STREQUAL _shift_ff_vdsp_src)
      file(WRITE "${_shift_ff_arm64_videodsp}" "${_shift_ff_vdsp_patched}")
    endif()
  endif()
  # FFmpeg 4.4 XMA1/XMA2 buffers up to 64 512-sample frames per 2048-byte packet before flushing;
  # quiet XMA1 intro packets (e.g. FM3 Music/*_Intro.xma) hold >64 frames and overflow offset >= 64,
  # dropping 16-41% of the track unless xma_decode_packet flushes when the 64-frame buffer fills.
  set(_shift_ff_wmapro "${SHIFT_FFMPEG_DIR}/libavcodec/wmaprodec.c")
  if(EXISTS "${_shift_ff_wmapro}")
    file(READ "${_shift_ff_wmapro}" _shift_ff_wma_src)
    string(REPLACE
           "if (s->xma[s->current_stream].packet_done ||\n        s->xma[s->current_stream].packet_loss) {\n        /* copy samples from buffer to output if possible */"
           "if (s->xma[s->current_stream].packet_done ||\n        s->xma[s->current_stream].packet_loss ||\n        s->offset[s->current_stream] >= 64) {\n        /* copy samples from buffer to output if possible */"
           _shift_ff_wma_patched "${_shift_ff_wma_src}")
    string(REPLACE
           "if (s->xma[s->current_stream].packet_done ||\r\n        s->xma[s->current_stream].packet_loss) {\r\n        /* copy samples from buffer to output if possible */"
           "if (s->xma[s->current_stream].packet_done ||\r\n        s->xma[s->current_stream].packet_loss ||\r\n        s->offset[s->current_stream] >= 64) {\r\n        /* copy samples from buffer to output if possible */"
           _shift_ff_wma_patched "${_shift_ff_wma_patched}")
    if(NOT _shift_ff_wma_patched STREQUAL _shift_ff_wma_src)
      file(WRITE "${_shift_ff_wmapro}" "${_shift_ff_wma_patched}")
    endif()
  endif()
  set(SHIFT_FFMPEG_OVERLAY "${CMAKE_BINARY_DIR}/ffmpeg_xma2_overlay")
  file(MAKE_DIRECTORY "${SHIFT_FFMPEG_OVERLAY}/libavcodec")
  if(_shift_embed_fmv)
    file(MAKE_DIRECTORY "${SHIFT_FFMPEG_OVERLAY}/libavformat")
  endif()

  function(_shift_write_if_changed _path _content)
    if(EXISTS "${_path}")
      file(READ "${_path}" _existing)
      if(_existing STREQUAL "${_content}")
        return()
      endif()
    endif()
    file(WRITE "${_path}" "${_content}")
  endfunction()

  if(_shift_embed_fmv)
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavcodec/codec_list.c"
"static const AVCodec * const codec_list[] = {
    &ff_xma1_decoder,
    &ff_xma2_decoder,
    &ff_wmapro_decoder,
    &ff_wmav2_decoder,
    &ff_xmaframes_decoder,
    &ff_wmv3_decoder,
    &ff_vc1_decoder,
    NULL
};
")
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavformat/demuxer_list.c"
"static const AVInputFormat * const demuxer_list[] = {
    &ff_asf_demuxer,
    NULL
};
")
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavformat/muxer_list.c"
"static const AVOutputFormat * const muxer_list[] = { NULL };
")
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavformat/protocol_list.c"
"static const URLProtocol * const url_protocols[] = {
    &ff_file_protocol,
    NULL
};
")
  else()
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavcodec/codec_list.c"
"static const AVCodec * const codec_list[] = {
    &ff_xma1_decoder,
    &ff_xma2_decoder,
    &ff_wmapro_decoder,
    &ff_xmaframes_decoder,
    NULL
};
")
  endif()
  _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavcodec/parser_list.c"
"static const AVCodecParser * const parser_list[] = { NULL };
")
  _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/libavcodec/bsf_list.c"
"static const AVBitStreamFilter * const bitstream_filters[] = {
#if CONFIG_NULL_BSF
    &ff_null_bsf,
#endif
    NULL
};
")
  _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/debug_deadcode_stubs.c"
"/* Stubs for compile-time-disabled FFmpeg cross-arch/encoder branches under -O0 / /Od. */
int shift_ffmpeg_debug_stubs_anchor(void) { return 0; }
#if !defined(NDEBUG)
#include <stddef.h>
int ff_frame_thread_encoder_init(void *a, void *b) { (void)a; (void)b; return -1; }
void ff_frame_thread_encoder_free(void *a) { (void)a; }
int ff_thread_video_encode_frame(void *a, void *b, const void *c, int *d) { (void)a; (void)b; (void)c; (void)d; return -1; }
#if !defined(__aarch64__) && !defined(_M_ARM64)
void ff_fft_init_aarch64(void *s) { (void)s; }
void ff_float_dsp_init_aarch64(void *s) { (void)s; }
int ff_get_cpu_flags_aarch64(void) { return 0; }
size_t ff_get_cpu_max_align_aarch64(void) { return 8; }
#endif
#if !defined(__arm__) && !defined(_M_ARM)
void ff_fft_init_arm(void *s) { (void)s; }
void ff_float_dsp_init_arm(void *s) { (void)s; }
int ff_get_cpu_flags_arm(void) { return 0; }
size_t ff_get_cpu_max_align_arm(void) { return 8; }
#endif
#if !defined(__mips__)
void ff_fft_init_mips(void *s) { (void)s; }
void ff_float_dsp_init_mips(void *s) { (void)s; }
int ff_get_cpu_flags_mips(void) { return 0; }
size_t ff_get_cpu_max_align_mips(void) { return 8; }
#endif
#if !defined(__powerpc__) && !defined(__ppc__)
void ff_fft_init_ppc(void *s) { (void)s; }
void ff_float_dsp_init_ppc(void *s) { (void)s; }
int ff_get_cpu_flags_ppc(void) { return 0; }
size_t ff_get_cpu_max_align_ppc(void) { return 8; }
#endif
#if !defined(__SSE4_1__)
void ff_image_copy_plane_uc_from_sse4(void *a, ptrdiff_t b, const void *c, ptrdiff_t d, ptrdiff_t e, int f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }
#endif
#endif
")

  set(_shift_ff_fmv_config_defines
"
/* Enable in-process ASF + WMV3 / VC-1 + WMAv2/WMAPro FMV decoding. */
#undef CONFIG_ASF_DEMUXER
#define CONFIG_ASF_DEMUXER 1
#undef CONFIG_FILE_PROTOCOL
#define CONFIG_FILE_PROTOCOL 1
#undef CONFIG_RIFFDEC
#define CONFIG_RIFFDEC 1
#undef CONFIG_WMV3_DECODER
#define CONFIG_WMV3_DECODER 1
#undef CONFIG_VC1_DECODER
#define CONFIG_VC1_DECODER 1
#undef CONFIG_WMAV2_DECODER
#define CONFIG_WMAV2_DECODER 1
#undef CONFIG_WMAPRO_DECODER
#define CONFIG_WMAPRO_DECODER 1
#undef CONFIG_VC1DSP
#define CONFIG_VC1DSP 1
#undef CONFIG_WMV2DSP
#define CONFIG_WMV2DSP 1
#undef CONFIG_INTRAX8
#define CONFIG_INTRAX8 1
#undef CONFIG_MPEGVIDEO
#define CONFIG_MPEGVIDEO 1
#undef CONFIG_ERROR_RESILIENCE
#define CONFIG_ERROR_RESILIENCE 1
#undef CONFIG_BLOCKDSP
#define CONFIG_BLOCKDSP 1
#undef CONFIG_HPELDSP
#define CONFIG_HPELDSP 1
#undef CONFIG_QPELDSP
#define CONFIG_QPELDSP 1
#undef CONFIG_H264CHROMA
#define CONFIG_H264CHROMA 1
#undef CONFIG_H264QPEL
#define CONFIG_H264QPEL 1
#undef CONFIG_VIDEODSP
#define CONFIG_VIDEODSP 1
#undef CONFIG_ME_CMP
#define CONFIG_ME_CMP 1
#undef CONFIG_PIXBLOCKDSP
#define CONFIG_PIXBLOCKDSP 1
")
  if(EMSCRIPTEN)
    set(_shift_ff_em_cfg
"/* Emscripten wasm32 pure-C FFmpeg config overlay (XMA2 / WMA Pro + WMV3/VC-1). */
#include \"config_linux_x86_64.h\"
#undef ARCH_X86
#define ARCH_X86 0
#undef ARCH_X86_32
#define ARCH_X86_32 0
#undef ARCH_X86_64
#define ARCH_X86_64 0
#undef HAVE_X86ASM
#define HAVE_X86ASM 0
#undef HAVE_INLINE_ASM
#define HAVE_INLINE_ASM 0
#undef HAVE_INLINE_ASM_LABELS
#define HAVE_INLINE_ASM_LABELS 0
#undef HAVE_INLINE_ASM_NONLOCAL_LABELS
#define HAVE_INLINE_ASM_NONLOCAL_LABELS 0
#undef HAVE_INLINE_ASM_DIRECT_SYMBOL_REFS
#define HAVE_INLINE_ASM_DIRECT_SYMBOL_REFS 0
#undef HAVE_AESNI
#define HAVE_AESNI 0
#undef HAVE_AMD3DNOW
#define HAVE_AMD3DNOW 0
#undef HAVE_AMD3DNOWEXT
#define HAVE_AMD3DNOWEXT 0
#undef HAVE_AVX
#define HAVE_AVX 0
#undef HAVE_AVX2
#define HAVE_AVX2 0
#undef HAVE_AVX512
#define HAVE_AVX512 0
#undef HAVE_FMA3
#define HAVE_FMA3 0
#undef HAVE_FMA4
#define HAVE_FMA4 0
#undef HAVE_MMX
#define HAVE_MMX 0
#undef HAVE_MMXEXT
#define HAVE_MMXEXT 0
#undef HAVE_SSE
#define HAVE_SSE 0
#undef HAVE_SSE2
#define HAVE_SSE2 0
#undef HAVE_SSE3
#define HAVE_SSE3 0
#undef HAVE_SSE4
#define HAVE_SSE4 0
#undef HAVE_SSE42
#define HAVE_SSE42 0
#undef HAVE_SSSE3
#define HAVE_SSSE3 0
#undef HAVE_XOP
#define HAVE_XOP 0
#undef HAVE_CPUNOP
#define HAVE_CPUNOP 0
#undef HAVE_I686
#define HAVE_I686 0
#undef HAVE_AESNI_INLINE
#define HAVE_AESNI_INLINE 0
#undef HAVE_AMD3DNOW_INLINE
#define HAVE_AMD3DNOW_INLINE 0
#undef HAVE_AMD3DNOWEXT_INLINE
#define HAVE_AMD3DNOWEXT_INLINE 0
#undef HAVE_AVX_INLINE
#define HAVE_AVX_INLINE 0
#undef HAVE_AVX2_INLINE
#define HAVE_AVX2_INLINE 0
#undef HAVE_AVX512_INLINE
#define HAVE_AVX512_INLINE 0
#undef HAVE_FMA3_INLINE
#define HAVE_FMA3_INLINE 0
#undef HAVE_FMA4_INLINE
#define HAVE_FMA4_INLINE 0
#undef HAVE_MMX_INLINE
#define HAVE_MMX_INLINE 0
#undef HAVE_MMXEXT_INLINE
#define HAVE_MMXEXT_INLINE 0
#undef HAVE_SSE_INLINE
#define HAVE_SSE_INLINE 0
#undef HAVE_SSE2_INLINE
#define HAVE_SSE2_INLINE 0
#undef HAVE_SSE3_INLINE
#define HAVE_SSE3_INLINE 0
#undef HAVE_SSE4_INLINE
#define HAVE_SSE4_INLINE 0
#undef HAVE_SSE42_INLINE
#define HAVE_SSE42_INLINE 0
#undef HAVE_SSSE3_INLINE
#define HAVE_SSSE3_INLINE 0
#undef HAVE_XOP_INLINE
#define HAVE_XOP_INLINE 0
#undef HAVE_EBP_AVAILABLE
#define HAVE_EBP_AVAILABLE 0
#undef HAVE_EBX_AVAILABLE
#define HAVE_EBX_AVAILABLE 0
#undef HAVE_FAST_64BIT
#define HAVE_FAST_64BIT 0
#undef HAVE_FAST_UNALIGNED
#define HAVE_FAST_UNALIGNED 0
#undef HAVE_LOCAL_ALIGNED
#define HAVE_LOCAL_ALIGNED 0
#undef HAVE_MMAP
#define HAVE_MMAP 0
#undef HAVE_LINUX_PERF_EVENT_H
#define HAVE_LINUX_PERF_EVENT_H 0
#undef HAVE_SYSCTL
#define HAVE_SYSCTL 0
#undef HAVE_GETAUXVAL
#define HAVE_GETAUXVAL 0
#undef HAVE_PRCTL
#define HAVE_PRCTL 0
#undef HAVE_SCHED_GETAFFINITY
#define HAVE_SCHED_GETAFFINITY 0
")
    if(_shift_embed_fmv)
      string(APPEND _shift_ff_em_cfg "${_shift_ff_fmv_config_defines}")
    endif()
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/config.h" "${_shift_ff_em_cfg}")
  elseif(_shift_embed_fmv)
    set(_shift_ff_base_cfg
"/* Non-Windows FFmpeg config overlay enabling ASF + WMV3/VC-1 FMV decoding. */
#if defined(__APPLE__) && defined(__MACH__)
#if defined(__aarch64__) || defined(__arm64__)
#include \"config_macos_aarch64.h\"
#else
#include \"config_macos_x86_64.h\"
#endif
#elif defined(__ANDROID__)
#if defined(__aarch64__)
#include \"config_android_aarch64.h\"
#else
#include \"config_android_x86_64.h\"
#endif
#elif defined(__aarch64__)
#include \"config_linux_aarch64.h\"
#else
#include \"config_linux_x86_64.h\"
#endif
${_shift_ff_fmv_config_defines}
")
    _shift_write_if_changed("${SHIFT_FFMPEG_OVERLAY}/config.h" "${_shift_ff_base_cfg}")
  endif()

  if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    if("arm64" IN_LIST CMAKE_OSX_ARCHITECTURES)
      set(_shift_ff_arm64 TRUE)
      set(_shift_ff_x86_64 FALSE)
    else()
      set(_shift_ff_arm64 FALSE)
      set(_shift_ff_x86_64 TRUE)
    endif()
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(_shift_ff_arm64 FALSE)
    set(_shift_ff_x86_64 TRUE)
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|ARM64|arm64)$")
    set(_shift_ff_arm64 TRUE)
    set(_shift_ff_x86_64 FALSE)
  else()
    set(_shift_ff_arm64 FALSE)
    set(_shift_ff_x86_64 FALSE)
  endif()

  if(WIN32)
    set(_shift_ff_atomics "${SHIFT_FFMPEG_DIR}/compat/atomics/win32")
  else()
    set(_shift_ff_atomics "${SHIFT_FFMPEG_DIR}/compat/atomics/gcc")
  endif()

  if(_shift_ff_arm64)
    enable_language(ASM)
  endif()

  add_library(shift_ffmpeg_avutil STATIC
    "${SHIFT_FFMPEG_DIR}/libavutil/adler32.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/aes.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/aes_ctr.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/audio_fifo.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/avstring.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/avsscanf.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/base64.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/blowfish.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/bprint.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/buffer.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/camellia.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/cast5.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/channel_layout.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/color_utils.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/cpu.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/crc.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/des.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/dict.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/display.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/dovi_meta.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/downmix_info.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/encryption_info.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/error.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/eval.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/fifo.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/file.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/file_open.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/film_grain_params.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/fixed_dsp.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/float_dsp.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/frame.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/hash.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/hdr_dynamic_metadata.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/hmac.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/hwcontext.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/imgutils.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/integer.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/intmath.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/lfg.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/lls.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/log.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/log2_tab.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/mastering_display_metadata.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/mathematics.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/md5.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/mem.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/murmur3.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/opt.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/parseutils.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/pixdesc.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/pixelutils.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/random_seed.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/rational.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/rc4.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/reverse.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/ripemd.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/samplefmt.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/sha.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/sha512.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/slicethread.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/spherical.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/stereo3d.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tea.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/threadmessage.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/time.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/timecode.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tree.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/twofish.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tx.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tx_double.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tx_float.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/tx_int32.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/utils.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/video_enc_params.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/xga_font_data.c"
    "${SHIFT_FFMPEG_DIR}/libavutil/xtea.c"
    "${SHIFT_FFMPEG_OVERLAY}/debug_deadcode_stubs.c")

  if(_shift_ff_x86_64)
    target_sources(shift_ffmpeg_avutil PRIVATE
      "${SHIFT_FFMPEG_DIR}/libavutil/x86/cpu.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/x86/fixed_dsp_init.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/x86/float_dsp_init.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/x86/imgutils_init.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/x86/lls_init.c")
  elseif(_shift_ff_arm64)
    target_sources(shift_ffmpeg_avutil PRIVATE
      "${SHIFT_FFMPEG_DIR}/libavutil/aarch64/cpu.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/aarch64/float_dsp_init.c"
      "${SHIFT_FFMPEG_DIR}/libavutil/aarch64/float_dsp_neon.S")
    target_compile_definitions(shift_ffmpeg_avutil PRIVATE HAVE_NEON=1 HAVE_ARMV8=1 HAVE_INLINE_ASM=1)
  endif()

  target_include_directories(shift_ffmpeg_avutil BEFORE PRIVATE "${SHIFT_FFMPEG_OVERLAY}")
  target_include_directories(shift_ffmpeg_avutil
    PUBLIC "${SHIFT_FFMPEG_DIR}"
    PRIVATE "${_shift_ff_atomics}")
  target_compile_definitions(shift_ffmpeg_avutil PRIVATE HAVE_AV_CONFIG_H _USE_MATH_DEFINES)
  if(MSVC)
    target_compile_options(shift_ffmpeg_avutil PRIVATE /w)
    target_link_libraries(shift_ffmpeg_avutil PRIVATE bcrypt)
  else()
    target_compile_options(shift_ffmpeg_avutil PRIVATE -w)
  endif()
  set_target_properties(shift_ffmpeg_avutil PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)

  add_library(shift_ffmpeg_avcodec STATIC
    "${SHIFT_FFMPEG_DIR}/libavcodec/aactab.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/allcodecs.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/avcodec.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/avdct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/avfft.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/avpacket.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/avpicture.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/bitstream.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/bitstream_filter.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/bitstream_filters.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/bsf.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/codec_desc.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/codec_par.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/d3d11va.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/dct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/dct32_fixed.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/dct32_float.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/decode.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/dirac.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/dv_profile.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/encode.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/faandct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/faanidct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/fdctdsp.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/fft_fixed_32.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/fft_float.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/fft_init_table.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/idctdsp.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/imgconvert.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/jfdctfst.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/jfdctint.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/jni.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/jrevdct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/mathtables.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/mdct_fixed_32.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/mdct_float.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/mediacodec.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/mpeg12framerate.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/null_bsf.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/options.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/parser.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/parsers.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/profiles.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/pthread.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/pthread_frame.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/pthread_slice.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/qsv_api.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/raw.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/rdft.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/simple_idct.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/sinewin.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/utils.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/wma.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/wma_common.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/wma_freqs.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/wmadec.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/wmaprodec.c"
    "${SHIFT_FFMPEG_DIR}/libavcodec/xiph.c")

  if(WIN32)
    target_sources(shift_ffmpeg_avcodec PRIVATE "${SHIFT_FFMPEG_DIR}/libavcodec/file_open.c")
  endif()
  if(_shift_ff_x86_64)
    target_sources(shift_ffmpeg_avcodec PRIVATE
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/constants.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/dct_init.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/fdct.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/fdctdsp_init.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/fft_init.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/x86/idctdsp_init.c")
  elseif(_shift_ff_arm64)
    target_sources(shift_ffmpeg_avcodec PRIVATE
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/fft_init_aarch64.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/fft_neon.S"
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/mdct_neon.S"
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/neon.S"
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/simple_idct_neon.S"
      "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/videodsp.S")
    target_compile_definitions(shift_ffmpeg_avcodec PRIVATE HAVE_NEON=1 HAVE_ARMV8=1 HAVE_INLINE_ASM=1)
  endif()

  target_include_directories(shift_ffmpeg_avcodec BEFORE PRIVATE "${SHIFT_FFMPEG_OVERLAY}")
  target_include_directories(shift_ffmpeg_avcodec
    PUBLIC "${SHIFT_FFMPEG_DIR}"
    PRIVATE "${_shift_ff_atomics}")
  target_compile_definitions(shift_ffmpeg_avcodec PRIVATE HAVE_AV_CONFIG_H _USE_MATH_DEFINES)
  if(MSVC)
    target_compile_options(shift_ffmpeg_avcodec PRIVATE /w)
    target_link_libraries(shift_ffmpeg_avcodec PRIVATE bcrypt)
  else()
    target_compile_options(shift_ffmpeg_avcodec PRIVATE -w)
  endif()
  if(_shift_embed_fmv)
    target_sources(shift_ffmpeg_avcodec PRIVATE
      "${SHIFT_FFMPEG_DIR}/libavcodec/blockdsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/error_resilience.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h263.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h263data.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h263dec.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h263dsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h264chroma.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/h264qpel.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/hpeldsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/intrax8.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/intrax8dsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/ituh263dec.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/me_cmp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpeg_er.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegvideodata.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpeg4video.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpeg4videodec.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegpicture.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegutils.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegvideo.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegvideo_motion.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/mpegvideodsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/msmpeg4.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/msmpeg4data.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/msmpeg4dec.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/pixblockdsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/qpeldsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/rl.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/startcode.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1_block.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1_loopfilter.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1_mc.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1_pred.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1data.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1dec.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/vc1dsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/videodsp.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/wmv2data.c"
      "${SHIFT_FFMPEG_DIR}/libavcodec/wmv2dsp.c")
    if(_shift_ff_arm64)
      target_sources(shift_ffmpeg_avcodec PRIVATE
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/h264chroma_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/h264cmc_neon.S"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/h264qpel_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/h264qpel_neon.S"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/hpeldsp_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/hpeldsp_neon.S"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/idctdsp_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/pixblockdsp_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/pixblockdsp_neon.S"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/vc1dsp_init_aarch64.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/aarch64/videodsp_init.c"
        "${SHIFT_FFMPEG_DIR}/libavcodec/neon/mpegvideo.c")
    endif()
  endif()

  target_link_libraries(shift_ffmpeg_avcodec PUBLIC shift_ffmpeg_avutil)
  set_target_properties(shift_ffmpeg_avcodec PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)

  if(_shift_embed_fmv)
    file(WRITE "${SHIFT_FFMPEG_OVERLAY}/ff_network_stubs.c"
      "int ff_network_init(void) { return 0; }\n"
      "void ff_network_close(void) {}\n"
      "void ff_tls_init(void) {}\n"
      "void ff_tls_deinit(void) {}\n")
    add_library(shift_ffmpeg_avformat STATIC
      "${SHIFT_FFMPEG_OVERLAY}/ff_network_stubs.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/allformats.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/asf.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/asfcrypt.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/asfdec_f.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/avio.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/aviobuf.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/avlanguage.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/dump.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/file.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/format.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/id3v1.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/id3v2.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/isom.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/metadata.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/mux.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/options.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/os_support.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/protocols.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/qtpalette.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/replaygain.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/riff.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/riffdec.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/sdp.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/url.c"
      "${SHIFT_FFMPEG_DIR}/libavformat/utils.c")
    target_include_directories(shift_ffmpeg_avformat BEFORE PRIVATE "${SHIFT_FFMPEG_OVERLAY}")
    target_include_directories(shift_ffmpeg_avformat
      PUBLIC "${SHIFT_FFMPEG_DIR}"
      PRIVATE "${_shift_ff_atomics}")
    target_compile_definitions(shift_ffmpeg_avformat PRIVATE HAVE_AV_CONFIG_H _USE_MATH_DEFINES)
    if(MSVC)
      target_compile_options(shift_ffmpeg_avformat PRIVATE /w)
    else()
      target_compile_options(shift_ffmpeg_avformat PRIVATE -w)
    endif()
    target_link_libraries(shift_ffmpeg_avformat PUBLIC shift_ffmpeg_avcodec shift_ffmpeg_avutil)
    set_target_properties(shift_ffmpeg_avformat PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
  endif()
endif()
