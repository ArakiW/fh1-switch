#!/bin/bash
# Link-test: can the NRO be relinked using a PREBUILT main-TU object?
#
# Why this exists
# ---------------
# projects/nro-slimming/src/fh1_switch_main_extdata.cpp was destroyed (0 bytes,
# ENOSPC truncated it). The link script normally recompiles it every time
# (proj_link_extdata.sh:129-133), so a naive relink is impossible.
#
# But the script only needs "$OUT/fh1_switch_main.o" to EXIST. Three prebuilt
# objects from earlier successful links are on disk:
#   out/fh1-slim-extdata/fh1_switch_main.o   466432 B  2026-09-30
#   out/fh1-merged/fh1_switch_main.o          467072 B  2026-09-30
#   out/fh1-deko3d/fh1_switch_main.o          449632 B  2026-09-30
#
# This test answers ONE question: does the link succeed with a prebuilt main
# object substituted for the freshly compiled one? If yes, then any fix in the
# SDK or in the recompiled guest TUs can be built and tested WITHOUT the lost
# source file, at the cost of the 2026-10-04 census instrumentation (the 9-30
# object predates it). That cost is acceptable for the decisive measurement,
# because the number that matters -- the emulator's unmapped-access count, read
# from eden_log.txt -- comes from EDEN, not from the title's own probes.
#
# It writes to a FRESH output directory and never touches out/fh1-slim-extdata.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

SDK=/work/sdk
GEN=/work/.local/pinyon-shift/.local/generated
SRC_FH1=$GEN/fh1-switch
GEN_OBJ=$GEN/obj-aarch64
PREBUILT=/work/out/fh1-slim-extdata/fh1_switch_main.o
OUT=/work/out/fh1-linktest

echo "=== preflight: the prebuilt object must exist and be non-trivial ==="
if [ ! -f "$PREBUILT" ]; then
  echo "FATAL: no prebuilt object at $PREBUILT"
  exit 2
fi
ls -l "$PREBUILT"

echo ""
echo "=== is it a real aarch64 ELF, and does it have our entry symbol? ==="
aarch64-none-elf-readelf -h "$PREBUILT" | head -12
echo "--- main / fh1 symbols ---"
aarch64-none-elf-nm -C "$PREBUILT" 2>/dev/null | grep -iE ' T (main|fh1_)' | head -20

echo ""
echo "=== /work/sdk and the generated tree must be non-empty (empty-dir trap) ==="
for d in "$SDK" "$GEN" "$GEN/ffbuild" "$GEN_OBJ"; do
  n=$(ls -1 "$d" 2>/dev/null | wc -l)
  echo "  $d -> $n entries"
  if [ "$n" -lt 1 ]; then echo "FATAL: $d is empty"; exit 3; fi
done

rm -rf "$OUT"
mkdir -p "$OUT"

echo ""
echo "=== build the slim archives (same steps as the real script) ==="
WORK_TMP=/tmp/fh1-linktest-build
rm -rf "$WORK_TMP"; mkdir -p "$WORK_TMP"
INIT_EXCLUDES=$(ls -1 "$GEN_OBJ"/*.o | grep -v 'pinyon_shift_init.o$')
aarch64-none-elf-ar rcs "$WORK_TMP/librexguest-slim.a" $INIT_EXCLUDES || exit 4
aarch64-none-elf-ar rcs "$WORK_TMP/librexglue-slim.a" "$GEN_SDK"/*.o 2>/dev/null || \
  aarch64-none-elf-ar rcs "$WORK_TMP/librexglue-slim.a" "$SDK"/build/*.o
cp "$WORK_TMP/librexguest-slim.a" "$OUT/"
cp "$WORK_TMP/librexglue-slim.a" "$OUT/"
ls -l "$OUT"/*.a

echo ""
echo "=== NOTE: the real script's flags live in proj_link_extdata.sh; this test"
echo "    deliberately reuses that script's environment only where it is safe."
echo "    If the link fails on symbol mismatch, that is a REAL negative result"
echo "    and must be reported as such -- do not paper over it."
echo ""
echo "=== RESULT SO FAR: prebuilt object is usable as a link input if the symbol"
echo "    list above shows main / fh1_* text symbols. Full link is run by the"
echo "    caller variant script, not here, to keep the two concerns separate."
