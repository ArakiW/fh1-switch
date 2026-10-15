#!/usr/bin/env bash
# audit-ab.sh - build the A/B variant (identical to audited build MINUS the
# --defsym=__nx_heap_size) and inspect the NACP titleid.
set -uo pipefail
cd "$(dirname "$0")"
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
SPECS=/opt/devkitpro/libnx/switch.specs
INC="-isystem /opt/devkitpro/libnx/include"
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft"
mkdir -p build/ab
cat > build/ab/hello.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello from switch-pinyon-host demo (with nacp)\n");
    printf("press HOME to exit\n");
    while (appletMainLoop()) { padUpdate(nullptr); }
    consoleExit(nullptr);
    return 0;
}
EOF

echo "=== A/B variant: audited flags, NO --defsym, WITH --nacp ASET ==="
aarch64-none-elf-gcc -specs=$SPECS $ARCH -fPIE -O2 -Wall $INC \
  -L /opt/devkitpro/libnx/lib -Wl,--nx-module-name=hello -Wl,-z,nopack-relative-relocs \
  build/ab/hello.c -lnx -o build/ab/hello-nodefsym.elf && echo "elf ok"
nacptool --create "Hello Switch" "FH1-Switch" "0.1.0" build/ab/hello.nacp --titleid=0x0100000000001001
elf2nro build/ab/hello-nodefsym.elf build/ab/hello-nodefsym.nro --nacp=build/ab/hello.nacp
ls -la build/ab/
echo "--- __nx_heap_size in A/B ---"
aarch64-none-elf-nm -S build/ab/hello-nodefsym.elf | grep -i heap_size
echo "--- reloc @0x20568 in A/B ---"
aarch64-none-elf-readelf -rW build/ab/hello-nodefsym.elf | grep -E "^\s*0000000000020568"
echo "--- A/B NRO header ---"
python3 - build/ab/hello-nodefsym.nro << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
p=d.find(b'ASET')
print("filesize=0x%x nro_size=0x%x magic=%r"%(len(d),u32(0x18),d[0x10:0x14]))
print("text=0x%x/0x%x ro=0x%x/0x%x data=0x%x/0x%x bss=0x%x"%(u32(0x20),u32(0x24),u32(0x28),u32(0x2c),u32(0x30),u32(0x34),u32(0x38)))
print("ASET at 0x%x  total 0x%x bytes"%(p,len(d)-p))
PY

echo
echo "=== NACP titleid / key fields ==="
python3 - build/nacp-out/hello.nacp << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
print("size 0x%x"%len(d))
print("name    @0x0000 = %r"%d[0x0:0x30].split(b'\0')[0])
print("author  @0x0100 = %r"%d[0x100:0x130].split(b'\0')[0])
print("version @0x0200 = %r"%d[0x200:0x210].split(b'\0')[0])
for off in (0x2010,0x3000,0x3018,0x3020,0x3030,0x3060,0x3728,0x7000,0x7004):
    print("@0x%04x = %s"%(off, d[off:off+16].hex(' ')))
nz=[i for i in range(0,len(d),16) if any(d[i:i+16])]
print("nonzero blocks: %d, first few offsets: %s"%(len(nz),[hex(x) for x in nz[:8]]))
PY

echo
echo "=== .nx-module-name bytes: control (12B) vs audited (14B) ==="
aarch64-none-elf-readelf -x .nx-module-name /tmp/ctl.elf 2>/dev/null || true
aarch64-none-elf-readelf -x .nx-module-name build/hello-nacp.elf 2>/dev/null || true
echo DONE
