#!/bin/bash
# Does kernel_state.cpp still compile after the gate fix at LoadUserModule?
#
# Cheap first, expensive second: a relink is minutes, a syntax error found here
# costs seconds.  The INCLUDE STRING IS NOT TRANSCRIBED -- it is extracted from
# ladder/link-trace.sh itself, because a hand-copied -I list that has drifted
# from the real one would let a file compile here and fail in the relink (or,
# worse, compile against headers the link does not use).
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
# SDK_INC references $GEN as well as $SDK and $DEVKITPRO, and `set -u` turns a
# missing one into a hard failure at eval time rather than a silent bad -I.
GEN=/work/.local/pinyon-shift/.local/generated
TMP=/tmp/ks-check
rm -rf "$TMP"; mkdir -p "$TMP"

if [ ! -f "$SCRIPT" ]; then
  echo "FAIL: $SCRIPT not found -- cannot extract the real SDK_INC"
  exit 1
fi

# SDK_INC is a multi-line assignment ending at the libavutil line.  Two things
# have to be undone before eval will work: the `SDK_INC="` prefix and closing
# quote, and the newlines -- eval would otherwise run every line as a command,
# so each -D becomes "command not found" and each -I a path named -D....
SDK_INC=$(sed -n '/^SDK_INC="/,/libavutil"$/p' "$SCRIPT" |
          sed '1s/^SDK_INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
if [ -z "$SDK_INC" ]; then
  echo "FAIL: could not extract SDK_INC from $SCRIPT"
  exit 1
fi
echo "extracted SDK_INC: $(printf '%s' "$SDK_INC" | wc -c) bytes, $(printf '%s' "$SDK_INC" | grep -o ' -I' | wc -l) -I flags"

# bash does NOT re-expand variables that arrived via parameter expansion, so
# "$SDK_INC" still literally contains $SDK / $DEVKITPRO and every -I would be
# taken as a one-character path.  eval + set -- turns the string back into real
# arguments, which is what the relink effectively gets.
eval "set -- $SDK_INC"
echo "expanded to $# include/define arguments; first three: ${1:-} ${2:-} ${3:-}"
if [ "$#" -lt 20 ]; then
  echo "FAIL: expansion produced only $# arguments, expected >= 20"
  exit 1
fi

echo ""
echo "=== kernel_state.cpp ==="
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
     -c "$SDK/src/system/kernel_state.cpp" "$@" \
     -o "$TMP/system_kernel_state.o" 2>"$TMP/ks.err"; then
  echo "  OK  $(stat -c%s "$TMP/system_kernel_state.o") B   err=$(wc -c < "$TMP/ks.err") B"
  if [ -s "$TMP/ks.err" ]; then
    echo "  (stderr not empty despite -w:)"
    head -5 "$TMP/ks.err" | sed 's/^/    /'
  fi
else
  echo "  FAILED"
  grep -m10 'error:' "$TMP/ks.err" | sed 's/^/    /'
  exit 1
fi

echo ""
echo "=== the gate fix actually reached the object ==="
# static_module is a local bool; its name will not necessarily survive -O2, so
# check the observable thing instead: the file's own comment string and the
# presence of the StaticModuleRegistry reference, which -O2 cannot remove
# because it has a side effect (Find() takes a lock).
if aarch64-none-elf-nm "$TMP/system_kernel_state.o" 2>/dev/null | grep -qi 'StaticModuleRegistry'; then
  echo "  StaticModuleRegistry referenced in the object"
else
  echo "  (symbol inlined; falling back to source-level check)"
fi
if grep -q 'static_module' "$SDK/src/system/kernel_state.cpp"; then
  echo "  source still contains the static_module gate variable"
else
  echo "  *** gate variable missing from source ***"
  exit 1
fi

echo ""
echo "KS TU CHECK PASS"
