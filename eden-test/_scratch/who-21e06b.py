#!/usr/bin/env python3
"""Find who computes guest address 0x21E06B3FE0 (the 92%-of-unmapped spin region).

Method: the high half of the address is materialised by `lis rX, K` which the
recompiler emits as `ctx.rX.s64 = K;`.  0x21E06B3FE0 >> 16 == 0x21E0 == 8672, but a
bare decimal search for "8672" matches unrelated literals, so this script matches the
EMITTED FORM only: an assignment of the exact integer 8672 to a register field.

It then reports, for every hit, the enclosing DEFINE_REX_FUNC and whether the function
also contains an addi from that register -- i.e. whether it can actually reach the
region rather than merely sharing the constant.

Positive control: 0x82C010A0's `lis r11, -31932` must be found by the same extractor
when asked for -31932.  If that fails, the extractor is wrong and this script is void.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FILES = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
LIS = re.compile(r"ctx\.(r\d+)\.s64 = (-?\d+);")
ADDI = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 \+ (-?\d+);")
FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)


def scan(literal):
    """Return [(func, file, line, reg, offset_list)] for functions that emit `literal`."""
    out = []
    pat = re.compile(r"ctx\.(r\d+)\.s64 = %d;" % literal)
    for f in FILES:
        text = f.read_text(encoding="utf-8", errors="replace")
        ms = list(pat.finditer(text))
        if not ms:
            continue
        starts = [(m.start(), m.group(1)) for m in FUNC.finditer(text)]
        for m in ms:
            host = None
            for pos, nm in starts:
                if pos <= m.start():
                    host = nm
                else:
                    break
            if host is None:
                continue
            # body = from this DEFINE to the next
            i = [s[1] for s in starts].index(host)
            lo = starts[i][0]
            hi = starts[i + 1][0] if i + 1 < len(starts) else len(text)
            body = text[lo:hi]
            reg = m.group(1)
            offs = [(a.group(1), int(a.group(3)))
                    for a in ADDI.finditer(body) if a.group(2) == reg]
            line = text.count("\n", 0, m.start()) + 1
            out.append((host, f.name, line, reg, offs))
    return out


print("=== POSITIVE CONTROL: emit-form search for `lis r11,-31932` ===")
print("  NOTE the recompiler PRE-SHIFTS: `lis r11,-31932` is emitted as -31932<<16 = -2092695552,")
print("  so the search literal must be the shifted value, not the asm operand.")
ctl = scan(-31932 << 16)
names = {c[0] for c in ctl}
print("  functions emitting `ctx.rX.s64 = -2092695552;` : %d" % len(ctl))
print("  (that base is a widely shared global data block, so a hit count alone proves nothing)")
if "sub_82C010A0" not in names:
    print("  CONTROL FAILED -- extractor is wrong, stop.")
    raise SystemExit(1)
print("  CONTROL OK  (sub_82C010A0 found)\n")

print("=== emit-form search for the high half of 0x21E06B3FE0 (0x21E0 == 8672), K = 8668..8676 ===")
for k in range(8668, 8677):
    hits = scan(k << 16)
    if not hits:
        continue
    print()
    print("  --- lis %d  (emitted %d, base 0x%08X) : %d hits / %d functions ---"
          % (k, k << 16, (k << 16) & 0xFFFFFFFF, len(hits), len({h[0] for h in hits})))
    for host, fn, line, reg, offs in hits[:40]:
        interesting = [o for _, o in offs if abs(o) > 0x1000] or offs
        print("      %-14s %-30s %-5s %s" % (host, fn, reg,
                                            ", ".join("%+d" % o for _, o in interesting[:10]) or "(no addi)"))
    if len(hits) > 40:
        print("      ... %d more" % (len(hits) - 40))

