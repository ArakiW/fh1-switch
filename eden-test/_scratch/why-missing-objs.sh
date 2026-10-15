#!/bin/bash
# Why are kernel_xam_ui.o etc. missing?  Two candidate causes:
#   (a) step 1 stopped early / errored and never produced them
#   (b) step 1 produced them somewhere other than $OUT
# Prints the raw evidence rather than asserting anything.
set -u
OUT=/work/out/fh1-trace
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

echo "=== how many .o actually exist in \$OUT ==="
ls -1 "$OUT"/*.o 2>/dev/null | wc -l

echo ""
echo "=== do the reported-missing ones exist? ==="
for o in kernel_xam_ui kernel_crt_file kernel_crt_heap kernel_kernel_init \
         kernel_xam_apps_xam_app kernel_xam_xam_avatar kernel_xam_xam_misc; do
  if [ -f "$OUT/$o.o" ]; then echo "  EXISTS  $o.o ($(stat -c%s "$OUT/$o.o") B)"; else echo "  MISSING $o.o"; fi
done

echo ""
echo "=== step 1: does it build them, and how are they named? ==="
grep -nE 'OUT/kernel_xam_ui|OUT/kernel_crt_file|OBJS=' "$S" | head -20

echo ""
echo "=== the \$OBJS accumulation lines (first 10) ==="
grep -nE '^\s*(NOGPL|GUEST|OBJS)=' "$S" | head -10
grep -nE 'OBJS="\$OBJS ' "$S" | head -5

echo ""
echo "=== is there a clean step that wipes \$OUT? ==="
grep -nE 'rm -rf|rm -f' "$S" | head -20
