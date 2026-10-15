#!/bin/bash
set +e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
OUT=/work/projects/switch-posix-shim/stage1
mkdir -p "$OUT"

echo "=== aarch64-none-elf-c++ --version ==="
aarch64-none-elf-c++ --version > "$OUT/version.txt" 2>&1

echo "=== relevant predefined macros ==="
aarch64-none-elf-c++ -E -dM -x c++ - < /dev/null > "$OUT/macros.txt" 2>&1
# Filter to interesting ones
awk '
/SWITCH/ || /REX/ || /libstdc/ || /__GLIBCXX/ || /__VERSION__/ ||
/__aarch64/ || /__ARM/ || /__NEWLIB/ || /unix/ || /__BSD/ || /__FreeBSD/
' "$OUT/macros.txt" > "$OUT/macros_filtered.txt"
cat "$OUT/macros_filtered.txt"

echo "=== try compiling an empty TU with __SWITCH__ forced ==="
cat > /tmp/probe.cc <<'EOF'
#ifdef __SWITCH__
#  define SWITCH_DEFINED 1
#else
#  define SWITCH_DEFINED 0
#endif
int probe[SWITCH_DEFINED ? 1 : -1];
EOF
aarch64-none-elf-c++ -c -o /tmp/probe.o /tmp/probe.cc > "$OUT/probe.txt" 2>&1
echo "EXIT=$?"
cat "$OUT/probe.txt"