#!/usr/bin/env bash
# audit-deep.sh - READ-ONLY deep audit: startup wiring, heap, ASET/MOD0, init_array.
set -uo pipefail
cd "$(dirname "$0")"
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
ELF=build/hello-nacp.elf
NRO=build/hello-with-nacp.nro

echo "=============== A. _start DISASSEMBLY ==============="
aarch64-none-elf-objdump -d --start-address=0x0 --stop-address=0x60 "$ELF" | tail -30

echo
echo "=============== B. WHERE DOES __libnx_init GET CALLED? ==============="
aarch64-none-elf-objdump -d "$ELF" > /tmp/dis.txt
echo "--- callers of __libnx_init (bl 8340 <__libnx_init>) ---"
grep -nE "bl\s+8340 <__libnx_init>" /tmp/dis.txt | head -20
echo "--- callers of __libnx_initheap (8130) ---"
grep -nE "bl\s+8130 <__libnx_initheap>" /tmp/dis.txt | head -20
echo "--- callers of __libnx_init_thread (aed0) ---"
grep -nE "bl\s+aed0 <__libnx_init_thread>" /tmp/dis.txt | head
echo "--- callers of __libnx_init_time (8430) ---"
grep -nE "bl\s+8430 <__libnx_init_time>" /tmp/dis.txt | head
echo "--- references to __system_argv (248c8) / __system_argc (248d0) ---"
grep -nE "248c8 <__system_argv>|248d0 <__system_argc>" /tmp/dis.txt | head -20
echo "--- any reference to __libnx_exception_returnentry / init_thread ---"
grep -nE "bl\s+a8e4 <__libnx_exception_returnentry>" /tmp/dis.txt | head

echo
echo "=============== C. __libnx_init DISASM ==============="
aarch64-none-elf-objdump -d --start-address=0x8340 --stop-address=0x8370 "$ELF" | tail -20

echo
echo "=============== D. __libnx_initheap DISASM (svcSetHeapSize path) ==============="
aarch64-none-elf-objdump -d --start-address=0x8130 --stop-address=0x8340 "$ELF" | tail -140

echo
echo "=============== E. __nx_heap_size SYMBOL VALUE IN FINAL ELF ==============="
aarch64-none-elf-nm -S "$ELF" | grep -iE "heap_size" || echo "(no __nx_heap_size symbol in final ELF)"
echo "--- is it in .data? scan .data for 0x20000000 (LE 00 00 00 20 00 00 00 02) ---"
python3 - "$ELF" <<'PY'
import sys,subprocess,re
# use readelf section offsets from objdump
out = subprocess.run(["aarch64-none-elf-objdump","-h",sys.argv[1]],capture_output=True,text=True).stdout
for line in out.splitlines():
    m = re.match(r'\s*\d+\s+(\S+)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})',line)
    if m and m.group(1) in ('.data','.bss','.rodata','.data.rel.ro','.got'):
        print(m.group(1),"size",m.group(2),"vma",m.group(3),"off",m.group(5))
PY
echo "--- libnx.a: which member defines/references __nx_heap_size ---"
aarch64-none-elf-nm -A /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -iE "heap_size" | head -20
echo "--- libnx.a: __nx_module_name references ---"
aarch64-none-elf-nm -A /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -iE "nx_module_name|module_name" | head -20
echo "--- libnx.a: all weak-def __libnx / __app symbols ---"
aarch64-none-elf-nm -A /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -E " [WV] (__appInit|__appExit|__libnx_init|__libnx_exit|__libnx_initheap)$" | head

echo
echo "=============== F. .init_array / .fini_array CONTENTS ==============="
aarch64-none-elf-objdump -s -j .init_array -j .fini_array "$ELF"
echo "--- symbols in .init_array range (0x20000-0x20010) ---"
aarch64-none-elf-nm -n "$ELF" | awk '$1>="000000000001fff0" && $1<="0000000000020015"'

echo
echo "=============== G. .nx-module-name / MOD0 SEMANTICS ==============="
echo "--- libnx header search for MOD0 / nx-module-name ---"
grep -rn "MOD0\|nx_module_name\|nx-module-name" /opt/devkitpro/libnx/include/ 2>/dev/null | head -20
echo "--- switch.ld section ---"
grep -n -A6 "nx-module-name" /opt/devkitpro/libnx/switch.ld

echo
echo "=============== H. ASET BLOCK HEX (corrected parse) ==============="
python3 - "$NRO" <<'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
p=d.find(b'ASET')
print("ASET at 0x%x ; file 0x%x"%(p,len(d)))
print("raw first 0x60 bytes of ASET:")
for off in range(0,0x60,16):
    chunk=d[p+off:p+off+16]
    print("  +0x%02x  %s  |%s|"%(off,chunk.hex(),''.join(chr(c) if 32<=c<127 else '.' for c in chunk)))
print()
print("ASET header fields (u32 at +0x00..+0x18):")
for i,nm in enumerate(["version","icon_off","icon_sz","nacp_off","nacp_sz","romfs_off","romfs_sz"]):
    print("  +0x%02x %-10s = 0x%x (%d)"%(i*4,nm,u32(p+i*4),u32(p+i*4)))
print()
# MOD0 blocks start at p+0x1c
q=p+0x1c
for nm in ["icon","nacp","romfs"]:
    mod0off=u32(q); 
    print("block '%s': MOD0 @0x%x  mod0off=0x%x pad=0x%x  str=%r"%(nm,q,mod0off,u32(q+4),d[q+8:q+8+16].split(b'\x00')[0]))
    if mod0off==0: break
    q=p+mod0off
print()
print("tail of file (last 0x40):")
for off in range(0,0x40,16):
    chunk=d[len(d)-0x40+off:len(d)-0x40+off+16]
    print("  %08x  %s  |%s|"%(len(d)-0x40+off,chunk.hex(),''.join(chr(c) if 32<=c<127 else '.' for c in chunk)))
PY

echo
echo "=============== I. NRO bss vs ELF bss REQUIREMENT ==============="
aarch64-none-elf-objdump -h "$ELF" | grep -E "\.bss|\.tbss|main\.tls|\.data " 
echo
echo "=============== DONE ==============="
