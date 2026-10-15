#!/usr/bin/env python3
"""How much of the guest address space the parser's inputs actually needed, and how
much of it is backed?

mman_switch.cpp:172 documents the design: the nine memory views are RECORDED, not
backed, so an unbacked range "reads as zero instead of corrupting the heap".  The
STRPROBE run then showed the guest feeding the string parser 30 distinct addresses,
every one of them reading as zero with state=0.

The number that decides whether this is worth changing is not "how big are the views"
but "are the addresses the guest actually used inside the backed set".  This computes
it from the run's own log:

  1. the nine recorded-but-not-backed views, from the `view[N] ... NOT backed` lines;
  2. every range the host DID back, from `place` / `place-INSIDE` lines;
  3. for each of the 30 STR addresses, which view it falls in and whether it is
     inside any backed range.

All arithmetic in Python: PowerShell overflowed on these host addresses (>4 GiB) and
threw one exception per line.
"""
import re
import sys
from pathlib import Path

RUN = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-033429")
BASE = 0x100000000  # the guest-VA base the views are recorded against

# ---- 1. the recorded-but-unbacked views -----------------------------------
views = []
for f in sorted(RUN.glob("*.log")):
    for ln in f.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"MMAN view\[(\d+)\]\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+)"
                      r".*NOT backed", ln)
        if m:
            views.append((int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)))
if not views:
    print("FAIL: no 'view[N] ... NOT backed' lines in %s" % RUN)
    print("      Without them the guest-VA ranges are unknown and nothing below is")
    print("      computable. That is a claim about the log, not about the run.")
    raise SystemExit(1)
views.sort()
print("=== the recorded-but-unbacked views (from the run's own log) ===")
for i, addr, want in views:
    guest_lo, guest_hi = addr - BASE, addr - BASE + want
    print("  view[%d] guest %08X..%08X  (%d MiB)"
          % (i, guest_lo, guest_hi, want // 1048576))
print("  total unbacked guest span: %.2f GiB" % (sum(w for _, _, w in views) / (1 << 30)))
print()

# ---- 2. the ranges the host DID back ---------------------------------------
backed = []
for f in sorted(RUN.glob("*.log")):
    for ln in f.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"MMAN (place|place-INSIDE)\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+)"
                      r"\s+got=0x([0-9A-Fa-f]+)", ln)
        if not m:
            continue
        addr, want, got = int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16)
        if got == 0:
            continue
        # addr here is a HOST address on this target; the guest VA is what the views
        # were recorded against, so the backed set is only comparable if addr is a
        # guest VA.  Report both readings rather than guessing which one it is.
        backed.append((m.group(1), addr, want, got))
guest_mapped = [(a, a + g) for k, a, w, g in backed if BASE <= a < BASE + 0x80000000]
host_only = [(a, a + g) for k, a, w, g in backed if not (BASE <= a < BASE + 0x80000000)]
print("=== ranges the host backed ===")
print("  place / place-INSIDE lines with got>0 : %d" % len(backed))
print("  of those, addr looks like a GUEST VA   : %d" % len(guest_mapped))
print("  of those, addr looks like a HOST addr  : %d" % len(host_only))
if guest_mapped:
    lo = min(a for a, _ in guest_mapped)
    hi = max(b for _, b in guest_mapped)
    tot = sum(b - a for a, b in guest_mapped)
    print("  guest-VA backed coverage: %08X..%08X  (%.2f MiB in %d ranges)"
          % (lo, hi, tot / 1048576.0, len(guest_mapped)))
print()

# ---- 3. the 30 addresses, against the views -------------------------------
cc = RUN / "fh1_call_census.log"
if not cc.exists():
    print("FAIL: no census log in %s" % RUN)
    raise SystemExit(1)
addrs = set()
for ln in cc.read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"\s*STR\[\d+\]\s+([0-9A-Fa-f]{8}):", ln)
    if m:
        addrs.add(int(m.group(1), 16))
print("=== the addresses the parser was fed ===")
print("  distinct: %d" % len(addrs))
if not addrs:
    raise SystemExit("no STR rows parsed -- the log format changed; re-read it")

inview = unbacked = outside = 0
detail = []
for a in sorted(addrs):
    v = next(((i, lo, hi) for i, hi, lo in
              ((i, a0 - BASE + want, a0 - BASE) for i, a0, want in views)
              if lo <= a < hi), None)
    if v is None:
        outside += 1
        detail.append((a, "outside all nine views", None))
        continue
    inview += 1
    detail.append((a, "view[%d]" % v[0], None))

print("  inside one of the nine recorded views : %d" % inview)
print("  outside every view                   : %d" % outside)
print()
print("  per address:")
for a, tag, _ in detail:
    print("    %08X  %s" % (a, tag))
print()

# Can I say how much would have to be backed?  The union of the views the guest
# actually touched, at their full size, is the worst case; the pages it actually
# hit is unknowable from this log and is NOT guessed here.
touched = [v[0] for v in
           ((i, a0 - BASE + want, a0 - BASE) for i, a0, want in views)]
used = sorted({tag.split("[")[1].rstrip("]") for _, tag, _ in detail if tag.startswith("view")})
print("=== how many distinct views the guest touched, and what that would cost ===")
used_i = sorted({int(u) for u in used})
cost = 0
for i in used_i:
    want = dict((j, w) for j, _, w in views)[i]
    cost += want
    lo, hi = want[0] if False else 0, 0
for i in used_i:
    want = [w for j, _, w in views if j == i][0]
    a0 = [aa for j, aa, _ in views if j == i][0]
    print("  view[%d] %08X..%08X  %d MiB" % (i, a0 - BASE, a0 - BASE + want, want // 1048576))
print("  backing every view the guest touched, in full: %.2f GiB"
      % (sum([w for j, _, w in views if j in used_i]) / (1 << 30)))
print("  budget in the run's log: 0x3A000000 = %d MiB" % (0x3A000000 // 1048576))
