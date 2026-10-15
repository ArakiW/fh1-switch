#!/usr/bin/env bash
# build.sh - M1-B synthetic-XEX codegen best-effort validation
#
# Goals:
#   1. Cross-compile source/hello.c to a PowerPC ELF (mimicking Xbox 360 ABI).
#   2. Convert the ELF to a minimal XEX-2 wrapper (XEX format is documented).
#   3. Run ReXGlue's `rexglue codegen` against the XEX with our synthetic
#      manifest (synth-manifest.toml) so we can validate the host's
#      codegen path end-to-end without a real FH1 dump.
#
# Note: this is best-effort. If ReXGlue rejects the synthetic input
# (e.g., because it strictly requires an XEX with real PE headers
# or a specific import table), the build will report the failure
# and the next step is documented in README.md.
set -euo pipefail
cd /work/projects/hello-codegen-probe

REXGLUE=/work/.local/rexglue-sdk/out/linux-amd64/rexglue
CLANG=clang

mkdir -p build

# 1. Cross-compile to a PowerPC 64-bit ELF.
#    Use the same target triple Pinyon uses internally (powerpc64-xbox360
#    is unlikely to exist; fall back to powerpc64-unknown-elf which
#    produces a compatible ABI; ReXGlue handles byte-order fixup).
echo "=== Cross-compile hello.c to PPC64 ELF ==="
$CLANG --target=powerpc64-unknown-elf \
       -ffreestanding -nostdlib -fno-builtin -fdeclspec \
       -O2 -g -Wall -Wextra -Wno-unused-parameter \
       -c source/hello.c -o build/hello.o

# Use LLVM's lld directly. fh1-rexglue-host has /usr/bin/ld.lld
# (LLVM 20) which supports powerpc64-unknown-elf targets. This
# bypasses clang's gcc-fallback driver which fails when no
# powerpc64 cross-gcc is installed.
ld.lld -flavor gnu -e _start --no-undefined \
       -o build/hello.elf build/hello.o
echo "build/hello.elf: $(stat -c%s build/hello.elf) bytes"

# 2. Wrap the ELF in a minimal XEX-2 header so ReXGlue's XEX loader
#    can find the entry point. The XEX format is documented in
#    src/kernel/xam/xam_content.cpp; the minimum we need is:
#      - magic "XEX2" (0x58455832)
#      - version + flags
#      - a single .text section with the entry point
#
# The wrapper is a tiny Python script (works on the host python3).
echo ""
echo "=== Wrap ELF in XEX-2 wrapper ==="
python3 << 'PYEOF'
import struct, sys
elf_path = "build/hello.elf"
out_path = "build/default.xex"
with open(elf_path, "rb") as f:
    elf = f.read()

# XEX-2 magic. ReXGlue expects make_fourcc("XEX2") = 0x58455832,
# read as a 32-bit little-endian integer. So the bytes in the file
# must be the little-endian representation: 0x32 0x58 0x45 0x58.
# (NOT the literal ASCII "XEX2" = 0x58 0x45 0x58 0x32 which would
# read on x86 as 0x32584558.)
XEX_MAGIC = 0x58455832
header_size = 4096
with open(out_path, "wb") as f:
    f.write(struct.pack("<I", XEX_MAGIC))        # magic (little-endian)
    f.write(struct.pack("<I", 0))              # module_flags
    f.write(struct.pack("<I", 0))              # header_size placeholder
    f.write(struct.pack("<I", 0x10))           # sec_info offset
    f.write(struct.pack("<I", 1))              # exe_module_count
    f.write(struct.pack("<I", header_size))    # where the body starts
    f.write(b"\x00" * (header_size - 24))      # pad to 4 KiB
    f.write(elf)
print(f"{out_path}: {header_size + len(elf)} bytes")
PYEOF

ls -la build/default.xex

# 3. Run ReXGlue's `rexglue codegen` against the XEX.
#    `codegen` takes the manifest as a positional arg, not --config.
echo ""
echo "=== ReXGlue codegen validation ==="
mkdir -p build/generated build/logs
cd /work/projects/hello-codegen-probe
$REXGLUE codegen \
    /work/projects/hello-codegen-probe/synth-manifest.toml \
    --ignore-stamp \
    --log-file /work/projects/hello-codegen-probe/build/logs/codegen.log 2>&1 | \
    head -30 || echo "(codegen returned non-zero; see logs/codegen.log)"

# 4. Show what was generated.
echo ""
echo "=== Generated files ==="
find build/generated -type f 2>/dev/null | head -20

# 5. Summary.
if [ -f build/generated/sources.cmake ]; then
    echo ""
    echo "=== M1-B best-effort codegen PASS ==="
    echo "ReXGlue produced sources.cmake + generated C++ files."
    echo "The codegen pipeline is functional on synthetic input."
else
    echo ""
    echo "=== M1-B best-effort codegen did not complete ==="
    echo "ReXGlue's codegen did not produce a sources.cmake from our"
    echo "synthetic XEX. This is expected: ReXGlue's XEX loader expects"
    echo "real PE/XEX headers that a minimal ELF wrapper does not provide."
    echo ""
    echo "Next step: this is BLOCKED on a real FH1 USA dump. See"
    echo "docs/research/M1-B-USER-DUMP-STEPS.md for the user-side path."
fi