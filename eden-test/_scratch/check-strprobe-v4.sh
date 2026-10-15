set -u
S=/tmp/s4.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
echo "=== STRPROBE revision markers ==="
for pat in "STRPROBE call sites, whole run:" "STRPROBE window split:" "SITE %08X calls=%u" "committed+readable="; do
  printf "  %-34s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
if grep -q "STRPROBE call sites, whole run:" "$S" && grep -q "STRPROBE window split:" "$S"; then
  echo "  OK  the whole-run-tally + bucket revision is in the NRO"
else
  echo "  FAIL this revision is NOT in the NRO -- do not deploy"
  exit 1
fi