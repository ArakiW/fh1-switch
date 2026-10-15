#!/usr/bin/env python3
"""Lane D part 2: the unaccounted enter gap, and the owner-field tautology."""
import re
from pathlib import Path

RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304")
OLD = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\lastwin-20261007-20261007-123225")

STRIDE = 4096
KMAX = 12
SRC = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
           r"\src\kernel\xboxkrnl\xboxkrnl_rtl.cpp")


def samples(log):
    rows = []
    for l in log.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"CS SAMPLE n=(\d+) cs=([0-9A-F]+) owner=([0-9A-F]+) "
                     r"me=([0-9A-F]+) enter=(\d+) reentrant=(\d+) "
                     r"tryfail=(\d+) blocked=(\d+) leave_unheld=(\d+)", l)
        if m:
            rows.append(dict(n=int(m.group(1)), cs=m.group(2), owner=m.group(3),
                             me=m.group(4), enter=int(m.group(5)),
                             reent=int(m.group(6)), tryf=int(m.group(7)),
                             blocked=int(m.group(8)), lu=int(m.group(9))))
    return rows


print("=" * 70)
print("D. the enter gap: last SAMPLE vs frozen TOTAL")
print("=" * 70)
for run in (RUN, OLD):
    rows = samples(run / "fh1_critsec.log")
    pat = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")
    txt = (run / "fh1_imports.log").read_text(encoding="utf-8", errors="replace")
    mx = 0
    for l in txt.splitlines():
        m = pat.match(l)
        if m and m.group(2) == "__imp__RtlEnterCriticalSection":
            mx = max(mx, int(m.group(1)))
    print()
    print(run.name)
    print("  CS SAMPLE lines        :", len(rows))
    if rows:
        print("  last SAMPLE enter=     :", rows[-1]["enter"])
        print("  frozen TOTAL Enter     :", mx)
        gap = mx - rows[-1]["enter"]
        print("  UNACCOUNTED enters     :", gap)
        nxt = ((rows[-1]["enter"] + 1) // STRIDE + 1) * STRIDE
        print("  next expected sample at: enter=%d  (printed as %d)" % (nxt, nxt - 1))
        print("  -> sample missing      :", nxt <= mx)
    print("  final counters         : reentrant=%d tryfail=%d blocked=%d leave_unheld=%d"
          % (rows[-1]["reent"], rows[-1]["tryf"], rows[-1]["blocked"], rows[-1]["lu"])
          if rows else "  (no samples)")
    print("  distinct cs= sampled   :", sorted(set(r["cs"] for r in rows)))
    print("  distinct me= sampled   :", sorted(set(r["me"] for r in rows)))
    print("  distinct owner= sampled:", sorted(set(r["owner"] for r in rows)))

print()
print("=" * 70)
print("E. OWNER FIELD -- where is it read? (authoritative source)")
print("=" * 70)
lines = SRC.read_text(encoding="utf-8", errors="replace").splitlines()
print("source:", SRC)
print("bytes :", SRC.stat().st_size, " lines:", len(lines))
print("POSITIVE CONTROL 'CS SAMPLE' in this file:",
      "CS SAMPLE" in SRC.read_text(encoding="utf-8", errors="replace"))
print()
print("--- 556..596 (RtlEnterCriticalSection_entry) ---")
for i in range(556, 596):
    print("%5d: %s" % (i + 1, lines[i].rstrip()[:150]))
print()
print("--- 623..656 (RtlLeaveCriticalSection_entry) ---")
for i in range(622, 656):
    print("%5d: %s" % (i + 1, lines[i].rstrip()[:150]))
print()
print("--- every write of state.owner ---")
for i, l in enumerate(lines, 1):
    if re.search(r"state\.owner\s*=", l) or re.search(r"state\.owner(?!=)", l) and "==" in l:
        print("%5d: %s" % (i, l.rstrip()[:150]))
