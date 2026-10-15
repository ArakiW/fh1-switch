#!/usr/bin/env python3
"""Entering critical sections that were never initialised.

Two counters from the same run's census, combined into one number:

    RtlEnterCriticalSection                  E
    RtlLeaveCriticalSection                 L
    RtlInitializeCriticalSectionAndSpinCount I1
    RtlInitializeCriticalSection            I2

E - L is how many sections the guest is HOLDING right now.
I = I1 + I2 is how many it ever initialised.
E - I is therefore how many enters hit a record whose critical section was never set up --
which on Xbox 360 is the guest reaching into an array element it has not prepared.

sub_82410630 (the main thread's hot function) indexes a table by
    (16-bit value) * 40 + base + 4
and takes the critical section at that address, so each table record carries one.  The
table is 65,536 records wide, which is what makes E-I interpretable: if E is a small
fraction of 65,536 the guest walked part of the table; if E is a large fraction, it is
walking essentially all of it.

Positive control: the log must yield at least one non-zero Rtl counter, and E must be
greater than L (the guest is mid-section when sampled).  Otherwise the arithmetic below
is describing nothing.
"""
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_imports.log")
txt = F.read_text(encoding="utf-8", errors="replace")

# TOTAL lines are cumulative and reprinted every heartbeat: take the max per name.
best = {}
for m in re.finditer(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$", txt, re.M):
    n, name = int(m.group(1)), m.group(2)
    if name not in best or n > best[name]:
        best[name] = n

E = best.get("__imp__RtlEnterCriticalSection", 0)
L = best.get("__imp__RtlLeaveCriticalSection", 0)
I1 = best.get("__imp__RtlInitializeCriticalSectionAndSpinCount", 0)
I2 = best.get("__imp__RtlInitializeCriticalSection", 0)
I = I1 + I2

print("=== %s ===" % F.parent.name)
print("  RtlEnterCriticalSection               %d" % E)
print("  RtlLeaveCriticalSection              %d" % L)
print("  RtlInitializeCriticalSectionAndSpin  %d" % I1)
print("  RtlInitializeCriticalSection         %d" % I2)
print()
if E == 0:
    print("  CONTROL FAILED: RtlEnterCriticalSection is 0 -- either the census is broken or")
    print("  the guest really never touches a critical section.  Everything below is void.")
    raise SystemExit(1)
if E <= L:
    print("  CONTROL FAILED: E(%d) <= L(%d); the guest is not mid-section at the end, so the")
    print("  'held right now' reading is not usable from this run." % (E, L))
    print("  CONTROL OK (E > L)\n")
else:
    print("  CONTROL OK\n")

print("  holds right now (E - L)          %d" % (E - L))
print("  ever initialised (I1 + I2)       %d" % I)
print("  enters on NEVER-initialised      %d  (%.1f%% of all enters)"
      % (E - I, 100.0 * (E - I) / E))
print()
TABLE = 65536
print("  the table sub_82410630 walks is 65,536 records (index * 40 + base + 4):")
print("      enters as a share of the table      %.2f%%" % (100.0 * E / TABLE))
print("      initialised as a share of the table %.2f%%" % (100.0 * I / TABLE))
print()
print("  --- context, the other sync/memory exports, same run ---")
for k in ("ExCreateThread", "NtCreateSemaphore", "NtCreateEvent", "NtWaitForSingleObjectEx",
          "NtAllocateVirtualMemory", "KeSetEvent", "KeReleaseSemaphore",
          "RtlEnterCriticalSection", "RtlLeaveCriticalSection"):
    n = best.get("__imp__" + k, 0)
    print("      %-30s %d" % (k, n))
