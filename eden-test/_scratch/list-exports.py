#!/usr/bin/env python3
"""List every xboxkrnl export by name, and say which families are present.

The first attempt searched for "__imp__Rtl" as a positive control and got 0 for every
family -- because the table's form is
    XE_EXPORT(xboxkrnl, 0x000001B1, VdCallGraphicsNotificationRoutines, kFunction),
not "__imp__Name".  A control that fails is the control working: it told us the whole
search was reading the wrong string, and the "XGPU 0" that came out of the same run was
therefore void too.

This parses the real form, groups by the conventional Xbox 360 export prefixes, and
reports the graphics-related ones explicitly.

Usage: list-exports.py [path/to/export_table.inc]
"""
import collections
import re
import sys
from pathlib import Path

T = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue\src\kernel\xboxkrnl\export_table.inc")
txt = T.read_text(encoding="utf-8", errors="replace")

RE_EXP = re.compile(r"XE_EXPORT\(\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*(\w+)\s*,\s*(\w+)\s*\)")
exps = RE_EXP.findall(txt)
print("=== %s ===" % T.name)
print("  XE_EXPORT entries parsed: %d" % len(exps))
if not exps:
    print("  CONTROL FAILED: no entries matched the real form -- the form changed")
    raise SystemExit(1)

# Positive control: the conventional Xbox 360 prefixes MUST be present.  If Rtl/Ke/Nt are
# all zero here, the parse is wrong and nothing below can be believed.
pref = collections.Counter()
for mod, ordi, name, kind in exps:
    pref[name[:2]] += 1
for must in ("Rt", "Ke", "Nt", "Ob", "Xe", "Ex", "Mm", "Io", "Cs"):
    print("  prefix %-3s x%-4d %s" % (must, pref.get(must, 0),
                                       "" if pref.get(must) else "<-- expected non-zero"))
if not any(pref.get(m) for m in ("Rt", "Ke", "Nt", "Ob")):
    print("  CONTROL FAILED: no conventional kernel prefix at all")
    raise SystemExit(1)
print("  CONTROL OK\n")

print("  all name prefixes by count:")
for p, c in pref.most_common(24):
    print("      %-4s x%d" % (p, c))
print()

GFX = ("xgpu", "d3d", "graphic", "render", "shader", "vertex", "texture", "draw",
       "display", "vid", "gpu", "flip", "present", "swapchain", "backbuffer", "depth",
       "blend", "viewport", "raster", "command", "packet")
print("  graphics-related exports (substring match, case-insensitive):")
hits = [(n, o, k) for _m, o, n, k in exps if any(g in n.lower() for g in GFX)]
if not hits:
    print("      (none)")
for n, o, k in sorted(hits):
    print("      0x%s  %-40s %s" % (o[2:].rjust(8, "0"), n, k))
print()
print("  total graphics-related: %d of %d exports" % (len(hits), len(exps)))
