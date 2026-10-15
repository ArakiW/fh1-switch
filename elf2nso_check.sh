#!/usr/bin/env bash
cat /opt/devkitpro/tools/bin/elf2nso 2>/dev/null | head -50
echo "---"
ls -la /opt/devkitpro/tools/bin/elf2nso
echo "---"
# 看 elf2nso 实现是不是 Python 脚本
file /opt/devkitpro/tools/bin/elf2nso