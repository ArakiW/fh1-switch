import re, sys
from pathlib import Path
RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-033429")
BASE = 0x100000000

views, backed, addrs = [], [], set()
for f in sorted(RUN.glob("*.log")):
    for ln in f.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"MMAN view\[(\d+)\]\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+).*NOT backed", ln)
        if m: views.append((int(m.group(1)), int(m.group(2),16)-BASE, int(m.group(3),16)))
        m = re.search(r"MMAN (?:place|place-INSIDE)\s+addr=0x([0-9A-Fa-f]+)\s+want=0x([0-9A-Fa-f]+)\s+got=0x([0-9A-Fa-f]+)", ln)
        if m:
            a, w, g = int(m.group(1),16), int(m.group(2),16), int(m.group(3),16)
            if g: backed.append((a, a+g))
for ln in (RUN/"fh1_call_census.log").read_text(encoding="utf-8", errors="replace").splitlines():
    m = re.match(r"\s*STR\[\d+\]\s+([0-9A-Fa-f]{8}):", ln)
    if m: addrs.add(int(m.group(1),16))

# guest-VA backed ranges only: the host also places at host addresses >= 4 GiB and
# those are not comparable to a guest VA, so they are excluded rather than coerced.
guest_backed = [(a, b) for a, b in backed if a < 0x400000000]
print("=== backed ranges: all vs guest-VA-comparable ===")
print("  all place/place-INSIDE with got>0 : %d" % len(backed))
print("  with addr < 4 GiB (comparable)   : %d" % len(guest_backed))
if guest_backed:
    print("  guest-VA backed span             : %08X .. %08X" % (min(a for a,_ in guest_backed), max(b for _,b in guest_backed)))
print()

def view_of(a):
    for i, lo, want in views:
        if lo <= a < lo+want: return i
    return None

def backed_hit(a):
    for lo, hi in guest_backed:
        if lo <= a < hi: return (lo, hi)
    return None

hit = [a for a in sorted(addrs) if backed_hit(a)]
miss = [a for a in sorted(addrs) if not backed_hit(a)]
print("=== of the %d addresses the parser was fed ===" % len(addrs))
print("  INSIDE a guest-VA backed range    : %d" % len(hit))
print("  NOT backed                        : %d" % len(miss))
print()
from collections import Counter
print("  view distribution, backed?:")
c = Counter((view_of(a), bool(backed_hit(a))) for a in addrs)
for (v, ok), n in sorted(c.items(), key=lambda kv: -kv[1]):
    print("    view[%s] backed=%-5s : %d" % (v, ok, n))
print()
if miss:
    lo = min(miss); hi = max(miss)
    print("  unbacked addresses span %08X .. %08X" % (lo, hi))
    print("  (all in the guest's virtual heap, which this port records but never backs)")