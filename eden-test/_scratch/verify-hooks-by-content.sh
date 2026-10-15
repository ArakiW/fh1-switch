#!/bin/bash
# mtime is not evidence here: the host's directory metadata for a 270 MB tree that the
# container just rewrote is stale (same class as the Windows-side "0 B" reading).  Read
# the objects' CONTENT instead, which is what actually gets archived.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64

echo "=== how many recomp objects reference each hook (content, not mtime) ==="
for s in fh1_watch::Count fh1_pc_sample; do
  n=0; tot=0
  for o in "$OBJ"/pinyon_shift_recomp.*.o; do
    tot=$((tot+1))
    c=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c "$s")
    n=$((n+c))
  done
  echo "  $s : $n / $tot objects"
done
echo ""
echo "=== POSITIVE CONTROL: a symbol every recomp object must define ==="
aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.72.o" 2>/dev/null | grep -c 'sub_' | sed 's/^/  sub_* symbols: /'
echo ""
echo "=== NEGATIVE CONTROL: fabricated symbol, must be 0 ==="
aarch64-none-elf-nm -C "$OBJ/pinyon_shift_recomp.72.o" 2>/dev/null | grep -c 'CanaryThatDoesNotExist' | sed 's/^/  /'
echo ""
echo "=== and the hook string must be in one object, proving the guest build saw it ==="
aarch64-none-elf-strings "$OBJ/pinyon_shift_recomp.72.o" 2>/dev/null | grep -c 'fh1_call_census' | sed 's/^/  (guest objs do not need the string; that is main-side) /'
echo ""
echo "=== the object that matters most: is the guest archive's input now instrumented? ==="
for f in 9 72 169 184 184; do
  o="$OBJ/pinyon_shift_recomp.$f.o"
  [ -f "$o" ] || continue
  c=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c 'fh1_watch::Count')
  p=$(aarch64-none-elf-nm -C "$o" 2>/dev/null | grep -c 'fh1_pc_sample')
  echo "  recomp.$f.o : Count=$c pc_sample=$p  ($(stat -c %s "$o") B)"
done
