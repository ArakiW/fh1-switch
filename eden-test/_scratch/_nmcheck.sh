#!/bin/bash
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
SCRIPT=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SDK=/work/.local/pinyon-shift/.local/rexglue
GEN=/work/.local/pinyon-shift/.local/generated
INC=$(sed -n '/^INC="/,/libavutil"$/p' "$SCRIPT" | sed '1s/^INC="//; $s/"[[:space:]]*$//' | tr '\n' ' ')
eval "set -- $INC"
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
  -c /work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp "$@" -o /tmp/m.o 2>/tmp/m.err || {
  echo COMPILE_FAILED; head -5 /tmp/m.err; exit 1; }
echo "object: $(stat -c%s /tmp/m.o) B"
echo "--- undefined refs to dispatcher entry points (these prove the calls exist) ---"
aarch64-none-elf-nm -u /tmp/m.o | grep -Ei 'RegisterModule|InitializeFunctionTable|RegisterTable|RegisterXMedia|RegisterSpeech' | sed 's/^/  /'
echo "--- strings unique to the new code ---"
aarch64-none-elf-strings /tmp/m.o | grep -E 'module range (NOT )?registered|InitializeFunctionTable refused|functions registered' | sed 's/^/  /'