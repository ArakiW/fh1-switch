#!/bin/bash
# The hook presence check, on the objects that will actually be archived.
# This is the check whose absence caused the whole "all_indirect=0 is a probe fault"
# episode: last time I ran nm on a freshly compiled syntaxcheck object instead.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
G=/work/.local/pinyon-shift/.local/generated
OBJ=$G/obj-aarch64

echo "=== freshness: recomp objects must be newer than the PCH ==="
# NOT `ls -t *.o | head -1`: that picks pinyon_shift_init.o, which link-trace.sh
# deliberately EXCLUDES from the archive and which this build does not recompile, so
# it is legitimately still 28-Sep.  Checking it made this look like a stale tree when
# the 234 recomp objects had in fact just been rebuilt.  A checker that cannot fail is
# no good; neither is one that fails for the wrong reason.
newest_obj=$(ls -t "$OBJ"/pinyon_shift_recomp.*.o 2>/dev/null | head -1)
oldest_obj=$(ls -t "$OBJ"/pinyon_shift_recomp.*.o 2>/dev/null | tail -1)
pch=$G/default/pinyon_shift_pch.h
echo "  newest recomp .o : $(stat -c %y "$newest_obj")  $(basename "$newest_obj")"
echo "  oldest recomp .o : $(stat -c %y "$oldest_obj")"
echo "  PCH              : $(stat -c %y "$pch")"
if [ "$oldest_obj" -nt "$pch" ]; then echo "  OK: ALL recomp objects are newer than the PCH"; else echo "  FAIL: some recomp objects are older than the PCH"; exit 1; fi
echo "  (excluded from the archive, so not required to be fresh: pinyon_shift_init.o mtime $(stat -c %y "$OBJ/pinyon_shift_init.o" 2>/dev/null))"
echo ""
echo "=== hook references across the whole tree (not a sample) ==="
for s in fh1_watch::Count fh1_pc_sample; do
  n=0
  for o in "$OBJ"/pinyon_shift_recomp.*.o; do
    c=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c "$s")
    n=$((n+c))
  done
  echo "  $s : $n objects reference it"
  [ "$n" -gt 200 ] || { echo "  FAIL: expected it in nearly every recomp object"; exit 1; }
done
echo ""
echo "=== NEGATIVE CONTROL: a fabricated symbol must be absent everywhere ==="
bad=0
for o in "$OBJ"/pinyon_shift_recomp.0.o "$OBJ"/pinyon_shift_recomp.72.o; do
  c=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c 'CanaryThatDoesNotExist')
  bad=$((bad+c))
done
echo "  fabricated hits: $bad"
[ "$bad" -eq 0 ] || { echo "  CONTROL FAILED"; exit 1; }
echo ""
echo "=== POSITIVE CONTROL ==="
aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.72.o" 2>/dev/null | grep -c 'sub_' | sed 's/^/  sub_* symbols: /'
echo ""
echo "=== object count and total size ==="
ls -1 "$OBJ"/*.o | wc -l | sed 's/^/  .o: /'
du -sh "$OBJ" | sed 's/^/  /'
echo ""
echo "ARTIFACT CHECK PASS"
