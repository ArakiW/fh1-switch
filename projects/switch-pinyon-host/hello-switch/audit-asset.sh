#!/usr/bin/env bash
# audit-asset.sh - byte-level ASET comparison: ours vs known-good rr3-native-rehost.nro
set -uo pipefail
cd "$(dirname "$0")"

python3 - << 'PY'
import struct, os
def dump(path, n=0x60):
    d = open(path,'rb').read()
    p = d.find(b'ASET')
    print("#"*90)
    print(path, "filesize=0x%x"%len(d), "ASET@0x%x"%p if p>=0 else "ASET: none")
    if p < 0: return
    for off in range(0, n, 16):
        c = d[p+off:p+off+16]
        print("  +0x%02x  %s  |%s|" % (off, c.hex(' '),
              ''.join(chr(x) if 32<=x<127 else '.' for x in c)))
    # interpret as {u32 magic, u32 version, u32 x6}
    for i,nm in enumerate(["magic","version","f8","f12","f16","f20","f24","f28"]):
        print("    u32[%-7s] = 0x%08x  (%d)" % (nm, struct.unpack_from('<I',d,p+i*4)[0],
              struct.unpack_from('<I',d,p+i*4)[0]))
    print("  u64 view: @+0x08=0x%x @+0x10=0x%x @+0x18=0x%x @+0x20=0x%x" % (
        struct.unpack_from('<Q',d,p+8)[0], struct.unpack_from('<Q',d,p+0x10)[0],
        struct.unpack_from('<Q',d,p+0x18)[0], struct.unpack_from('<Q',d,p+0x20)[0]))
    tail = len(d) - p
    print("  ASET total bytes = 0x%x (%d)" % (tail, tail))

dump('build/hello-with-nacp.nro')
if os.path.exists('/sdmc/rr3-native-rehost/rr3-native-rehost.nro'):
    dump('/sdmc/rr3-native-rehost/rr3-native-rehost.nro')
PY

echo
echo "=== our NACP (build/nacp-out/hello.nacp) first 0x40 + last 0x20 ==="
python3 - build/nacp-out/hello.nacp << 'PY'
import sys
d=open(sys.argv[1],'rb').read()
print("size=0x%x"%len(d))
for off in list(range(0,0x40,16))+[len(d)-0x20]:
    c=d[off:off+16]
    print("  +0x%03x  %s  |%s|"%(off,c.hex(' '),''.join(chr(x) if 32<=x<127 else '.' for x in c)))
print("nonzero 16-byte blocks:", sum(1 for i in range(0,len(d),16) if any(d[i:i+16])))
PY

echo
echo "=== our NRO ASET region: is the 16K payload identical to build/nacp-out/hello.nacp? ==="
python3 - << 'PY'
d=open('build/hello-with-nacp.nro','rb').read()
n=open('build/nacp-out/hello.nacp','rb').read()
p=d.find(b'ASET')
i=d.find(n[:64], p)
print("ASET@0x%x ; nacp 64-byte prefix found at 0x%x (delta from ASET = 0x%x)"%(p,i,i-p))
print("full nacp present:", n in d)
print("bytes ASET+0x20..0x40:", d[p+0x20:p+0x40].hex(' '))
PY
