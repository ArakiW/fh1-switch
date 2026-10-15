#!/bin/bash
set -u
echo "nproc=$(nproc)"
echo "mem=$(awk 'BEGIN{printf "%.1f GiB", 0}')"
grep -m1 MemTotal /proc/meminfo
for t in python3 gawk mawk od xxd cksum; do
  printf '%-8s %s\n' "$t" "$(command -v $t || echo MISSING)"
done
python3 -c 'print("python3 ok")' 2>&1 | head -1
