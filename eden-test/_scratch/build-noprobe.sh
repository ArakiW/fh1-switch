#!/bin/bash
# Probe-free control run, take two.  Includes the recomp rebuild the first attempt skipped.
#
# WHY THE REBUILD IS MANDATORY.  The first attempt flipped -DFH1_CALL_CENSUS to 0 in
# link-trace.sh only, and the link died with
#     undefined reference to `fh1_sweep_probe(unsigned int)'
# That macro gates BOTH the probe bodies in the host TU and FH1_SWEEP in the PCH, so
# turning it off in the host TU removed the definition while the 233 recomp objects on
# disk -- built earlier with -DFH1_CALL_CENSUS=1 -- still called it.  build-all-aarch64.sh
# detects staleness by comparing .o against .cpp MTIMES ONLY: it does not look at the PCH
# and it does not look at the flags, so a flag flip cannot trigger a recomp rebuild.  That
# is the same trap as reverting a PCH edit and trusting the object files.
#
# WHY A SEPARATE OBJ DIRECTORY.  obj-aarch64/ holds the objects the ordinary build uses.
# Overwriting them would leave the working build's inputs in an unknown state, and a second
# writer on the same objects is the concurrent-writer hazard this project already paid for
# once today.  obj-noprobe/ is disjoint.
#
# CONTROLS, all asserted before the long build:
#   1. six probes off in the link INC, FH1_SETUP_MARKS still on
#   2. six probes off in the recomp INC (this is what the first attempt missed)
#   3. OBJ redirected to a disjoint directory
#   4. after the build: the recomp objects must be newer than the build start, so a
#      silently-skipped recompile cannot masquerade as a clean control
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
LAD=/work/.local/pinyon-shift/.local/generated/ladder
GEN=/work/.local/pinyon-shift/.local/generated
LINK_SRC="$LAD/link-trace.sh"
BUILD_SRC="$GEN/build-all-aarch64.sh"
LINK_VAR="$LAD/link-noprobe.sh"
BUILD_VAR="$GEN/build-all-noprobe.sh"
OUTDIR=/work/out/fh1-noprobe
OBJ="$GEN/obj-noprobe"

echo "########## 0. generate both variants ##########"
cp "$BUILD_SRC" "$BUILD_VAR"
cp "$LINK_SRC" "$LINK_VAR"

# --- recomp build variant: flip the census off, redirect OBJ -------------------
sed -i 's#^OBJ=${OBJ:-/work/.local/pinyon-shift/.local/generated/obj-aarch64}#OBJ=${OBJ:-/work/.local/pinyon-shift/.local/generated/obj-noprobe}#' "$BUILD_VAR"
sed -i 's#^LOG=${LOG:-/work/.local/pinyon-shift/.local/generated/build-all-aarch64.log}#LOG=${LOG:-/work/.local/pinyon-shift/.local/generated/build-all-noprobe.log}#' "$BUILD_VAR"
sed -i 's#^SUMMARY=${SUMMARY:-/work/.local/pinyon-shift/.local/generated/build-all-aarch64.tsv}#SUMMARY=${SUMMARY:-/work/.local/pinyon-shift/.local/generated/build-all-noprobe.tsv}#' "$BUILD_VAR"
sed -i 's/-DFH1_CALL_CENSUS=1/-DFH1_CALL_CENSUS=0/' "$BUILD_VAR"

# --- link variant: all six off, OUT disjoint ---------------------------------
sed -i 's#^OUT=/work/out/fh1-trace#OUT=/work/out/fh1-noprobe#' "$LINK_VAR"
for m in FH1_HOSTPTR_SCAN FH1_HANDLE_CENSUS FH1_WAITER_SEARCH FH1_GUEST_GAP FH1_CALL_CENSUS; do
  sed -i "s/-D$m=1/-D$m=0/g" "$LINK_VAR"
done
sed -i 's/-DFH1_CALL_CENSUS=0$/-DFH1_CALL_CENSUS=0 -DFH1_CRITSEC_PROBE=0/' "$LINK_VAR"
# link-trace.sh has NO OBJ variable: line 123 archives the recomp objects with a RELATIVE
# glob, `ls obj-aarch64/*.o`, relying on the earlier `cd "$GEN"`.  So the redirect has to
# be on that bare string, not on an assignment.  Getting this wrong makes the link archive
# the INSTRUMENTED objects into a probe-free NRO, which is a control run that measures
# nothing -- which is exactly what the control below exists to catch.
sed -i 's#obj-aarch64#obj-noprobe#g' "$LINK_VAR"

