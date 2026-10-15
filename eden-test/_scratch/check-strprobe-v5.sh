set -u
S=/tmp/s5.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
for pat in "STRPROBE AT-CALL split" "STRPROBE FLUSH-TIME" "STRPROBE call sites, whole run:"; do
  printf "  %-32s x%s\n" "$pat" "$(grep -c -- "$pat" "$S" 2>/dev/null || true)"
done
grep -q "STRPROBE AT-CALL split" "$S" || { echo "  FAIL at-call revision not in the NRO"; exit 1; }
echo "  OK  the at-call revision is in the NRO"