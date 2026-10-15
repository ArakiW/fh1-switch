#!/bin/bash
# Print the raw extracted values so the extraction itself can be inspected.
# No assertions here -- this is a probe, and a probe that also asserts is the thing
# that goes wrong silently.
set -u
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

echo "=== the \$REBUILD assignment, first 6 raw lines ==="
grep -n 'REBUILD' "$S" | head -6

echo ""
echo "=== sed extraction, first 8 lines VERBATIM (with cat -A style markers) ==="
sed -n '/^REBUILD="/,/"/p' "$S" | head -8 | cat -n

echo ""
echo "=== how many lines does the sed range return? ==="
sed -n '/^REBUILD="/,/"/p' "$S" | wc -l

echo ""
echo "=== the LAST 3 lines of the range (the closing quote line matters) ==="
sed -n '/^REBUILD="/,/"/p' "$S" | tail -3 | cat -n

echo ""
echo "=== after tr/grep/sed: first 8 names ==="
sed -n '/^REBUILD="/,/"/p' "$S" | tr -d '"' | tr ' \t' '\n\n' | grep ':' | sed 's/:.*//' | sed 's/\.o$//' | head -8 | cat -n

echo ""
echo "=== does the first name survive? ==="
first=$(sed -n '/^REBUILD="/,/"/p' "$S" | tr -d '"' | tr ' \t' '\n\n' | grep ':' | sed 's/:.*//' | sed 's/\.o$//' | head -1)
printf 'first=[%s]\n' "$first"
[ "$first" = "system_runtime_marks" ] && echo "first name is correct" || echo "FIRST NAME IS WRONG"
