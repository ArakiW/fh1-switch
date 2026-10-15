#!/usr/bin/env python3
"""What kind of object are the three guest=0 ones, versus the four with guest addresses?

The handle census prints kind= and host= at insert time.  Comparing the two groups
on the same fields is cheaper than a new probe.
"""
import re
import os
import sys

RUN = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304"
CENSUS = os.path.join(RUN, "fh1_handle_census.log")
TRACE = os.path.join(RUN, "fh1_trace.log")

alloc_re = re.compile(
    r"ALLOC seq=(\d+) handle=(F800[0-9A-Fa-f]+) slot=(\d+)\s+kind=(\S+)\s+"
    r"host=([0-9A-Fa-f]+) guest=([0-9A-Fa-f]+)")
wait_re = re.compile(r"WAIT in\s+obj=(\w+) handle=(F800[0-9A-Fa-f]+) guest=([0-9A-Fa-f]+)")

census = {}
with open(CENSUS, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = alloc_re.search(line)
        if m:
            census[m.group(2).upper()] = dict(seq=int(m.group(1)), slot=int(m.group(3)),
                                               kind=m.group(4), host=m.group(5).upper(),
                                               guest0=m.group(6))
wait = {}
with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = wait_re.search(line)
        if m:
            wait[m.group(2).upper()] = dict(obj=m.group(1), guest=m.group(3))

print("%-10s %-5s %-8s %-12s %-10s %-10s" %
      ("handle", "seq", "slot", "kind", "census.ho", "wait.guest"))
print("-" * 62)
for h in sorted(wait):
    c = census.get(h, {})
    w = wait[h]
    print("%-10s %-5s %-8s %-12s %-10s %-10s" %
          (h, c.get("seq", "?"), c.get("slot", "?"), c.get("kind", "?"),
           c.get("host", "?")[:8], w["guest"]))