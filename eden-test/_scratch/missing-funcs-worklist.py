VOID 2026-10-06 -- DO NOT ACT ON THIS FILE.

The criterion was wrong: every l target was mapped to sub_<ADDR> and looked up in
the DEFINE_REX_FUNC set, so any target bound to a non-sub_ symbol was falsely
reported as missing.  In pinyon_shift_register.cpp all 383 targets DO have
implementations -- 299 are XDK/kernel import thunks (__imp__*, all 0x831Exxxx) and
84 are CRT stubs (__savegprlr_N etc., all 0x82A7xxxx).  0x82A7DE0C == __savegprlr_29.

See docs/FH1-SESSION-2026-10-05-evening.md section 11.
Also note: ripgrep silently skips the 236 large pinyon_shift_recomp.*.cpp files in
directory-level searches; use [System.IO.File]::ReadLines() instead.
#!/usr/bin/env python3
"""Emit the work list: every `bl` target the recompiled guest calls that has no body.

All 383 of them fall in exactly two 64 KiB regions of the XEX image, which is a
selection boundary in the codegen/recomp pipeline rather than scattered gaps.
The guest's last executed instruction before it stopped running recompiled code
for the rest of a 300 s run was `bl 0x82A7DE0C` -- the #1 entry here.

Output columns are tab separated so the file can be sorted and worked directly.
"""
import os
import re
import sys
import collections

GEN = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default"
OUT = sys.argv[2] if len(sys.argv) > 2 else \
    r"E:\AI\FH1_SWITCH\eden-test\_scratch\missing-funcs.tsv"

# Only `bl`.  `beq`/`blt`/`ba` branch to local labels inside the same function and
# are NOT calls; a first pass counted them and reported 69,588 "missing" targets,
# which was this measurement's own bug, not a finding.
call_re = re.compile(r"//\s*bl\s+0x([0-9a-fA-F]{6,8})\b")
def_re = re.compile(r"DEFINE_REX_FUNC\((\w+)\)")

defined = set()
calls = collections.Counter()
callers = collections.defaultdict(set)
cur = None

for fn in sorted(f for f in os.listdir(GEN) if f.endswith(".cpp")):
    with open(os.path.join(GEN, fn), "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = def_re.search(line)
            if m:
                cur = m.group(1)
                defined.add(cur)
                continue
            for c in call_re.finditer(line):
                a = c.group(1).lower()
                calls[a] += 1
                if cur:
                    callers[a].add(cur)

rows = []
for a, n in calls.items():
    if ("sub_%s" % a.upper()) not in defined:
        rows.append((a.upper(), n, callers[a]))

rows.sort(key=lambda r: -r[1])
with open(OUT, "w", encoding="utf-8", newline="\n") as f:
    f.write("target\tsites\tcallers\n")
    for a, n, who in rows:
        f.write("0x%s\t%d\t%s\n" % (a, n, ",".join(sorted(who))))

print("wrote %s  rows=%d" % (OUT, len(rows)))
print("total missing call sites: %d" % sum(r[1] for r in rows))
by_region = collections.Counter(int(r[0], 16) >> 16 for r in rows)
for k in sorted(by_region, key=lambda x: -by_region[x]):
    sub = [r for r in rows if int(r[0], 16) >> 16 == k]
    print("  region 0x%08X..0x%08X  %d targets  %d sites"
          % (k << 16, (k << 16) + 0xFFFF, by_region[k], sum(r[1] for r in sub)))
