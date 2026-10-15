#!/bin/bash
set -u
F=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_waiter_search.log
ln=$(grep -n 'HANDLE-TABLE base=' "$F" | tail -1 | cut -d: -f1)
echo "last HANDLE-TABLE at line $ln of $(wc -l < "$F")"
echo ""
sed -n "${ln},$((ln+22))p" "$F"
