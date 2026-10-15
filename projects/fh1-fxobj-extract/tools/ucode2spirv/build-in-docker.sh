#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build-in-docker.sh — build ucode2spirv inside fh1-rexglue-host:latest.
#
# This script does NOT rebuild all of ReXGlue — the docker image already has
# out/linux-amd64/{librexruntime.so, librexgpu-xenos.so, libglslang.a,
# libSPIRV.a, libMachineIndependent.a, libGenericCodeGen.a, libOSDependent.a,
# libOGLCompiler.a}. We just compile ucode2spirv against those + the headers
# in the in-tree source dir.
#
# Why a separate build dir (not out/build/host-amd64-release)? That build
# directory was configured for the full host preset (rexglue exe, tests,
# codegen cmd). Re-using it for a new executable risks touching its cache and
# breaking the existing build. Always start a fresh sibling directory.
set -euo pipefail

WORKSPACE="${WORKSPACE:-/work}"
UCODEDIR="${UCODEDIR:-/work/projects/fh1-fxobj-extract/ucode}"
OUTDIR="${OUTDIR:-/work/projects/fh1-fxobj-extract/spirv}"
LIMIT="${LIMIT:-0}"          # 0 = no limit
SAMPLE_ONLY="${SAMPLE_ONLY:-0}"
REXGLUE_DIR="${REXGLUE_DIR:-/work/.local/rexglue-sdk}"

if [[ ! -d "${REXGLUE_DIR}" ]]; then
  echo "REXGLUE_DIR=${REXGLUE_DIR} not mounted" >&2
  exit 2
fi
if [[ ! -d "${REXGLUE_DIR}/out/linux-amd64" ]]; then
  echo "ReXGlue host build outputs missing — re-run ReXGlue build first" >&2
  exit 2
fi

TOOL_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${TOOL_DIR}/out-build"

# Configure against the existing static libs without rebuilding ReXGlue.
# We point CMAKE_PROJECT_INCLUDE so each add_subdirectory just no-ops the
# heavy subdirs but still builds rexruntime/rexgpu-xenos targets in-place.
#
# For simplicity: include the rexglue top-level CMakeLists via add_subdirectory
# but skip the heavyweight targets by setting options.
cmake -S "${TOOL_DIR}" \
      -B "${BUILD_DIR}" \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_COMPILER=clang \
      -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_CXX_FLAGS="-mssse3 -msse4.1 -stdlib=libc++" \
      -DCMAKE_EXE_LINKER_FLAGS="-stdlib=libc++ -lc++abi" \
      -DREXGLUE_SOURCE_DIR="${REXGLUE_DIR}" \
      -DREXGLUE_BUILD_HOST=OFF \
      -DREXGLUE_BUILD_TESTS=OFF \
      -DREXGLUE_BUILD_CODEC_GEN=OFF \
      -DREXGLUE_BUILD_TOOLS=OFF

cmake --build "${BUILD_DIR}" --target ucode2spirv -j"$(nproc)"

EXE="${BUILD_DIR}/ucode2spirv"
if [[ ! -x "${EXE}" ]]; then
  echo "ucode2spirv build failed — no executable at ${EXE}" >&2
  exit 3
fi

echo "Built: ${EXE} ($(stat -c '%s' "${EXE}") bytes)"
file "${EXE}"

# Make sure shared libs are findable when we run.
export LD_LIBRARY_PATH="${REXGLUE_DIR}/out/linux-amd64:${LD_LIBRARY_PATH:-}"

mkdir -p "${OUTDIR}"

ARGS=("${UCODEDIR}" "${OUTDIR}")
if [[ "${LIMIT}" != "0" ]]; then
  ARGS+=(--limit "${LIMIT}")
fi

echo "Running: ${EXE} ${ARGS[*]}"
"${EXE}" "${ARGS[@]}"
EXITCODE=$?

echo "ucode2spirv exit=${EXITCODE}"
exit "${EXITCODE}"