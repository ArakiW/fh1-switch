#!/usr/bin/env bash
# Sanity: did deko3d + the FH1 .dksh really make it into the NRO payload?
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
OUT=/work/sp/hello-switch/build/fix2

for elf in $OUT/m3-e2.elf; do
  echo "=== $elf ==="
  [ -f "$elf" ] || { echo "  missing"; continue; }
  echo "  total dk* symbols linked : $(aarch64-none-elf-nm "$elf" | grep -cE ' [TtWw] dk')"
  echo "  key deko3d funcs:"
  aarch64-none-elf-nm "$elf" | grep -E ' [Tt] dk(DeviceCreate|QueueCreate|SwapchainCreate|CmdBufCreate|MemBlockCreate|ImageInitialize|QueueAcquireImage|QueuePresentImage|QueueFlush|ShaderInitialize)$' | sed 's/^/    /'
  echo "  dksh symbols:"
  aarch64-none-elf-nm "$elf" | grep -i dksh | sed 's/^/    /'
  echo "  loadable segments:"
  aarch64-none-elf-readelf -l "$elf" | grep -A1 ' LOAD' | grep -E 'LOAD|0x' | head -12 | sed 's/^/    /'
  echo "  sections holding .text/.rodata sizes:"
  aarch64-none-elf-size -A "$elf" 2>/dev/null | grep -E '\.text|\.rodata|\.data|\.bss' | sed 's/^/    /'
done

echo ""
echo "=== NRO payload check ==="
python3 - <<'PY'
import glob
for p in sorted(glob.glob('/work/sp/hello-switch/build/fix2/*.nro')):
    d = open(p,'rb').read()
    dksh = d.find(b'DKSH')
    aset = d.find(b'ASET')
    import struct
    # NRO header: 0x20 text off, 0x24 text size, 0x28 ro off, 0x2c ro size
    txt_sz = struct.unpack_from('<I', d, 0x24)[0]
    ro_sz  = struct.unpack_from('<I', d, 0x2c)[0]
    dat_sz = struct.unpack_from('<I', d, 0x34)[0]
    print(f"  {p.split('/')[-1]}: {len(d)} B  text=0x{txt_sz:x} ro=0x{ro_sz:x} data=0x{dat_sz:x}  DKSH@{dksh if dksh>=0 else 'MISS'}  ASET@0x{aset:x}")
PY
