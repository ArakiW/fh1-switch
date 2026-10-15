#!/usr/bin/env bash
# Final candidate build.
# Fixes applied, with evidence:
#  1. REMOVED -Wl,--defsym=__nx_heap_size=0x20000000
#     Proven fatal: --defsym creates an ABSOLUTE symbol. libnx __libnx_initheap
#     does `adrp x0,..; ldr x0,[x0,#1384]` -> dereferences base+0x20000000,
#     unmapped before the heap exists -> data abort inside _start, zero output.
#     libnx's own default is ~156 MiB and needs no override for a hello world.
#  2. Kept -z,nopack-relative-relocs (harmless; produces classic RELA, the
#     most conservative encoding an hbloader can handle).
#  3. Kept --nacp so the ASET block exists (container format is provably
#     equivalent to known-good hbmenu.nro either way).
#  4. Single compile+link in one gcc invocation, so gcc resolves its own
#     cross-ld. Never call bare `ld` in this image (it is x86_64).
set -euo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd "$(dirname "$0")"
mkdir -p build

cat > /tmp/hello_final.c << 'EOF'
#include <stdio.h>
#include <switch.h>

int main(int argc, char* argv[])
{
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("HELLO FROM FH1-SWITCH\n");
    printf("press HOME to exit\n");
    while (appletMainLoop()) { consoleUpdate(NULL); }
    consoleExit(NULL);
    return 0;
}
EOF

aarch64-none-elf-gcc \
    -specs=$DEVKITPRO/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall \
    -isystem $DEVKITPRO/libnx/include \
    -L $DEVKITPRO/libnx/lib \
    -Wl,--nx-module-name=fh1test1 \
    -Wl,-z,nopack-relative-relocs \
    /tmp/hello_final.c -lnx -o build/fh1test1.elf

nacptool --create "FH1 Test 1" "FH1" "0.1.0" build/fh1test1.nacp --titleid=0x0100000000001001
elf2nro build/fh1test1.elf build/fh1test1.nro --nacp=build/fh1test1.nacp

echo "=== verification ==="
python3 - <<'PY'
import struct, hashlib
p = "build/fh1test1.nro"
d = open(p, "rb").read()
print(f"size        = {len(d)}")
print(f"NRO0@0x10   = {d[0x10:0x14]!r}")
print(f"HOMEBREW@08 = {d[0x08:0x10]!r}")
a = d.find(b"ASET")
print(f"ASET        = {'0x%x' % a if a >= 0 else 'NOT FOUND'}")
print(f"sha256      = {hashlib.sha256(d).hexdigest()}")
# NRO header fields
f = struct.unpack_from("<8I", d, 0x18)
print(f"total={f[0]:#x} flags={f[1]:#x} text={f[2]:#x}/{f[3]:#x} ro={f[4]:#x}/{f[5]:#x} data={f[6]:#x}/{f[7]:#x}")
PY
echo "=== elf sanity (must be AArch64, no TEXTREL) ==="
aarch64-none-elf-readelf -h build/fh1test1.elf | grep -E "Type|Machine|Entry"
if aarch64-none-elf-readelf -l build/fh1test1.elf | grep -q TEXTREL; then echo "TEXTREL: PRESENT (bad)"; else echo "TEXTREL: none (good)"; fi
if aarch64-none-elf-readelf -d build/fh1test1.elf | grep -q RELR; then echo "DT_RELR: present"; else echo "DT_RELR: none (classic RELA)"; fi
echo "=== heap symbol (must be a real object, not absolute) ==="
aarch64-none-elf-nm build/fh1test1.elf | grep -i heap || echo "no heap symbol -> libnx default used (good)"
ls -la build/fh1test1.nro