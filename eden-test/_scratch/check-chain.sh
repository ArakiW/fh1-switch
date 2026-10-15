set -u
S=/tmp/c.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
for pat in "CHAIN sub_82C06AD8" "CHAIN sub_824E2E48" "hop 2: caller of sub_82CFC530" "hop 3: caller of sub_82C06AD8"; do
  printf "  %-40s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
grep -q "hop 3: caller of sub_82C06AD8" "$S" || { echo "  FAIL the chain-tally revision is NOT in the NRO"; exit 1; }
echo "  OK  the chain-tally revision is in the NRO"