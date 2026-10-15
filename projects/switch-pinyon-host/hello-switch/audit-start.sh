#!/usr/bin/env bash
# audit-start.sh - inspect .text entry region + switch.ld + heap constants
set -uo pipefail
cd "$(dirname "$0")"
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
ELF=build/hello-nacp.elf

echo "=============== switch.ld (FULL) ==============="
cat /opt/devkitpro/libnx/switch.ld

echo
echo "=============== symbols 0x0 - 0x130 ==============="
aarch64-none-elf-nm -n "$ELF" | awk '{a=strtonum("0x" $1)} a<=0x140'

echo
echo "=============== .text raw first 0x120 bytes ==============="
python3 - "$ELF" << 'PY'
import sys,subprocess,re,struct
o=subprocess.run(["aarch64-none-elf-objdump","-h",sys.argv[1]],capture_output=True,text=True).stdout
off=None
for line in o.splitlines():
    m=re.match(r'\s*\d+\s+(\.text)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})',line)
    if m: off=int(m.group(5),16); break
d=open(sys.argv[1],'rb').read()[off:off+0x120]
for i in range(0,0x120,16):
    c=d[i:i+16]
    print("%04x  %s  |%s|"%(i,c.hex(' '),''.join(chr(x) if 32<=x<127 else '.' for x in c)))
PY

echo
echo "=============== nm for __nx_dev_path_buf / mod0 / nro hdr symbols ==============="
aarch64-none-elf-nm -C "$ELF" | grep -iE "dev_path|mod0|nro|__start$|__entry|_start" | head -20
echo "--- libnx.a symbols mentioning mod0/nro header ---"
aarch64-none-elf-nm -A /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -iE "mod0|nro_header|__nro" | head -20

echo
echo "=============== who defines the 0x0 blob? search libnx.a init/env objects ==============="
aarch64-none-elf-nm -A /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -E " (T|t|W) (_start|__nx_dev_path_buf)$" | head
echo "--- objdump .text of _start from the final elf with reloc-free raw ---"
aarch64-none-elf-objdump -d --start-address=0x0 --stop-address=0xd0 "$ELF" | tail -50

echo
echo "=============== elf2nro version/usage ==============="
elf2nro --help 2>&1 | head -20 || true
echo "--- strings elf2nro for nx-module-name ---"
strings /opt/devkitpro/tools/bin/elf2nro 2>/dev/null | grep -iE "nx-module-name|mod0|HOMEBREW|ASET" | head -20

echo
echo "=============== libnx.a: any 0x20000000 heap constants near init ==============="
strings /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -iE "heap" | head -20

echo
echo "=============== DONE ==============="
