set -u
NRO=/work/out/fh1-trace/fh1-switch.nro
S=/tmp/s3.txt
strings -a "$NRO" > "$S"
echo "=== which STRPROBE markers are in the artifact? ==="
for pat in "STRPROBE call sites:" "SITE %08X rows=" "site=%08X" "distinct-addr="; do
  printf "  %-28s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
if grep -q "STRPROBE call sites:" "$S" && grep -q "SITE %08X rows=" "$S"; then
  echo "  OK   the call-site revision is in the NRO"
else
  echo "  FAIL the call-site revision is NOT in the NRO -- do not deploy"
  exit 1
fi