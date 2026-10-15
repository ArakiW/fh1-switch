#!/bin/bash
# Did my PCH edit ever reach the guest?  The guest recomp TUs are NOT in $REBUILD
# (that list is rexglue sources); they are linked from a PREBUILT archive.  A hook
# verified in a freshly compiled object proves nothing about that archive.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated/default
A=$GEN/librexguest-noinit.a
P=$GEN/pinyon_shift_pch.h

echo "=== timestamps: PCH vs the guest archive ==="
ls -l --time-style=full-iso "$P" "$A" 2>&1
echo ""
echo "  PCH        mtime: $(stat -c %y "$P" 2>/dev/null)"
echo "  guest .a   mtime: $(stat -c %y "$A" 2>/dev/null)"
if [ "$A" -nt "$P" ]; then
  echo "  => THE ARCHIVE IS NEWER THAN THE PCH: it cannot contain the edit."
elif [ "$P" -nt "$A" ]; then
  echo "  => the PCH is newer than the archive (edit not rebuilt into it)"
fi
echo ""
echo "=== does the archive reference the hooks at all? ==="
echo "  fh1_watch::Count      : $(aarch64-none-elf-nm "$A" 2>/dev/null | grep -c 'fh1_watch')"
echo "  fh1_pc_sample         : $(aarch64-none-elf-nm "$A" 2>/dev/null | grep -c 'fh1_pc_sample')"
echo ""
echo "=== POSITIVE CONTROL: a symbol that IS in the archive (proves nm works here) ==="
aarch64-none-elf-nm "$A" 2>/dev/null | grep -c 'DEFINE\|sub_' | sed 's/^/  sub_* symbols: /'
aarch64-none-elf-nm "$A" 2>/dev/null | head -3 | sed 's/^/  /'
echo ""
echo "=== NEGATIVE CONTROL: a fabricated symbol must be absent ==="
echo "  fh1_watch::CanaryThatDoesNotExist : $(aarch64-none-elf-nm "$A" 2>/dev/null | grep -c 'CanaryThatDoesNotExist')"
echo ""
echo "=== is there a prebuilt object tree for the guest, and when was it built? ==="
ls -l --time-style=full-iso "$GEN"/*.a 2>/dev/null | head
echo ""
echo "=== which script rebuilds the guest archive? ==="
grep -rln 'librexguest-noinit' /work --include=*.sh 2>/dev/null | head
