#!/usr/bin/env bash
# Single-variable bisect.
#   Test B: fh1test1 (PROVEN to boot) + ONLY -ldeko3d  -> is deko3d the killer?
#   Test A: pinyon_host WITHOUT -ldeko3d               -> is pinyon's own source the killer?
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall
      -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
cd /work/sp/hello-switch
mkdir -p build/bisect

# ---------- Test B: known-good hello + deko3d only ----------
cat > /tmp/hb.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("TEST-B: hello + deko3d linked\n");
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE \
    -Wl,--nx-module-name=testb -Wl,-z,nopack-relative-relocs \
    /tmp/hb.c -ldeko3d -lnx -o build/bisect/test-b-deko3d.elf
nacptool --create "Test B deko3d" "FH1" "0.1.0" build/bisect/test-b.nacp --titleid=0x0100000000001010
elf2nro build/bisect/test-b-deko3d.elf build/bisect/test-b-deko3d.nro --nacp=build/bisect/test-b.nacp

# ---------- Test C: known-good hello, no deko3d, but call a deko3d symbol ----------
# (proves whether merely *referencing* a dk* function is enough, or if it
#  is just the static link that matters)
cat > /tmp/hc.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("TEST-C: hello, deko3d linked, dkDeviceCreate NOT called\n");
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE \
    -Wl,--nx-module-name=testc -Wl,-z,nopack-relative-relocs \
    /tmp/hc.c -ldeko3d -lnx -o build/bisect/test-c-deko3d-nocall.elf
nacptool --create "Test C deko3d nocall" "FH1" "0.1.0" build/bisect/test-c.nacp --titleid=0x0100000000001011
elf2nro build/bisect/test-c-deko3d-nocall.elf build/bisect/test-c-deko3d-nocall.nro --nacp=build/bisect/test-c.nacp

# ---------- Test A: pinyon_host WITHOUT deko3d ----------
cd /work/sp/host
mkdir -p build/bisect
cp source/main.c /tmp/pm.c
if aarch64-none-elf-gcc $BASE \
        -Wl,--nx-module-name=pinynodk -Wl,-z,nopack-relative-relocs \
        /tmp/pm.c -lnx -o build/bisect/pinyon-nodk.elf 2>build/bisect/linkA.log; then
  echo "TEST-A: pinyon_host links WITHOUT -ldeko3d (deko3d not referenced)"
  nacptool --create "Pinyon no dk" "FH1" "0.1.0" build/bisect/pinyon-nodk.nacp --titleid=0x0100000000001012
  elf2nro build/bisect/pinyon-nodk.elf build/bisect/pinyon-nodk.nro --nacp=build/bisect/pinyon-nodk.nacp
else
  echo "TEST-A: pinyon_host NEEDS -ldeko3d (link failed):"
  head -8 build/bisect/linkA.log
fi

echo ""
echo "=============== results ==============="
for f in /work/sp/hello-switch/build/bisect/*.nro /work/sp/host/build/bisect/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
import sys
d=open('$f','rb').read(); a=d.find(b'ASET')
print(f'  {d[0x10:0x14]!r}  size={len(d):>7}  ASET={\"0x%x\"%a if a>=0 else \"MISSING\"}  $(basename $f)')"
done
