#!/usr/bin/env python3
"""Name the guest functions sitting under the fault the emulator finally caught.

Eden does emit a guest backtrace -- core/arm/arm_interface.cpp:43 LogBacktrace,
automatically, on a fault.  It was never missing; the guest simply had to survive
long enough to reach a real fault.  Pre-committing 0x02E00000-0x08000000 did that:
function calls went 794 -> 549,879 in 150 s and Eden logged

    Backtrace @ PC=0000000000000004
    R01=0000000087501100 R21=00000000815B6100 R30=00000000815B5F38
    fh1-switch  0000007101023F38  Original 00000000815B5F38

so the guest branched to address 4 while holding a host pointer (0x87501100 is in
Eden's own image) in r1, and its return addresses point into the main image.

This script resolves those image addresses to guest function names using the
dispatch blob, which is a flat array of u32 pairs, so the record layout does not
have to be known: collect every u32 that looks like a main-image address, sort, and
a function's extent is the gap to the next entry.
"""
import struct
import sys
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin")
LOG = Path(sys.argv[1]) if len(sys.argv) > 1 else None

# Everything the backtrace named, plus the neighbours worth naming.
WANTED = [
    0x815B5F38, 0x815B6100, 0x8154B834, 0x8154EB98, 0x1023F38, 0x1024128,
    0x0FB9834, 0x0FBCB98, 0x31A9F83, 0x87501100, 0x00000004,
]

if LOG and LOG.exists():
    txt = LOG.read_text(encoding="utf-8", errors="replace")
    extra = []
    for line in txt.splitlines():
        if "R" in line and "=" in line and line.count("=") >= 8:
            for tok in line.split():
                if tok.startswith("R") and "=" in tok:
                    try:
                        extra.append(int(tok.split("=", 1)[1], 16))
                    except ValueError:
                        pass
    WANTED += extra
    print("addresses harvested from the backtrace: %d" % len(extra))

data = BLOB.read_bytes()
seen = set()
for off in range(4):
    buf = data[off:]
    n = len(buf) & ~3
    for (v,) in struct.iter_unpack("<I", buf[:n]):
        if 0x80000000 <= v <= 0x84000000:
            seen.add(v)
addrs = sorted(seen)
nxt = {a: (addrs[i + 1] if i + 1 < len(addrs) else None) for i, a in enumerate(addrs)}

# positive control: the main image's declared entry, seen in every run log
ctl = 0x82A6FBC0
print("blob: %d B, %d distinct main-image addresses" % (len(data), len(addrs)))
print("positive control 0x82A6FBC0 in blob: %s" % (ctl in seen))
if ctl not in seen:
    print("  control MISSING -- resolution below is meaningless")
    sys.exit(1)
print()

resolved = {}
for w in sorted(set(WANTED)):
    hit = None
    for a in addrs:
        n = nxt[a]
        if a <= w and (n is None or w < n):
            hit = (a, n)
            break
    if hit:
        a, n = hit
        size = (n - a) if n else None
        resolved[w] = (a, size)
        print("  %08X -> function at %08X  size=%s" % (w, a, ("0x%X" % size) if size else "?"))
    else:
        print("  %08X -> no mapping in the blob" % w)

# Which resolved function contains the most named addresses?  That is the frame the
# guest was executing in, not the one it merely had on the stack.
if resolved:
    print()
    byfn = {}
    for w, (a, s) in resolved.items():
        byfn.setdefault(a, []).append(w)
    for a, ws in sorted(byfn.items(), key=lambda kv: -len(kv[1])):
        s = nxt[a]
        print("  frame %08X (size %s) holds %d of the named addresses: %s"
              % (a, ("0x%X" % (s - a)) if s else "?", len(ws),
                 ", ".join("%08X" % w for w in sorted(ws))))