echo "--- recomp INC (build variant) ---"
grep -n 'FH1_CALL_CENSUS\|^OBJ=' "$BUILD_VAR" | sed 's/^/  /'
echo "--- link INC (link variant) ---"
grep -n 'FH1_HOSTPTR_SCAN\|FH1_CALL_CENSUS\|FH1_CRITSEC_PROBE\|FH1_SETUP_MARKS\|^OUT=\|^OBJ=' "$LINK_VAR" | sed 's/^/  /'
echo ""

echo "########## 1. controls ##########"
b_off=$(grep -cE 'FH1_(HOSTPTR_SCAN|HANDLE_CENSUS|WAITER_SEARCH|GUEST_GAP|CALL_CENSUS)=0' "$BUILD_VAR" || true)
l_off=$(grep -oE 'FH1_(HOSTPTR_SCAN|HANDLE_CENSUS|WAITER_SEARCH|GUEST_GAP|CALL_CENSUS|CRITSEC_PROBE)=0' "$LINK_VAR" | sort -u | wc -l)
echo "  probes off in recomp INC : $b_off (expect >=1 -- this is what attempt 1 missed)"
echo "  probes off in link INC   : $l_off (expect 6)"
[ "$b_off" -ge 1 ] || { echo "  FAIL: recomp INC still has CALL_CENSUS=1"; exit 1; }
[ "$l_off" -eq 6 ] || { echo "  FAIL: link INC flips incomplete"; exit 1; }
grep -q 'FH1_SETUP_MARKS=0' "$LINK_VAR" && { echo "  FAIL: SETUP_MARKS flipped"; exit 1; }
grep -q 'FH1_SETUP_MARKS=0' "$BUILD_VAR" && { echo "  FAIL: SETUP_MARKS flipped in build"; exit 1; }
echo "  SETUP_MARKS intact in both: ok"
grep -q 'obj-aarch64' "$LINK_VAR" && { echo "  FAIL: link variant still archives obj-aarch64 -- it would build a probe-free NRO from INSTRUMENTED objects"; exit 1; }
grep -q 'obj-noprobe' "$LINK_VAR" || { echo "  FAIL: link variant does not mention obj-noprobe at all"; exit 1; }
echo "  link variant archives obj-noprobe: ok"
echo "  CONTROLS PASS"
echo ""

echo "########## 2. recomp rebuild (the ~16 min part) ##########"
T0=$(date +%s)
bash "$BUILD_VAR" 2>&1 | tail -14
echo "  elapsed: $(( ($(date +%s) - T0) / 60 )) min"
echo ""
n_obj=$(ls -1 "$OBJ"/pinyon_shift_recomp.*.o 2>/dev/null | wc -l)
newest=$(ls -1t "$OBJ"/pinyon_shift_recomp.*.o 2>/dev/null | head -1)
echo "  objects in $OBJ: $n_obj"
echo "  newest: $newest"
if [ "$n_obj" -lt 230 ]; then echo "  FAIL: too few objects -- the recompile did not run"; exit 3; fi
if [ -n "$newest" ] && [ "$newest" -ot "$BUILD_VAR" ]; then
  echo "  FAIL: newest object is older than the build script -- the recompile did not happen"
  exit 3
fi
echo "  recompile freshness control: ok"
echo ""

echo "########## 3. link ##########"
rm -rf "$OUTDIR"
bash "$LINK_VAR" 2>&1 | tail -18
NRO="$OUTDIR/fh1-switch.nro"
if [ ! -f "$NRO" ]; then echo "STOP: no NRO at $NRO"; exit 4; fi
echo "built NRO: $NRO  $(stat -c%s "$NRO") B"
echo ""
echo "########## 4. probe strings must be gone; baseline string must remain ##########"
aarch64-none-elf-strings "$NRO" > /tmp/np-strings.txt
for s in 'CALL-CENSUS' 'PC-SAMPLE' 'SWEEP-TOTAL' 'OOR-IMAGE' 'CS SAMPLE'; do
  printf "  absent-expect %-14s x%s\n" "$s" "$(grep -cF "$s" /tmp/np-strings.txt || true)"
done
printf "  present-expect %-14s x%s\n" 'Pre-committed guest' "$(grep -cF 'Pre-committed guest' /tmp/np-strings.txt || true)"
grep -qF 'Pre-committed guest' /tmp/np-strings.txt || { echo "  FAIL: baseline string absent -- build is broken"; exit 5; }
leftover=$(grep -cF 'CALL-CENSUS' /tmp/np-strings.txt || true)
echo "  leftover census strings: $leftover"
echo ""
echo "NOPROBE BUILD DONE  (NRO: $NRO)"
