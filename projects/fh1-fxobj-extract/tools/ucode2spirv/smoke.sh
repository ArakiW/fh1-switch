#!/usr/bin/env bash
set -e
cd /work/projects/fh1-fxobj-extract
rm -rf spirv-smoke
mkdir -p spirv-smoke
./tools/ucode2spirv/out-build/ucode2spirv ./ucode ./spirv-smoke --limit 10
echo "=== spv count ==="
find ./spirv-smoke -name '*.spv' | wc -l
echo "=== magics ==="
for f in $(find ./spirv-smoke -name '*.spv'); do
  printf '%-80s ' "$f"
  od -An -tx1 -N 4 "$f"
done
echo "=== summary ==="
cat ./spirv-smoke/translation_summary.json