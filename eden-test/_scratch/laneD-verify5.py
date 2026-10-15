#!/usr/bin/env python3
"""Lane D part 5: torn-snapshot hypothesis + TryEnter asymmetry + script audit facts."""
import re
from pathlib import Path

RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304")
SRC = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
           r"\src\kernel\xboxkrnl\xboxkrnl_rtl.cpp")
CENSUS = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_switch_main_extdata.cpp")

print("=" * 70)
print("K. READ ORDER inside each TOTAL snapshot (tearing test)")
print("=" * 70)
lines = (RUN / "fh1_imports.log").read_text(encoding="utf-8", errors="replace").splitlines()
pat = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")
i_e = i_l = None
order = []
for i, l in enumerate(lines, 1):
    m = pat.match(l)
    if not m:
        continue
    nm = m.group(2)
    if nm == "__imp__RtlEnterCriticalSection" and i_e is None:
        i_e = i
        order.append((i, nm))
    elif nm == "__imp__RtlLeaveCriticalSection" and i_l is None and i_e is not None:
        i_l = i
        order.append((i, nm))
    if i_l is not None:
        break
print("  first snapshot registration/read order:")
for i, nm in order:
    print("    line %d  %s" % (i, nm))
print("  Enter is read BEFORE Leave:", i_e < i_l)
print("  -> a balanced Enter+Leave pair landing between the two reads")
print("     shows up as diff = -1 (or -2 for two pairs).")

print()
print("=" * 70)
print("L. dump_import_totals is a NON-ATOMIC loop (proof)")
print("=" * 70)
cl = CENSUS.read_text(encoding="utf-8", errors="replace").splitlines()
print("  bytes:", CENSUS.stat().st_size, "lines:", len(cl))
for i in range(1690, 1710):
    if i < len(cl):
        print("%6d: %s" % (i + 1, cl[i].rstrip()[:150]))
print()
print("  heartbeat call site:")
for i, l in enumerate(cl, 1):
    if "dump_import_totals" in l:
        print("%6d: %s" % (i, l.rstrip()[:150]))
print()
print("  note_import (the ++ site):")
for i in range(1648, 1672):
    if i < len(cl):
        print("%6d: %s" % (i + 1, cl[i].rstrip()[:150]))

print()
print("=" * 70)
print("M. RtlTryEnterCriticalSection does NOT touch g_cs_enter")
print("=" * 70)
sl = SRC.read_text(encoding="utf-8", errors="replace").splitlines()
enter_fn = sl[556:596]
try_fn = sl[597:621]
leave_fn = sl[622:656]
for label, body in (("RtlEnterCriticalSection_entry", enter_fn),
                    ("RtlTryEnterCriticalSection_entry", try_fn),
                    ("RtlLeaveCriticalSection_entry", leave_fn)):
    hits = [i for i, l in enumerate(body, 1) if "g_cs_enter" in l]
    print("  %-36s g_cs_enter refs: %d" % (label, len(hits)))
print()
print("  -> g_cs_enter counts ONLY RtlEnterCriticalSection.")
print("  -> g_cs_enter is the DENOMINATOR/NUMERATOR used by critsec-ratio? no:")
print("     critsec-ratio.py reads the LOG's TOTAL lines (__imp__ counters), not g_cs_enter.")
print()
print("  but the CS SAMPLE 'enter=' field IS g_cs_enter, so it under-counts")
print("  TryEnter acquires (1 in this run) -- a 1-in-36674 discrepancy.")
print()
print("  every g_cs_* counter and its increment site:")
for i, l in enumerate(sl, 1):
    if re.search(r"g_cs_\w+\.fetch_add", l):
        print("%6d: %s" % (i, l.rstrip()[:150]))
