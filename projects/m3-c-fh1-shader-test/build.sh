#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build.sh - m3-c-fh1-shader-test inside ac-switch-builder:latest
#
# Pipeline (everything pre-baked; no UAM step needed):
#   1. Make compiles fh1_shader_test.cpp + links with the two embedded
#      .dksh objects (bin2c-converted to .o/.h at make time).
#   2. elf2nro wraps the resulting .elf into a Switch homebrew nro.
#
# The .dksh files in source/ were produced by the M3-C Sub-task A+B pipeline
# (Xenos ucode -> SPIR-V 1.5 -> GLSL ES 3.10 -> .dksh) and copied here. We do
# NOT call UAM during build.
set -euo pipefail
cd /work/projects/m3-c-fh1-shader-test

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

make 2>&1 | tail -40

echo "=== output ==="
ls -la m3-c-fh1-shader-test.{nro,elf,nacp} 2>/dev/null || \
    ls -la m3-c-fh1-shader-test.elf 2>/dev/null || \
    echo "(no elf produced; see build.log)"