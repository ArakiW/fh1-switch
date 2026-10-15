#!/usr/bin/env bash
# fix4: two proven root causes.
#   m3clean2: .dksh layout was ignored. A .dksh is
#       [ DkshHeader 24B ][ control section control_sz ][ code section code_sz ]
#     and the control section MUST be handed to DkShaderMaker.control -- the
#     official SampleFramework/CShader.cpp uses two memblocks (codemem +
#     ctrlmem) and calls .setControl(ctrlmem). We memcpy'd the whole file as
#     "code" and never set control -> garbage output (full-screen noise).
#   p3: pinyon_host called padUpdate() in its main loop but NEVER called
#     padInitializeDefault(). d1..d4 all used consoleUpdate() and passed, so
#     the uninitialised pad subsystem was the remaining difference.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix4
mkdir -p $OUT

# ============================ p3 ============================
cd /work/sp/host
mkdir -p build/fix4
cp build/fix3/main.c build/fix4/main.c
python3 - <<'PY'
p = '/work/sp/host/build/fix4/main.c'
s = open(p).read()
s = s.replace('    init_sockets();',
'''    init_sockets();

    // FIX: padUpdate() below needs padInitializeDefault() first. Every
    // diagnostic NRO that passed (d1..d4) used consoleUpdate() instead, which
    // is why this survived so long. Calling padUpdate on an uninitialised pad
    // subsystem faults inside libnx.
    padInitializeDefault(&g_pad);''')
s = s.replace('    while (appletMainLoop()) {\n        padUpdate(nullptr);\n    }',
              '    while (appletMainLoop()) {\n        padUpdate(&g_pad);\n    }')
# declare the pad state
s = s.replace('static int g_sockets_initialized = 0;',
              'static int g_sockets_initialized = 0;\nstatic PadState g_pad;')
open(p,'w').write(s)
print('  padInitializeDefault injected:', 'padInitializeDefault' in s)
PY
grep -n "g_pad\|padUpdate\|padInitializeDefault" build/fix4/main.c | sed 's/^/    /'
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=p3pad -Wl,-z,nopack-relative-relocs \
    build/fix4/main.c -lnx -o $OUT/p3.elf
nacptool --create "p3 pad init" "FH1" "0.1.0" $OUT/p3.nacp --titleid=0x0100000000010501
elf2nro $OUT/p3.elf $OUT/p3-padinit.nro --nacp=$OUT/p3.nacp
echo "  p3 built: $(stat -c%s $OUT/p3-padinit.nro) B"

# ============================ m3clean2 ============================
cd /work/m3
mkdir -p build/fix4
cp build/fix3/tri_vsh.glsl build/fix3/tri_fsh.glsl build/fix4/
cp build/fix3/tri_vsh.dksh build/fix3/tri_fsh.dksh build/fix4/
cp build/fix3/tri_vsh_dksh.h build/fix3/tri_fsh_dksh.h build/fix4/
cp build/fix3/tri_vsh.dksh.o build/fix3/tri_fsh.dksh.o build/fix4/

cat > build/fix4/m3c2.cpp << 'EOF'
// m3 e2 pipeline + hand-written shaders, with CORRECT .dksh parsing.
// A .dksh file is:  [DkshHeader 24B][control control_sz][code code_sz]
// The control section must be passed via DkShaderMaker.control.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "tri_vsh_dksh.h"
#include "tri_fsh_dksh.h"

#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
#define CMBUF (64*1024)
#define CODEBUF (128*1024)
#define OUT(x) svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader {
    uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs;
};

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc;
static DkCmdBuf g_cb; static DkMemBlock g_fbMem, g_codeMem, g_cmdMem;
static DkShader g_vert, g_frag;

// control blobs must stay alive; keep them in static storage per slot
static uint8_t s_ctrl[2][4096];

