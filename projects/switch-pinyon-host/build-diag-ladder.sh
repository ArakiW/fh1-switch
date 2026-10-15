#!/usr/bin/env bash
# Diagnostic ladder: 6 NROs, each adds ONE more thing on top of the
# proven-good fh1test1 base. User copies all 6 once, reports which ones
# reach which line -> exact culprit, no more guessing rounds.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/diag
mkdir -p $OUT
cd /work/sp/hello-switch

mk() { # mk <name> <title-id-low> <body-file> [extra-libs...]
  local name="$1" id="$2" src="$3"; shift 3
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE \
      -Wl,--nx-module-name="$name" -Wl,-z,nopack-relative-relocs \
      "$src" "$@" -lnx -o $OUT/$name.elf 2>$OUT/$name.linkerr
  if [ ! -f $OUT/$name.elf ]; then echo "  $name: LINK FAILED"; head -4 $OUT/$name.linkerr; return; fi
  nacptool --create "$name" "FH1" "0.1.0" $OUT/$name.nacp --titleid=0x010000000001$id >/dev/null
  elf2nro $OUT/$name.elf $OUT/$name.nro --nacp=$OUT/$name.nacp
  python3 -c "
d=open('$OUT/$name.nro','rb').read(); a=d.find(b'ASET')
print(f'  {\"$name\":<22} {len(d):>7} B  NRO0={d[0x10:0x14]!r}  ASET={\"0x%x\"%a if a>=0 else \"MISS\"}')"
}

echo "=========== 1. base: console only (control) ==========="
cat > /tmp/d1.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D1 base: console alive\n"); consoleUpdate(NULL);
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
mk d1-base 0101 /tmp/d1.c

echo "=========== 2. base + socketInitializeDefault ==========="
cat > /tmp/d2.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D2: before socketInitializeDefault\n"); consoleUpdate(NULL);
    socketInitializeDefault();
    printf("D2: after socketInitializeDefault\n"); consoleUpdate(NULL);
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    socketExit();
    return 0;
}
EOF
mk d2-socket 0102 /tmp/d2.c

echo "=========== 3. base + svcGetInfo memory query ==========="
cat > /tmp/d3.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D3: before svcGetInfo\n"); consoleUpdate(NULL);
    u64 avail=0, used=0;
    Result r1 = svcGetInfo(&avail, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    Result r2 = svcGetInfo(&used,  InfoType_UsedMemorySize,  CUR_PROCESS_HANDLE, 0);
    printf("D3: r1=0x%x avail=%llu  r2=0x%x used=%llu\n",
           (unsigned)r1,(unsigned long long)avail,(unsigned)r2,(unsigned long long)used);
    consoleUpdate(NULL);
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
mk d3-meminfo 0103 /tmp/d3.c

echo "=========== 4. base + svcSetHeapSize ==========="
cat > /tmp/d4.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D4: before svcSetHeapSize(96MiB)\n"); consoleUpdate(NULL);
    void* addr = NULL;
    Result rc = svcSetHeapSize(&addr, 0x6000000u);
    printf("D4: rc=0x%x addr=%p\n", (unsigned)rc, addr); consoleUpdate(NULL);
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
mk d4-setheap 0104 /tmp/d4.c

echo "=========== 5. base + deko3d linked + dkDeviceCreate ==========="
cat > /tmp/d5.c << 'EOF'
#include <stdio.h>
#include <switch.h>
#include <deko3d.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D5: console alive, calling dkDeviceCreate\n"); consoleUpdate(NULL);
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    DkDevice dev = dkDeviceCreate(&dm);
    printf("D5: dkDeviceCreate -> %p\n", (void*)dev); consoleUpdate(NULL);
    if (dev == nullptr) { printf("D5: device is NULL\n"); consoleUpdate(NULL); }
    else { dkDeviceDestroy(dev); printf("D5: device ok, destroyed\n"); consoleUpdate(NULL); }
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
mk d5-dekodevice 0105 /tmp/d5.c -ldeko3d

echo "=========== 6. base + deko3d + nwindowGetDefault + swapchain ==========="
cat > /tmp/d6.c << 'EOF'
#include <stdio.h>
#include <switch.h>
#include <deko3d.h>
static DkImage g_fb[2];
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("D6: step1 device\n"); consoleUpdate(NULL);
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    DkDevice dev = dkDeviceCreate(&dm);
    if (!dev) { printf("D6: FAIL device\n"); consoleUpdate(NULL); return 1; }
    printf("D6:   device ok\n"); consoleUpdate(NULL);

    printf("D6: step2 nwindowGetDefault\n"); consoleUpdate(NULL);
    void* nwin = nwindowGetDefault();
    printf("D6:   nwindow=%p\n", nwin); consoleUpdate(NULL);

    printf("D6: step3 image layout + memblock\n"); consoleUpdate(NULL);
    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, dev);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=1280; ilm.dimensions[1]=720;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    u32 sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    u32 need=(sz+al-1)&~(al-1);
    need=(need+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);
    printf("D6:   sz=0x%x al=0x%x need*2=0x%x (4096-align %s)\n",
           sz, al, need*2, ((need*2)%DK_MEMBLOCK_ALIGNMENT==0)?"OK":"BAD");
    consoleUpdate(NULL);
    DkMemBlockMaker mbm; dkMemBlockMakerDefaults(&mbm, dev, need*2);
    mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    DkMemBlock mb = dkMemBlockCreate(&mbm);
    printf("D6:   memblock=%p\n",(void*)mb); consoleUpdate(NULL);
    if(!mb) return 1;
    for (u32 i=0;i<2;i++) dkImageInitialize(&g_fb[i], &lay, mb, i*need);

    printf("D6: step4 swapchain\n"); consoleUpdate(NULL);
    DkImage const* imgs[2]={&g_fb[0],&g_fb[1]};
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, dev, nwin, imgs, 2);
    DkSwapchain sc = dkSwapchainCreate(&sm);
    printf("D6:   swapchain=%p\n",(void*)sc); consoleUpdate(NULL);
    if(!sc) return 1;
    printf("D6: ALL STEPS OK\n"); consoleUpdate(NULL);
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
mk d6-swapchain 0106 /tmp/d6.c -ldeko3d

echo ""
echo "=========== summary ==========="
ls -la $OUT/*.nro | awk '{printf "  %s %s\n", $5, $9}'
