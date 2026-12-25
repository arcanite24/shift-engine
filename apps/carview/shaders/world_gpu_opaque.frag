#version 450
#extension GL_GOOGLE_include_directive : enable
#define GPU_DRIVEN 1
#define OPAQUE_NO_DISCARD 1
layout(early_fragment_tests) in;
#include "world_frag.glsl"
