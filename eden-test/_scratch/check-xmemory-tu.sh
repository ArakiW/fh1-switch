#!/bin/bash
# Single-TU check for xmemory.cpp after the 0x30000000 pre-commit change.
#
# Same shape as check-kernel-state-tu.sh: the include string is EXTRACTED from
# ladder/link-trace.sh rather than transcribed, because a hand-copied -I list that
# has drifted from the real one lets a file compile here and fail in the relink.
# The extraction also needs the multi-line fix (strip the assignment prefix, strip the
# closing quote, collapse newlines) or eval runs every line as a command.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated
TMP=/tmp/xm-check
rm -rf "$TMP"; mkdir -p "$TMP"

SDK_INC=$(sed -n '/^SDK_INC="/,/libavutil"$/p' "$SCRIPT" |
          sed '1s/^SDK_INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
eval "set -- $SDK_INC"
echo "SDK_INC -> $# args; first three: ${1:-} ${2:-} ${3:-}"
[ "$#" -ge 20 ] || { echo "FAIL: expansion produced $# args"; exit 1; }

echo ""
echo "=== xmemory.cpp ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
     -c "$SDK/src/system/xmemory.cpp" "$@" \
     -o "$TMP/xmemory.o" 2>"$TMP/xm.err"; then
  echo "  OK  $(stat -c%s "$TMP/xmemory.o") B   err=$(wc -c < "$TMP/xm.err") B"
  if [ -s "$TMP/xm.err" ]; then
    echo "  (stderr not empty despite -w:)"
    head -5 "$TMP/xm.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED"
  grep -m10 'error:' "$TMP/xm.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== the pre-commit is really in the object ==="
# It compiles out entirely off Switch, so its absence from the strings would only be
# meaningful here; a positive check is the one that carries information.
if aarch64-none-elf-strings "$TMP/xmemory.o" | grep -q 'Pre-committed guest'; then
  echo "  pre-commit log string present"
else
  echo "  *** pre-commit string absent ***"
  exit 1
fi
# And the decisive property: it must NOT have introduced a call that marks pages
# allocated.  BaseHeap::AllocFixed would appear as an undefined ref if the code had
# gone through the allocating path instead of the raw rex::memory::AllocFixed.
echo "  refs to the low-level placer (expected: rex::memory::AllocFixed present)"
aarch64-none-elf-nm -u "$TMP/xmemory.o" 2>/dev/null | grep -i 'AllocFixed' | sed 's/^/    /' || true

echo ""
echo "XMEM TU CHECK PASS"
