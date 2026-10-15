#!/bin/bash
# What does __imp__XMsgStartIORequest actually resolve to in the linked NRO?
#
# The SDK ships include/rex/system/xio.h but there is no src/system/xio.cpp, only a
# 1.6 KB xiocompletion.cpp. exports.def lists the symbol, so it is exported -- but
# exported and implemented are different claims, and the guest calls it.
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
ELF=/work/out/fh1-trace/fh1-switch.elf

echo "=== is the import thunk defined, and where ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -i 'XMsgStartIORequest'

echo
echo "=== any XMsg / XIO symbols at all in the linked image ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -iE 'XMsg|Xio|IoRequest' | head -20

echo
echo "=== the whole XMsg family the guest could import ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -iE '__imp__X(Msg|IO)' | head -20

echo
echo "=== what does XMsgStartIORequest's body do (first 24 instructions) ==="
aarch64-none-elf-objdump -d --disassemble='__imp__XMsgStartIORequest' "$ELF" 2>/dev/null | head -32
aarch64-none-elf-objdump -d "$ELF" 2>/dev/null \
  | grep -A24 '<.*XMsgStartIORequest.*>:' | head -32

echo
echo "=== does the SDK even declare a handler for it? ==="
grep -rn 'XMsgStartIORequest' /work/.local/pinyon-shift/.local/rexglue/src/ 2>/dev/null | head -10
echo "(empty above = declared/exported but no implementation in src/)"

echo
echo "=== for contrast: a symbol we KNOW is implemented ==="
aarch64-none-elf-nm -C "$ELF" 2>/dev/null | grep -i 'KeReleaseSemaphore_entry' | head -3
echo DONE
