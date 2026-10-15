#!/usr/bin/env bash
# audit-ctlfinal.sh - CONTROL artifact (no --nx-module-name, no --defsym) + full diff
set -uo pipefail
cd "$(dirname "$0")"
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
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
H=build/hello-nacp.elf

# reproduce audited build (single invocation, exact flag set) -> must equal $H
aarch64-none-elf-gcc -specs=$SPECS $ARCH -fPIE -O2 -Wall $INC \
  -L /opt/devkitpro/libnx/lib -Wl,--nx-module-name=hello -Wl,-z,nopack-relative-relocs \
  -Wl,--defsym=__nx_heap_size=0x20000000 build/ctl/hello.c -lnx -o /tmp/repro.elf
echo "repro elf = $(stat -c%s /tmp/repro.elf) ; audited = $(stat -c%s $H)"

# CONTROL: same but WITHOUT --nx-module-name and WITHOUT --defsym
aarch64-none-elf-gcc -specs=$SPECS $ARCH -fPIE -O2 -Wall $INC \
  -Wl,-z,nopack-relative-relocs -L /opt/devkitpro/libnx/lib \
  build/ctl/hello.c -lnx -o /tmp/ctl.elf
elf2nro /tmp/ctl.elf /tmp/ctl.nro
echo "CONTROL elf = $(stat -c%s /tmp/ctl.elf)  nro = $(stat -c%s /tmp/ctl.nro)"
echo "AUDITED elf = $(stat -c%s $H)  nro = $(stat -c%s build/hello-with-nacp.nro)"

echo; echo "=== dynamic tags ==="
echo "[audited]"; aarch64-none-elf-readelf -dW $H | grep -iE "RELR|RELA|REL |FLAGS"
echo "[control]"; aarch64-none-elf-readelf -dW /tmp/ctl.elf | grep -iE "RELR|RELA|REL |FLAGS" || echo "  (none)"
echo "[reloc types control]"; aarch64-none-elf-readelf -rW /tmp/ctl.elf | grep R_AARCH64 | awk '{print $3}' | sort | uniq -c

echo; echo "=== .nx-module-name ==="
echo "[audited]"; aarch64-none-elf-objdump -s -j .nx-module-name $H 2>/dev/null | tail -3
echo "[control]"; aarch64-none-elf-readelf -SW /tmp/ctl.elf | grep -i nx-module || echo "  NONE in CONTROL"
echo "[control] objdump:"; aarch64-none-elf-objdump -h /tmp/ctl.elf | grep -iE "nx-module" || echo "  (absent)"

echo; echo "=== __nx_heap_size ==="
echo "[audited] $(aarch64-none-elf-nm -S $H | grep -i heap_size)"
echo "[control] $(aarch64-none-elf-nm -S /tmp/ctl.elf | grep -i heap_size || echo 'not in symtab')"
echo "--- audited __libnx_initheap (12) ---"
aarch64-none-elf-objdump -d $H | awk '/<__libnx_initheap>:/{p=1} p{print; n++} n>12{exit}'
echo "--- control __libnx_initheap (12) ---"
aarch64-none-elf-objdump -d /tmp/ctl.elf | awk '/<__libnx_initheap>:/{p=1} p{print; n++} n>12{exit}'

echo; echo "=== reloc @0x20568 (heap-size GOT slot) ==="
echo -n "[audited] "; aarch64-none-elf-readelf -rW $H | grep -E "^\s*0000000000020568" || echo none
echo -n "[control] "; aarch64-none-elf-readelf -rW /tmp/ctl.elf | grep -E "^\s*0000000000020568" || echo none
echo "[control] .got around 20560:"; aarch64-none-elf-objdump -s -j .got /tmp/ctl.elf | grep "20560\|20570" | head -4

echo; echo "=== symbols ==="
printf "%-20s %-20s %-20s\n" SYMBOL AUDITED CONTROL
for s in __libnx_init __libnx_exit __appInit __appExit __system_argv __system_argc _start __libc_init_array __nx_mod0 __nx_dynamic __nx_heap_size __nx_module_name __nx_module_id; do
  a=$(aarch64-none-elf-nm $H          | grep -E "^[0-9a-f]+ [a-zA-Z] ${s}$" | awk '{print $1}')
  b=$(aarch64-none-elf-nm /tmp/ctl.elf | grep -E "^[0-9a-f]+ [a-zA-Z] ${s}$" | awk '{print $1}')
  printf "%-20s %-20s %-20s\n" "$s" "${a:-ABSENT}" "${b:-ABSENT}"
done

echo; echo "=== section layout diff (debug sections filtered) ==="
aarch64-none-elf-objdump -h $H          | sed -n '/Sections:/,$p' | grep -vE "\.debug|line_str" | sed 's/2\*\*[0-9]*//' > /tmp/h.txt
aarch64-none-elf-objdump -h /tmp/ctl.elf | sed -n '/Sections:/,$p' | grep -vE "\.debug|line_str" | sed 's/2\*\*[0-9]*//' > /tmp/c.txt
diff -u /tmp/h.txt /tmp/c.txt || echo "  (identical modulo debug sections)"

echo; echo "=== CONTROL NRO ==="
python3 - /tmp/ctl.nro << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
print("filesize=0x%x nro_size=0x%x magic=%r flags=0x%x"%(len(d),u32(0x18),d[0x10:0x14],u32(0x1c)))
print("text off=0x%x sz=0x%x | ro off=0x%x sz=0x%x | data off=0x%x sz=0x%x | bss=0x%x"%(
 u32(0x20),u32(0x24),u32(0x28),u32(0x2c),u32(0x30),u32(0x34),u32(0x38)))
p=d.find(b'ASET'); print("ASET:", "none" if p<0 else "at 0x%x"%p)
PY
echo "=== phdr diff ==="
aarch64-none-elf-readelf -lW $H | sed -n '/Program Headers/,/^$/p' > /tmp/ph.txt
aarch64-none-elf-readelf -lW /tmp/ctl.elf | sed -n '/Program Headers/,/^$/p' > /tmp/pc.txt
diff -u /tmp/ph.txt /tmp/pc.txt || echo "  (identical)"
echo DONE
