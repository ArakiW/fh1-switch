#!/bin/bash
# Are the objects link-trace.sh EXCLUDES from the prebuilt archive actually
# replaced by recompiled ones, or do they silently vanish from the NRO?
#
# The mechanism: the archive is built from sdk-obj/*.o minus a long `grep -v`
# exclusion list, and only the REBUILD list is recompiled from source. If the
# exclusion list is longer than REBUILD, every object in the difference is
# dropped with no replacement.
#
# This matters beyond bookkeeping. A source-level fix to an excluded-and-not-
# rebuilt object compiles fine, reads correctly, and is not in the binary -- so
# "I fixed it" and "it runs" are different claims and only one of them is testable.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

GEN=/work/.local/pinyon-shift/.local/generated
OUT=/work/out/fh1-trace
ELF="$OUT/fh1-switch.elf"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

echo "############ 1. exclusion list vs REBUILD list ############"
# Every 'grep -v <name>.o' the archive construction performs.
EXCL=$(grep -o "grep -v '[a-z0-9_]*\.o'" "$SCRIPT" | sed "s/.*'\(.*\)'/\1/" | sort -u)
# Every object the REBUILD loop actually produces.
REB=$(sed -n '/^REBUILD="/,/"$/p' "$SCRIPT" | grep -oE '^[a-z0-9_]+\.o:' | tr -d ':' | sort -u)
echo "  excluded objects : $(echo "$EXCL" | grep -c .)"
echo "  rebuilt objects  : $(echo "$REB"   | grep -c .)"

echo
echo "  --- excluded but NOT rebuilt (no replacement => code is dropped) ---"
COMM=$(comm -23 <(echo "$EXCL") <(echo "$REB"))
if [ -z "$COMM" ]; then
  echo "    (none: every excluded object has a recompiled replacement)"
else
  echo "$COMM" | sed 's/^/    /'
  echo "    count: $(echo "$COMM" | grep -c .)"
fi

echo
echo "############ 2. do the dropped symbols resolve at all? ############"
if [ ! -f "$ELF" ]; then
  echo "  ELF not present yet -- run the build first. rc=1 for this section."
else
  echo "  ELF: $(stat -c%s "$ELF") B  $(stat -c%y "$ELF")"
  echo
  echo "  --- CriticalSection symbols DEFINED in the ELF ---"
  aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -i 'CriticalSection' | head -30
  echo
  echo "  --- UNDEFINED CriticalSection symbols (would be a link failure or a stub) ---"
  aarch64-none-elf-nm -u -C "$ELF" 2>/dev/null | grep -i 'CriticalSection' | head -20
  echo "  (empty above = all resolved)"
  echo
  echo "  --- does the implementation call pthread_cond_wait (host version)"
  echo "      or touch guest memory (old guest-arithmetic version)? ---"
  aarch64-none-elf-elf() { :; }
  aarch64-none-elf-objdump -d --disassemble='RtlEnterCriticalSection_entry' "$ELF" 2>/dev/null | tail -n +5 | head -45
  echo
  echo "  --- external calls it makes ---"
  aarch64-none-elf-objdump -d --disassemble='RtlEnterCriticalSection_entry' "$ELF" 2>/dev/null \
    | grep -oE 'bl\s+[0-9a-f]+ <[^>]+>' | sed 's/^/    /' | head -20
fi

echo
echo "############ 3. which archive/object supplies it ############"
for a in "$OUT"/*.a "$GEN/sdk-obj"/*.a; do
  [ -f "$a" ] || continue
  hit=$(aarch64-none-elf-nm --defined-only -A "$a" 2>/dev/null \
        | grep -E 'RtlEnterCriticalSection_entry|__imp__RtlEnterCriticalSection' | head -4)
  if [ -n "$hit" ]; then
    echo "  $a:"
    echo "$hit" | sed 's/^/    /'
  fi
done

echo
echo "############ 4. the raw prebuilt object, for comparison ############"
RAW="$GEN/sdk-obj/kernel_xboxkrnl_xboxkrnl_rtl.o"
if [ -f "$RAW" ]; then
  echo "  $RAW ($(stat -c%s "$RAW") B, $(stat -c%y "$RAW"))"
  echo "  --- does the prebuilt one call pthread_cond_wait? ---"
  aarch64-none-elf-objdump -dr "$RAW" 2>/dev/null \
    | grep -A40 '<RtlEnterCriticalSection_entry>:' | grep -oE 'bl\s+[0-9a-f]+ <[^>]+>' | head -12
  echo "  (pthread_cond_wait present => the host cv.wait version is in that object)"
fi
echo DONE
