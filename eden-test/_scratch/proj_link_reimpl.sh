#!/bin/bash
# Full link of the reimplemented entry TU, into a fresh output dir, RESUMABLE.
#
# WHY RESUMABLE: Docker Desktop on this box crash-loops, and the full link takes
# roughly ten minutes (archives, then a 2.3 MB kHostTable.cpp, then ld on a ~90 MB
# output with ~10 MB of relocations). The first attempt died with
#   error waiting for container: unexpected EOF   (docker rc=125)
# after building nothing. Without resume guards every retry pays the whole ten
# minutes and is likely to die at the same place again.
#
# Each expensive step is skipped when its output already exists AND is newer than
# every input it depends on. That makes a retry cheap after a crash, and still
# correct after a source change: touch a source, the guard fails, the step re-runs.
#
# THE ONE DELIBERATE DIFFERENCE from projects/nro-slimming/scripts/proj_link_extdata.sh
# is the OUT line. Every flag, archive and link argument is byte-identical, so this
# is the real build path, not a reduced one. It compiles the real source; it does
# NOT substitute a prebuilt object (unlike _scratch/proj_link_with_stubs.sh, which
# was a dead end -- the 2026-09-30 object has ABI drift and dies 4.2 s in).
#
# Why a fresh dir: out/fh1-slim-extdata still holds the 2026-09-30 delivery and this
# workspace has no git, so an overwrite there would be unrecoverable.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

SDK=/work/sdk
GEN=/work/.local/pinyon-shift/.local/generated
SRC_FH1=$GEN/fh1-switch
GEN_OBJ=$GEN/obj-aarch64
GEN_SDK=$GEN/sdk-obj
STAGE=/work/projects/nro-slimming/stage
OUT=/work/out/fh1-reimpl          # REDIRECTED: must not clobber out/fh1-slim-extdata
MAIN_SRC=/work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp
KHT_SRC="$STAGE/kHostTable.cpp"

# newer() : 0 if $1 is at least as new as every file in $2
newer() {
  [ -f "$1" ] || return 1
  local out="$1"; shift
  local f
  for f in "$@"; do
    [ -e "$f" ] || return 1
    [ "$out" -nt "$f" ] || return 1
  done
  return 0
}

mkdir -p "$OUT"

echo "=== inputs ==="
echo "  recompiled XEX objects: $(ls -1 "$GEN_OBJ"/*.o 2>/dev/null | wc -l)"
echo "  ReXGlue runtime objs : $(ls -1 "$GEN_SDK"/*.o 2>/dev/null | wc -l)"
ls -l "$KHT_SRC" "$MAIN_SRC" "$STAGE/ppc_func_mappings.bin" 2>/dev/null

