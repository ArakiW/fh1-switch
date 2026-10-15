#!/bin/bash
# Link, then immediately run it under Eden. Chained so the whole round is one
# notification, and so a link failure is visible as such rather than as a
# confusing "the game still crashes" report.
#
# The facade archives are NOT rebuilt: they were verified green in the previous
# round and nothing about them changed. build-verify.sh does not touch
# out/fh1-facade, so the existing archives are the ones linked.
set -u
LOG=/work/out/link-and-run.log
mkdir -p /work/out
: > "$LOG"
say() { echo "$@" | tee -a "$LOG"; }

say "########## LINK ##########"
bash /work/eden-test/build-verify.sh >>"$LOG" 2>&1
RC=$?
tail -45 "$LOG" | sed 's/^/  /'
say "  build-verify rc=$RC"
if [ "$RC" -ne 0 ]; then
  say "ABORT: the link did not produce a fresh NRO; not running it"
  say "DONE"
  exit 1
fi

say ""
say "########## staged for the host-side Eden run ##########"
NRO=/work/out/fh1-trace/fh1-switch.nro
say "  NRO: $(stat -c%s "$NRO") B"
# The title reads the blobs at runtime, so keep them beside the NRO. Eden is
# launched from the Windows host, not from this container -- powershell does not
# exist here -- so the run is a separate step.
for b in ppc_func_mappings.bin ppc_func_mappings_xmedia.bin ppc_func_mappings_speech.bin; do
  if [ -f "/work/projects/nro-slimming/stage/$b" ]; then
    cp -f "/work/projects/nro-slimming/stage/$b" /work/out/fh1-trace/
    say "  staged $b ($(stat -c%s "/work/out/fh1-trace/$b") B)"
  fi
done
say "DONE"