static bool loadDksh(DkShader* out, const uint8_t* file, uint32_t fileSize,
                     DkMemBlock codeMem, uint32_t codeOffset, int slot)
{
    if (fileSize < sizeof(DkshHeader)) return false;
    DkshHeader h;
    memcpy(&h, file, sizeof(h));
    if (h.magic != 0x48534B44u) { OUT("dksh: bad magic\n"); return false; }
    if (h.control_sz > sizeof(s_ctrl[0])) { OUT("dksh: control too big\n"); return false; }
    if (h.control_sz + h.code_sz > fileSize) { OUT("dksh: truncated\n"); return false; }
    if (h.code_sz > CODEBUF) { OUT("dksh: code too big\n"); return false; }

    // control section lives at the very start of the file
    memcpy(s_ctrl[slot], file, h.control_sz);

    // code section follows the control section
    void* cpu = dkMemBlockGetCpuAddr(codeMem);
    memcpy((uint8_t*)cpu + codeOffset, file + h.control_sz, h.code_sz);
    dkMemBlockFlushCpuCache(codeMem, codeOffset, h.code_sz);

    DkShaderMaker sm;
    dkShaderMakerDefaults(&sm, codeMem, codeOffset);
    sm.control   = s_ctrl[slot];
    sm.programId = 0;
    dkShaderInitialize(out, &sm);
    return true;
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("mc2: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("mc2: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    uint32_t sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    uint32_t stride=(sz+al-1)&~(al-1);
    uint32_t total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb; dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image;  g_fbMem  = dkMemBlockCreate(&mb);
    DkMemBlockMaker mc; dkMemBlockMakerDefaults(&mc, g_dev, CODEBUF);
    mc.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&mc);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    if (!g_fbMem||!g_codeMem||!g_cmdMem) { OUT("mc2: no mem\n"); return 1; }

    // code offsets must be DK_SHADER_CODE_ALIGNMENT (0x100) aligned
    uint32_t vOff = 0;
    uint32_t fOff = (tri_vsh_dksh_size + DK_SHADER_CODE_ALIGNMENT - 1)
                    & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    if (!loadDksh(&g_vert, tri_vsh_dksh, tri_vsh_dksh_size, g_codeMem, vOff, 0)) { OUT("mc2: vs fail\n"); return 1; }
    if (!loadDksh(&g_frag, tri_fsh_dksh, tri_fsh_dksh_size, g_codeMem, fOff, 1)) { OUT("mc2: fs fail\n"); return 1; }
    OUT("mc2: shaders ok\n");

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm); dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb,&v,NULL); g_fbCmd[i]=dkCmdBufFinishList(g_cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,g_dev,nwindowGetDefault(),arr,FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("mc2: no sc\n"); return 1; }

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2]={&g_vert,&g_frag};
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb,0,&vp,1);
    dkCmdBufSetScissors(g_cb,0,&sr,1);
    dkCmdBufClearColorFloat(g_cb,0,DkColorMask_RGBA,0.03f,0.05f,0.12f,1.0f);
    dkCmdBufBindShaders(g_cb,DkStageFlag_GraphicsMask,sh,2);
    dkCmdBufBindRasterizerState(g_cb,&rs);
    dkCmdBufBindColorState(g_cb,&cs);
    dkCmdBufBindColorWriteState(g_cb,&cws);
    dkCmdBufDraw(g_cb,DkPrimitive_Triangles,3,1,0,0);
    g_renderCmd=dkCmdBufFinishList(g_cb);
    OUT("mc2: rendering\n");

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
    -Ibuild/fix4 -c build/fix4/m3c2.cpp -o build/fix4/m3c2.o 2>$OUT/mc2.err
if [ -f build/fix4/m3c2.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=m3c2 -Wl,-z,nopack-relative-relocs \
      build/fix4/m3c2.o build/fix4/*.dksh.o -ldeko3d -lnx -o $OUT/m3c2.elf
  echo "  m3c2.elf: $(stat -c%s $OUT/m3c2.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/m3c2.elf | grep -cE ' [Tt] dk')"
  nacptool --create "M3 clean v2" "FH1" "0.1.0" $OUT/mc2.nacp --titleid=0x0100000000010502
  elf2nro $OUT/m3c2.elf $OUT/m3clean2.nro --nacp=$OUT/mc2.nacp
  echo "  m3clean2 built: $(stat -c%s $OUT/m3clean2.nro) B"
else
  echo "  m3clean2 COMPILE FAILED:"; head -25 $OUT/mc2.err
fi

echo ""
echo "=============== results ==============="
for f in $OUT/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET'); k=d.find(b'DKSH')
print(f'  $(basename $f)  {len(d)} B  ASET=0x{a:x}  DKSH={\"0x%x\"%k if k>=0 else \"-\"}')"
done
