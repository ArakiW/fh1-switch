#!/usr/bin/env bash
# Why do the 8 REAL fragment shaders (splitscreen 296-303) produce no .dksh?
# Re-run postproc + UAM on one of them and capture the actual error, after the
# binding-collision fix and the macro-injection idempotence fix.
set -uo pipefail
SPV=/work/spv
WORK=/work/build/realfrag
PP=/work/pp
mkdir -p "$WORK"

SRC="$SPV/glsl/Cars/shaders_splitscreen_v16.296.ps_ps_3_0.ucode.frag.glsl"
[ -f "$SRC" ] || { echo "missing: $SRC"; exit 1; }

echo "=== 1. run the fixed postproc ==="
python3 "$PP/glsl-postproc-oneshot.py" "$SRC" "$WORK/real296.glsl" || exit 1

echo
echo "=== 2. bindings after the fix ==="
grep -nE 'layout[[:space:]]*\(' "$WORK/real296.glsl" | head -12
echo
echo "=== 3. how many SPIRV_CROSS macro blocks (was 5x duplicated) ==="
grep -c 'define SPIRV_CROSS_FLATTEN' "$WORK/real296.glsl"

echo
echo "=== 4. UAM vert/frag attempt ==="
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
if uam -s frag -o "$WORK/real296.dksh" "$WORK/real296.glsl" 2>"$WORK/uam.err"; then
  echo "  UAM OK: $(stat -c%s "$WORK/real296.dksh") B"
  echo "  DKSH magic: $(od -An -c -N4 "$WORK/real296.dksh" | tr -s ' ')"
else
  echo "  UAM FAILED:"
  head -20 "$WORK/uam.err"
fi

echo
echo "=== 5. try the ES 3.10 -> 4.6 prep that the working pipeline uses ==="
python3 - <<'PY'
import re
p = '/work/build/realfrag/real296.glsl'
s = open(p).read()
s = s.replace('#version 310 es', '#version 460')
s = re.sub(r'^\s*precision\s+\w+\s+\w+\s*;\s*$', '', s, flags=re.M)
s = re.sub(r'layout\(\s*set\s*=\s*\d+\s*,', 'layout(', s)
# ES 3.10 has no gl_SampleMask without the extension; make sure it is declared
if 'GL_OES_sample_variables' in s and '#extension GL_OES_sample_variables' not in s:
    s = s.replace('#version 460', '#version 460\n#extension GL_OES_sample_variables : enable', 1)
open('/work/build/realfrag/real296_460.glsl','w').write(s)
print('  wrote real296_460.glsl (%d bytes)' % len(s))
PY
if uam -s frag -o "$WORK/real296_460.dksh" "$WORK/real296_460.glsl" 2>"$WORK/uam2.err"; then
  echo "  UAM (460) OK: $(stat -c%s "$WORK/real296_460.dksh") B"
else
  echo "  UAM (460) FAILED:"
  head -20 "$WORK/uam2.err"
fi

echo
echo "=== 6. what the shipped .dksh set says about these files ==="
echo "  uam_failures.tsv rows mentioning splitscreen 296:"
grep -i 'splitscreen_v16\.29[6-9]\|splitscreen_v16\.30[0-3]' "$SPV/dksh/uam_failures.tsv" 2>/dev/null | head -10 || echo "  (none)"
echo
echo "  total uam_failures.tsv rows: $(wc -l < "$SPV/dksh/uam_failures.tsv" 2>/dev/null || echo '?')"
echo "  distinct error texts:"
cut -f2- "$SPV/dksh/uam_failures.tsv" 2>/dev/null | sort | uniq -c | sort -rn | head -10
