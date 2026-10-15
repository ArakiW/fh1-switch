#!/usr/bin/env bash
# build-clean.sh - clean stale build artifacts and rebuild with NACP
set -euo pipefail
cd /work

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

# Remove stale .o, .d, .lst, plus elf/nro/nacp so they don't shadow fresh outputs
rm -f build/*.o build/*.d build/*.lst m3-c-fh1-shader-test.elf m3-c-fh1-shader-test.nro m3-c-fh1-shader-test.nacp work.elf work.nro work.nacp

# Patch Makefile to add nopack-relative-relocs and heap defsym BEFORE building.
# These flags are critical for older hbloaders (per AC-SWITCH CMakeLists.txt).
# We inject them via LDFLAGS override since switch_rules doesn't expose them.
export LDFLAGS_EXTRA="-Wl,-z,nopack-relative-relocs -Wl,--defsym=__nx_heap_size=0x20000000"
sed -i "s|LDFLAGS  := -specs=\$(DEVKITPRO)/libnx/switch.specs -g \$(ARCH)|LDFLAGS  := -specs=\$(DEVKITPRO)/libnx/switch.specs -g \$(ARCH) \${LDFLAGS_EXTRA}|" Makefile
grep "^LDFLAGS" Makefile | head -3

# Rebuild
make -f Makefile 2>&1 | tail -10

# Generate proper NACP
mkdir -p build/nacp-out
nacptool --create "M3 Shader Test" "FH1-Switch" "0.1.0" \
    build/nacp-out/m3.nacp \
    --titleid=0x0100000000001003

# elf2nro with --nacp to embed ASET
# Note: Makefile's TARGET = $(notdir $(CURDIR)) = "work" when run from /work
elf2nro work.elf m3-c-fh1-shader-test-with-nacp.nro \
    --nacp=build/nacp-out/m3.nacp

python3 - <<'PY'
import sys
data = open("m3-c-fh1-shader-test-with-nacp.nro", "rb").read()
aset_pos = data.find(b'ASET')
print(f"size = {len(data)} bytes, ASET@0x{aset_pos:x}" if aset_pos >= 0 else "FAIL: ASET NOT FOUND")
PY
ls -la m3-c-fh1-shader-test-with-nacp.nro