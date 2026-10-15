#!/usr/bin/env bash
# fix6 — three fixes, all backed by concrete API/header evidence:
#
#   p6 : pinyon_host with NO pad calls at all. padUpdate(PadState* pad) in this
#        libnx takes a plain "Pointer to PadState" with no NULL special case and
#        dereferences it internally, so the old padUpdate(nullptr) was a
#        guaranteed null deref. p1..p5 all died there. p6 uses consoleUpdate.
#   p7 : p6 + padInitializeDefault(&g_pad) + padUpdate(&g_pad) — the correct
#        way, to prove the pad path itself is fine.
#   m3fh1v : m3-fh1 plus a real vertex buffer. The FH1 Bentley_paint vertex
#        shader is an NDC transform that reads its position from the VERTEX
#        INPUT (gl_Position), so with no vertex buffer bound the 3 vertices
#        are undefined and the transformed primitive lands off-screen — which
#        is exactly the "blue screen only" we saw. Now we feed it a real NDC
#        triangle.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix6
mkdir -p $OUT

# ============================ p6 / p7 ============================
cd /work/sp/host
mkdir -p build/fix6
for v in p6 p7; do
  cp build/fix3/main.c build/fix6/$v.c
  python3 - "$v" <<'PY'
import sys, re
v = sys.argv[1]
p = '/work/sp/host/build/fix6/%s.c' % v
s = open(p).read()
# Whatever form the loop body has, force it to consoleUpdate for p6 and
# to a properly-initialised pad for p7.
s = re.sub(r'while \(appletMainLoop\(\)\) \{\s*\n\s*(padUpdate\([^)]*\)|consoleUpdate\([^)]*\));\s*\n\s*\}',
           'while (appletMainLoop()) {\n        consoleUpdate(nullptr);\n    }', s)
s = s.replace('static int g_sockets_initialized = 0;',
              'static int g_sockets_initialized = 0;\nstatic PadState g_pad;')
if v == 'p7':
    s = s.replace('    init_sockets();',
                  '    init_sockets();\n\n'
                  '    // padUpdate takes a PadState pointer and dereferences it; the previous\n'
                  '    // padUpdate(nullptr) was a straight null deref. Initialise properly.\n'
                  '    padInitializeDefault(&g_pad);')
    s = s.replace('        consoleUpdate(nullptr);',
                  '        padUpdate(&g_pad);', 1) if False else s
    # replace the LOOP body specifically (the one after the appletMainLoop line)
    s = re.sub(r'(while \(appletMainLoop\(\)\) \{\s*\n\s*)consoleUpdate\(nullptr\);',
               r'\1padUpdate(&g_pad);', s)
open(p,'w').write(s)
body = re.search(r'while \(appletMainLoop\(\)\) \{\s*\n\s*(.*?);', s)
print('  %s: loop body = %s' % (v, body.group(1) if body else 'NOT FOUND'))
PY
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=$v -Wl,-z,nopack-relative-relocs \
      build/fix6/$v.c -lnx -o $OUT/$v.elf
  id=$([ "$v" = p6 ] && echo 0701 || echo 0702)
  nacptool --create "$v padtest" "FH1" "0.1.0" $OUT/$v.nacp --titleid=0x010000000001$id
  elf2nro $OUT/$v.elf $OUT/$v.nro --nacp=$OUT/$v.nacp
  echo "  $v built: $(stat -c%s $OUT/$v.nro) B"
done

# ============================ m3fh1v ============================
cd /work/m3
mkdir -p build/fix6
cp build/fix5/vs.dksh build/fix5/ps.dksh build/fix5/vs_dksh.h build/fix5/ps_dksh.h \
   build/fix5/vs.dksh.o build/fix5/ps.dksh.o build/fix6/

cat > build/fix6/m3fh1v.cpp << 'EOF'
// m3clean2 (PROVEN working) + real FH1 .dksh shaders + a real vertex buffer.
// The FH1 Bentley_paint vertex shader is an NDC transform: it reads the vertex
// INPUT position, applies flags/ndc_scale/ndc_offset from XeSystemConstants and
// writes gl_Position. With no vertex buffer bound the input is undefined, so the
// transformed triangle lands off-screen (blue clear only). Feeding a real NDC
// triangle through binding 0 makes it visible.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "vs_dksh.h"
#include "ps_dksh.h"

#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
#define CMBUF (64*1024)
#define CODEBUF (128*1024)
#define VBOBUF (64*1024)
#define UBOSIZE 4096
#define OUT(x) svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

struct XeSystemConstants {
    uint32_t flags;
    uint32_t pad0;
    float    ndc_scale[4];
    uint32_t pad1;
    float    ndc_offset[4];
    uint8_t  rest[UBOSIZE - 0x24];
};

// 3 vertices, xyzw each (16 B stride) — a big obvious triangle in NDC.
static const float kVerts[12] = {
     0.0f,  0.7f, 0.0f, 1.0f,
    -0.7f, -0.6f, 0.0f, 1.0f,
     0.7f, -0.6f, 0.0f, 1.0f,
};

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc;
static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
static DkShader g_vert, g_frag;
static uint8_t s_ctrl[2][4096];

