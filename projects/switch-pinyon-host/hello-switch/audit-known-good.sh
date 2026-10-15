#!/usr/bin/env bash
# audit-known-good.sh - parse NRO headers of host NROs (read-only mount) and
# compare with build/hello-with-nacp.nro.  Run with /sdmc mounted.
set -uo pipefail
cd "$(dirname "$0")"

python3 - << 'PY'
import struct, glob, os
def parse(path):
    d = open(path,'rb').read()
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]
    hdr = dict(
        file=path, size=len(d),
        mod0 = d[0:16],
        magic = d[0x10:0x14],
        ver = u32(0x14), nro_size = u32(0x18), flags = u32(0x1c),
        text_off=u32(0x20), text_sz=u32(0x24),
        ro_off=u32(0x28), ro_sz=u32(0x2c),
        data_off=u32(0x30), data_sz=u32(0x34),
        bss=u32(0x38),
    )
    return hdr, d

files = []
files += sorted(glob.glob('/sdmc/**/*.nro', recursive=True))
files += ['build/hello-with-nacp.nro']
for f in files:
    if os.path.isdir(f): continue
    try:
        h, d = parse(f)
    except Exception as e:
        print(f, "ERR", e); continue
    p = d.find(b'ASET')
    aset = "none"
    if p >= 0:
        def a(i): return struct.unpack_from('<I', d, p+i)[0]
        aset = ("icon off=0x%x sz=0x%x | nacp off=0x%x sz=0x%x | romfs off=0x%x sz=0x%x" %
                (a(8),a(12),a(16),a(20),a(24),a(28)))
    print("="*100)
    print(f"{h['file']}   filesize=0x{h['size']:x} ({h['size']})")
    print(f"  mod0[0:16]={h['mod0'].hex(' ')}  ({h['mod0'][8:16]!r})")
    print(f"  magic={h['magic']!r} ver=0x{h['ver']:x} nro_size=0x{h['nro_size']:x} flags=0x{h['flags']:x}")
    print(f"  text off=0x{h['text_off']:x} sz=0x{h['text_sz']:x}")
    print(f"  ro   off=0x{h['ro_off']:x} sz=0x{h['ro_sz']:x}")
    print(f"  data off=0x{h['data_off']:x} sz=0x{h['data_sz']:x}")
    print(f"  bss  =0x{h['bss']:x}    (end of bss = 0x{h['data_off']+h['data_sz']+h['bss']:x}, page-align up = 0x{((h['data_off']+h['data_sz']+h['bss']+0xFFF)//0x1000)*0x1000:x})")
    print(f"  ASET: {aset}")
    # RELR / RELA probe inside the NRO: the embedded .dynamic lives in the data segment
    # For NROs the dynamic section is at vaddr 0x1d000-ish; search for DT tags by scanning
    # the first 0x30000 bytes for a DT_NULL-terminated dynamic array is fragile; instead
    # report whether ".relr.dyn" style entries exist is not possible from NRO alone.
    # So print the NRO .ro segment slice around the dynamic section for manual diff.
PY

echo
echo "=============== compare: dynamic section of our NRO vs known-good ==============="
for f in /sdmc/skeleton.nro /sdmc/probe-switch-runtime.nro /sdmc/hello-switch.nro build/hello-with-nacp.nro; do
  echo "--- $f ---"
  python3 - "$f" << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
# .dynamic is the first section of the data segment in NRO layout; data_off from hdr
do=u32(0x30)
print("  data_off=0x%x ; first 0x60 bytes of data seg:"%do, d[do:do+0x60].hex(' '))
PY
done
