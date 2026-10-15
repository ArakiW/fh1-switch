# Namespace: run devkitPro Switch homebrew headlessly in an emulator so we stop
# burning real-hardware runs on questions an emulator can answer.
#
# Eden 0.2.1 is the primary. Eden ships an nand/sdmc user tree:
#   user\keys\prod.keys              (present, 15834 B)
#   user\sdmc\switch\<name>\<name>.nro
#   user\cache\launched.json
# `eden-cli.exe -g <nro>` runs a homebrew and streams the log to stdout.
#
# A deko3d NRO will NOT render in Eden (NVN is stubbed) — the point is to catch
# the classes of failure that would otherwise cost a real-device round trip:
#   * the NRO does not load at all            (wrong container / ASET / NRO0)
#   * it faults before the first frame        (startup ordering, heap, stack)
#   * it faults during graphics setup         (device/queue/swapchain)
# and to read console/stdout output that the real device never shows.
#
# Usage:
#   emu-edenvm.sh put   <nro> [name]     copy an NRO into the emulated sdmc
#   emu-edenvm.sh run   [name] [secs]     run it headless, print the log
#   emu-edenvm.sh list                    show what is installed
set -uo pipefail

EDEN="${EDEN_HOME:-E:/Eden}"
CLI="$EDEN/eden-cli.exe"
SDMC="$EDEN/user/sdmc/switch"
CACHE="$EDEN/user/cache/launched.json"
LOGDIR="$EDEN/user/log"

mkdir -p "$SDMC" "$LOGDIR"

cmd_put() {
  local nro="$1" name="${2:-$(basename "${1%.nro}")}"
  [ -f "$nro" ] || { echo "no such file: $nro" >&2; return 1; }
  mkdir -p "$SDMC/$name"
  cp -f "$nro" "$SDMC/$name/$name.nro"
  echo "installed $name -> $SDMC/$name/$name.nro ($(stat -c%s "$SDMC/$name/$name.nro") B)"
}

cmd_run() {
  local name="${1:-fh1demo}" secs="${2:-25}"
  local nro="$SDMC/$name/$name.nro"
  [ -f "$nro" ] || { echo "not installed: $name" >&2; return 1; }
  [ -f "$CLI" ]  || { echo "missing $CLI" >&2; return 1; }

  echo "=== running $name for ${secs}s in Eden ==="
  # Eden's -g takes a path; it also needs the user dir on PATH for its DLLs.
  PATH="$(dirname "$CLI"):$PATH" \
  timeout "${secs}s" "$CLI" -g "$nro" 2>&1 | tail -120
  local rc=$?
  echo "--- exit: $rc (124 = timed out, which is normal for a render loop) ---"
  if [ -f "$LOGDIR/eden_log.txt" ]; then
    echo "--- last 40 lines of eden_log.txt ---"
    tail -40 "$LOGDIR/eden_log.txt"
  fi
}

cmd_list() {
  echo "=== homebrew in $SDMC ==="
  find "$SDMC" -name '*.nro' -printf '%-46p %10s B\n' 2>/dev/null | sort
  echo
  echo "=== prod.keys ==="
  ls -l "$EDEN/user/keys/prod.keys" 2>/dev/null || echo "  MISSING"
}

case "${1:-list}" in
  put)  shift; cmd_put "$@" ;;
  run)  shift; cmd_run "$@" ;;
  list) cmd_list ;;
  *)    echo "usage: $0 {put <nro> [name] | run [name] [secs] | list}" >&2; exit 2 ;;
esac
