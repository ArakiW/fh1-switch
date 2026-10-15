set -u
S=/tmp/h4.txt
strings -a /work/out/fh1-trace/fh1-switch.nro > "$S"
grep -q "hop 4: caller of sub_82C06AD8 via the live site" "$S" || { echo "  FAIL hop-4 revision not in the NRO"; exit 1; }
echo "  OK   hop-4 revision is in the NRO"