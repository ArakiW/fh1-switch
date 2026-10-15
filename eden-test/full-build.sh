#!/bin/bash
# Full rebuild of the trace NRO inside the builder image.
#
# Kept as a file rather than an inline `docker run -lc "..."` because PowerShell
# rewrites quotes, $(...) and < on such a command line, and this script needs all
# three. The host invokes it as:
#   docker run --rm -v <ws>:/work -w /work --memory=12g <image> bash /work/eden-test/full-build.sh
set -u

export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

echo "=== toolchain ==="
which aarch64-none-elf-g++ || { echo "MISSING aarch64-none-elf-g++"; exit 1; }
aarch64-none-elf-g++ --version | head -1
echo "DEVKITPRO=$DEVKITPRO"

# The real SDK. /work/sdk is an empty-directory trap -- linking against it
# produces a NRO that never runs and looks like a code problem.
if [ ! -d /work/.local/pinyon-shift/.local/rexglue ]; then
  echo "MISSING real SDK at /work/.local/pinyon-shift/.local/rexglue"
  exit 1
fi
echo "SDK OK"

echo ""
echo "=== build-verify.sh (backend + 26 TUs + link + elf2nro + per-TU err sweep) ==="
# build-verify.sh is the single source of truth for the acceptance iron law:
#   - every per-TU .err must be 0 bytes
#   - elf2nro.err must be empty
#   - the NRO must be newer than the ELF it came from
# Linking successfully is NOT success; a stale NRO survives a failed elf2nro and
# every later test then runs the wrong binary.
bash /work/eden-test/build-verify.sh
rc=$?
echo ""
echo "=== build-verify rc=$rc ==="
exit $rc
