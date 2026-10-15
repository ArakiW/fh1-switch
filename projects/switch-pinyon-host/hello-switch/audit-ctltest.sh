#!/usr/bin/env bash
# audit-ctltest.sh - find which single difference lets the canonical
# switch_rules link succeed, and produce the CONTROL artifacts for comparison.
set -uo pipefail
cd "$(dirname "$0")"
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=${DEVKITPRO}/devkitA64
export PATH=$DEVKITARM/bin:/opt/devkitpro/tools/bin:$PATH

rm -rf build/ctl; mkdir -p build/ctl
cat > build/ctl/hello.c << 'EOF'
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

SPECS=/opt/devkitpro/libnx/switch.specs
INC="-isystem /opt/devkitpro/libnx/include"
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft"

try() {  # $1 = label, rest = extra link flags
  local lbl="$1"; shift
  rm -f /tmp/t.o /tmp/t.elf
  if aarch64-none-elf-gcc $ARCH -O2 -Wall $INC -c build/ctl/hello.c -o /tmp/t.o 2>/dev/null &&
     aarch64-none-elf-gcc -specs=$SPECS $ARCH "$@" -Wl,-z,nopack-relative-relocs \
        /tmp/t.o -L /opt/devkitpro/libnx/lib -lnx -o /tmp/t.elf 2>/tmp/t.err; then
     printf "%-42s LINK OK   elf=0x%x\n" "$lbl" $(stat -c%s /tmp/t.elf)
  else
     printf "%-42s LINK FAIL %s\n" "$lbl" "$(head -1 /tmp/t.err)"
  fi
}

echo "=============== single-gcc-invocation (compile+link together, like build-with-nacp.sh) ==============="
for extra in "" "-Wl,-z,nopack-relative-relocs" "-fPIE" "-fPIE -Wl,-z,nopack-relative-relocs"; do
  rm -f /tmp/t2.elf
  if aarch64-none-elf-gcc -specs=$SPECS $ARCH $extra -O2 -Wall $INC \
      -L /opt/devkitpro/libnx/lib -lnx build/ctl/hello.c -o /tmp/t2.elf 2>/tmp/t2.err; then
     printf "%-52s OK  elf=0x%x\n" "[$extra]" $(stat -c%s /tmp/t2.elf)
  else
     printf "%-52s FAIL %s\n" "[$extra]" "$(head -1 /tmp/t2.err)"
  fi
done

echo
echo "=============== separate compile (NO -fPIE) then link ==============="
try "separate-compile, -z nopack, no -fPIE"
try "separate-compile, -z nopack, + -fPIE@link" -fPIE

echo
echo "=============== separate compile WITH -fPIE, then link (CONTROL recipe) ==============="
rm -f /tmp/c.o /tmp/c.elf
aarch64-none-elf-gcc $ARCH -g -Wall -O2 -ffunction-sections -fPIE $INC -D__SWITCH__ \
    -c build/ctl/hello.c -o /tmp/c.o 2>&1 | head -3
aarch64-none-elf-gcc -specs=$SPECS $ARCH -Wl,-Map,/tmp/c.map -Wl,-z,nopack-relative-relocs \
    /tmp/c.o -L /opt/devkitpro/libnx/lib -lnx -o /tmp/c.elf 2>&1 | head -3
echo "control elf size = 0x$(stat -c%s /tmp/c.elf 2>/dev/null || echo NA)"
elf2nro /tmp/c.elf /tmp/c.nro 2>&1 | head -3
echo "control nro size = $(stat -c%s /tmp/c.nro 2>/dev/null || echo NA)"

echo
echo "=============== CONTROL vs AUDITED ==============="
if [ -f /tmp/c.elf ]; then
  echo "--- control dynamic tags ---"
  aarch64-none-elf-readelf -dW /tmp/c.elf | grep -iE "RELR|RELA|REL |FLAGS|TEXTREL" || echo "  (none)"
  echo "--- control reloc types ---"
  aarch64-none-elf-readelf -rW /tmp/c.elf | grep R_AARCH64 | awk '{print $3}' | sort | uniq -c
  echo "--- control phdrs ---"
  aarch64-none-elf-readelf -lW /tmp/c.elf | sed -n '/Program Headers/,/^$/p'
  echo "--- control elf header ---"
  aarch64-none-elf-readelf -h /tmp/c.elf | grep -E "Type|Entry"
  echo "--- control .nx-module-name ---"
  aarch64-none-elf-readelf -SW /tmp/c.elf | grep -i nx-module || echo "  NO .nx-module-name section"
  echo "--- control __nx_heap_size ---"
  aarch64-none-elf-nm -S /tmp/c.elf | grep -i heap_size || echo "  (absent)"
  echo "--- control __libnx_initheap (first 22 insns) ---"
  aarch64-none-elf-objdump -d /tmp/c.elf | awk '/<__libnx_initheap>:/{p=1} p{print; n++} n>22{exit}'
  echo "--- control key symbols ---"
  for s in __libnx_init __appInit __appExit _start __libc_init_array __system_argc __nx_mod0; do
     a=$(aarch64-none-elf-nm /tmp/c.elf | grep -E "^[0-9a-f]+ [a-zA-Z] ${s}$" | awk '{print $1}')
     printf "  %-20s %s\n" "$s" "${a:-ABSENT}"
  done
  echo "--- section layout diff (audited vs control) ---"
  aarch64-none-elf-objdump -h build/hello-nacp.elf | sed -n '/Sections:/,$p' > /tmp/h.txt
  aarch64-none-elf-objdump -h /tmp/c.elf            | sed -n '/Sections:/,$p' > /tmp/c.txt
  diff -u /tmp/h.txt /tmp/c.txt | head -60 || true
  echo "--- control NRO ---"
  python3 - /tmp/c.nro << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
print("filesize=0x%x nro_size=0x%x magic=%r"%(len(d),u32(0x18),d[0x10:0x14]))
print("text off=0x%x sz=0x%x | ro off=0x%x sz=0x%x | data off=0x%x sz=0x%x | bss=0x%x"%(
 u32(0x20),u32(0x24),u32(0x28),u32(0x2c),u32(0x30),u32(0x34),u32(0x38)))
p=d.find(b'ASET'); print("ASET:", "none" if p<0 else "at 0x%x"%p)
PY
fi
echo
echo "=============== DONE ==============="
