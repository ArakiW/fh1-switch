#!/usr/bin/env python3
"""Cross-check the two probes that both report a guest address for the same handle.

object_table.cpp:165 (handle census, at INSERT time) and
xobject.cpp:399    (WAIT in, at WAIT time) both print object->guest_object().
If they disagree for the same handle, one of them reads it at a different moment --
and "guest=0" would be an artifact of WHEN, not a property of the object.
"""
import re
import os
import sys

RUN = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304"
CENSUS = os.path.join(RUN, "fh1_handle_census.log")
TRACE = os.path.join(RUN, "fh1_trace.log")

alloc_re = re.compile(r"ALLOC seq=(\d+) handle=(F800[0-9A-Fa-f]+).*?guest=([0-9A-Fa-f]+)")
wait_re = re.compile(r"WAIT in\s+obj=(\w+) handle=(F800[0-9A-Fa-f]+) guest=([0-9A-Fa-f]+)")

census = {}
with open(CENSUS, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = alloc_re.search(line)
        if m:
            census[m.group(2).upper()] = (int(m.group(1)), m.group(3))

wait = {}
with open(TRACE, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = wait_re.search(line)
        if m:
            wait[m.group(2).upper()] = (m.group(1), m.group(3))

print("census ALLOC lines parsed : %d" % len(census))
print("trace  WAIT in lines      : %d" % len(wait))
print()
print("%-10s %-10s %-10s %s" % ("handle", "census@ins", "wait@wait", "verdict"))
print("-" * 58)
common = sorted(set(census) & set(wait))
agree = dis = 0
for h in common:
    c = census[h][1]
    w = wait[h][1]
    same = (c.upper() == w.upper())
    agree += same
    dis += (not same)
    print("%-10s %-10s %-10s %s" % (h, c, w, "same" if same else "DIFFERENT"))
print()
print("compared %d handles: %d same, %d different" % (len(common), agree, dis))
print()
if dis:
    print("=> The census and the wait trace DISAGREE for some handles.")
    print("   guest=0 at insert time therefore says nothing about guest=0 at wait time.")
    print("   Only the WAIT-time value (the trace column) is the meaningful one.")
else:
    print("=> The two probes agree on every shared handle.")