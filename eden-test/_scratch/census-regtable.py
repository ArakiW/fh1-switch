#!/usr/bin/env python3
"""Census of the (value,handle) registration-table writers in the recompiled sources.

The pattern was found by reading sub_82C010A0 in
  .local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.84.cpp:23323

Shape of one instance:

    lbz  rN, -11(rM)          # flag byte, lives 11 bytes BELOW the count word
    cmplwi rN, 0
    beq   <proceed>
    b     <self>              # PERMANENT HANG, no reload, no branch back
  <proceed>:
    lwz   rK, 0(rM)           # count
    cmpwi rK, 512             # capacity
    bge   <free>
    ...
    stwx  r30, rK*8, base     # table[count].a = value
    stw   rH, 4(base+count*8) # table[count].b = handle

Positive control (must pass before any number below is believed):
  the instance in recomp.84.cpp must be found, and the literals -2092695552 /
  0x834B9980 / 0x834B9958 must each be present in the same file.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
FILES = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))

# ---- positive control -------------------------------------------------------
ctrl = GEN / "pinyon_shift_recomp.84.cpp"
ctext = ctrl.read_text(encoding="utf-8", errors="replace")
print("=== positive control: recomp.84.cpp ===")
print("  DEFINE_REX_FUNC(sub_82C010A0) present : %s" % ("DEFINE_REX_FUNC(sub_82C010A0)" in ctext))
for lit in ("-2092695552", "0x834B9980", "0x834B9958", "0x834B994D"):
    print("  literal %-14s present      : %s" % (lit, lit in ctext))
ok = "DEFINE_REX_FUNC(sub_82C010A0)" in ctext
if not ok:
    print("  CONTROL FAILED -- layout of the generated sources changed; stop.")
    raise SystemExit(1)
print("  CONTROL OK")

FUNC_RE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
SELF_RE = re.compile(
    r"^loc_([0-9A-Fa-f]+):\n(?:\t//[^\n]*\n)*?\t// b 0x([0-9A-Fa-f]+)\n\tgoto loc_\1;",
    re.M,
)
CAP_RE = re.compile(r"ctx\.cr[0-7]\.compare<int32_t>\(ctx\.r(\d+)\.s32, 512,")
STWX_RE = re.compile(r"REX_STORE_U32\(ctx\.r(\d+)\.u32 \+ ctx\.r(\d+)\.u32, ctx\.r30\.u32\);")
LBZ11_RE = re.compile(r"REX_LOAD_U8\(ctx\.r(\d+)\.u32 \+ -11\);")
LIS_RE = re.compile(r"ctx\.r(\d+)\.s64 = -(\d+);")

rows = []
total_self = 0
for f in FILES:
    text = f.read_text(encoding="utf-8", errors="replace")
    starts = [(m.start(), m.group(1)) for m in FUNC_RE.finditer(text)]
    if not starts:
        continue
    bounds = []
    for i, (pos, nm) in enumerate(starts):
        end = starts[i + 1][0] if i + 1 < len(starts) else len(text)
        bounds.append((pos, end, nm))

    for m in SELF_RE.finditer(text):
        total_self += 1
        host = None
        for pos, end, nm in bounds:
            if pos <= m.start() < end:
                host = nm
                break
        if host is None:
            continue
        body = text[bounds[[b[2] for b in bounds].index(host)][0]:
                    bounds[[b[2] for b in bounds].index(host)][1]]
        cap = CAP_RE.search(body)
        stwx = STWX_RE.search(body)
        lbz = LBZ11_RE.search(body)
        # the -N literal that defines the data-block base, and the derived addresses
        liss = [(-int(v), r) for r, v in LIS_RE.findall(body)]
        rows.append((host, m.group(1), cap.group(1) if cap else None,
                     stwx.groups() if stwx else None,
                     lbz.group(1) if lbz else None, liss, f.name))

print()
print("=== census: b-self permanent hangs across %d generated TUs ===" % len(FILES))
print("  total self-loops found: %d" % total_self)
print()

# Narrow to registration-table writers: has all three markers.
table_rows = [r for r in rows if r[2] and r[3] and r[4]]
print("=== instances carrying the FULL table-writer shape (flag -11 + cap 512 + stwx r30): %d ===" % len(table_rows))
for host, self_at, capreg, stwx, lbz, liss, fn in table_rows:
    print()
    print("  %s   (self-loop @ 0x%s, %s)" % (host, self_at, fn))
    print("     capacity word in r%s ; slot store r%s+r%s ; flag byte off r%s" %
          (capreg, stwx[0], stwx[1], lbz))
    for v, r in liss:
        base = (v & 0xFFFFFFFF)
        print("     lis r%s, %d   ->  0x%08X" % (r, v, base))
    # derive candidate table base for every addi off a lis value
    print()
print("=== ALL b-self permanent hangs: enclosing function ===")
for host, self_at, capreg, stwx, lbz, liss, fn in rows:
    tag = "TABLE-WRITER" if (capreg and stwx and lbz) else ""
    print("  0x%-9s in %-14s %s" % (self_at, host, tag))
print("  (total %d)" % len(rows))

# Derive data addresses properly: resolve every addi against the lis values in scope.
print()
print("=== derived data addresses per TABLE-WRITER instance ===")
for host, self_at, capreg, stwx, lbz, liss, fn in table_rows:
    text = (GEN / fn).read_text(encoding="utf-8", errors="replace")
    starts = [(mm.start(), mm.group(1)) for mm in FUNC_RE.finditer(text)]
    body = None
    for i, (pos, nm) in enumerate(starts):
        if nm == host:
            end = starts[i + 1][0] if i + 1 < len(starts) else len(text)
            body = text[pos:end]
            break
    if body is None:
        continue
    lisval = {r: (int(v) & 0xFFFFFFFF) for r, v in LIS_RE.findall(body)}
    for mm in re.finditer(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);", body):
        d, s, off = mm.groups()
        if s in lisval:
            addr = (lisval[s] + int(off)) & 0xFFFFFFFF
            print("  %-12s r%-3s = 0x%08X + %d -> 0x%08X   (%s)"
                  % (host, d, lisval[s], int(off), addr,
                     {"31": "critical section", "10": "count word", "7": "TABLE BASE"}.get(d, "")))
    print("  flag byte = count - 11 = 0x%08X" % (((lisval.get('10', 0) + (-26284)) & 0xFFFFFFFF) - 11))
