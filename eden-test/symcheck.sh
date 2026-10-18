#!/bin/bash
# Why a script file: the one-liner form of this check had its `<` eaten by
# PowerShell before docker ever saw it, and an earlier attempt reported
# "command not found" for aarch64-none-elf-nm -- i.e. TWO false negatives from the
# instrument, one of which I nearly wrote into the investigation record.
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ELF=/work/out/fh1-trace/fh1-switch.elf

if ! command -v aarch64-none-elf-nm >/dev/null 2>&1; then
  echo "*** aarch64-none-elf-nm still not on PATH -- refusing to report a negative"
  exit 1
fi

aarch64-none-elf-nm "$ELF" > /tmp/nm.txt 2>/tmp/nm.err
rc=$?
echo "nm rc=$rc  lines=$(wc -l < /tmp/nm.txt)"
if [ ! -s /tmp/nm.err ]; then echo "(nm stderr empty)"; else head -3 /tmp/nm.err; fi

echo "--- sanity: symbols that MUST be present ---"
for s in fh1_handle_census_on_alloc fh1_pc_sample fh1_spinflag_report; do
  printf '  %-30s %s\n' "$s" "$(grep -c "$s" /tmp/nm.txt)"
done

echo "--- guest_fn symbols ---"
grep -i 'guest_fn' /tmp/nm.txt | head -10 || echo "  (none)"

echo "--- TLS symbols ---"
grep -i 'TLS\|tbss' /tmp/nm.txt | head -5 || true
