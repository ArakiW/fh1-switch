#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# spirv-to-glsl.sh — convert SPIR-V .spv to GLSL ES 3.10 via spirv-cross.
#
# Usage:
#   spirv-to-glsl.sh <spirv_dir> <glsl_out_dir> [--limit N]
#
# Requires spirv-cross (apt: spirv-cross) and the SPIR-V outputs from
# ucode2spirv. Output filenames mirror the input layout; VS samples get
# .vert.glsl, PS samples get .frag.glsl.
#
# Caveat: ReXGlue's SpirvShaderTranslator emits SPIR-V with `Features(true)`
# which enables every Vulkan extension (shader interlock, demote, etc.).
# spirv-cross (2021.01.15 in apt) cannot downgrade these to GLSL ES 3.10;
# the converted .glsl file will be flagged as incompatible. For Switch deko3d
# we need a Vulkan 1.0 baseline subset, which requires either:
#   - using a newer spirv-cross with --no-420pack-extension
#   - or stripping extensions via spirv-opt first
# This script attempts the conversion and records failures in
# <out>/spirv_cross_summary.json so we can spot the patterns.
set -uo pipefail

if [[ $# -lt 2 ]]; then
  echo "Usage: $0 <spirv_dir> <glsl_out_dir> [--limit N]" >&2
  exit 2
fi
SPIRV_DIR="$1"
GLSL_DIR="$2"
LIMIT=0
[[ "${3:-}" == "--limit" ]] && LIMIT="$4"

# The ReXGlue SPIR-V outputs use a UBO with interleaved int/float members.
# spirv-cross's std140 / std430 / scalar layout engines all fail on it
# because the basic types don't align. Two flags together fix it:
#   --vulkan-semantics  keeps the buffer as a UBO with explicit layout(offset=)
#   --es --version 310  targets Switch deko3d's GLSL ES 3.10 baseline
# Output uses GL_EXT_scalar_block_layout, which deko3d supports.
SC="${SC:-spirv-cross}"

if ! command -v "$SC" >/dev/null; then
  echo "spirv-cross not installed. Build from source (see ucode2spirv notes)." >&2
  exit 3
fi

mkdir -p "$GLSL_DIR"

failures=0
ok=0
total=0

shopt -s nullglob
for spv in $(find "$SPIRV_DIR" -name '*.spv' | sort); do
  total=$((total+1))
  if [[ "$LIMIT" != "0" && "$total" -gt "$LIMIT" ]]; then
    break
  fi

  rel="${spv#$SPIRV_DIR/}"
  base="${rel%.spv}"
  if [[ "$base" == *_vs_* ]]; then
    stage="vert"
  elif [[ "$base" == *_ps_* ]]; then
    stage="frag"
  else
    stage="unk"
  fi
  out="$GLSL_DIR/${base}.${stage}.glsl"
  mkdir -p "$(dirname "$out")"

  # Two flags together fix the Xenos UBO layout issue:
  #   --vulkan-semantics  keeps the buffer as a UBO with explicit layout(offset=)
  #   --es --version 310  targets Switch deko3d's GLSL ES 3.10 baseline
  #
  # Note: --flatten-ubo was tried (Jan 2026) but rejected — Xenos UBOs have mixed
  # basic types (uint, int, vec4, float) interleaved, and --flatten-ubo requires
  # all members to be the same basic type. ~10 cases still fail with the
  # "Buffer block cannot be expressed as std430/std140/scalar" error; those are
  # Xenos SSBOs that need a different fix (e.g. pre-spirv-opt --flatten-ubo only
  # on the SSBO blocks, or post-process the SPIR-V with spirv-replace).
  err=$("$SC" --version 310 --es --vulkan-semantics --output "$out" "$spv" 2>&1 1>/dev/null) || true
  if [[ -s "$out" ]]; then
    ok=$((ok+1))
  else
    failures=$((failures+1))
    printf '%s\t%s\n' "$rel" "${err//$'\n'/ | }" >> "$GLSL_DIR/spirv_cross_failures.tsv"
  fi

  if (( total % 100 == 0 )); then
    echo "[$total] ok=$ok fail=$failures last=$rel" >&2
  fi
done

echo "DONE ok=$ok fail=$failures total=$total out=$GLSL_DIR" >&2