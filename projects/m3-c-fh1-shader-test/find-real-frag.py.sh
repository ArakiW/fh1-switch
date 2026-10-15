#!/usr/bin/env bash
# Locate the fragment shaders that actually write a colour output, and check
# whether they already produced a .dksh.
set -uo pipefail
SPV=/work/spv

cd "$SPV/glsl" || exit 1
echo "=== fragment shaders declaring an out variable ==="
mapfile -t REALS < <(grep -rlE '^[[:space:]]*layout[[:space:]]*\([[:space:]]*location[[:space:]]*=[[:space:]]*0[[:space:]]*\)[[:space:]]*(invariant[[:space:]]+)?out\b' \
                     --include='*.frag.glsl' . 2>/dev/null | sort)
printf '%s\n' "${REALS[@]}"
echo "  count: ${#REALS[@]}"
echo
echo "=== .dksh presence for each ==="
for f in "${REALS[@]}"; do
  b=$(basename "$f" .frag.glsl)
  d=$(find "$SPV/dksh" -name "$b.dksh" 2>/dev/null | head -1)
  if [ -n "$d" ]; then
    echo "  OK   $b  ($(stat -c%s "$d") B)"
  else
    echo "  --   $b  NO DKSH"
  fi
done

echo
echo "=== resource bindings declared by the first real one ==="
if [ "${#REALS[@]}" -gt 0 ]; then
  first="${REALS[0]}"
  echo "--- $first ---"
  grep -nE 'layout[[:space:]]*\(' "$first" | head -20
  echo
  echo "--- samplers / textures ---"
  grep -nE 'sampler|texture[0-9A-Za-z]*\(|textureLod' "$first" | head -10
  echo
  echo "--- discard / FragCoord / SampleMask ---"
  grep -nE 'discard|gl_FragCoord|gl_SampleMask' "$first" | head -10
  echo
  echo "--- out write ---"
  grep -nE 'xe_out_fragment_data_0[[:space:]]*=' "$first" | head -3
fi

echo
echo "=== UBO/SSBO binding collision census across ALL fragment shaders ==="
python3 - <<'PY'
import re, glob, collections
from pathlib import Path
root = Path('/work/spv/glsl')
blk = re.compile(r'layout\(\s*binding\s*=\s*(\d+)\s*,\s*(std140|std430)\s*\)\s*'
                 r'(?:restrict\s+)?(?:readonly\s+)?(uniform|buffer)\s+(\w+)\s*\{')
coll = collections.Counter()
total = 0
for p in root.rglob('*.frag.glsl'):
    total += 1
    t = p.read_text(encoding='utf-8', errors='replace')
    bynum = collections.defaultdict(list)
    for m in blk.finditer(t):
        bynum[int(m.group(1))].append((m.group(2), m.group(3), m.group(4)))
    for n, lst in bynum.items():
        if len(lst) > 1:
            coll[n] += 1
print('  fragment shaders scanned:', total)
if not coll:
    print('  no intra-file binding collisions found')
else:
    for n, c in coll.most_common(10):
        print('  binding %d shared by %d shaders' % (n, c))
PY
