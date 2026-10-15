#!/usr/bin/env python3
"""Final per-export call counts, grouped by family.  Run against a run dir's imports log.

The TOTAL lines are cumulative and reprinted on every heartbeat, so the value to use is
the MAXIMUM per name, not the last line and not the first.  An earlier attempt sorted by
the wrong split field and printed the same 18,892 for every line; another inlined the
regex in PowerShell and lost the $ anchor, returning 0 distinct exports for a log that
clearly has them.  Both are why this is a file.
"""
import collections
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\oor-20261005-194904\fh1_imports.log")
txt = F.read_text(encoding="utf-8", errors="replace")

best = {}
for m in re.finditer(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$", txt, re.M):
    n, name = int(m.group(1)), m.group(2)
    if name not in best or n > best[name]:
        best[name] = n

if not best:
    print("  CONTROL FAILED: no TOTAL lines parsed from %s" % F)
    print("  %d lines in the file; a real census always has some." % len(txt.splitlines()))
    raise SystemExit(1)
if sum(best.values()) == 0:
    print("  CONTROL FAILED: every count is zero -- the census is broken, not silent")
    raise SystemExit(1)

print("=== %s ===" % F.parent.name)
print("  distinct exports: %d   total calls: %d" % (len(best), sum(best.values())))
print()

FAM = {
    "graphics":  ("xenos", "xgpu", "gpu", "d3d", "draw", "texture", "rendertarget",
                  "vertex", "shader", "pixel", "present", "flip", "swapchain", "backbuffer"),
    "thread/sync": ("thread", "event", "semaphore", "mutex", "wait", "signal", "suspend",
                    "resume", "priority", "affinity", "apc"),
    "memory":    ("virtualmemory", "physicalmemory", "memory", "alloc", "free", "protect",
                  "query", "cache", "tlb"),
    "object":    ("object", "handle", "reference", "dereference", "duplicate", "openby",
                  "symbolic"),
    "io/file":   ("file", "device", "directory", "read", "write", "ioctl", "asynchnc",
                  "fscontrol"),
    "critsec":   ("criticalsection", "enter", "leave", "spincount"),
}
buckets = collections.defaultdict(list)
for name, n in best.items():
    low = name.lower()
    for fam, keys in FAM.items():
        if any(k in low for k in keys):
            buckets[fam].append((n, name))
            break
    else:
        buckets["other"].append((n, name))

for fam in ["graphics", "thread/sync", "memory", "object", "io/file", "critsec", "other"]:
    it = buckets.get(fam, [])
    print("--- %s : %d exports, %d calls ---" % (fam, len(it), sum(n for n, _ in it)))
    for n, name in sorted(it, reverse=True)[:12]:
        print("      %8d  %s" % (n, name))
    if len(it) > 12:
        print("      ... %d more" % (len(it) - 12))
    print()
