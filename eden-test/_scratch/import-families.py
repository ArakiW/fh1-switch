#!/usr/bin/env python3
"""What did the guest actually ask the kernel for?  Especially: any graphics at all.

The memory line of inquiry is closed (102 -> 10, and the wild-pointer storm correlates with
the guest getting FURTHER, so it is a late symptom).  The strategic question is now whether
the guest ever reaches graphics at all.  This reads the existing import census -- no build,
no run -- and answers it.

Positive control: the file must contain a `TOTAL` section and at least one non-zero count.
An all-zero census would mean the log is broken, not that the guest called nothing.
"""
import re
from collections import Counter, defaultdict
from pathlib import Path

F = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\pre192-20261005-180020\fh1_imports.log")
txt = F.read_text(encoding="utf-8", errors="replace")

RE_TOTAL = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$", re.M)
RE_IMP = re.compile(r"^\s*IMP\s+(\S+)\s*$", re.M)
RE_HDR = re.compile(r"^IMPORTS total=(\d+) tail", re.M)

totals = {m.group(2): int(m.group(1)) for m in RE_TOTAL.finditer(txt)}
imps = Counter(m.group(1) for m in RE_IMP.finditer(txt))
hdrs = RE_HDR.findall(txt)

print("=== import census, %s ===" % F.parent.name)
print("  distinct exports with a TOTAL: %d" % len(totals))
print("  IMP lines (per-heartbeat tails): %d" % sum(imps.values()))
print("  import headers seen: %s" % ", ".join(hdrs[-3:]) if hdrs else "  (no headers!)")
if not totals:
    print("  CONTROL FAILED: no TOTAL section")
    raise SystemExit(1)
if sum(totals.values()) == 0:
    print("  CONTROL FAILED: every TOTAL is zero -- the census is broken, not silent")
    raise SystemExit(1)
print("  CONTROL OK: %d calls recorded across %d exports" % (sum(totals.values()), len(totals)))
print()

# Families that decide whether graphics was ever entered.
FAMILIES = {
    "graphics/XGPU": ("xenos", "xgpu", "gpu", "d3d", "d3ddevice", "draw", "texture",
                      "rendertarget", "vertex", "indexbuffer", "shader", "pixel",
                      "blendstate", "depthstencil", "viewport", "clear", "present",
                      "flip", "swapchain", "backbuffer", "framebuffer"),
    "thread/sync":   ("thread", "event", "semaphore", "mutex", "wait", "signal",
                      "suspend", "resume", "priority", "affinity", "apc"),
    "memory":        ("virtualmemory", "physicalmemory", "memory", "alloc", "free",
                      "protect", "query", "cache", "tlb"),
    "object/handle": ("object", "handle", "reference", "dereference", "duplicate",
                      "symbolic", "openby"),
    "io/file":       ("file", "device", "directory", "read", "write", "ioctl",
                      "asynchnc", "fscontrol"),
}
buckets = defaultdict(list)
for name, n in sorted(totals.items(), key=lambda kv: -kv[1]):
    low = name.lower()
    placed = False
    for fam, keys in FAMILIES.items():
        if any(k in low for k in keys):
            buckets[fam].append((n, name))
            placed = True
            break
    if not placed:
        buckets["other"].append((n, name))

for fam in ["graphics/XGPU", "thread/sync", "memory", "object/handle", "io/file", "other"]:
    items = buckets.get(fam, [])
    print("--- %s : %d exports, %d calls ---" % (fam, len(items), sum(n for n, _ in items)))
    for n, name in items[:14]:
        print("      %8d  %s" % (n, name))
    if len(items) > 14:
        print("      ... %d more" % (len(items) - 14))
    print()

print("=== THE QUESTION ===")
gfx = buckets.get("graphics/XGPU", [])
gfx_calls = sum(n for n, _ in gfx)
print("  graphics-family exports called: %d, total calls: %d" % (len(gfx), gfx_calls))
if gfx_calls == 0:
    print("  => the guest NEVER entered graphics.  Nothing downstream of it can be the")
    print("     wall; the guest is stopping upstream of the first draw.")
else:
    print("  => the guest DID enter graphics.  The wall is at or after that point, and the")
    print("     per-export counts below say how far it got.")
