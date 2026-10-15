#!/bin/sh
# Rebuild the two facade archives the link needs.  They lived in out/fh1-facade/,
# which was removed by the 2026-10-06 workspace cleanup; this regenerates them.
set -u
exec bash /work/eden-test/ladder-facade/build-facades.sh "$@"
