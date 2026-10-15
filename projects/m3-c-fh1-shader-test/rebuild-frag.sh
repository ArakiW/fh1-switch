#!/usr/bin/env bash
# Re-run the fixed postproc + UAM over the whole fragment set and report what
# now compiles. The binding-collision fix is the point of this run: previously
# XeSystemConstants (UBO) and XeSharedMemory (SSBO) both sat at binding 0 in
# 1080/1080 fragment shaders, which made the GLSL unparseable for UAM.
set -uo pipefail
SPV=/work/spv
PP=/work/pp
OUTDIR=/work/build/refrag
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
mkdir -p "$OUTDIR/dksh" "$OUTDIR/glsl"

TOTAL=0; POSTPROC_OK=0; UAM_OK=0; UAM_FAIL=0
: > "$OUTDIR/uam_failures.tsv"
: > "$OUTDIR/summary.txt"

cd "$SPV/glsl" || exit 1
while IFS= read -r -d '' f; do
  TOTAL=$((TOTAL+1))
  b=$(basename "$f" .frag.glsl)
  rel=$(dirname "${f#./}")
  g="$OUTDIR/glsl/$rel/$b.frag.glsl"
  mkdir -p "$(dirname "$g")"
  if ! python3 "$PP/glsl-postproc-oneshot.py" "$f" "$g" >/dev/null 2>&1; then
    continue
  fi
  POSTPROC_OK=$((POSTPROC_OK+1))
  # ES 3.10 -> 4.6 prep, same as the working vertex path
  python3 - "$g" <<'PY' || continue
import re, sys
p = sys.argv[1]
s = open(p).read()
s = s.replace('#version 310 es', '#version 460')
s = re.sub(r'^\s*precision\s+\w+\s+\w+\s*;\s*$', '', s, flags=re.M)
s = re.sub(r'layout\(\s*set\s*=\s*\d+\s*,', 'layout(', s)
if 'gl_SampleMask' in s and 'GL_OES_sample_variables' not in s:
    s = s.replace('#version 460', '#version 460\n#extension GL_OES_sample_variables : enable', 1)
open(p, 'w').write(s)
PY
  d="$OUTDIR/dksh/$rel/$b.dksh"
  mkdir -p "$(dirname "$d")"
  if uam -s frag -o "$d" "$g" 2>"$d.err"; then
    UAM_OK=$((UAM_OK+1))
  else
    UAM_FAIL=$((UAM_FAIL+1))
    msg=$(head -2 "$d.err" | tr '\n' ' ' | cut -c1-220)
    printf '%s\t%s\n' "$b" "$msg" >> "$OUTDIR/uam_failures.tsv"
  fi
  rm -f "$d.err"
done < <(find . -name '*.frag.glsl' -print0)

{
  echo "fragment shaders scanned : $TOTAL"
  echo "postproc succeeded      : $POSTPROC_OK"
  echo "UAM produced a .dksh    : $UAM_OK   ($(python3 -c "print(f'{$UAM_OK/max($UAM_OK+$UAM_FAIL,1)*100:.1f}')")%)"
  echo "UAM failed              : $UAM_FAIL"
} | tee "$OUTDIR/summary.txt"

echo
echo "=== remaining failure modes ==="
cut -f2- "$OUTDIR/uam_failures.tsv" 2>/dev/null \
  | sed -E 's/.*error: //; s/[0-9]+:[0-9]+/L:C/g; s/[0-9]+/N/g' \
  | sort | uniq -c | sort -rn | head -12
echo
echo "=== outputs ==="
echo "  dksh : $OUTDIR/dksh"
echo "  glsl : $OUTDIR/glsl"
echo "  log  : $OUTDIR/summary.txt, $OUTDIR/uam_failures.tsv"
