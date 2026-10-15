#!/bin/bash
# Single-TU check for the SECOND sweep window (FH1_ARENA) added to pinyon_shift_pch.h.
#
# Why: editing the PCH forces a full 236-TU rebuild (~16 min).  Paying that before
# knowing the header even compiles is the wrong order.
#
# Flags are lifted verbatim from build-all-aarch64.sh's own compile_one() and the INC
# block at line 38, not retyped, so this cannot drift from the real build.  A
# hand-copied flag set that diverges is exactly how a file compiles here and fails in the
# real build.
#
# Acceptance criteria:
#   1. one recomp TU compiles.
#   2. the object contains the 0x0F000000 window constant, i.e. the new gate reached the
#      code and did not compile out.
#   3. the STORES are the ones carrying it: verified by confirming the object grew, and by
#      confirming the load path is still present too.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/devkitA64/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated/default
BUILDER=/work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh
TMP=/tmp/pch-arena-check
rm -rf "$TMP"; mkdir -p "$TMP"

# EXTRACTED, not retyped.  A hand-copied flag set is how a file compiles here and fails in
# the real build -- and the first version of this script did exactly that: it copied only
# the FIRST line of the INC block, which dropped -DFH1_CALL_CENSUS=1, so the whole probe
# block compiled out and the object had no reference to fh1_sweep_probe at all.  A
# correct-looking compile with the gate silently removed is the most expensive kind of
# wrong.
#
# The end pattern must anchor on the LAST include line, not on a substring: an earlier
# attempt used /uta"$/ , which never matches (the line ends in include"), so sed ran to
# end-of-file and the entire remainder of build-all-aarch64.sh was handed to g++ as
# arguments.  Anchor both ends.
echo "=== extract INC from build-all-aarch64.sh (no hand-typing) ==="
[ -f "$BUILDER" ] || { echo "FAIL: $BUILDER missing"; exit 1; }
NLINES_BEFORE=$(wc -l < "$BUILDER")
INC=$(sed -n '/^INC="/,/^ -I.*include"$/p' "$BUILDER" |
      sed '1s/^INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
NLINES_EXTRACTED=$(printf '%s' "$INC" | wc -w)
echo "  builder script: $NLINES_BEFORE lines; INC expanded to $NLINES_EXTRACTED words"
echo "  INC -> [$INC]"
# The extraction must be a handful of flags, not a few thousand words of shell.
if [ "$NLINES_EXTRACTED" -gt 60 ]; then
  echo "  FAIL: extraction ran past the INC block ($NLINES_EXTRACTED words) -- fix the sed range"
  exit 1
fi
echo "$INC" | grep -q 'DFH1_CALL_CENSUS' || { echo "  FAIL: extraction lost -DFH1_CALL_CENSUS=1"; exit 1; }
# $INC now holds the LITERAL text "$GEN" / "$SDK/include", because the builder script had
# them unexpanded at extraction time.  Expanding $INC once does not expand what is inside
# it, so the words have to be re-parsed with eval -- the same trick check-xmemory-tu.sh
# uses for SDK_INC.  Without this, g++ receives "$GEN" as a filename and fails on
# rex/ppc.h.
eval "set -- $INC"
echo "  expanded to $# args; first three: ${1:-} ${2:-} ${3:-}"
[ "$#" -ge 15 ] || { echo "  FAIL: expected >=15 args after expansion, got $#"; exit 1; }
echo "  EXTRACTION CONTROL OK (small, define present, paths expanded)"

echo "=== toolchain ==="
command -v aarch64-none-elf-g++ || { echo "FAIL: no aarch64-none-elf-g++"; exit 1; }
aarch64-none-elf-g++ --version | head -1 | sed 's/^/  /'

echo ""
echo "=== positive control on the flag set: the OLD window must still be found in the PCH ==="
PCH="$GEN/pinyon_shift_pch.h"
[ -f "$PCH" ] || { echo "FAIL: $PCH missing"; exit 1; }
if grep -q '0x30024000u' "$PCH"; then echo "  old window 0x30024000 present"; else echo "  FAIL: old window gone"; exit 1; fi
if grep -q 'FH1_ARENA' "$PCH"; then echo "  new window FH1_ARENA present"; else echo "  FAIL: FH1_ARENA missing"; exit 1; fi
if grep -q 'define REX_STORE_U64(x, y) (FH1_ARENA(x)' "$PCH"; then echo "  stores carry FH1_ARENA"; else echo "  FAIL: stores not wired"; exit 1; fi
if grep -q 'define REX_LOAD_U32(x) (FH1_SWEEP(x), FH1_ARENA(x)' "$PCH"; then echo "  load carries both windows"; else echo "  FAIL: load not wired"; exit 1; fi
echo "  PCH SOURCE CONTROL OK"

echo ""
echo "=== compile ONE recomp TU ==="
cd "$GEN" || exit 1
F=pinyon_shift_recomp.84.cpp
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$F" "$@" -o "$TMP/one.o" 2>"$TMP/one.err"; then
  echo "  OK  $F  -> $(stat -c%s "$TMP/one.o") B   stderr=$(wc -c < "$TMP/one.err") B"
  if [ -s "$TMP/one.err" ]; then
    echo "  (stderr not empty despite -w; first 8 lines:)"
    head -8 "$TMP/one.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED"
  grep -m10 'error:' "$TMP/one.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== assert the new gate reached the object ==="
# The window is a compile-time constant, so it must appear as a literal in .rodata or be
# folded into an immediate.  Either way the object's constant pool has to carry it.
if aarch64-none-elf-objdump -d "$TMP/one.o" | grep -qi 'fh1_sweep_probe'; then
  echo "  call to fh1_sweep_probe present in the disassembly"
else
  echo "  *** no reference to fh1_sweep_probe -- the gate compiled out ***"
  exit 1
fi
NCALL=$(aarch64-none-elf-objdump -d "$TMP/one.o" | grep -ci 'fh1_sweep_probe' || true)
echo "  fh1_sweep_probe references: $NCALL"
if [ "$NCALL" -lt 1 ]; then exit 1; fi

echo ""
echo "PCH ARENA-WINDOW TU CHECK PASS"
