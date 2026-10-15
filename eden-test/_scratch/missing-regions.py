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
"""Exact extent of the two missing-function regions, read from the work list."""
import collections

TSV = r"E:\AI\FH1_SWITCH\eden-test\_scratch\missing-funcs.tsv"

addrs = []
with open(TSV, "r", encoding="utf-8") as f:
    next(f)
    for line in f:
        parts = line.rstrip("\n").split("\t")
        if len(parts) < 2:
            continue
        addrs.append((int(parts[0], 16), int(parts[1])))

print("rows read:", len(addrs))
by = collections.defaultdict(list)
for a, n in addrs:
    by[a >> 16].append((a, n))

print()
for base in sorted(by, key=lambda b: -len(by[b])):
    g = sorted(by[base])
    lo, hi = g[0][0], g[-1][0]
    print("region 0x%08X..0x%08X" % (base << 16, (base << 16) + 0xFFFF))
    print("  targets      : %d" % len(g))
    print("  first / last : 0x%08X  0x%08X" % (lo, hi))
    print("  span         : %d bytes (%.2f KiB)" % (hi - lo, (hi - lo) / 1024))
    print("  call sites   : %d" % sum(n for _, n in g))
    print("  top 6        : " + ", ".join("0x%X(%d)" % (a, n) for a, n in sorted(g, key=lambda x: -x[1])[:6]))
    print()