static bool loadDksh(DkShader* out, const uint8_t* f, uint32_t n, DkMemBlock cm,
                     uint32_t off, int slot) {
    if (n < sizeof(DkshHeader)) return false;
    DkshHeader h; memcpy(&h, f, sizeof(h));
    if (h.magic != 0x48534B44u) return false;
    if (h.control_sz > sizeof(s_ctrl[0])) return false;
    if (h.control_sz + h.code_sz > n) return false;
    memcpy(s_ctrl[slot], f, h.control_sz);
    memcpy((uint8_t*)dkMemBlockGetCpuAddr(cm) + off, f + h.control_sz, h.code_sz);
    dkMemBlockFlushCpuCache(cm, off, h.code_sz);
    DkShaderMaker sm; dkShaderMakerDefaults(&sm, cm, off);
    sm.control = s_ctrl[slot];
    sm.programId = 0;
    dkShaderInitialize(out, &sm);
    return true;
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("v: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("v: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    uint32_t sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    uint32_t stride=(sz+al-1)&~(al-1);
    uint32_t total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb; dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image; g_fbMem = dkMemBlockCreate(&mb);
    DkMemBlockMaker mc; dkMemBlockMakerDefaults(&mc, g_dev, CODEBUF);
    mc.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&mc);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UBOSIZE);
    mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_uboMem = dkMemBlockCreate(&mu);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_vboMem = dkMemBlockCreate(&mv);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("v: no mem\n"); return 1; }

    uint32_t vOff = 0;
    uint32_t fOff = (vs_dksh_size + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    if (!loadDksh(&g_vert, vs_dksh, vs_dksh_size, g_codeMem, vOff, 0)) { OUT("v: vs fail\n"); return 1; }
    if (!loadDksh(&g_frag, ps_dksh, ps_dksh_size, g_codeMem, fOff, 1)) { OUT("v: fs fail\n"); return 1; }

    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;
    xsc.ndc_scale[0] = xsc.ndc_scale[1] = xsc.ndc_scale[2] = 1.0f;
    xsc.ndc_offset[0] = xsc.ndc_offset[1] = xsc.ndc_offset[2] = 0.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);

    // real vertex data
    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));
    OUT("v: shaders+ubo+vbo ok\n");

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm); dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb,&v,NULL); g_fbCmd[i]=dkCmdBufFinishList(g_cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,g_dev,nwindowGetDefault(),arr,FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("v: no sc\n"); return 1; }

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2]={&g_vert,&g_frag};
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb,0,&vp,1);
    dkCmdBufSetScissors(g_cb,0,&sr,1);
    dkCmdBufClearColorFloat(g_cb,0,DkColorMask_RGBA,0.02f,0.03f,0.10f,1.0f);

    DkBufExtents uboExt; uboExt.addr = dkMemBlockGetGpuAddr(g_uboMem); uboExt.size = UBOSIZE;
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex,   0, &uboExt, 1);
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &uboExt, 1);

    DkBufExtents vboExt; vboExt.addr = dkMemBlockGetGpuAddr(g_vboMem); vboExt.size = sizeof(kVerts);
    dkCmdBufBindVtxBuffers(g_cb, 0, &vboExt, 1);
    DkVtxBufferState vbs; vbs.stride = 16; vbs.divisor = 0;
    dkCmdBufBindVtxBufferState(g_cb, &vbs, 1);
    DkVtxAttribState vas;
    vas.bufferId = 0; vas.offset = 0;
    vas.size      = DkVtxAttribSize_4x32;
    vas.type      = DkVtxAttribType_Float;
    vas.isFixed   = 0; vas.isBgra = 0;
    dkCmdBufBindVtxAttribState(g_cb, &vas, 1);

    dkCmdBufBindShaders(g_cb,DkStageFlag_GraphicsMask,sh,2);
    dkCmdBufBindRasterizerState(g_cb,&rs);
    dkCmdBufBindColorState(g_cb,&cs);
    dkCmdBufBindColorWriteState(g_cb,&cws);
    dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    g_renderCmd=dkCmdBufFinishList(g_cb);
    OUT("v: rendering\n");

    while (appletMainLoop()) {
        int s=dkQueueAcquireImage(g_q,g_sc);
        if (s<0) continue;
        dkQueueSubmitCommands(g_q,g_fbCmd[s]);
        dkQueueSubmitCommands(g_q,g_renderCmd);
        dkQueuePresentImage(g_q,g_sc,s);
        dkQueueFlush(g_q);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix6 -c build/fix6/m3fh1v.cpp -o build/fix6/m3fh1v.o 2>$OUT/v.err
if [ -f build/fix6/m3fh1v.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=fh1v -Wl,-z,nopack-relative-relocs \
      build/fix6/m3fh1v.o build/fix6/*.dksh.o -ldeko3d -lnx -o $OUT/fh1v.elf
  echo "  fh1v.elf: $(stat -c%s $OUT/fh1v.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/fh1v.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 shader + vbo" "FH1" "0.1.0" $OUT/v.nacp --titleid=0x0100000000010703
  elf2nro $OUT/fh1v.elf $OUT/m3-fh1-vbo.nro --nacp=$OUT/v.nacp
  echo "  m3-fh1-vbo built: $(stat -c%s $OUT/m3-fh1-vbo.nro) B"
else
  echo "  COMPILE FAILED:"; head -20 $OUT/v.err
fi

echo ""
echo "=============== results ==============="
for f in $OUT/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET'); k=d.find(b'DKSH')
print(f'  $(basename $f)  {len(d)} B  ASET=0x{a:x}  DKSH={\"0x%x\"%k if k>=0 else \"-\"}')"
done
