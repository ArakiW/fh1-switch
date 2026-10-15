#!/bin/bash
# 60-second smoke run: does the script get PAST the INC assignment and start
# compiling?  Last time it died instantly at line 39 with "INC: unbound variable",
# before compiling anything, while still looking like a successful rebuild.
set -u
G=/work/.local/pinyon-shift/.local/generated
timeout 60 bash "$G/build-all-aarch64.sh"
echo "smoke rc=$? (124 = still running at the timeout, which is what we want)"
echo ""
echo "=== log head: '=== toolchain ===' is printed right after INC, so seeing it ==="
echo "=== means the assignment survived. ==="
head -14 "$G/build-all-aarch64.log"
echo ""
echo "=== did any object get its mtime bumped past the 28-Sep tree? ==="
find "$G/obj-aarch64" -name '*.o' -newermt '2026-10-04' 2>/dev/null | wc -l | sed 's/^/  objects rebuilt today: /'
find "$G/obj-aarch64" -name '*.o' -newermt '2026-10-04' 2>/dev/null | head -3 | sed 's/^/  /'
