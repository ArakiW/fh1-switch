#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build-all.sh — M3-C end-to-end pipeline in one command.
#
# Run from the HOST (not from inside a docker container). Each stage is a
# separate `docker run` invocation against the prebuilt images.
#
# Stages:
#   1. ucode -> SPIR-V  (fh1-rexglue-host:latest with ucode2spirv prebuilt)
#   2. SPIR-V -> GLSL ES 3.10  (same image, with SPIRV-Cross vulkan-sdk-1.4.321.0)
#   3. glsl-postproc.py over GLSL  (same image, python3)
#   4. GLSL -> .dksh via UAM  (ac-switch-builder:latest)
#
# Usage (from FH1_SWITCH root, on host):
#   ./projects/fh1-fxobj-extract/tools/ucode2spirv/build-all.sh
#
# Env overrides:
#   UCODEDIR    (default /work/projects/fh1-fxobj-extract/ucode)
#   OUTROOT     (default /work/projects/fh1-fxobj-extract)
#   FH1_REX_IMAGE  (default fh1-rexglue-host:latest)
#   ACSB_IMAGE  (default ac-switch-builder:latest)
#   SPIRV_CROSS_BRANCH  (default vulkan-sdk-1.4.321.0)
set -euo pipefail

if ! command -v docker >/dev/null; then
  echo "ERROR: docker not on PATH" >&2
  exit 1
fi

WORKSPACE="${WORKSPACE:-/work}"
UCODEDIR="${UCODEDIR:-$WORKSPACE/projects/fh1-fxobj-extract/ucode}"
OUTROOT="${OUTROOT:-$WORKSPACE/projects/fh1-fxobj-extract}"
FH1_REX_IMAGE="${FH1_REX_IMAGE:-fh1-rexglue-host:latest}"
ACSB_IMAGE="${ACSB_IMAGE:-ac-switch-builder:latest}"
SPIRV_CROSS_BRANCH="${SPIRV_CROSS_BRANCH:-vulkan-sdk-1.4.321.0}"
TOOL_DIR="$WORKSPACE/projects/fh1-fxobj-extract/tools/ucode2spirv"

UC2S_BIN="$TOOL_DIR/out-build/ucode2spirv"

stage() {
  printf '\n==== Stage %s: %s ====\n' "$1" "$2"
}

stage 1 "ucode -> SPIR-V ($FH1_REX_IMAGE)"
if [[ ! -x "$UC2S_BIN" ]]; then
  echo "ERROR: $UC2S_BIN not built. Run build-in-docker.sh first." >&2
  exit 2
fi
docker run --rm -v "$WORKSPACE:/work" "$FH1_REX_IMAGE" bash -c "
  cd /work/projects/fh1-fxobj-extract &&
  ./tools/ucode2spirv/out-build/ucode2spirv ./ucode ./spirv
  2>./spirv-run.log
"
echo "  ucode -> spirv complete"

stage 2 "SPIR-V -> GLSL ES 3.10 (with SPIRV-Cross $SPIRV_CROSS_BRANCH)"
docker run --rm -v "$WORKSPACE:/work" "$FH1_REX_IMAGE" bash -c "
  cd /work/projects/fh1-fxobj-extract &&
  if [[ ! -x /tmp/SPIRV-Cross/build/spirv-cross ]]; then
    echo 'SPIRV-Cross not in image; one-time setup...' &&
    cd /tmp &&
    [ -d SPIRV-Cross ] || git clone --depth=1 --branch='$SPIRV_CROSS_BRANCH' \
      https://github.com/KhronosGroup/SPIRV-Cross.git &&
    cd SPIRV-Cross &&
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release &&
    cmake --build build -j\$(nproc)
  fi &&
  cd /work/projects/fh1-fxobj-extract &&
  ./tools/ucode2spirv/spirv-to-glsl.sh ./spirv ./glsl
"
echo "  spirv -> glsl complete"

stage 3 "post-process GLSL for Switch deko3d"
docker run --rm -v "$WORKSPACE:/work" "$FH1_REX_IMAGE" bash -c "
  cd /work/projects/fh1-fxobj-extract &&
  python3 ./tools/ucode2spirv/glsl-postproc.py ./glsl
"
echo "  postproc complete"

stage 4 "GLSL -> .dksh via UAM ($ACSB_IMAGE)"
docker run --rm -v "$WORKSPACE:/work" "$ACSB_IMAGE" bash -c "
  cd /work/projects/fh1-fxobj-extract &&
  bash ./tools/ucode2spirv/glsl-to-dksh.sh ./glsl ./dksh
"
echo "  dksh complete"

printf '\n==== SUMMARY: M3-C end-to-end ====\n'
total=$(find "$UCODEDIR" -name '*.ucode.bin' | wc -l)
spv=$(find "$OUTROOT/spirv" -name '*.spv' | wc -l)
glsl=$(find "$OUTROOT/glsl" -name '*.glsl' | wc -l)
dksh=$(find "$OUTROOT/dksh" -name '*.dksh' | wc -l)
printf '  %-12s %6d\n' "ucode"   "$total"
printf '  %-12s %6d  (%5.1f%%)\n' "spirv"   "$spv"   "$(awk "BEGIN{print $spv*100.0/$total}")"
printf '  %-12s %6d  (%5.1f%%)\n' "glsl"    "$glsl"  "$(awk "BEGIN{print $glsl*100.0/$total}")"
printf '  %-12s %6d  (%5.1f%%)\n' "dksh"    "$dksh"  "$(awk "BEGIN{print $dksh*100.0/$total}")"
echo
echo "Outputs under $WORKSPACE/projects/fh1-fxobj-extract/:"
echo "  ./ucode  (input)"
echo "  ./spirv/"
echo "  ./glsl/"
echo "  ./dksh/"
echo "  ./spirv/translation_summary.json  (Sub-task A failures)"
echo "  ./glsl/spirv_cross_failures.tsv   (Sub-task B step-1 failures)"
echo "  ./dksh/uam_failures.tsv           (Sub-task B step-2 failures)"