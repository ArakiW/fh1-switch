# SPDX-License-Identifier: BSD-3-Clause
# aarch64-none-elf-switch.cmake - CMake toolchain for ReXGlue SDK on Switch
#
# The ReXGlue SDK has presets for win-amd64, win-arm64, linux-arm64, mac-arm64
# but no switch preset. This toolchain fills that gap so we can attempt
# `cmake -B out/build/switch -S . --toolchain aarch64-none-elf-switch.cmake`
# to find out which ReXGlue subsystems are reachable from a Switch homebrew
# (no D3D12, no Vulkan, no SDL2 by default) and which require a new HAL.
#
# To use this in a Pinyon Shift worktree:
#   1. Set up ac-switch-builder-llvm18 with Clang 18 (already on host).
#   2. cmake -B out/build/switch -S . \
#         -DCMAKE_TOOLCHAIN_FILE=projects/switch-pinyon-host/cmake/aarch64-none-elf-switch.cmake \
#         -DREXGLUE_USE_D3D12=OFF -DREXGLUE_USE_VULKAN=OFF
#   3. cmake --build out/build/switch --target rex
#
# Expected outcome: cmake configure passes (since we bypass the D3D12 /
# Vulkan requirement). The actual build of the runtime will fail in
# `pinyon_shift_app.cpp` because `config.gpu_plugin = "xenos"` has no
# Switch backend. The Switch graphics HAL is the 4-6 week task that
# comes after this toolchain lands.

set(CMAKE_SYSTEM_NAME Linux)  # Hack: ReXGlue hard-codes "Windows/Linux/macOS only"
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_SIZEOF_VOID_P 8)  # Force 64-bit pointer (Switch is AArch64)

# ReXGlue internally uses CMAKE_SYSTEM_NAME to gate platform-specific
# code paths. "Linux" picks the linux-amd64 build which uses POSIX file
# IO and POSIX threading. Switch newlib 1.6 is POSIX-compatible enough
# for the ReXGlue runtime to run; the bigger gap is the graphics
# backend (D3D12 / Vulkan → Switch has neither).

set(CMAKE_C_COMPILER_FORCED   ON CACHE BOOL "" FORCE)
set(CMAKE_CXX_COMPILER_FORCED ON CACHE BOOL "" FORCE)
set(CMAKE_SYSTEM_NAME         Linux CACHE STRING "" FORCE)

# Use the Clang 18 toolchain that ac-switch-builder-llvm18 installs.
# Inherit from the standard Linux-arm64 base preset so we get -march=armv8-a
# and the right libc++ search paths.
set(_clang_dir "/opt/llvm-18/bin")
if(NOT EXISTS "${_clang_dir}/clang")
    message(FATAL_ERROR
        "Clang 18 not found at ${_clang_dir}. "
        "Run ac-switch-builder-llvm18 docker image first.")
endif()
set(CMAKE_C_COMPILER   "${_clang_dir}/clang")
set(CMAKE_CXX_COMPILER "${_clang_dir}/clang++")
# Hardcode the devkitPro path because CMake does not propagate
# environment variables set outside the toolchain (you must pass
# DEVKITPRO=/opt/devkitpro to the docker exec, but CMake re-evaluates
# the toolchain and may not see it). All paths in this toolchain
# assume /opt/devkitpro is where devkitPro lives in the
# ac-switch-builder-llvm18 docker image.
set(_devkitpro "/opt/devkitpro")

# Switch newlib shim directory (provides headers newlib does not
# ship: <sys/mman.h>, <sys/syscall.h>, <endian.h>). Added BEFORE
# -isystem ${_devkitpro}/libnx/include in CMAKE_C_FLAGS_INIT so the
# shim wins the #include lookup.
set(_shim_dir "${CMAKE_CURRENT_LIST_DIR}/../cmake/shim")
set(CMAKE_AR            "${_devkitpro}/devkitA64/bin/aarch64-none-elf-ar")
set(CMAKE_STRIP         "${_devkitpro}/devkitA64/bin/aarch64-none-elf-strip")
set(CMAKE_OBJCOPY       "${_devkitpro}/devkitA64/bin/aarch64-none-elf-objcopy")
set(CMAKE_RANLIB        "${_devkitpro}/devkitA64/bin/aarch64-none-elf-ranlib")
set(CMAKE_LINKER        "${_devkitpro}/devkitA64/bin/aarch64-none-elf-ld")

