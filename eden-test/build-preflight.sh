#!/bin/bash
# Refuse to start a build while another builder container is already running.
#
# This is not hypothetical.  On 2026-10-04 a build was "cancelled" with task_stop at
# 05:44; that only detached the local task and left `docker run` alive, so the
# container kept compiling.  A second build was started at 05:48, and because
# link-trace.sh line 38 does `rm -rf "$OUT"` and both containers share /work through
# the same bind mount, the two builds overwrote each other's objects.  The second one
# then failed the link with ~20 "cannot find kernel_*.o" and build-verify reported
# "ELF MISSING" -- a failure that looked like a code problem and was entirely
# self-inflicted.  Detecting it cost a 45-minute build.
#
# The check is cheap, it is exact, and it CAN fail: it just did.
set -u

IMAGE="ac-switch-builder-llvm18:latest"
running=$(docker ps --filter "ancestor=$IMAGE" --format '{{.ID}} {{.Status}} {{.Command}}' 2>/dev/null)
n=$(printf '%s' "$running" | grep -c . || true)

if [ "$n" -ne 0 ]; then
  echo "REFUSING TO START: $n builder container(s) already running on $IMAGE."
  echo ""
  printf '%s\n' "$running" | sed 's/^/  /'
  echo ""
  echo "  A previous build is still writing into /work/out/fh1-trace and its"
  echo "  'rm -rf \$OUT' races with this one. Two concurrent builds produce"
  echo "  'cannot find *.o' link errors that look like code problems but are not."
  echo ""
  echo "  Inspect, then stop them:"
  echo "    docker logs  <id> | tail -40"
  echo "    docker rm -f <id>"
  exit 1
fi

echo "preflight: no other builder container running, safe to start"
