#!/bin/bash
export PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin
aarch64-none-elf-nm /opt/devkitpro/libnx/lib/libnx.a > /tmp/libnx_all.txt 2>&1
echo "=== libnx alloc-ish exports ==="
awk '/ [Tt] / {print $3}' /tmp/libnx_all.txt | sort -u | grep -iE "alloc|memalign|sbrk|heap" > /tmp/libnx_alloc_all.txt
wc -l /tmp/libnx_alloc_all.txt
cat /tmp/libnx_alloc_all.txt
echo "=== libc.a heap-ish exports ==="
aarch64-none-elf-nm /opt/devkitpro/devkitA64/aarch64-none-elf/lib/libc.a > /tmp/libc_all.txt 2>&1
awk '/ [Tt] / {print $3}' /tmp/libc_all.txt | sort -u | grep -iE "aligned_alloc|malloc|memalign|sbrk|heap|free|_init" > /tmp/libc_alloc.txt
wc -l /tmp/libc_alloc.txt
cat /tmp/libc_alloc.txt
