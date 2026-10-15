#!/bin/bash
# Symbolize the host backtrace Eden printed, using the nearest preceding symbol.
#
# Two things had to be worked around, both worth remembering:
#   * the cross toolchain is not on the default PATH; link-trace.sh exports it
#   * the image's awk is mawk, which has no strtonum (that is a gawk extension)
# addr2line returns nothing because the link does not pass -g, so there is no
# line table; the symbol table is enough to say which function holds an offset.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

ELF=/work/out/fh1-trace/fh1-switch.elf
LOG=$(ls -t /work/eden-test/runs/*/eden_log.RUN.txt 2>/dev/null | head -1)
[ -f "$ELF" ] || { echo "no elf at $ELF"; exit 1; }
[ -n "$LOG" ] && [ -f "$LOG" ] || { echo "no eden log"; exit 1; }

H2D='
function h2d(h,   i,c,n,v,d) {
  n = length(h); v = 0
  for (i = 1; i <= n; i++) {
    c = tolower(substr(h, i, 1))
    d = index("0123456789abcdef", c) - 1
    v = v * 16 + d
  }
  return v
}'

SYMS=/tmp/syms.txt
aarch64-none-elf-nm -C -n --defined-only "$ELF" 2>/dev/null \
  | grep -E '^[0-9a-fA-F]+ [tTwW] ' \
  | awk '{print $1, substr($0, index($0, $3))}' > "$SYMS"
echo "=== $(wc -l < "$SYMS") text symbols"
[ -s "$SYMS" ] || { echo "no text symbols in the elf"; exit 1; }

echo "=== eden log: $LOG"
addrs=$(grep -oE 'fh1-switch +[0-9A-Fa-f]+ +[0-9A-Fa-f]+ +[0-9A-Fa-f]+' "$LOG" \
        | awk '{print $4}' | sort -u)
[ -n "$addrs" ] || { echo "no frames"; exit 0; }

for a in $addrs; do
  awk -v t="$a" "$H2D"'
    { addr = h2d($1); tv = h2d(t);
      if (addr <= tv) { bo = $1; bn = $2 }
    }
    END { if (bo == "") { print "  (below first symbol)"; exit }
          printf "  +0x%X  %s\n", tv - h2d(bo), bn }' "$SYMS" \
    | sed "s|^|$a |"
done
