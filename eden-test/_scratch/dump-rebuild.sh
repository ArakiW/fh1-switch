#!/bin/bash
# Reconcile $REBUILD against what actually landed in $OUT.
# The link step names its inputs from $REBUILD via ${entry%%:*}, so a name in
# $REBUILD with no matching .o on disk is a guaranteed "cannot find" at link time.
set -u
OUT=/work/out/fh1-trace
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
cd "$(dirname "$S")" || exit 1

echo "=== \$REBUILD definition (name: entries only) ==="
sed -n '/^REBUILD=/,/^[^ ]/p' "$S" | head -80
