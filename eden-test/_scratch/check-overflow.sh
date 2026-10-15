set -u
S=/tmp/o.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
for pat in "total_calls=%u  distinct_sites_shown=%u" "shown_calls=%u" "HOOK NEVER REACHED" "CAPPED, more sites exist"; do
  printf "  %-42s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
grep -q "total_calls=%u  distinct_sites_shown=%u" "$S" || { echo "  FAIL the overflow-aware revision is NOT in the NRO"; exit 1; }
echo "  OK  the overflow-aware revision is in the NRO"