echo ""
echo "=== [1/4] slim archives ==="
WORK_TMP=/tmp/fh1-reimpl-build
if newer "$OUT/librexguest-slim-extdata.a" "$GEN_OBJ"/*.o 2>/dev/null; then
  echo "  SKIP librexguest archive (up to date)"
else
  rm -rf "$WORK_TMP"; mkdir -p "$WORK_TMP"
  INIT_EXCLUDES=$(ls -1 "$GEN_OBJ"/*.o | grep -v 'pinyon_shift_init.o$')
  aarch64-none-elf-ar rcs "$WORK_TMP/librexguest-slim-extdata.a" $INIT_EXCLUDES || exit 4
  cp "$WORK_TMP/librexguest-slim-extdata.a" "$OUT/"
  echo "  slim guest archive: $(stat -c%s "$OUT/librexguest-slim-extdata.a") B"
fi
if newer "$OUT/librexglue-slim-extdata.a" "$GEN_SDK"/*.o 2>/dev/null; then
  echo "  SKIP librexglue archive (up to date)"
else
  rm -rf "$WORK_TMP"; mkdir -p "$WORK_TMP"
  aarch64-none-elf-ar rcs "$WORK_TMP/librexglue-slim-extdata.a" "$GEN_SDK"/*.o || exit 4
  cp "$WORK_TMP/librexglue-slim-extdata.a" "$OUT/"
  echo "  slim sdk  archive: $(stat -c%s "$OUT/librexglue-slim-extdata.a") B"
fi

echo ""
echo "=== [2/4] compile kHostTable.cpp ==="
if newer "$OUT/kHostTable.o" "$KHT_SRC" "$STAGE/ppc_func_mappings.bin" 2>/dev/null; then
  echo "  SKIP kHostTable.o (up to date)"
else
  cd "$GEN" || exit 1
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC $SLIM_FLAGS \
    -c "$KHT_SRC" "${FLAGS[@]}" \
    -o "$OUT/kHostTable.o" 2>"$OUT/kHostTable.err" || {
      echo "kHostTable.cpp FAILED"; head -25 "$OUT/kHostTable.err"; exit 1;
    }
  echo "  kHostTable.o OK ($(stat -c%s "$OUT/kHostTable.o") B)"
fi

echo ""
echo "=== [3/4] compile the reimplemented main.cpp ==="
if newer "$OUT/fh1_switch_main.o" "$MAIN_SRC" 2>/dev/null; then
  echo "  SKIP fh1_switch_main.o (up to date)"
else
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC $SLIM_FLAGS \
    -c "$MAIN_SRC" "${FLAGS[@]}" \
    -o "$OUT/fh1_switch_main.o" 2>"$OUT/main.err" || {
      echo "fh1_switch_main_extdata.cpp FAILED"; head -25 "$OUT/main.err"; exit 1;
    }
  echo "  fh1_switch_main.o OK ($(stat -c%s "$OUT/fh1_switch_main.o") B)"
fi
if [ -s "$OUT/main.err" ]; then echo "  main.err had $(wc -l < "$OUT/main.err") diagnostic line(s)"; fi

echo ""
echo "=== [4/4] link ==="
if newer "$OUT/fh1-switch.nro" "$OUT/fh1_switch_main.o" "$OUT/kHostTable.o" \
     "$OUT/librexguest-slim-extdata.a" "$OUT/librexglue-slim-extdata.a" 2>/dev/null; then
  echo "  SKIP link (NRO up to date)"
else
  cd "$GEN" || exit 1
  aarch64-none-elf-g++ \
    -specs=$DEVKITPRO/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -Wl,--nx-module-name=fh1-switch \
    -Wl,-z,nopack-relative-relocs \
    -Wl,--gc-sections \
    -L "$GEN/ffbuild" \
    -L $DEVKITPRO/portlibs/switch/lib \
    -L $DEVKITPRO/libnx/lib \
    -o "$OUT/fh1-switch.elf" \
    -Wl,--start-group "$OUT/librexglue-slim-extdata.a" "$OUT/librexguest-slim-extdata.a" \
    "$GEN"/ffbuild/libavcodec.a "$GEN"/ffbuild/libavutil.a \
    "$OUT/kHostTable.o" "$OUT/fh1_switch_main.o" -Wl,--end-group \
    -Wl,--whole-archive -lrexgenerated -Wl,--no-whole-archive \
    -Wl,-Map="$OUT/link.map" 2>"$OUT/link.err" || {
      echo "LINK FAILED"; head -30 "$OUT/link.err"; exit 1;
    }
  echo "  LINK OK"
  ls -l "$OUT/fh1-switch.elf"
  aarch64-none-elf-elf2nro "$OUT/fh1-switch.elf" "$OUT/fh1-switch.nro" \
      "$OUT/fh1-switch.nacp" --nacp="$STAGE/fh1-switch.nacp" 2>"$OUT/elf2nro.err" || {
      echo "elf2nro FAILED"; head -10 "$OUT/elf2nro.err"; exit 1; }
  echo "  NRO: $(stat -c%s "$OUT/fh1-switch.nro") B"
fi

echo ""
echo "=== [5/5] SD-card payload ==="
if [ -f "$STAGE/ppc_func_mappings.bin" ] && [ ! -f "$OUT/ppc_func_mappings.bin" ]; then
  cp "$STAGE/ppc_func_mappings.bin" "$OUT/"
fi
ls -l "$OUT/ppc_func_mappings.bin" 2>/dev/null
echo "DONE"