# Match the Win-amd64 / Linux-arm64 preset flags (without -march override;
# the base preset already sets -march=armv8-a). Switch deko3d needs CRC + AES.
set(CMAKE_C_FLAGS_INIT
    "-target aarch64-none-elf \
     -isystem ${_shim_dir} \
     -isystem ${_devkitpro}/devkitA64/aarch64-none-elf/include/c++/15.2.0 \
     -isystem ${_devkitpro}/devkitA64/aarch64-none-elf/include/c++/15.2.0/aarch64-none-elf \
     -isystem ${_devkitpro}/devkitA64/aarch64-none-elf/include \
     -isystem ${_devkitpro}/libnx/include \
     -isystem ${_devkitpro}/portlibs/aarch64-none-elf/include \
     -fuse-ld=lld -rtlib=libgcc \
     -pthread \
     -D_GNU_SOURCE \
     -D_POSIX_C_SOURCE=200809L \
     -D_BSD_SOURCE \
     -D_XOPEN_SOURCE=700 \
     -D_XOPEN_SOURCE_EXTENDED=1 \
     -DHAVE_TRUNC=1 -DHAVE_TRUNCF=1 \
     -DHAVE_ROUND=1 -DHAVE_ROUNDF=1 \
     -DHAVE_LRINT=1 -DHAVE_LRINTF=1 \
     -DHAVE_LLRINT=1 -DHAVE_LLRINTF=1 \
     -DHAVE_CBRT=1 -DHAVE_CBRTF=1 \
     -DHAVE_COPYSIGN=1 -DHAVE_COPYSIGNF=1 \
     -DHAVE_HYPOT=1 -DHAVE_HYPOTF=1 \
     -DHAVE_RINT=1 -DHAVE_RINTF=1 \
     -DHAVE_SQRT=1 -DHAVE_SQRTF=1 \
     -DHAVE_ISNAN=1 -DHAVE_ISINF=1 \
     -DHAVE_ERF=1 -DHAVE_ERFF=1 -DHAVE_ERFC=1 -DHAVE_ERFCF=1 \
     -DHAVE_CEIL=1 -DHAVE_CEILF=1 \
     -DHAVE_FLOOR=1 -DHAVE_FLOORF=1 \
     -DHAVE_LDEXP=1 -DHAVE_LDEXPF=1 \
     -DHAVE_FREXP=1 -DHAVE_FREXPF=1 \
     -DHAVE_MODF=1 -DHAVE_MODFF=1 \
     -DHAVE_NEARBYINT=1 -DHAVE_NEARBYINTF=1 \
     -D__linux__ -D__gnu_linux__ \
     -UHAVE_MMAP -UHAVE_MAPVIEWOFFILE \
     -std=gnu99 \
    --sysroot=${_devkitpro}/devkitA64/aarch64-none-elf"
    CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_INIT
    "${CMAKE_C_FLAGS_INIT} -stdlib=libstdc++ -fno-rtti -fno-exceptions"
    CACHE STRING "" FORCE)
set(CMAKE_SHARED_LINKER_FLAGS_INIT
    "-specs=${_devkitpro}/libnx/switch.specs"
    CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "${CMAKE_SHARED_LINKER_FLAGS_INIT}"
    CACHE STRING "" FORCE)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
list(APPEND CMAKE_FIND_ROOT_PATH
    "${_devkitpro}/devkitA64"
    "${_devkitpro}/libnx"
    "${_devkitpro}/portlibs"
    "${_devkitpro}/tools"
    "/opt/llvm-18")

# spdlog 1.17 calls find_package(Threads) which runs a host-side pthread
# link test that always fails for cross compile. Override with explicit
# pthread library path; libnx exposes pthread on Switch newlib.
#
# Modern CMake FindThreads.cmake honors the result variable once we set
# Threads_FOUND in cache. Setting it as a CACHE FORCE before the first
# find_package(Threads) call makes the call short-circuit. We also
# write the legacy CMAKE_THREAD_LIBS_INIT so spdlog's transitive
# find_package_standard_args check doesn't run the pthread link test.
set(THREADS_FOUND     TRUE    CACHE INTERNAL "" FORCE)
set(Threads_FOUND    TRUE    CACHE INTERNAL "" FORCE)
set(CMAKE_THREAD_LIBS_INIT "pthread" CACHE STRING "" FORCE)
set(CMAKE_HAVE_THREADS_LIBRARY 1 CACHE BOOL "" FORCE)
# Create a fake Threads::Threads imported target so transitive
# target_link_libraries(Threads::Threads) does not fail.
if(NOT TARGET Threads::Threads)
    add_library(Threads::Threads INTERFACE IMPORTED)
    set_property(TARGET Threads::Threads APPEND PROPERTY
        INTERFACE_LINK_LIBRARIES "pthread")
endif()
# SDL3's own check uses HAVE_SDL_THREADS / HAVE_PTHREADS (separate from
# the CMAKE Threads module). Override both so the FATAL_ERROR at
# CMakeLists.txt:3669 ("Threads are needed by many SDL subsystems
# and may not be disabled") does not fire on cross compile. The real
# pthread is in devkitPro's newlib; we use it for static linking.
set(HAVE_SDL_THREADS ON CACHE BOOL "" FORCE)
set(HAVE_PTHREADS    ON CACHE BOOL "" FORCE)
set(SDL3_DISABLE_SDL2_COMPAT ON CACHE BOOL "" FORCE)
# libunwind is not in Switch newlib; tell SDL3 we don't have it so
# SDL3's HAVE_LIBUNWIND tests short-circuit.
set(HAVE_LIBUNWIND  OFF CACHE BOOL "" FORCE)