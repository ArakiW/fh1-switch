#!/bin/bash
# One-shot: rebuild the facades (xstart rename + register-thunk weakening),
# then relink the trace NRO. Chained so the result arrives as one notification.
#
# Everything is teed to /work/out/rebuild-facades-and-link.log as it goes.
# The previous run buffered all output and was killed at the 50-minute
# container timeout having produced nothing at all -- the log is how the next
# timeout stays diagnosable.
#
# Written as a file rather than an inline `docker run -lc "..."`: PowerShell
# corrupts quotes, $(...) and < inside such a command line.
set -u
LOG=/work/out/rebuild-facades-and-link.log
mkdir -p /work/out
: > "$LOG"

say() { echo "$@" | tee -a "$LOG"; }

say "########## PART 1/2: facades ##########"
bash /work/eden-test/ladder-facade/build-facades.sh >>"$LOG" 2>&1
RC1=$?
tail -45 "$LOG" | sed 's/^/  /'
say "  build-facades rc=$RC1"
if [ "$RC1" -ne 0 ]; then
  say "ABORT: the facade build failed; not relinking against stale archives"
  say "DONE"
  exit 1
fi

say ""
say "########## verify the rename and the weakening actually took effect ##########"
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
for m in xmedia speech; do
  A=/work/out/fh1-facade/librex-facade-$m.a
  say "  [$m] $(stat -c%s "$A" 2>/dev/null || echo MISSING) B"
  say -n "    xstart_$m defined (want >0): "
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk -v s="xstart_$m" 'NF>=3 && $NF==s {c++} END {print c+0}' | tee -a "$LOG"
  say -n "    bare xstart present (want 0): "
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF=="xstart" {c++} END {print c+0}' | tee -a "$LOG"
  say -n "    strong thunks left, bare+__imp__ (want 0): "
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}' | tee -a "$LOG"
  say -n "    weak thunks, bare+__imp__: "
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[WV]$/ {c++} END {print c+0}' | tee -a "$LOG"
  say -n "    guest functions (sub_8x bare+__imp__, want >0): "
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF ~ /^(__imp__)?sub_8[89]/ {c++} END {print c+0}' | tee -a "$LOG"
done

say ""
say "########## PART 2/2: link ##########"
bash /work/eden-test/build-verify.sh >>"$LOG" 2>&1
RC2=$?
tail -60 "$LOG" | sed 's/^/  /'
say "  build-verify rc=$RC2"
say "DONE"
