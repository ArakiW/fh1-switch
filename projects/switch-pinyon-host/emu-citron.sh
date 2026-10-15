# Namespace: headless Switch homebrew test harness via Citron.
#
# Why Citron and not Eden: Eden needs a real GUI session for its Vulkan surface,
# so `eden-cli.exe` returns nothing from a headless shell. Citron's
# `citron-cmd.exe -g <nro>` boots a homebrew and streams its console/stdout to
# the terminal, which is exactly what we need.
#
# It has already run deko3d homebrew in this workspace: deko3d init throws
# (Citron's NVN emulation is incomplete) but a try/catch falls back and the
# runtime keeps running, so we still get boot-level diagnostics.
#
# What this harness CAN answer (and therefore should replace a real-device run for):
#   * does the NRO container load at all (NRO0 magic, ASET, size)
#   * does it reach the first console line
#   * does it fault during startup / libnx init / graphics init
#   * what does the applet print
# What it CANNOT answer:
#   * does deko3d actually rasterise (NVN is stubbed -> no framebuffer output)
#   * anything that needs a real GPU result
set -uo pipefail

CITRON="${CITRON_HOME:-E:/AI/AC-SWITCH/tools/citron}"
CMD="$CITRON/citron-cmd.exe"
GUI="$CITRON/citron.exe"
CONTENTS="$CITRON/user/nand/user/Contents"
KEYS="$CITRON/user/keys/prod.keys"
# homebrew with no title id lives under this fake title id
TITLEID="${TITLEID:-0100000000010000}"
WORKDIR="${WORKDIR:-E:/AI/FH1_SWITCH/.tmp-citron}"

mkdir -p "$WORKDIR"

die() { echo "ERROR: $*" >&2; exit 1; }

check_prereqs() {
  [ -f "$CMD" ]  || die "missing $CMD"
  [ -f "$KEYS" ] || die "missing $KEYS (dump prod.keys from the console with Lockpick_RCM)"
}

install_nro() {
  local nro="$1" name="${2:-homebrew}"
  check_prereqs
  [ -f "$nro" ] || die "no such NRO: $nro"
  local dir="$CONTENTS/$TITLEID/$name"
  mkdir -p "$dir"
  cp -f "$nro" "$dir/$name.nro"
  echo "installed $name -> $dir/$name.nro  ($(stat -c%s "$dir/$name.nro" 2>/dev/null || echo '?') B)"
}

run_nro() {
  local name="${1:-homebrew}" secs="${2:-30}"
  check_prereqs
  local nro="$CONTENTS/$TITLEID/$name/$name.nro"
  [ -f "$nro" ] || die "not installed: $name"
  echo "=== Citron: $name  (${secs}s budget) ==="
  ( cd "$CITRON" && PATH="$(dirname "$CMD"):$PATH" \
    timeout "${secs}s" ./citron-cmd.exe -g "$nro" 2>&1 ) | tail -80
  local rc=${PIPESTATUS[0]:-$?}
  echo "--- exit $rc (124 = still running when the budget expired, normal for a render loop) ---"
}

case "${1:-}" in
  prereq)  check_prereqs && echo "prereqs OK: $CMD + prod.keys present" ;;
  put)     shift; install_nro "$@" ;;
  run)     shift; run_nro "$@" ;;
  *)
    cat <<EOF
usage: $0 <command>

  prereq                 check citron-cmd.exe and prod.keys
  put <nro> [name]       install an NRO into the emulated nand Contents tree
  run [name] [secs]      run an installed NRO headless and print its output

env overrides: CITRON_HOME, TITLEID
EOF
    exit 2 ;;
esac
