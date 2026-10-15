# SPDX-License-Identifier: BSD-3-Clause
# aarch64-none-elf-gcc.cmake - CMake toolchain file for Nintendo Switch
#
# Targets devkitPro / ac-switch-builder:latest with:
#   - aarch64-none-elf-gcc (C/C++ cross compiler for ARMv8-A +crc +crypto)
#   - libnx (userland: switch.h, pad, fs, sockets)
#   - deko3d 0.5.x (low-level GPU API; replaces D3D12/Vulkan in Pinyon Shift)
#   - NVN (high-level GPU API; devkitPro optional)
#
# Build:
#   cmake -B out/switch -S . -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-none-elf-gcc.cmake
#   cmake --build out/switch
#
# Required environment (set in docker image or local devkitPro install):
#   DEVKITPRO=/opt/devkitpro
#   PATH includes /opt/devkitpro/tools/bin and /opt/devkitpro/devkitA64/bin

set(CMAKE_SYSTEM_NAME Switch)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# Don't let CMake try to autodetect compilers when we already have them.
set(CMAKE_C_COMPILER_FORCED   ON CACHE BOOL "" FORCE)
set(CMAKE_CXX_COMPILER_FORCED ON CACHE BOOL "" FORCE)
set(CMAKE_SYSTEM_NAME         Switch CACHE STRING "" FORCE)

# Cross-compile tools from devkitPro
if(NOT DEFINED DEVKITPRO)
    set(DEVKITPRO /opt/devkitpro)
endif()
list(APPEND CMAKE_FIND_ROOT_PATH
    "${DEVKITPRO}/devkitA64"
    "${DEVKITPRO}/libnx"
    "${DEVKITPRO}/portlibs"
    "${DEVKITPRO}/tools")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Toolchain locations
set(_gcc_dir "${DEVKITPRO}/devkitA64/bin")
if(NOT EXISTS "${_gcc_dir}/aarch64-none-elf-gcc")
    message(FATAL_ERROR
        "aarch64-none-elf-gcc not found at ${_gcc_dir}. "
        "Install devkitPro devkitA64 or run inside ac-switch-builder docker.")
endif()
set(CMAKE_C_COMPILER   "${_gcc_dir}/aarch64-none-elf-gcc")
set(CMAKE_CXX_COMPILER "${_gcc_dir}/aarch64-none-elf-g++")
set(CMAKE_AR            "${_gcc_dir}/aarch64-none-elf-ar"   CACHE FILEPATH "ar")
set(CMAKE_STRIP         "${_gcc_dir}/aarch64-none-elf-strip" CACHE FILEPATH "strip")
set(CMAKE_OBJCOPY       "${_gcc_dir}/aarch64-none-elf-objcopy" CACHE FILEPATH "objcopy")
set(CMAKE_RANLIB        "${_gcc_dir}/aarch64-none-elf-ranlib"  CACHE FILEPATH "ranlib")
set(CMAKE_LINKER        "${_gcc_dir}/aarch64-none-elf-ld"      CACHE FILEPATH "ld")

# Switch / ARMv8-A + Tegra X1 baseline
set(CMAKE_CXX_STANDARD 23 CACHE STRING "")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(_arch_flags
    "-march=armv8-a+crc+crypto+fp16      "
    "-mtune=cortex-a57                   "
    "-mtp=soft                           "
    "-fPIE                               ")

set(CMAKE_C_FLAGS_INIT       "${_arch_flags}" CACHE STRING "")
set(CMAKE_CXX_FLAGS_INIT     "${_arch_flags}" CACHE STRING "")
set(CMAKE_SHARED_LINKER_FLAGS_INIT
    "-specs=${DEVKITPRO}/libnx/switch.specs" CACHE STRING "")
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "-specs=${DEVKITPRO}/libnx/switch.specs" CACHE STRING "")

# libnx provides pthread/atomic/SEH replacement for the Win32 threads API.
# Pinyon Shift's host uses std::thread / std::mutex / std::atomic. All
# standard on libnx's newlib-nx.
set(CMAKE_THREAD_PREFER_PTHREAD ON CACHE STRING "")
set(THREADS_PREFER_PTHREAD_FLAG ON CACHE STRING "")

# Switch ELF ABI specifics
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fno-rtti -fno-exceptions -D__SWITCH__" CACHE STRING "" FORCE)
set(CMAKE_C_FLAGS   "${CMAKE_C_FLAGS}   -D__SWITCH__"                     CACHE STRING "" FORCE)

# ReXGlue's source-side headers (rex/runtime.h, rex/system/xthread.h, etc.)
# reference platform headers that don't exist on Switch. We shim them
# via the libnx export directory. Pinyon Shift's host API surface is
# covered by libnx's <switch.h> and deko3d's <deko3d.h>.
set(REXGLUE_PLATFORM_INCLUDE_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../include/switch_shim"
    CACHE PATH "Switch HAL shim for ReXGlue")
