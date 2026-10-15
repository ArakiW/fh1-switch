# SPDX-License-Identifier: BSD-3-Clause
# ucode2spirv — batch Xenos ucode -> SPIR-V tool.
#
# Built standalone, NOT as part of the ReXGlue host build. We compile the
# SPIR-V translator sources directly into our binary because rexgpu-xenos.so
# does NOT export the SpirvShaderTranslator class symbols — the design note
# on that target says "consumers never link this target".
#
# Source we add (in addition to main.cpp):
#   src/graphics/pipeline/shader/spirv_translator.cpp
#   src/graphics/pipeline/shader/spirv_translator_alu.cpp
#   src/graphics/pipeline/shader/spirv_translator_fetch.cpp
#   src/graphics/pipeline/shader/spirv_translator_memexport.cpp
#   src/graphics/pipeline/shader/spirv_translator_rb.cpp
#   src/graphics/pipeline/shader/spirv_builder.cpp
#   src/graphics/pipeline/shader/spirv.cpp
#   src/graphics/pipeline/shader/translator.cpp
#   src/graphics/pipeline/shader/translator_disasm.cpp
#   src/graphics/pipeline/shader/shader.cpp
#   src/graphics/format/ucode.cpp
#   src/graphics/flags.cpp
#
# Prebuilt static libs we link (whole-archive for glslang / SPIRV internals):
#   libglslang.a libSPIRV.a libMachineIndependent.a libGenericCodeGen.a
#   libOSDependent.a libOGLCompiler.a
#
# Shared lib we link (for StringBuffer, cvars, logging):
#   librexruntime.so
#
# Configure (from inside docker):
#   cmake -S . -B out-build -G Ninja \
#         -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS="-stdlib=libstdc++" \
#         -DREXGLUE_SOURCE_DIR=/work/.local/rexglue-sdk
#   cmake --build out-build -j$(nproc)

cmake_minimum_required(VERSION 3.20)

project(ucode2spirv LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT DEFINED REXGLUE_SOURCE_DIR)
  message(FATAL_ERROR
    "Pass -DREXGLUE_SOURCE_DIR=<absolute path to rexglue-sdk checkout>")
endif()

set(REX_OUT "${REXGLUE_SOURCE_DIR}/out/linux-amd64")
foreach(f librexruntime.so libglslang.a libSPIRV.a libMachineIndependent.a
            libGenericCodeGen.a libOSDependent.a libOGLCompiler.a)
  if(NOT EXISTS "${REX_OUT}/${f}")
    message(FATAL_ERROR
      "Missing ${REX_OUT}/${f} — build ReXGlue host first (REXGLUE_USE_VULKAN=ON)")
  endif()
endforeach()

set(TRANSLATOR_SOURCES
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_translator.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_translator_alu.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_translator_fetch.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_translator_memexport.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_translator_rb.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv_builder.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/spirv.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/translator.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/translator_disasm.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/pipeline/shader/shader.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/format/ucode.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/flags.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/util/draw.cpp"
  "${REXGLUE_SOURCE_DIR}/src/graphics/registers.cpp"
)

foreach(s ${TRANSLATOR_SOURCES})
  if(NOT EXISTS "${s}")
    message(FATAL_ERROR "Translator source missing: ${s}")
  endif()
endforeach()

add_executable(ucode2spirv main.cpp ${TRANSLATOR_SOURCES})

target_include_directories(ucode2spirv PRIVATE
  "${REXGLUE_SOURCE_DIR}/include"
  "${REXGLUE_SOURCE_DIR}/src"
  "${REXGLUE_SOURCE_DIR}/thirdparty/glslang"
  "${REXGLUE_SOURCE_DIR}/thirdparty/vulkan-headers/include"
  "${REXGLUE_SOURCE_DIR}/thirdparty/fmt/include"
  "${REXGLUE_SOURCE_DIR}/thirdparty/spdlog/include"
  "${REXGLUE_SOURCE_DIR}/thirdparty/xxHash"
  "${REXGLUE_SOURCE_DIR}/thirdparty/spirv-headers/include"
  "${REXGLUE_SOURCE_DIR}/thirdparty/spirv-tools/include"
  "${REXGLUE_SOURCE_DIR}/thirdparty/renderdoc"
)

target_link_libraries(ucode2spirv PRIVATE
  # glslang / SPIRV internals: whole-archive so SPIR-V builder's static
  # initializers and template instantiations are pulled in.
  -Wl,--whole-archive
  "${REX_OUT}/libglslang.a"
  "${REX_OUT}/libSPIRV.a"
  "${REX_OUT}/libMachineIndependent.a"
  "${REX_OUT}/libGenericCodeGen.a"
  "${REX_OUT}/libOSDependent.a"
  "${REX_OUT}/libOGLCompiler.a"
  -Wl,--no-whole-archive
  # rexruntime supplies StringBuffer / cvar / logging / filesystem etc.
  "${REX_OUT}/librexruntime.so"
  pthread
  dl
  m
)

set_target_properties(ucode2spirv PROPERTIES
  BUILD_RPATH   "${REX_OUT}"
  INSTALL_RPATH "${REX_OUT}"
)

target_compile_options(ucode2spirv PRIVATE
  -mssse3 -msse4.1 -stdlib=libstdc++
  # translator.cpp uses assertions on unexpected fetch destination swizzles;
  # for batch work we want to skip past them rather than abort the whole run.
  -DNDEBUG
)