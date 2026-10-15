#!/bin/bash
# Final pre-flight before the Eden run: prove the NRO actually contains the two
# facades' code, not just that the link returned 0.
#
# A link returning 0 is not evidence that a module contributed anything. The
# facade archives are in a --start-group, and if nothing had referenced their
# members the linker would simply have skipped them and still exited 0. The
# counts below are the check that distinguishes "linked" from "included".
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
OUT=/work/out/fh1-trace
E="$OUT/fh1-switch.elf"
N="$OUT/fh1-switch.nro"

echo "=== artifacts ==="
for f in "$E" "$N"; do
  [ -f "$f" ] && echo "  OK      $f  $(stat -c%s "$f") B  $(stat -c%y "$f")" \
              || echo "  MISSING $f"
done
[ -f "$N" ] || { echo "NO NRO"; exit 1; }
if [ "$N" -nt "$E" ]; then echo "  NRO is newer than the ELF: OK"
else echo "  NRO IS STALE -- refusing"; exit 1; fi
[ -s "$OUT/elf2nro.err" ] && { echo "  elf2nro.err is NOT empty:"; sed 's/^/    /' "$OUT/elf2nro.err"; exit 1; }
echo "  elf2nro.err is empty: OK"

echo ""
echo "=== guest-code coverage per image ==="
# sub_<hex> names encode the guest address, so the 0x82/0x88/0x89 prefixes
# separate the three images with no ambiguity.
for spec in "main   :8[0-3]" "xmedia :88" "speech :89"; do
  name=${spec%%:*}
  re=${spec##*:}
  n=$(aarch64-none-elf-nm "$E" 2>/dev/null \
      | awk -v re="^sub_$re" 'NF>=3 && $NF ~ re {c++} END {print c+0}')
  nimp=$(aarch64-none-elf-nm "$E" 2>/dev/null \
      | awk -v re="^__imp__sub_$re" 'NF>=3 && $NF ~ re {c++} END {print c+0}')
  printf '  %-7s bare sub_%-4s = %-7s  __imp__sub_ = %s\n' "$name" "$re" "$n" "$nimp"
done

echo ""
echo "=== the exact address that used to trap ==="
for a in sub_88050388 sub_88050000; do
  hit=$(aarch64-none-elf-nm "$E" 2>/dev/null | awk -v s="$a" 'NF>=3 && $NF==s {print $(NF-1); exit}')
  echo "  $a : ${hit:-ABSENT}"
done

echo ""
echo "=== module entry points and registration ==="
for s in xstart xstart_xmedia xstart_speech __imp__xstart_xmedia __imp__xstart_speech \
         RegisterRecompiledModules StaticModuleRegistry::Register; do
  n=$(aarch64-none-elf-nm -C "$E" 2>/dev/null | grep -c "$s")
  printf '  %-34s %s\n' "$s" "$([ "$n" -gt 0 ] && echo "PRESENT ($n)" || echo "ABSENT")"
done

echo ""
echo "=== blobs staged next to the NRO ==="
for m in "" _xmedia _speech; do
  f="$OUT/ppc_func_mappings$m.bin"
  [ -f "$f" ] && echo "  OK      $(basename "$f")  $(stat -c%s "$f") B" \
              || echo "  MISSING $f"
done
echo "DONE"
