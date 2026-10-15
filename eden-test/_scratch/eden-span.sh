#!/bin/bash
# Decisive: did Eden keep emulating for the full timeout, or did it stop at ~13 s?
# Eden brackets its own log lines with wall-clock seconds.
set -u
F=/work/eden-test/runs/ctrl-20261004-070214/eden_log.RUN.txt

echo "=== file ==="
ls -l "$F"
echo ""
echo "=== bracket distribution: how many lines per second-bucket ==="
grep -oE '^\[ *[0-9]+\.' "$F" 2>/dev/null | tr -d '[ ' | cut -d. -f1 | sort -n | uniq -c | tail -25
echo ""
echo "=== first and last 3 bracketed lines (raw, truncated) ==="
grep -E '^\[' "$F" 2>/dev/null | head -3 | cut -c1-110 | sed 's/^/  /'
echo "  ..."
grep -E '^\[' "$F" 2>/dev/null | tail -3 | cut -c1-110 | sed 's/^/  /'
echo ""
echo "=== last timestamp, by category ==="
for pat in 'HW.Memory' 'HW.Memory.*Unmapped' 'gpu' 'core' ; do
  last=$(grep -E "$pat" "$F" 2>/dev/null | grep -oE '^\[ *[0-9]+\.[0-9]+\]' | tail -1)
  echo "  $pat -> ${last:-none}"
done
