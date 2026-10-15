#!/bin/bash
# Does build-all-aarch64.sh actually FAIL when the build fails?
#
# This test exists because the script used to end on `echo DONE` and therefore
# returned 0 unconditionally -- including the run where every one of the 233
# translation units failed to compile.  A caller that trusts rc believes a no-op
# rebuild was a real one, and on 2026-10-05 that is exactly how a probe edit
# "produced" two byte-identical NROs and a false A/B result.
#
# It runs the REAL script, unmodified, with a stubbed compiler on PATH.  Four
# modes, each with a pass condition that is stated as a number:
#
#   ok     -> every unit compiles and writes a fresh .o   => rc 0, "VERDICT: PASS"
#   fail   -> one unit exits 1 and writes no .o           => rc 1, "VERDICT: FAIL"
#   noobj  -> compiler exits 0 but writes NO .o           => rc 1, stale > 0
#   stale  -> compiler exits 0 but the .o is OLDER than
#             the .cpp (a failed compile leaving the
#             previous object in place)                 => rc 1, stale > 0
#
# `noobj` and `stale` are the two modes that the OLD script reported as success.
# If this test ever passes with mode=noobj or mode=stale, the assertion is gone.
set -u

SCRIPT=/work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh
WORK=/tmp/assert-test
FAKE_DKP=/tmp/fake-devkitpro
STUB=$FAKE_DKP/devkitA64/bin

rm -rf "$WORK" "$FAKE_DKP"
mkdir -p "$WORK/gen" "$WORK/obj" "$STUB"

# --- three recomp units + the init unit the script always appends -------------
for i in 0 1 2; do echo "int recomp_$i(void){return $i;}" > "$WORK/gen/pinyon_shift_recomp.$i.cpp"; done
echo "int init_fn(void){return 0;}" > "$WORK/gen/pinyon_shift_init.cpp"

# --- the stub compiler --------------------------------------------------------
cat > "$STUB/aarch64-none-elf-g++" <<'STUBEOF'
#!/bin/bash
if [ "${1:-}" = "--version" ]; then echo "stub aarch64-none-elf-g++ 0.0"; exit 0; fi
src=""; out=""; prev=""
for a in "$@"; do
  [ "$prev" = "-c" ] && src="$a"
  [ "$prev" = "-o" ] && out="$a"
  prev="$a"
done
base=$(basename "$src")
case "$MODE" in
  ok)
    printf 'STUBOBJ:%s\n' "$base" > "$out"; exit 0 ;;
  fail)
    if [ "$base" = "pinyon_shift_recomp.1.cpp" ]; then
      echo "$src:11:5: error: stubbed compile failure" >&2; exit 1
    fi
    printf 'STUBOBJ:%s\n' "$base" > "$out"; exit 0 ;;
  noobj)
    exit 0 ;;                      # claims success, produces nothing
  stale)
    printf 'STUBOBJ:%s\n' "$base" > "$out"
    touch -d '2001-01-01 00:00:00' "$out"; exit 0 ;;   # old object left behind
esac
exit 0
STUBEOF
chmod +x "$STUB/aarch64-none-elf-g++"

# aarch64-none-elf-readelf is called once for the sample-objects section
cat > "$STUB/aarch64-none-elf-readelf" <<'REOF'
#!/bin/bash
echo "Class:                             ELF64"
echo "Machine:                           AArch64"
exit 0
REOF
chmod +x "$STUB/aarch64-none-elf-readelf"

FAILED=0
run_case() {
  local mode="$1" want_rc="$2" want_verdict="$3"
  local log="$WORK/$mode.log"
  local sum="$WORK/$mode.tsv"
  rm -f "$WORK/obj"/* 2>/dev/null
  MODE="$mode" \
  DEVKITPRO="$FAKE_DKP" \
  GEN="$WORK/gen" OBJ="$WORK/obj" LOG="$log" SUMMARY="$sum" \
    bash "$SCRIPT"
  local rc=$?
  local verdict
  verdict=$(grep -o 'VERDICT: [A-Z]*' "$log" 2>/dev/null | tail -1)
  local ok=1
  [ "$rc" = "$want_rc" ] || { ok=0; echo "    rc=$rc want=$want_rc"; }
  [ "$verdict" = "$want_verdict" ] || { ok=0; echo "    verdict='$verdict' want='$want_verdict'"; }
  if [ "$ok" = 1 ]; then
    printf '  %-6s rc=%s  %-16s  PASS\n' "$mode" "$rc" "$verdict"
  else
    printf '  %-6s rc=%s  %-16s  *** FAIL ***\n' "$mode" "$rc" "$verdict"
    FAILED=$((FAILED + 1))
  fi
  # keep the numbers visible so a regression is diagnosable, not just detectable
  grep -E '^(total|ok|fail|stale) ' "$log" 2>/dev/null | sed 's/^/         /'
}

echo "=== build assertion self-test (real script, stubbed compiler) ==="
run_case ok    0 "VERDICT: PASS"
run_case fail  1 "VERDICT: FAIL"
run_case noobj 1 "VERDICT: FAIL"
run_case stale 1 "VERDICT: FAIL"

echo ""
if [ "$FAILED" -eq 0 ]; then
  echo "ALL 4 CASES PASS -- the script fails when the build fails"
  exit 0
fi
echo "$FAILED CASE(S) FAILED -- the build assertion is not holding"
exit 1
