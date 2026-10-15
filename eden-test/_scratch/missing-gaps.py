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
"""Gap structure of the two missing clusters: are they functions, or a pointer table?

If the missing addresses are spaced a multiple of 4 and densely packed, they are
entries of a function-pointer table, not separate functions.  That changes the fix:
ReXGlue classified the containing span as embedded data, so nothing was emitted for
the table's contents, and the guest's `bl` through the table lands on nothing.
"""
import collections

TSV = r"E:\AI\FH1_SWITCH\eden-test\_scratch\missing-funcs.tsv"
addrs = []
with open(TSV, "r", encoding="utf-8") as f:
    next(f)
    for line in f:
        p = line.rstrip("\n").split("\t")
        if len(p) >= 2:
            addrs.append((int(p[0], 16), int(p[1])))

for base, label in ((0x82A70000, "0x82A7xxxx (where the guest stops)"),
                    (0x831E0000, "0x831Exxxx")):
    g = sorted(a for a, _ in addrs if (a >> 16) == (base >> 16))
    if not g:
        continue
    print("=" * 70)
    print(label)
    print("=" * 70)
    gaps = collections.Counter(g[i + 1] - g[i] for i in range(len(g) - 1))
    print("consecutive-address gaps (top 8):")
    for d, c in gaps.most_common(8):
        print("   %6d bytes  x%-4d  %s" % (d, c, "<= 4-aligned" if d % 4 == 0 else "NOT 4-aligned"))
    aligned = sum(c for d, c in gaps.items() if d % 4 == 0)
    print("  gaps that are multiples of 4 : %d / %d  (%.0f%%)" % (aligned, sum(gaps.values()), 100.0 * aligned / sum(gaps.values())))
    print("  span %d bytes, %d missing addrs -> mean spacing %.1f B"
          % (g[-1] - g[0], len(g), (g[-1] - g[0]) / max(1, len(g) - 1)))
    print("  first 24 addresses:")
    for i in range(0, min(24, len(g)), 6):
        print("     " + "  ".join("0x%08X" % x for x in g[i:i + 6]))
    print()
