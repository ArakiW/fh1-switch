#!/usr/bin/env python3
"""Name the wait-for deadlock: the three blocked threads and what they are waiting on.

The 600 s run froze three threads in a perfect 3-cycle, all at the same lr:

    F80003FC  lr=82465EF8  r30=00000000  r31=F80003F8
    F8000374  lr=82465EF8  r30=00000000  r31=F8000370
    F8000014  lr=82465EF8  r30=00000000  r31=F80003C4

so 82465EF8 is the wait primitive and the three r31 values are the handles.  The
JOB-QUEUE at 0x83316590 has a drainer event at 0x833165A0 that reads 0 on every pass,
and sub_82A74820 is documented in the project's own waiter log as enqueuing and then
calling KeSetEvent(r31+16, 1, 0) -- so the event that should wake the drainer is not
being observed as set.

Resolution caveat, stated because it has already burned this project: the dispatch
blob carries about one main-image address per 55 bytes, so a "size" here is an upper
bound and a nearest-symbol-below attribution is not reliable.  What IS reliable is
whether the offset lands inside the named function's extent at all, so that is
printed explicitly for every address.
"""
import struct
import sys
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin")

BLOCKED = [("F80003FC", 0x82465EF8, 0x82C010E4, 0x82C07088, 0x82A7C8E0, 0x82C07068, 0x82A7D44C),
           ("F8000374", 0x82465EF8, 0x82C010E4, 0x82C07088, 0x82A7C8E0, 0x82C07068, 0x82A7D44C),
           ("F8000014", 0x82465EF8, 0x823E91D4, 0x8255AEE4, 0x82A7C7F0, 0x8255EB74, 0x82A6FD50)]
EXTRA = [("JOB-QUEUE drainer event", 0x833165A0), ("JOB-QUEUE head", 0x83316590)]

data = BLOB.read_bytes()
addrs = set()
for off in range(4):
    buf = data[off:]
    n = len(buf) & ~3
    for (v,) in struct.iter_unpack("<I", buf[:n]):
        if 0x82000000 <= v <= 0x83620000:
            addrs.add(v)
a = sorted(addrs)
nxt = {x: (a[i + 1] if i + 1 < len(a) else None) for i, x in enumerate(a)}
print("dispatch blob: %d main-image addresses, one per %.0f bytes" % (len(a), 0x1620000 / len(a)))
ctl = 0x82A6FBC0
print("positive control 0x82A6FBC0 present: %s" % (ctl in addrs))
print()


def show(label, v):
    hit = None
    for base in a:
        if base > v:
            break
        n = nxt[base]
        if base <= v and (n is None or v < n):
            hit = (base, n)
            break
    if not hit:
        print("  %-22s %08X  -> no mapping" % (label, v))
        return None
    base, n = hit
    size = (n - base) if n else None
    inside = "INSIDE" if size is not None and (v - base) < size else "PAST-END (attribution unsafe)"
    print("  %-22s %08X  -> fn @%08X +0x%-5X size<=%-8s %s"
          % (label, v, base, v - base, ("0x%X" % size) if size else "?", inside))
    return base


for h, lr, *stack in BLOCKED:
    print("thread %s   lr=%08X  r30=0" % (h, lr))
    show("  lr (wait site)", lr)
    for k, s in enumerate(stack):
        show("  stack[%d]" % k, s)
    print()

for label, v in EXTRA:
    show(label, v)
