# Shared shader embedding helper used by both carview_render and shift_forzatech_render.
function(shift_ensure_carview_shaders out_generated_dir out_headers_var)
  set(shader_dir "${PROJECT_SOURCE_DIR}/apps/carview/shaders")
  set(generated "${PROJECT_BINARY_DIR}/generated/carview_shaders")
  file(MAKE_DIRECTORY "${generated}")

  if(TARGET shift_carview_shaders_gen)
    get_target_property(_cached_headers shift_carview_shaders_gen SHIFT_SHADER_HEADERS)
    set(${out_generated_dir} "${generated}" PARENT_SCOPE)
    set(${out_headers_var} "${_cached_headers}" PARENT_SCOPE)
    return()
  endif()

  set(SHIFT_GLSL_COMPILER "" CACHE FILEPATH "glslangValidator or glslc (optional)")
  if(NOT SHIFT_GLSL_COMPILER)
    find_program(SHIFT_GLSL_FOUND NAMES glslc glslangValidator
      HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
    if(SHIFT_GLSL_FOUND)
      set(SHIFT_GLSL_COMPILER "${SHIFT_GLSL_FOUND}")
    endif()
  endif()
  find_program(SHIFT_SPIRV_OPT NAMES spirv-opt
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

  set(shader_headers "")
  set(carview_shaders
    car.vert car.frag showroom.vert showroom.frag showroom_opaque.frag mask.frag
    world.vert world.frag world_opaque.frag world_gpu.vert world_gpu.frag world_gpu_opaque.frag world_gpu_shadow.frag
    world_tree_gpu.vert world_cull.comp tree_cull.comp hiz_gen.comp hiz_gen_r32.comp
    post.vert post_composite.vert post.frag msaa_tonemap_resolve.frag bloom_down.frag bloom_up.frag
    xb1_lut8_composite.comp xb1_bloom_extract.comp xb1_bloom_blur15.comp xb1_bloom_large.comp
    xb1_ssr_prepass.comp xb1_rain_particles.comp xb1_rain_particles.vert xb1_rain_particles.frag xb1_rain_upsample.frag
    xb1_cluster_cull.comp
    ssao.frag sscs.frag ssr.frag volumetric.frag
    fxaa.frag upscale.frag motion_vectors.frag car_motion.frag mblur_tile.frag temporal_upscale.frag
    inspector_preview.frag hdr_output.frag shadow.frag
    ui.vert ui.frag ui_fast.vert ui_fast.frag ui4_mesh.vert ui4_mesh.frag ui_blur.frag
    ui4_ff.vert ui4_ff.frag ui4_overlay.vert ui4_overlay.frag ui4_vfont.vert ui4_vfont.frag
    ui4_map.vert ui4_map.frag
    sky.vert sky.frag stars.vert stars.frag xb1_sky_integral.comp xb1_rainbow.frag glow.vert glow.frag
    particle.vert particle.frag skid.vert skid.frag env_prefilter.frag
    contact_shadow.vert contact_shadow.frag)
  if(SHIFT_ENABLE_RAY_TRACING)
    list(APPEND carview_shaders
      rt_reflections.comp rt_shadows.comp rt_ao.comp rt_pathtrace.comp
      rt_svgf_temporal.comp rt_svgf_atrous.comp rt_composite.comp)
  endif()

  set(shader_includes
    "${shader_dir}/world_vert.glsl"
    "${shader_dir}/world_frag.glsl"
    "${shader_dir}/showroom_frag.glsl"
    "${shader_dir}/rt_common.glsl"
    "${shader_dir}/car_families/car_common.glsl"
    "${shader_dir}/car_families/car_cockpit_family.glsl"
    "${shader_dir}/car_families/car_paint_family.glsl"
    "${shader_dir}/car_families/car_glass_lamp_family.glsl"
    "${shader_dir}/car_families/car_rim_tyre_family.glsl"
    "${shader_dir}/world_families/world_common.glsl"
    "${shader_dir}/world_families/world_pbr_xb1.glsl"
    "${shader_dir}/world_families/world_wetness_xb1.glsl"
    "${shader_dir}/world_families/world_wind_xb1.glsl"
    "${shader_dir}/world_families/world_water_family.glsl"
    "${shader_dir}/world_families/world_foliage_family.glsl"
    "${shader_dir}/world_families/world_terrain_road_family.glsl")

  if(EMSCRIPTEN)
    if(DEFINED ENV{EMSDK_PYTHON} AND EXISTS "$ENV{EMSDK_PYTHON}")
      set(SHIFT_WGSL_PYTHON "$ENV{EMSDK_PYTHON}")
    else()
      find_package(Python3 REQUIRED COMPONENTS Interpreter)
      set(SHIFT_WGSL_PYTHON "${Python3_EXECUTABLE}")
    endif()
    foreach(shader ${carview_shaders})
      string(REPLACE "." "_" id "${shader}")
      string(SUBSTRING "${id}" 0 1 first)
      string(TOUPPER "${first}" first)
      string(SUBSTRING "${id}" 1 -1 rest)
      set(wgsl "${shader_dir}/prebuilt/wgsl/${shader}.wgsl")
      set(header "${generated}/${id}_spv.h")
      if(EXISTS "${wgsl}")
        set(_wgsl_in "${wgsl}")
        set(_wgsl_dep "${wgsl}")
      else()
        set(_wgsl_in "NONE")
        set(_wgsl_dep "")
      endif()
      add_custom_command(OUTPUT "${header}"
        COMMAND "${SHIFT_WGSL_PYTHON}" "${PROJECT_SOURCE_DIR}/tools/embed-wgsl.py"
                "${_wgsl_in}" "${header}" "k${first}${rest}_spv"
        DEPENDS ${_wgsl_dep} "${PROJECT_SOURCE_DIR}/tools/embed-wgsl.py" VERBATIM)
      list(APPEND shader_headers "${header}")
    endforeach()
    message(STATUS "carview shaders: embedding prebuilt WebGPU WGSL shaders")
  else()
    foreach(shader ${carview_shaders})
      string(REPLACE "." "_" id "${shader}")
      string(SUBSTRING "${id}" 0 1 first)
      string(TOUPPER "${first}" first)
      string(SUBSTRING "${id}" 1 -1 rest)
      set(source "${shader_dir}/${shader}")
      set(header "${generated}/${id}_spv.h")
      if(SHIFT_GLSL_COMPILER)
        set(spv "${generated}/${shader}.spv")
        get_filename_component(compiler_name "${SHIFT_GLSL_COMPILER}" NAME_WE)
        if(compiler_name STREQUAL "glslc")
          set(compile_args -O --target-env=vulkan1.3 -o "${spv}" "${source}")
          add_custom_command(OUTPUT "${spv}"
            COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
            DEPENDS "${source}" ${shader_includes} VERBATIM)
        elseif(SHIFT_SPIRV_OPT)
          set(compile_args -V --target-env vulkan1.3 -o "${spv}" "${source}")
          add_custom_command(OUTPUT "${spv}"
            COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
            COMMAND "${SHIFT_SPIRV_OPT}" -O "${spv}" -o "${spv}"
            DEPENDS "${source}" ${shader_includes} VERBATIM)
        else()
          set(compile_args -V --target-env vulkan1.3 -o "${spv}" "${source}")
          add_custom_command(OUTPUT "${spv}"
            COMMAND "${SHIFT_GLSL_COMPILER}" ${compile_args}
            DEPENDS "${source}" ${shader_includes} VERBATIM)
        endif()
      else()
        set(spv "${shader_dir}/prebuilt/${shader}.spv")
      endif()
      add_custom_command(OUTPUT "${header}"
        COMMAND "${CMAKE_COMMAND}" -DINPUT=${spv} -DOUTPUT=${header} -DNAME=k${first}${rest}_spv
                -P "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
        DEPENDS "${spv}" "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake" VERBATIM)
      list(APPEND shader_headers "${header}")
    endforeach()
    if(SHIFT_GLSL_COMPILER)
      message(STATUS "carview shaders: compiled with ${SHIFT_GLSL_COMPILER}")
    else()
      message(STATUS "carview shaders: no GLSL compiler found, using shaders/prebuilt")
    endif()
  endif()

  add_custom_target(shift_carview_shaders_gen DEPENDS ${shader_headers})
  set_target_properties(shift_carview_shaders_gen PROPERTIES SHIFT_SHADER_HEADERS "${shader_headers}")

  set(${out_generated_dir} "${generated}" PARENT_SCOPE)
  set(${out_headers_var} "${shader_headers}" PARENT_SCOPE)
endfunction()
