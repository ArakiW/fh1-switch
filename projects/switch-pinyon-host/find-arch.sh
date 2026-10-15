#!/usr/bin/env bash
cd /work/.local/rexglue-sdk
echo "=== grep march=armv8 ==="
grep -rln "march=armv8" . 2>/dev/null | grep -v "out/" | head -5
echo "=== done ==="