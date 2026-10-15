#!/usr/bin/env bash
# audit-inspect.sh - READ-ONLY audit of build/hello-nacp.elf. Creates no changes to existing files.
set -uo pipefail
cd "$(dirname "$0")"
export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH

ELF=build/hello-nacp.elf
NRO=build/hello-with-nacp.nro

echo "=============== 0. TOOLCHAIN / LIBNX VERSION ==============="
aarch64-none-elf-gcc --version | head -2
echo "--- libnx dir ---"
ls -la /opt/devkitpro/libnx/lib/ | head -30
echo "--- libnx pkgversion ---"
cat /opt/devkitpro/pacman*/pkgs/libnx*/*.PKGINFO 2>/dev/null | head -20 || true
dpkg -l 2>/dev/null | grep -i libnx || pacman -Q 2>/dev/null | grep -i libnx || echo "no pkg db"
echo "--- libnx include dir listing (top) ---"
ls /opt/devkitpro/libnx/include/switch/ 2>/dev/null | head -40

echo
echo "=============== 1. SYMBOL PRESENCE ==============="
for s in __libnx_init __libnx_exit __appInit __appExit __system_argv __nx_module_name _start __libc_init_array __nx_module_id __system_argc __libnx_initheap __libnx_initheap_locked __nx_link_map __serviceInitialize __system_init __init_array __atexit __libnx_exitthread; do
  out=$(aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -E "^[0-9a-f]+ [a-zA-Z] ${s//./\\.}$" || true)
  if [ -n "$out" ]; then
    printf "%-22s PRESENT   %s\n" "$s" "$out"
  else
    printf "%-22s ABSENT\n" "$s"
  fi
done

echo "--- undefined (U) symbols that look like libnx init path ---"
aarch64-none-elf-nm -u "$ELF" | grep -iE "libnx|appInit|system_arg|module" || echo "(none)"

echo
echo "=============== 1b. FULL __libnx* SYMBOL TABLE ==============="
aarch64-none-elf-nm -C "$ELF" | grep -iE "libnx" | head -60

echo
echo "=============== 1c. ENTRY POINT / PROGRAM HEADERS ==============="
aarch64-none-elf-readelf -h "$ELF"
echo "--- program headers ---"
aarch64-none-elf-readelf -lW "$ELF"

echo
echo "=============== 2. .nx-module-name SECTION ==============="
aarch64-none-elf-objdump -h "$ELF" | grep -iE "nx-module|nx_version|module" || echo "(no nx-module section matched)"
echo "--- objdump -s -j .nx-module-name ---"
aarch64-none-elf-objdump -s -j .nx-module-name "$ELF" 2>&1 || true
echo "--- readelf -x .nx-module-name ---"
aarch64-none-elf-readelf -x .nx-module-name "$ELF" 2>&1 || true

echo
echo "=============== 3. HEAP SIZE EVIDENCE (libnx) ==============="
echo "--- grep __nx_heap_size in libnx include ---"
grep -rn "__nx_heap_size" /opt/devkitpro/libnx/include/ 2>/dev/null | head -20
echo "--- grep __nx_heap_size anywhere in devkitpro libnx ---"
grep -rn "__nx_heap_size" /opt/devkitpro/libnx/ 2>/dev/null | head -20
echo "--- default heap header value ---"
grep -rn -A4 -B4 "nx_heap_size" /opt/devkitpro/libnx/include/switch/loader.h 2>/dev/null | head -40
echo "--- libnx static lib symbol presence ---"
aarch64-none-elf-nm /opt/devkitpro/libnx/lib/libnx.a 2>/dev/null | grep -iE "heap_size|libnx_init" | head -20

echo
echo "=============== 4. DYNAMIC RELOCS ==============="
echo "--- readelf -d ---"
aarch64-none-elf-readelf -dW "$ELF" 2>&1
echo "--- DT tags grep ---"
aarch64-none-elf-readelf -dW "$ELF" 2>/dev/null | grep -iE "RELR|RELA|REL\b|FLAGS|TEXTREL" || echo "(no reloc tags)"

echo
echo "=============== 5. SECTION LAYOUT (objdump -h) ==============="
aarch64-none-elf-objdump -h "$ELF"

echo
echo "=============== 6. NRO HEADER PARSE ==============="
python3 - "$NRO" <<'PY'
import struct, sys
d = open(sys.argv[1],'rb').read()
def u32(o): return struct.unpack_from('<I', d, o)[0]
print("file size      =", len(d))
print("0x00 branch    =", d[0x00:0x04].hex())
print("0x04 mod0 off  = 0x%x" % u32(0x04))
print("0x08           =", d[0x08:0x10])
print("0x10 magic     =", d[0x10:0x14])
print("0x14 version   = 0x%x" % u32(0x14))
print("0x18 size      = 0x%x (%d)" % (u32(0x18), u32(0x18)))
print("0x1c flags     = 0x%x" % u32(0x1c))
print("0x20 text off  = 0x%x  size 0x%x" % (u32(0x20), u32(0x24)))
print("0x28 ro   off  = 0x%x  size 0x%x" % (u32(0x28), u32(0x2c)))
print("0x30 data off  = 0x%x  size 0x%x" % (u32(0x30), u32(0x34)))
print("0x38 bss  size = 0x%x" % u32(0x38))
print("0x3c build id  =", d[0x3c:0x5c].hex())
print("0x5c dso handle base = 0x%x" % u32(0x5c))
print("0x60 dso size        = 0x%x" % u32(0x60))
print("0x64 nso handle base = 0x%x" % u32(0x64))
print("0x68 nso size        = 0x%x" % u32(0x68))
print("0x6c api ro   off    = 0x%x size 0x%x" % (u32(0x6c), u32(0x70)))
print("0x74 api data off    = 0x%x size 0x%x" % (u32(0x74), u32(0x78)))
print("0x7c bss   off       = 0x%x size 0x%x" % (u32(0x7c), u32(0x80)))
p = d.find(b'ASET')
print("ASET at 0x%x" % p if p>=0 else "ASET: NOT FOUND")
if p>=0:
    print("ASET version=0x%x icon_off=0x%x icon_sz=0x%x nacp_off=0x%x nacp_sz=0x%x romfs=0x%x romfs_sz=0x%x" %
          (u32(p+4), u32(p+8), u32(p+12), u32(p+16), u32(p+20), u32(p+24), u32(p+28)))
    print("icon png? ", d[u32(p+8):u32(p+8)+8].hex())
PY

echo
echo "=============== DONE ==============="
