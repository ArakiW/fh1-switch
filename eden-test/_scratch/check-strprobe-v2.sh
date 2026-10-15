set -u
NRO=/work/out/fh1-trace/fh1-switch.nro
echo "=== content check: which STRPROBE format strings are in the artifact? ==="
S=/tmp/nro-strings.txt
strings -a "$NRO" > "$S"
for pat in "STRPROBE calls=" "STRPROBE page state:" "NOT-IN-HEAP" "UNCOMMITTED" "TranslateVirtual returned null" "HOTGLOBAL" "BOOTGATE"; do
  n=$(grep -c -- "$pat" "$S" 2>/dev/null || true)
  printf "  %-34s x%s\n" "$pat" "$n"
done
echo
echo "  'STRPROBE page state:' is the marker for THIS revision. If it is 0, the"
echo "  page-state query did not ship and a run would print the old format."
if grep -q "STRPROBE page state:" "$S"; then
  echo "  OK   the page-state revision is in the NRO"
else
  echo "  FAIL the page-state revision is NOT in the NRO -- do not deploy"
  exit 1
fi