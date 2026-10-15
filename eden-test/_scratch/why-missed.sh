#!/bin/bash
# Why did the literal `-o "$OUT/NAME.o"` grep miss kHostTable_xmedia.o?
set -u
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh
echo "=== every -o \"...o\" in link-trace.sh ==="
grep -nE '\-o +"[^"]*\.o"' "$S"
echo ""
echo "=== OUT= in link-trace.sh ==="
grep -nE '^OUT=|^ *OUT=' "$S" | head -5
echo ""
echo "=== kHostTable_xmedia compile context ==="
grep -n -B6 -A2 'kHostTable_xmedia\.o' "$S" | head -40
