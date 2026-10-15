#!/bin/bash
# 13 heartbeats in a 300-second run.  Two very different causes:
#   (a) the host is slow / the probe starves the heartbeat  -> Eden log spans ~300 s
#   (b) the guest is stuck and never reaches the title loop -> Eden log ends near 13 s
# Eden brackets its own timestamps, so its last timestamp is the wall clock reached.
# Heartbeat count is a PROGRESS measure, not a time measure.
set -u
L=/work/tools/Eden-Windows-v0.2.1-pgo/user/eboot.log
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc

echo "=== what log files does the Eden user dir actually have? ==="
ls -1 /work/tools/Eden-Windows-v0.2.1-pgo/user/*.log 2>/dev/null
echo ""
for f in /work/tools/Eden-Windows-v0.2.1-pgo/user/*.log; do
  [ -f "$f" ] || continue
  first=$(grep -oE '^\[ *[0-9]+\.[0-9]+\]' "$f" 2>/dev/null | head -1)
  last=$(grep  -oE '^\[ *[0-9]+\.[0-9]+\]' "$f" 2>/dev/null | tail -1)
  lines=$(grep -cE '^\[ *[0-9]+\.[0-9]+\]' "$f" 2>/dev/null)
  echo "  $(basename "$f")  brackets=$lines  first=$first  last=$last"
done
echo ""
echo "=== guest-side progress: highest seq= value on the alive line ==="
echo "  alive count: $(grep -c 'alive' "$S/fh1_trace.log")"
grep 'alive' "$S/fh1_trace.log" | tail -1
echo ""
echo "=== the run directory the harness just archived ==="
d=$(ls -1d /work/eden-test/runs/ctrl-* 2>/dev/null | tail -1)
echo "  $d"
if [ -n "$d" ]; then
  ls -l "$d" 2>/dev/null
fi
