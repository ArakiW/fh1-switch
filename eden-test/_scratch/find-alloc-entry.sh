#!/bin/bash
# 38 grants of size=0x1000 with a range hint, and they are NOT in the NtAlloc trace.
# So they arrive through a different kernel entry.  Find which one, then the guest
# call site can be read statically -- no 233-TU rebuild needed.
set -u
SDK=/work/.local/pinyon-shift/.local/rexglue
echo "=== kernel-layer callers of BaseHeap::Alloc / AllocFixed ==="
grep -rn 'AllocFixed\|->Alloc(' "$SDK/src/kernel" 2>/dev/null | head -20 | sed 's/^/  /'
echo ""
echo "=== which of those export a guest-visible name (REX_EXPORT) ==="
for f in xboxkrnl_memory.cpp xboxkrnl_virtual.cpp; do
  p="$SDK/src/kernel/xboxkrnl/$f"
  [ -f "$p" ] || continue
  echo "  --- $f ---"
  grep -nE 'REX_EXPORT' "$p" | head -20 | sed 's/^/      /'
done
echo ""
echo "=== guest imports that look like an allocator (from the run's import log) ==="
T=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_imports.log
grep -oE '__imp__(XMem|Nt|Virtual|Mem)[A-Za-z0-9_]*' "$T" 2>/dev/null | sort | uniq -c | sort -rn | head -15 | sed 's/^/  /'
echo ""
echo "=== the guest code that passes a RANGE HINT (low/high) plus a size ==="
grep -n 'AR collapse' "$SDK/src/system/xmemory.cpp" | sed 's/^/  /'
echo ""
echo "=== callers of BaseHeap::Alloc inside the SDK (non-kernel too) ==="
grep -rn 'BaseHeap::Alloc\b\|Alloc(size\|->Alloc(' "$SDK/src" 2>/dev/null | grep -v 'xmemory.cpp' | head -12 | sed 's/^/  /'
