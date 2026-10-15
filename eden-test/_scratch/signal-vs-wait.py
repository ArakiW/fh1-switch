#!/usr/bin/env python3
"""Does the set of signalled objects intersect the set of objects waited on forever?

If not, the signaller and the waiters are working on disjoint objects, which is
a much more specific statement than "a wait never returns".
"""
import re
import os
import sys
import collections

RUN = sys.argv[1] if len(sys.argv) > 1 else r"E:\AI\FH1_SWITCH\eden-test\runs\lastwin-20261007-20261007-123225"
TRACE = os.path.join(RUN, "fh1_trace.log")

stall_re = re.compile(r"stall: guest thread (\d+) still waiting after \d+s on handle (F800[0-9A-Fa-f]+) type (\d+)")
set_re = re.compile(r"KeSetEvent: origin=(\S+) hostptr=(0x[0-9A-Fa-f]+)")
wait_re = re.compile(r"WAIT in\s+obj=(\w+) handle=(F800[0-9A-Fa-f]+)")
blink_re = re.compile(r"XOBJ POST host=(0x[0-9A-Fa-f]+).*?blink=(F800[0-9A-Fa-f]+)")

stalled = {}          # handle -> (thread, type)
waited = {}           # handle -> obj host pointer
signalled = {}        # hostptr -> origin
obj2handle = {}       # guest/dispatch addr -> handle

with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = stall_re.search(line)
        if m:
            stalled[m.group(2).upper()] = (int(m.group(1)), int(m.group(3)))
        m = set_re.search(line)
        if m:
            signalled[m.group(2)] = m.group(1)
        m = wait_re.search(line)
        if m:
            waited[m.group(2).upper()] = m.group(1)
        m = blink_re.search(line)
        if m:
            obj2handle[m.group(1)] = m.group(2).upper()

print("=" * 72)
print("WAITED ON FOREVER (stall detector):  %d" % len(stalled))
for h, (t, ty) in sorted(stalled.items()):
    print("   %s  thread=%d type=%-2d  host-obj=%s" % (h, t, ty, waited.get(h, "(no WAIT line)")))
print()
print("SIGNALLED (KeSetEvent):              %d" % len(signalled))
for o, org in sorted(signalled.items()):
    print("   %-12s origin=%-13s handle=%s" % (o, org, obj2handle.get(o, "(no XOBJ POST)")))
print()

# Map each signalled object to its handle and test membership in the stalled set.
signalled_handles = {obj2handle[o] for o in signalled if o in obj2handle}
print("=" * 72)
print("signalled objects that resolved to a handle: %d" % len(signalled_handles))
inter = sorted(signalled_handles & set(stalled))
print("INTERSECTION (signalled AND waited-forever): %s"
      % (" ".join(inter) if inter else "EMPTY -- the two sets are disjoint"))
print()
print("interpretation guide:")
print("  EMPTY       -> the signaller and the waiters never touch the same object;")
print("                 either the signal path is dead, or the guest waits on the")
print("                 wrong handle.  Needs the four-tuple experiment.")
print("  NON-EMPTY   -> at least some waits should have been satisfied; the bug is")
print("                 in the wake path (host event vs guest-visible state).")
