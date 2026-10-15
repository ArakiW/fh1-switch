#!/usr/bin/env bash
# build.sh - m3-c-m3-d-full-demo end-to-end pipeline
#
# 1. Compile the m3c_translate adapter (from m3-c-m3-d-integration)
#    and run it with --ir full + --init-file source/init.glsl to
#    produce build/m3c_fragment.glsl (M3-C-translated + adapter +
#    init injection).
# 2. Compile the GLSL 4.6 fragment shader to .dksh via UAM.
# 3. Compile the hand-written vertex shader to .dksh via UAM.
# 4. Invoke make to compile + link full_demo.cpp + the two .dksh
#    objects into m3-c-m3-d-full-demo.nro.
set -euo pipefail
cd /work/projects/m3-c-m3-d-full-demo

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:${PATH}"

mkdir -p build

# 1. Build the m3c_translate adapter (host x86_64) using the integration
#    project's translator source. We can't rely on the integration
#    project's existing m3c_translate binary because we want
#    --init-file support which we just added.
echo "=== Compile m3c_translate (host) ==="
HOST_CXX=${DEVKITPRO}/devkitA64/bin/aarch64-linux-gnu-g++
[ -x "$(command -v $HOST_CXX 2>/dev/null || echo)" ] || HOST_CXX=g++
g++ -std=gnu++17 -O2 -Wall -Wextra -I /work/projects/m3-c-m3-d-integration/source \
    /work/projects/m3-c-m3-d-integration/source/translate.cpp \
    /work/projects/m3-c-m3-d-integration/source/xenos_to_glsl.cpp \
    -o /work/projects/m3-c-m3-d-full-demo/build/m3c_translate
echo "build/m3c_translate built"

# 2. Run translator + adapter with --ir full + --init-file + --decl-file.
echo ""
echo "=== Run M3-C translator (--ir full --decl-file + --init-file) ==="
/work/projects/m3-c-m3-d-full-demo/build/m3c_translate \
    /work/projects/m3-c-m3-d-full-demo/build/m3c_fragment.glsl \
    --ir full \
    --decl-file /work/projects/m3-c-m3-d-full-demo/source/init-decl.glsl \
    --init-file /work/projects/m3-c-m3-d-full-demo/source/init-body.glsl

# 3. UAM compile both GLSL shaders.
echo ""
echo "=== UAM compile both shaders ==="
uam -s vert -o /work/projects/m3-c-m3-d-full-demo/build/triangle_vsh.dksh \
    /work/projects/m3-c-m3-d-full-demo/source/triangle_vsh.glsl
uam -s frag -o /work/projects/m3-c-m3-d-full-demo/build/m3c_fragment.dksh \
    /work/projects/m3-c-m3-d-full-demo/build/m3c_fragment.glsl

# Verify DKSH magic.
echo ""
echo "=== Verify DKSH magic ==="
for dksh in /work/projects/m3-c-m3-d-full-demo/build/triangle_vsh.dksh \
            /work/projects/m3-c-m3-d-full-demo/build/m3c_fragment.dksh; do
    size=$(stat -c%s "$dksh")
    magic=$(od -An -tx1 -N4 "$dksh" | tr -d ' ')
    echo "$(basename $dksh): $size B  magic=$magic"
done

# Run bin2s + cc explicitly to produce .o + .h for each .dksh (the .dksh
# was produced outside of make by UAM, so the implicit rule won't fire
# before full_demo.cpp needs the headers).
echo ""
echo "=== bin2s + cc: convert .dksh to .o + .h ==="
DEVKITPRO_PATH="/opt/devkitpro"
BIN2S="$DEVKITPRO_PATH/tools/bin/bin2s"
CC="$DEVKITPRO_PATH/devkitA64/bin/aarch64-none-elf-gcc"
echo "bin2s: $BIN2S"
echo "cc:    $CC"
(cd /work/projects/m3-c-m3-d-full-demo/build && \
    for dksh in triangle_vsh.dksh m3c_fragment.dksh; do
        stem=${dksh%.dksh}
        hname=${stem}_dksh.h
        oname=${stem}_dksh.o
        # bin2s -a 8 emits assembly with .byte directives + header decl.
        "$BIN2S" -a 8 -H "$hname" "$dksh" > "${stem}_dksh.s"
        "$CC" -x assembler-with-cpp -c "${stem}_dksh.s" -o "$oname"
        rm -f "${stem}_dksh.s"
    done)
ls -la /work/projects/m3-c-m3-d-full-demo/build/*_dksh.h

# 4. make: compile + link full_demo.cpp + .dksh objects into .nro.
echo ""
echo "=== Build .nro via make ==="
make 2>&1 | tail -10

# 5. Final artifacts
echo ""
echo "=== Final artifacts ==="
ls -la m3-c-m3-d-full-demo.{nro,elf,nacp} 2>/dev/null
nro_size=$(stat -c%s m3-c-m3-d-full-demo.nro)
echo ""
echo "=== SUCCESS ==="
echo "m3-c-m3-d-full-demo.nro size: $nro_size bytes"
echo "(should be ~270 KB, similar to m3-deko3d-hello-triangle.nro)"