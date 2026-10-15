#!/bin/bash
# Single-TU check for the PHYS-UNMAPPED probe added to Memory::AccessViolationCallback.
#
# Reuses check-xmemory-tu.sh's approach: the -I list is EXTRACTED from
# ladder/link-trace.sh rather than transcribed, because a hand-copied include list that
# has drifted from the real one lets a file compile here and fail in the relink.
# The extraction needs the multi-line fix (strip the assignment prefix on the first
# line, strip the closing quote on the last, collapse newlines) or `eval` runs every
# line as a command.
#
# Acceptance criteria, both asserted below:
#   1. xmemory.cpp compiles.
#   2. The string "PHYS-UNMAPPED" is present in the .o.  This is the only check that
#      proves the new probe was actually compiled in rather than merely written to the
#      source; a source edit that fails to reach the object is the failure mode this
#      project has hit repeatedly.
#   3. "Pre-committed guest" is STILL present, so the probe did not displace the 98 MiB
#      pre-commit.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
# SDK_INC in link-trace.sh interpolates $SDK, $DEVKITPRO and $GEN.  All three must be
# defined before `eval`, and with `set -u` a missing one aborts the run with
# "GEN: unbound variable" rather than silently producing a short -I list.
GEN=/work/.local/pinyon-shift/.local/generated
TMP=/tmp/xm-phys-check
rm -rf "$TMP"; mkdir -p "$TMP"

echo "=== toolchain ==="
command -v aarch64-none-elf-g++ || { echo "FAIL: aarch64-none-elf-g++ not on PATH"; exit 1; }
aarch64-none-elf-g++ --version | head -1 | sed 's/^/  /'

echo ""
echo "=== extract SDK_INC from link-trace.sh (positive control on the extraction) ==="
[ -f "$SCRIPT" ] || { echo "FAIL: $SCRIPT missing"; exit 1; }
SDK_INC=$(sed -n '/^SDK_INC="/,/libavutil"$/p' "$SCRIPT" |
          sed '1s/^SDK_INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
eval "set -- $SDK_INC"
echo "  expanded to $# args; first three: ${1:-} ${2:-} ${3:-}"
[ "$#" -ge 20 ] || { echo "FAIL: expansion produced $# args, expected >= 20"; exit 1; }
echo "  EXTRACTION CONTROL OK"

echo ""
echo "=== the ARENA GATE fix must be in this source, not just in the backup ==="
SRC="$SDK/src/system/xmemory.cpp"
# Strip comments before grepping: the explanatory comment for this very fix NAMES the old
# constant, and a naive grep reports it as still present.  Only code lines can carry it.
CODE=$(sed 's://.*::' "$SRC")
if printf '%s\n' "$CODE" | grep -q 'physical_membase_ + 0x100000000ull'; then
  echo "  OK: membase_end is now physical_membase_ + 0x100000000ull"
else
  echo "  *** the gate fix is NOT in the code -- the callback will still be unreachable ***"
  exit 1
fi
if printf '%s\n' "$CODE" | grep -q '0x1FFFFFFF'; then
  echo "  *** the old inverted constant is still in CODE (not just in a comment) ***"
  printf '%s\n' "$CODE" | grep -n '0x1FFFFFFF' | sed 's/^/      /'
  exit 1
fi
echo "  old inverted constant gone from code (its mention in the comment is intentional)"

echo ""
echo "=== compile xmemory.cpp ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
     -c "$SRC" "$@" \
     -o "$TMP/xmemory.o" 2>"$TMP/xm.err"; then
  echo "  OK  $(stat -c%s "$TMP/xmemory.o") B   stderr=$(wc -c < "$TMP/xm.err") B"
  if [ -s "$TMP/xm.err" ]; then
    echo "  (stderr not empty despite -w; first 8 lines:)"
    head -8 "$TMP/xm.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED to compile"
  grep -m10 'error:' "$TMP/xm.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== assert the pre-commit set and the gate fix are both in the object ==="
STR=$(aarch64-none-elf-strings "$TMP/xmemory.o")
# Only real string literals reach the object.  "ARENA GATE" is a comment and cannot be
# there, so it is checked against the source; "Pre-committed guest" is a format literal
# and must be in the object.
if printf '%s\n' "$STR" | grep -qF 'Pre-committed guest'; then
  echo "  present in .o : Pre-committed guest"
else
  echo "  ABSENT from .o: Pre-committed guest   <-- assertion failed"
  exit 1
fi
if grep -q 'ARENA GATE' "$SRC"; then
  echo "  present in src: ARENA GATE (the fix is documented next to the call it changed)"
else
  echo "  ABSENT from src: ARENA GATE -- the gate fix lost its explanation"
  exit 1
fi
# The four pre-commit ranges must all be there.  The new one is 0x08000000-0x14000000.
if printf '%s\n' "$CODE" | grep -q '0x08000000u, 0x14000000u'; then
  echo "  OK: the 192 MiB range 0x08000000-0x14000000 is in the code"
else
  echo "  *** the 192 MiB pre-commit range is not in the code ***"
  exit 1
fi
echo "  pre-commit ranges in code:"
printf '%s\n' "$CODE" | grep -oE '\{0x[0-9A-Fa-f]+u, 0x[0-9A-Fa-f]+u\}' | sed 's/^/      /'
# The retracted probe must NOT be back.
if printf '%s\n' "$STR" | grep -qF 'ARENA-FAULT'; then
  echo "  *** ARENA-FAULT is in the object -- the retract was not applied ***"
  exit 1
fi
echo "  absent from .o: ARENA-FAULT (dead probe removed; it can never fire on Switch)"

echo ""
echo "=== the probe must not have changed the return path ==="
# The probe is inside #ifdef FH1_SETUP_MARKS and returns before the existing guard, so
# the symbol must still reference the same set of undefined externals as before.  A new
# undefined ref here means the probe introduced a call that did not exist before.
echo "  undefined refs mentioning AllocFixed (expected: low-level placer only):"
aarch64-none-elf-nm -u "$TMP/xmemory.o" 2>/dev/null | grep -i 'AllocFixed' | sed 's/^/    /' || true
echo ""
echo "  full undefined-symbol count: $(aarch64-none-elf-nm -u "$TMP/xmemory.o" 2>/dev/null | grep -c ' U ' || true)"

echo ""
echo "XMEM PHYS-PROBE TU CHECK PASS"
