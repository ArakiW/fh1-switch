#!/bin/bash
# Where do the facade host-table objects get compiled, and from which sources?
# Answers the staleness question for build-verify.sh's link-line check.
set -u
F=/work/eden-test/ladder-facade/build-facades.sh
echo "=== compile lines mentioning the host tables ==="
grep -n 'kHostTable_xmedia\|kHostTable_speech' "$F" | head -30
echo ""
echo "=== every g++ -c line in that script ==="
grep -nE '^\s*aarch64-none-elf-g\+\+.*-c ' "$F" | head -20
echo ""
echo "=== OUT definition ==="
grep -nE '^\s*OUT=' "$F" | head -5
