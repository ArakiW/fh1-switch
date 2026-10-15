set -u
S=/tmp/ac.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
for pat in "ALL ZERO AT CALL TIME" "at_call_head" "total_calls=%u  distinct_sites_shown=%u"; do
  printf "  %-42s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
grep -q "ALL ZERO AT CALL TIME" "$S" || { echo "  FAIL the at-call-head revision is NOT in the NRO"; exit 1; }
echo "  OK  the at-call-head revision is in the NRO"