"""Is F80003C4 the SAME kernel object as F8000404?

The architect's objection to the root cause: "the main thread never wakes" only holds
if the two handles are DIFFERENT kernel objects. If the host handle factory handed out
two handles for one object, "the release goes to the wrong semaphore" is a FALSE root
cause and the real bug is in the handle factory. That must be falsified before acting.

Falsifier: compare the host object addresses recorded at allocation. Two handles on the
same object share a host pointer; two distinct objects do not.

Note on a confound this script deliberately avoids: at AddHandle time XObject::XObject
has not yet allocated the guest-side body, so many lines carry host=0000000000000000.
Grouping by host with those included manufactures collisions that are not real, so
zero hosts are excluded BEFORE grouping and counted separately.
"""
import re
import sys

LOG = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw61-01-20261018-162505/fh1_handle_census.log"

pat = re.compile(r"ALLOC seq=(\d+) handle=(\w+) slot=(\d+)\s+kind=(\w+)\(\d+\)\s+host=(\S+)\s+guest=(\S+)")
rows = []
for line in open(LOG, "r", encoding="latin-1", errors="replace"):
    m = pat.search(line)
    if m:
        rows.append((int(m.group(1)), m.group(2), int(m.group(3)), m.group(4),
                     m.group(5), m.group(6)))

print("parsed %d ALLOC lines" % len(rows))
real = [r for r in rows if r[4] != "0000000000000000"]
print("with a NON-ZERO host: %d      with host==0 (body not yet allocated): %d"
      % (len(real), len(rows) - len(real)))

print("\n=== THE TWO IN QUESTION ===")
for r in rows:
    if r[1] in ("F80003C4", "F8000404"):
        print("  seq=%-4d %s slot=%-4d %s host=%s guest=%s" % (r[0], r[1], r[2], r[3], r[4], r[5]))
h = {r[1]: r[4] for r in rows if r[1] in ("F80003C4", "F8000404")}
if len(h) == 2:
    a, b = h["F80003C4"], h["F8000404"]
    print("\n  F80003C4 host = %s" % a)
    print("  F8000404 host = %s" % b)
    if a == b:
        print("  *** SAME HOST OBJECT -> the architect's objection STANDS, my root cause is FALSE")
    elif a != "0000000000000000" and b != "0000000000000000":
        print("  ==> DIFFERENT kernel objects. The objection is FALSIFIED and the root cause holds:")
        print("      the main thread waits on one semaphore while the release path targets another.")
    else:
        print("  *** one of them has host=0 at allocation -- NOT falsifiable from this log")

print("\n=== any REAL host shared by two handles? (zero hosts excluded) ===")
byhost = {}
for r in real:
    byhost.setdefault(r[4], []).append((r[1], r[3]))
shared = 0
for host, who in sorted(byhost.items()):
    names = sorted({n for n, _ in who})
    if len(names) > 1:
        shared += 1
        print("  host=%s  ->  %s" % (host, ", ".join(names)))
if not shared:
    print("  none: every non-zero host belongs to exactly one handle")
