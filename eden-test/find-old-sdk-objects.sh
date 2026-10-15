#!/bin/bash
# Which prebuilt objects still carry the OLD SDK's thread_state.h path?
#
# The root cause of the TLS split: /work/sdk was a real SDK checkout when these
# 432 objects were compiled, and current_ppc_context() is inline, so each
# object's copy of the thread_local thread_state_ is baked in from whichever
# header tree it saw. grepping the __FILE__ string that assert messages carry
# is the fastest way to find exactly which ones still hold the wrong copy,
# instead of recompiling the whole kernel directory and hoping.
set -u
OBJDIR=/work/.local/pinyon-shift/.local/generated/sdk-obj
cd "$OBJDIR" || exit 1

OLD='/work/sdk/include/rex/system/thread_state.h'
echo "=== objects with the OLD /work/sdk copy inlined ==="
n=0
for f in *.o; do
  if strings "$f" 2>/dev/null | grep -qF "$OLD"; then
    echo "  $f"
    n=$((n + 1))
  fi
done
echo "  total: $n"

echo ""
echo "=== objects with the pinyon-shift copy inlined ==="
m=0
for f in *.o; do
  if strings "$f" 2>/dev/null | grep -qF '.local/pinyon-shift/.local/rexglue/include/rex/system/thread_state.h'; then
    m=$((m + 1))
  fi
done
echo "  total: $m"

echo ""
echo "=== any object referencing current_ppc_context at all ==="
k=0
for f in *.o; do
  if nm -C "$f" 2>/dev/null | grep -q 'current_ppc_context'; then
    echo "  $f"
    k=$((k + 1))
  fi
done
echo "  total: $k"
