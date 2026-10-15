#!/usr/bin/env bash
# Decisive: is a DKSH uniform block EVER usable in this deko3d build?
#
# Proven on hardware (m3-ubostage): cells that bind NO uniform draw triangles
# (both controls, cells 0 and 8). Every cell that binds a uniform at binding 0
# draws nothing, across all of:
#   size      144 / 160 / 256 / 512 / 528 / 1024 / 2048 / 4096
#   flags     CpuUncached|GpuCached  and  GpuCached only
#   stage     Vertex  /  Fragment  /  both
#   api       dkCmdBufBindUniformBuffer (inline)  /  dkCmdBufBindUniformBuffers (array)
#   address   base  and  base + 0x100
# So the binding mechanism is not the variable. The remaining candidate is the
# DKSH control section that UAM emits for a shader WITH a uniform block.
#
# This build settles it with a hand-written shader that we KNOW renders, plus a
# deliberately trivial 16-byte uniform block. If that also vanishes, DKSH
# uniform blocks are unusable in this deko3d version and the M3-C pipeline has
# to inline its uniform constants instead of binding them.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix20
mkdir -p $OUT
cd /work
mkdir -p build/fix20

echo "=============== A. compare control sections: UBO vs no-UBO ==============="
python3 - <<'PY'
import struct

def hdr(p):
    d = open(p,'rb').read()
    magic, hsz, csz, codesz, poff, nprog = struct.unpack_from('<6I', d, 0)
    return d, hsz, csz, codesz

for p, lbl in [('/work/build/fix16/fh1_vs_uboonly.dksh', 'FH1 VS WITH UBO'),
               ('/work/build/fix15/fh1_vs_noubo.dksh',  'FH1 VS NO UBO (renders)')]:
    d, hsz, csz, codesz = hdr(p)
    print()
    print('%s  (%s)' % (lbl, p.split('/')[-1]))
    print('  file=%d  header_sz=%d control_sz=0x%x code_sz=0x%x' % (len(d), hsz, csz, codesz))
    # header copy + 4 descriptor words
    w = struct.unpack_from('<8I', d, 0x18)
    print('  ctrl+0x18: ' + ' '.join('%#010x' % x for x in w))
    # find every non-zero 32-bit word in the control section (0x18 .. 0x18+csz)
    cs = d[0x18:0x18+csz]
    nz = [(o, struct.unpack_from('<I', cs, o)[0]) for o in range(0, len(cs)-3, 4)
          if any(cs[o:o+4])]
    print('  non-zero words in control section: %d' % len(nz))
    for o, v in nz[:16]:
        print('     +0x%03x : %#010x  (%d)' % (o, v, v))
    if len(nz) > 16:
        print('     ... %d more' % (len(nz)-16))
PY

echo ""
echo "=============== B. hand-written shader WITH a trivial uniform ==============="
cat > /work/build/fix20/ubo_tri_vsh.glsl << 'EOF'
#version 460
layout(binding = 0, std140) uniform Small {
    vec4 tint;
} u;
layout(location = 0) out vec4 outColor;
const vec2 P[3] = vec2[3](
    vec2( 0.0,  0.6), vec2(-0.6, -0.5), vec2( 0.6, -0.5)
);
void main() {
    outColor = u.tint;
    gl_Position = vec4(P[gl_VertexID], 0.0, 1.0);
}
EOF
cat > /work/build/fix20/ubo_tri_fsh.glsl << 'EOF'
#version 460
layout(location = 0) in vec4 inColor;
layout(location = 0) out vec4 outColor;
void main() { outColor = inColor; }
EOF
# no-UBO twin of the same shader, for the control cells
sed 's|^layout(binding = 0, std140) uniform Small {.*|// no uniform|; s|^} u;|// no uniform|; s|outColor = u.tint;|outColor = vec4(0.2, 0.9, 0.3, 1.0);|' \
    /work/build/fix20/ubo_tri_vsh.glsl > /work/build/fix20/noubo_tri_vsh.glsl

for n in ubo_tri_vsh ubo_tri_fsh noubo_tri_vsh; do
  case $n in
    *_fsh) st=frag ;;
    *)     st=vert ;;
  esac
  if uam -s $st -o build/fix20/$n.dksh build/fix20/$n.glsl; then
    echo "  UAM $n OK: $(stat -c%s build/fix20/$n.dksh) B"
  else
    echo "  UAM $n FAILED"; exit 1
  fi
done
( cd /work/build/fix20 && for n in ubo_tri_vsh ubo_tri_fsh noubo_tri_vsh; do
    /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_dksh.h $n.dksh > $n.s
    aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.dksh.o
  done ) && echo "  bin2o ok: $(ls /work/build/fix20/*.dksh.o | tr '\n' ' ')"
