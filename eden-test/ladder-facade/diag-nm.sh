#!/bin/bash
# Why did the symbol check in derisk-critsec.sh report everything as missing?
# Prints the raw nm output so the answer is visible rather than inferred from
# a grep that returned nothing.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue

echo "which nm      : $(command -v aarch64-none-elf-nm || echo NOT-FOUND)"
echo "which g++     : $(command -v aarch64-none-elf-g++ || echo NOT-FOUND)"
echo ""

O=/work/out/fh1-trace/kernel_xboxkrnl_xboxkrnl_rtl.o
if [ ! -f "$O" ]; then
  echo "no prebuilt object at $O (the link step may not keep it) -- compiling a probe instead"
  exit 0
fi

echo "=== raw nm (first 15 lines) ==="
aarch64-none-elf-nm -C "$O" 2>&1 | head -15
echo ""
echo "=== raw nm line count ==="
aarch64-none-elf-nm -C "$O" 2>&1 | wc -l
echo ""
echo "=== does the name appear at all, un-demangled? ==="
aarch64-none-elf-nm "$O" 2>&1 | grep -c 'RtlEnterCriticalSection_entry'
echo ""
echo "=== and with the demangled full signature? ==="
aarch64-none-elf-nm -C "$O" 2>&1 | grep -c 'RtlEnterCriticalSection_entry'
echo "DONE"
