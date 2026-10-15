#!/bin/bash
# Name the three addresses in the spin cycle, using the ELF symbol table.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
ELF=/work/out/fh1-trace/fh1-switch.elf
aarch64-none-elf-nm -n -C "$ELF" 2>/dev/null > /tmp/all.txt
echo "=== raw lines containing the 0x84F73D40 cycle addresses ==="
grep -iE '^0*84f73d40 |^0*82ecc0a0 |^0*8554ade0 |^0*83a2c120 |^0*83fb2d90 ' /tmp/all.txt | head -12
echo ""
echo "=== exact-address lookup, each of the five hot addresses ==="
for a in 84F73D40 82ECC0A0 8554ADE0 83A2C120 83FB2D90; do
  line=$(grep -iE "^0*$a " /tmp/all.txt | head -1)
  if [ -n "$line" ]; then
    echo "  0x$a = $line"
  else
    echo "  0x$a = (no exact symbol; nearest below:)"
    grep -iE "^0*$a " /tmp/all.txt | head -1
    awk -v t=$((16#$a)) '{a=strtonum("0x"$1); if (a<=t) {n=$0} else {print "      " n; exit}}' /tmp/all.txt 2>/dev/null || \
    python3 -c "
import sys
t=int('$a',16); best=None
for l in open('/tmp/all.txt'):
    p=l.split(None,2)
    if len(p)<3: continue
    try: v=int(p[0],16)
    except: continue
    if v<=t: best=(v,p[2].strip())
    else: break
print('      nearest below:', hex(best[0]) if best else None, best[1] if best else '')
"
  fi
done
echo ""
echo "=== control: does sub_82CBB520 appear, and at what host address? ==="
grep -E ' sub_82CBB520$' /tmp/all.txt | head -2
echo "=== negative control ==="
grep -c 'CanaryThatDoesNotExist' /tmp/all.txt
