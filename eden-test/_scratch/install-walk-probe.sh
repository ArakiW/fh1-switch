#!/bin/bash
# Insert the walk probe at the loop head.  The target is the 16-byte-element release
# walk in pinyon_shift_recomp.109.cpp:
#
#   loc_82F12728:  mr r4,r28 ; mr r3,r29 ; bl sub_831EF3A8
#   loc_82F12734:  ... addi r27,r27,1 ; addi r29,r29,16 ; addi r28,r28,16
#                  cmplw cr6,r27,r30 ; blt loc_82F12728
#
# r30 is the element COUNT, r29/r28 are the begin/end pointers, both advancing by 16.
# If the count is one more than the elements actually present, the final iteration
# reads exactly one element past -- which is what the run showed (granted through guest
# 0x30025FFF, first fault at 0x30026000).
#
# This script only ever appends AFTER the loc_ label line, and refuses to run twice.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
f=$GEN/pinyon_shift_recomp.109.cpp
MARK='FH1_WALK_PROBE'

[ -f "$f" ] || { echo "TARGET MISSING: $f"; exit 1; }

# --- guards: refuse to double-insert, and require the label to exist ---
if grep -q "$MARK" "$f"; then
  echo "REFUSING: '$MARK' already present -- the probe is already installed"
  exit 1
fi
if ! grep -q 'loc_82F12728:' "$f"; then
  echo "REFUSING: label loc_82F12728 not found -- script is stale, re-locate the loop"
  exit 1
fi

# --- back up once ---
if [ ! -f "$f.probe-orig" ]; then
  cp "$f" "$f.probe-orig"
  echo "  backup: $f.probe-orig"
fi

python3 - "$f" "$MARK" <<'PY'
import sys, io
path, mark = sys.argv[1], sys.argv[2]
lines = io.open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
out, inserted = [], False
for ln in lines:
    out.append(ln)
    if not inserted and ln.strip() == 'loc_82F12728:':
        out.append('\t\t// ---- DIAGNOSTIC (temporary, remove before any release build) ----')
        out.append('\t\t// The loop below is bounded only by cmplw r27,r30.  r30 is an element')
        out.append('\t\t// COUNT, r29/r28 are begin/end, both advancing by 16.  A count one')
        out.append('\t\t// above the elements actually present reads exactly one element')
        out.append('\t\t// past, which is the shape of the measured overrun.')
        out.append('\t\tFH1_WALK_PROBE(ctx.r30.u32, ctx.r29.u32, ctx.r28.u32,')
        out.append('\t\t               ctx.r26.u32, ctx.r31.u32, base);')
        out.append('\t\t// ---- end diagnostic ----')
        inserted = True
assert inserted, 'label matched but insertion did not happen'
io.open(path, 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(out))
print(f'  inserted after loc_82F12728:')
PY

# --- self-check: the probe must be in, and only in the one place ---
n=$(grep -c "$MARK" "$f")
echo "  '$MARK' occurrences: $n"
[ "$n" -ge 1 ] || { echo "  SELFTEST FAIL: not inserted"; exit 1; }
sed -n "$(grep -n 'loc_82F12728:' "$f" | head -1 | cut -d: -f1),+9p" "$f" | sed 's/^/    /'
echo "  SELFTEST PASS"
