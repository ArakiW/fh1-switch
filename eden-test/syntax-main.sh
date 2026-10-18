#!/bin/bash
# Syntax-only check of fh1_switch_main_extdata.cpp.
#
# WHY THIS EXISTS: the previous attempt burned ~25 minutes of wall clock compiling
# all of step 1 before main.cpp turned out to have three trivial errors (a comment
# block whose first line had lost its "//", parameters attached to the wrong
# function, and two namespace-less calls).  Step 1 does not depend on this file, so
# a syntax error in it should never again be discovered 25 minutes late.
#
# DISCIPLINE: $INC and $SLIM_FLAGS are NOT retyped here.  They are extracted from
# the real build script with sed, because a hand-copied $INC is exactly how a TU
# change ends up "verified" against flags the real build never uses.
set -u
LAD=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
SL=/work/projects/nro-slimming

# Same environment the real script sets up at its top (lines 28-29), so the
# cross compiler resolves. Without this the first version died with
# "aarch64-none-elf-g++: command not found" -- a false failure that looks exactly
# like a broken source.
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue

# INC spans lines 247..262 in the real script; SLIM_FLAGS is the next assignment.
#
# EVAL THE ASSIGNMENT ITSELF, verbatim.  Two bugs lived here, both of which look
# like a broken source file rather than a broken check:
#
#  1. sed returns UNEXPANDED text, and bash does not expand variables inside an
#     expanded value -- so `$DEVKITPRO/libnx/include` reached the compiler as a
#     literal, and the answer was "fatal error: switch.h: No such file".
#     Fixed by re-running the assignment, which is what the real script does.
#  2. sed's range STARTS on the line `INC="-D__SWITCH__ ...`, so the captured text
#     already begins with `INC=`. Writing `eval "INC=$RAW_INC"` therefore assigned
#     the value `INC="-D__SWITCH__ ...` -- the first flag the compiler saw was the
#     literal token `INC="-D__SWITCH__`, `-D__SWITCH__` was never defined, and the
#     failure surfaced 60 lines deep as
#     "rex/platform.h:50: #error Unsupported target OS."
#     Fixed by evaluating the captured line AS IS, with no prefix of my own.
RAW_INC=$(sed -n '/^INC="/,/-I\$SDK\/thirdparty\/libavutil"$/p' "$LAD")
RAW_SLIM=$(sed -n 's/^SLIM_FLAGS="\(.*\)"$/\1/p' "$LAD")

if [ -z "$RAW_INC" ] || [ -z "$RAW_SLIM" ]; then
  echo "*** could not extract INC/SLIM_FLAGS from $LAD -- refusing to guess"
  exit 1
fi
case "$RAW_INC" in
  INC=*) ;;
  *) echo "*** extracted INC text does not start with 'INC=' -- extraction is wrong"; exit 1 ;;
esac
eval "$RAW_INC"
SLIM=$RAW_SLIM

echo "extracted INC from $LAD ($(echo "$INC" | wc -l) lines), SLIM_FLAGS='$SLIM'"
echo "--- first 6 flags the compiler will see (must include -D__SWITCH__) ---"
n=0
for f in $INC; do echo "  $f"; n=$((n + 1)); [ $n -ge 6 ] && break; done
echo "--- sanity checks ---"
case " $INC " in
  *" -D__SWITCH__ "*) echo "  OK   -D__SWITCH__ is present (platform.h will take the Switch branch)" ;;
  *) echo "  *** FAIL: -D__SWITCH__ missing"; exit 1 ;;
esac
if echo "$INC" | grep -q '\$[A-Za-z_]'; then
  echo "  *** FAIL: INC still contains unexpanded variables"; exit 1
fi
echo "  OK   no unexpanded \$ left"
ls -d "$DEVKITPRO/libnx/include" >/dev/null 2>&1 \
  && echo "  OK   $DEVKITPRO/libnx/include exists" \
  || { echo "  *** FAIL: libnx include missing"; exit 1; }

# Both translation units are checked, because the second one was left out of the
# first version of this script and a change to it would again have been discovered
# 25 minutes late, in step 1's wake.  Both use the same $INC and $SLIM_FLAGS in
# link-trace.sh (steps 2.1 and 2.4).
rc=0
for tu in src/fh1_switch_main_extdata.cpp src/fh1_handle_census.cpp \
          src/fh1_waiter_search.cpp src/fh1_graphics_probe.cpp; do
  echo "--- -fsyntax-only $tu ---"
  if ! aarch64-none-elf-g++ -std=gnu++23 -fsyntax-only -w -fPIC $SLIM \
        "$SL/$tu" $INC 2>&1 | head -30; then
    :
  fi
  aarch64-none-elf-g++ -std=gnu++23 -fsyntax-only -w -fPIC $SLIM \
    "$SL/$tu" $INC
  r=$?
  if [ $r -ne 0 ]; then
    echo "SYNTAX FAILED in $tu (rc=$r)"
    rc=1
  else
    echo "SYNTAX OK  $tu"
  fi
done
exit $rc
