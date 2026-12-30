# cmake -DINPUT=<file.spv> -DOUTPUT=<file.h> -DNAME=<symbol> -P EmbedSpirv.cmake
# Writes the SPIR-V words as a C++ array.
file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" length)
math(EXPR remainder "${length} % 8")
if(NOT remainder EQUAL 0)
  message(FATAL_ERROR "${INPUT} is not a whole number of 32-bit words")
endif()
# Little-endian 32-bit words: bytes b0 b1 b2 b3 -> 0xb3b2b1b0u, wrapped 8 words per line.
set(_b "([0-9a-fA-F][0-9a-fA-F])")
string(REGEX REPLACE "${_b}${_b}${_b}${_b}" "0x\\4\\3\\2\\1u," words "${hex}")
set(_w "0x[0-9a-fA-F]+u,")
string(REGEX REPLACE "(${_w}${_w}${_w}${_w}${_w}${_w}${_w}${_w})" "\\1\n" words "${words}")
file(WRITE "${OUTPUT}"
  "// Generated from ${INPUT}; do not edit.\n#pragma once\n#include <cstdint>\n"
  "inline constexpr uint32_t ${NAME}[] = {\n${words}};\n")
