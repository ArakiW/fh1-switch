#!/bin/bash
# Wait for the Docker daemon, then relink the NRO with the hardened instrument.
#
# Why a wait loop: Docker Desktop on this host crash-loops. The process stays
# listed, `docker ps` intermittently succeeds, and `docker run` usually fails with
#   500 Internal Server Error ... dockerDesktopLinuxEngine
# Retrying beats declaring the build impossible on the first failure.
#
# Why only a relink: obj-aarch64/ still holds all 235 prebuilt guest objects
# (233 recomp + init + register), so the 45-minute guest rebuild is NOT needed.
# Only fh1_switch_main_extdata.cpp changed, and that is an extdata-link input.
set -u

TRIES="${1:-40}"
SLEEP="${2:-15}"

for i in $(seq 1 "$TRIES"); do
  if docker info >/dev/null 2>&1; then
    echo "=== docker is up on attempt $i ==="
    docker version --format 'server={{.Server.Version}}' 2>&1 || true
    break
  fi
  echo "attempt $i/$TRIES: docker not ready, sleeping ${SLEEP}s"
  sleep "$SLEEP"
done

if ! docker info >/dev/null 2>&1; then
  echo "=== DOCKER NEVER CAME UP after $TRIES attempts ==="
  exit 1
fi

echo ""
echo "=== bind-mount preflight: /work and /work/sdk must be non-empty ==="
# /work/sdk has silently been an EMPTY directory before. A build against an empty
# SDK produces a confusing wall of missing-header errors, so fail loudly here.
for d in /work /work/sdk /work/projects/nro-slimming/scripts; do
  n=$(ls -1 "$d" 2>/dev/null | wc -l)
  echo "  $d -> $n entries"
  if [ "$n" -lt 1 ]; then
    echo "FATAL: $d is empty (known /work/sdk empty-directory trap)"
    exit 2
  fi
done

echo ""
echo "=== preflight: the TU we changed must be present and non-empty ==="
ls -l /work/projects/nro-slimming/src/fh1_switch_main_extdata.cpp

echo ""
echo "=== relink ==="
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
bash /work/projects/nro-slimming/scripts/proj_link_extdata.sh
rc=$?
echo ""
echo "=== proj_link_extdata.sh rc=$rc ==="
exit $rc
