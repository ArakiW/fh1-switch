#!/bin/bash
set -u
OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
G15="$OBJ/pinyon_shift_recomp.15.o"
echo "=== what IS this object? ==="
file "$G15" 2>/dev/null | sed 's/^/  /'
echo "  magic bytes: $(head -c 16 "$G15" | od -An -tx1 | tr -s ' ')"
echo
echo "=== ELF? LLVM bitcode? ==="
if head -c 4 "$G15" | grep -q 'ELF'; then
  echo "  ELF: nm should work. Trying variants:"
  for t in "aarch64-none-elf-nm" "llvm-nm" "nm"; do
    n=$($t "$G15" 2>&1 | wc -l)
    echo "    $t -> $n lines of output"
  done
elif head -c 4 "$G15" | grep -q 'BC'; then
  echo "  LLVM BITCODE (magic 'BC..'), NOT ELF."
  echo "  nm cannot read it -- that is the whole CHECKER BROKEN story."
  echo "  The right tool is llvm-dis / llvm-nm on the bitcode:"
  for t in "llvm-dis" "llvm-nm" "llvm-nm-18" "aarch64-none-elf-llvm-dis"; do
    if command -v $t >/dev/null 2>&1; then
      n=$($t "$G15" 2>&1 | head -1)
      echo "    $t available; first line: ${n:0:80}"
    fi
  done
  echo "  searching for llvm-nm / llvm-dis on PATH:"
  ls /usr/bin/llvm* /usr/lib/llvm*/bin/llvm-nm /usr/lib/llvm*/bin/llvm-dis 2>/dev/null | head -20 | sed 's/^/    /'
else
  echo "  unknown format"
fi
echo
echo "=== and the HOST objects, for contrast (those DO have .err files checked) ==="
file /work/out/fh1-trace/waiter_search.o 2>/dev/null | sed 's/^/  /'
echo "  nm on host object: $(aarch64-none-elf-nm /work/out/fh1-trace/waiter_search.o 2>/dev/null | wc -l) lines"