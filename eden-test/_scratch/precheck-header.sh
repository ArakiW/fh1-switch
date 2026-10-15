#!/bin/bash
# Verify the script is runnable BEFORE spending 45 minutes on it: bash -n, then source
# it in a dry-run mode that stops right after INC is built and prints it.
set -u
S=/work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh
echo "=== bash -n ==="
bash -n "$S" && echo "  SYNTAX OK" || { echo "  SYNTAX FAIL"; exit 1; }
echo ""
echo "=== does the INC assignment survive to the end of the string? ==="
# Take only the header (everything up to and including the closing quote of INC) and
# evaluate it, which is exactly what failed last time.
head -n "$(grep -n '^ -I\$SDK/thirdparty/simde' "$S" | cut -d: -f1)" "$S" > /tmp/hdr.sh
if bash -n /tmp/hdr.sh 2>/tmp/hdr.err; then
  ( set -u; . /tmp/hdr.sh; echo "  INC evaluated, ${#INC} chars" ) 2>&1 | tail -3
else
  echo "  HEADER SYNTAX FAIL:"; cat /tmp/hdr.err | sed 's/^/    /'; exit 1
fi
echo ""
echo "=== is FH1_CALL_CENSUS actually in INC? (this is the whole point) ==="
( set -u; . /tmp/hdr.sh; case "$INC" in *FH1_CALL_CENSUS=1*) echo "  PRESENT";; *) echo "  ABSENT - the guest hooks would compile out"; exit 1;; esac )
echo ""
echo "=== are the paths real? ==="
for v in SDK GEN OBJ; do
  p=$( ( set -u; . /tmp/hdr.sh; eval echo \$$v ) )
  [ -d "$p" ] && echo "  $v -> $p  EXISTS" || { echo "  $v -> $p  MISSING"; exit 1; }
done
echo ""
echo "=== how many TUs will it compile? ==="
n=$( ( set -u; . /tmp/hdr.sh; ls -1 "$GEN"/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l ) )
echo "  recomp .cpp under GEN: $n"
[ "$n" -gt 200 ] || { echo "  TOO FEW - the script would compile almost nothing"; exit 1; }
rm -f /tmp/hdr.sh /tmp/hdr.err
echo ""
echo "HEADER PRECHECK PASS"
