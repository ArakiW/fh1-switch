#!/bin/bash
# Guard against exactly the failure that just happened: link-trace.sh was
# edited while a background `bash link-trace.sh` was still reading it. bash
# reads a script lazily by file offset, so inserting or removing bytes mid-run
# makes it resume at the wrong place and it dies with
#   "error reading input file: No data available"
# A syntax check here does NOT catch that class of bug (the file is valid); it
# only confirms the current on-disk copy is parseable before spending 25
# minutes on it. The real rule is: never edit a script that is executing.
set -u
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
echo "=== syntax check: $S ==="
bash -n "$S"
echo "  bash -n rc=$?"
echo ""
echo "=== also check the wrappers and the facade pipeline ==="
for f in /work/eden-test/build-verify.sh \
         /work/eden-test/ladder-facade/build-facades.sh \
         /work/eden-test/ladder-facade/verify-facade-symbols.sh; do
  bash -n "$f" 2>&1 && echo "  OK       $f" || echo "  SYNTAX   $f"
done
echo ""
echo "=== the facade block, as it now stands on disk ==="
sed -n '/facades ----/,/^echo ""$/p' "$S" | head -50
echo "DONE"
