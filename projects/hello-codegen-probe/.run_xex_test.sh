#!/usr/bin/env bash
cd /work/projects/hello-codegen-probe
mkdir -p build logs
clang --target=powerpc64-unknown-elf -ffreestanding -nostdlib -fno-builtin -fdeclspec -O2 -g -Wall -Wextra -Wno-unused-parameter -c source/hello.c -o build/hello.o 2>&1 || exit 1
ld.lld -flavor gnu -e _start --no-undefined -o build/hello.elf build/hello.o 2>&1 || exit 1
python3 /work/projects/hello-codegen-probe/.xex_wrap.py
ls -la build/hello.elf build/default.xex
xxd -l 4 build/default.xex
echo "=== codegen ==="
/work/.local/rexglue-sdk/out/linux-amd64/rexglue codegen \
    /work/projects/hello-codegen-probe/synth-manifest.toml \
    --ignore-stamp \
    --log-file /work/projects/hello-codegen-probe/build/logs/codegen.log 2>&1 | head -10
echo "=== codegen.log ==="
tail -20 /work/projects/hello-codegen-probe/build/logs/codegen.log 2>/dev/null