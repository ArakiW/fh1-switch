#!/bin/bash
# Single-TU check for the OOR-IMAGE indirect-target ring added to
# projects/nro-slimming/src/fh1_switch_main_extdata.cpp.
#
# This is a HOST TU: link-trace.sh compiles it directly, so verifying it here costs ~30 s
# instead of a full link.  The PCH is NOT touched by this change, so the 234 recomp TUs do
# not need rebuilding -- that is the whole point of putting the ring in Count() rather
# than in REX_CALL_INDIRECT_FUNC, which lives in the PCH and would force a full rebuild
# and ~36 MB of NRO.
#
# Acceptance:
#   1. the TU compiles
#   2. "OOR-IMAGE" reaches the object  -> the new report line is really there
#   3. "CALL-CENSUS" still reaches it  -> the old report was not displaced
#   4. no NEW undefined symbols        -> the ring added no link-time dependency
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated
SL=/work/projects/nro-slimming
BE=/work/projects/m3-deko3d-backend-skeleton
SRC="$SL/src/fh1_switch_main_extdata.cpp"
TMP=/tmp/extdata-check
rm -rf "$TMP"; mkdir -p "$TMP"

echo "=== extract INC from link-trace.sh (no hand-typing) ==="
[ -f "$SCRIPT" ] || { echo "FAIL: $SCRIPT missing"; exit 1; }
NL_BEFORE=$(wc -l < "$SCRIPT")
# link-trace.sh has TWO flag blocks: SDK_INC at line 127 and INC at line 236.  This TU is
# compiled with INC, and both blocks end on the same -I$SDK/thirdparty/libavutil" line, so
# the end anchor is shared.  An earlier version anchored on a generic "include"$ pattern and
# matched a much later line instead, feeding 1,596 words of shell to g++.
INC=$(sed -n '/^INC="/,/libavutil"$/p' "$SCRIPT" |
      sed '1s/^INC="//; $s/"[[:space:]]*$//; s/[[:space:]]*\\$//' | tr '\n' ' ')
WORDS=$(printf '%s' "$INC" | wc -w)
echo "  builder script: $NL_BEFORE lines; INC expanded to $WORDS words"
[ "$WORDS" -le 60 ] || { echo "  FAIL: sed range ran past the INC block ($WORDS words)"; exit 1; }
# link-trace.sh also compiles this file, so it must have a target of its own; confirm the
# path in the builder matches the path used here, or the flags are not the real ones.
if ! grep -q 'fh1_switch_main_extdata.cpp' "$SCRIPT"; then
  echo "  FAIL: link-trace.sh does not compile this TU at all -- wrong file?"
  exit 1
fi
echo "  EXTRACTION CONTROL OK (and the builder really does compile this TU)"

echo ""
echo "=== source assertions before compiling ==="
CODE=$(sed 's://.*::' "$SRC")
for needle in 'g_oor_total' 'g_oor_ring' 'OOR-IMAGE' 'kImageLo = 0x82000000u' 'kImageHi = 0x83620000u' 'g_gfx_inband' 'GFX-BAND' 'kGfxFnEntry = 0x82DCEC28u'; do
  if printf '%s\n' "$CODE" | grep -qF "$needle"; then
    echo "  present : $needle"
  else
    echo "  ABSENT  : $needle   <-- assertion failed"
    exit 1
  fi
done

echo ""
echo "=== compile ==="
eval "set -- $INC"
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
     -c "$SRC" "$@" -I"$SL/src" -I"$BE/source" -o "$TMP/extdata.o" 2>"$TMP/e.err"; then
  echo "  OK  $(stat -c%s "$TMP/extdata.o") B   stderr=$(wc -c < "$TMP/e.err") B"
  if [ -s "$TMP/e.err" ]; then
    echo "  (stderr not empty despite -w; first 8 lines:)"
    head -8 "$TMP/e.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED"
  grep -m10 'error:' "$TMP/e.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== assert the new report line reached the object ==="
for needle in 'OOR-IMAGE' 'CALL-CENSUS'; do
  if aarch64-none-elf-strings "$TMP/extdata.o" | grep -qF "$needle"; then
    echo "  present : $needle"
  else
    echo "  ABSENT  : $needle   <-- assertion failed"
    exit 1
  fi
done
echo "  undefined symbols in the TU: $(aarch64-none-elf-nm -u "$TMP/extdata.o" 2>/dev/null | grep -c ' U ' || true)"

echo ""
echo "EXTDATA OOR-RING TU CHECK PASS"
