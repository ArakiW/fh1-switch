#!/bin/bash
export PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin
aarch64-none-elf-nm /opt/devkitpro/devkitA64/aarch64-none-elf/lib/libc.a > /tmp/libc_all.txt 2>&1
awk "/ [Tt] / {print \$3}" /tmp/libc_all.txt | sort -u | grep -iE "aligned_alloc|^malloc|memalign|sbrk|heap|free|_init|__libc_init|__malloc|__sbrk" > /tmp/libc_alloc.txt
cat /tmp/libc_alloc.txt