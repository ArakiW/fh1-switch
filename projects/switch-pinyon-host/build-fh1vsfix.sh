#!/usr/bin/env bash
# fix14 — build the NRO around the REPAIRED FH1 vertex shader.
# The only difference from m3-fh1fix is that the vertex shader is the patched
# one from fix13 (layout(location=0) in vec4 inPosition + all reads rewritten),
# so gl_Position is no longer read before it is written.
# Still a 2x3 grid so several attribute layouts can be read off one screen.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix14
mkdir -p $OUT

cd /work/m3
mkdir -p build/fix14
cp build/fix13/fh1_vs_fixed.dksh build/fix13/fh1_vs_fixed_dksh.h build/fix13/fh1_vs_fixed.dksh.o build/fix14/
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix14/

# generate the C++ by substituting the shader header + symbol names
python3 - <<'PY'
src = open('/work/m3/build/fix12/fh1fixed.cpp').read()
src = src.replace('#include "vs_dksh.h"', '#include "fh1_vs_fixed_dksh.h"')
src = src.replace('ok &= loadDksh(&s_fh1V,  vs_dksh,        vs_dksh_size,        0);',
                  'ok &= loadDksh(&s_fh1V,  fh1_vs_fixed_dksh, fh1_vs_fixed_dksh_size, 0);')
# The FH1 fragment shader is not used by this build (hand-written pass-through),
# so drop its header and its loadDksh call entirely.
src = src.replace('#include "ps_dksh.h"\n', '')
src = src.replace('    ok &= loadDksh(&s_fh1F,  ps_dksh,        ps_dksh_size,        2);\n', '')
src = src.replace('static DkShader s_fh1V, s_handF, s_fh1F;',
                  'static DkShader s_fh1V, s_handF;')
open('/work/m3/build/fix14/fh1vsfix.cpp','w').write(src)
print('  generated fh1vsfix.cpp (%d bytes)' % len(src))
leftover = [t for t in ('vs_dksh', 'ps_dksh', 's_fh1F') if t in src]
print('  leftover references:', leftover if leftover else 'none')
PY

# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix14 -c build/fix14/fh1vsfix.cpp -o build/fix14/fh1vsfix.o 2>$OUT/v.err
if [ -f build/fix14/fh1vsfix.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/fix14 \
      -Wl,--nx-module-name=fh1vsfix -Wl,-z,nopack-relative-relocs \
      build/fix14/fh1vsfix.o build/fix14/fh1_vs_fixed.dksh.o build/fix14/tri_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/fh1vsfix.elf
  echo "  fh1vsfix.elf: $(stat -c%s $OUT/fh1vsfix.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/fh1vsfix.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 VS position fix" "FH1" "0.1.0" $OUT/v.nacp --titleid=0x0100000000011400
  elf2nro $OUT/fh1vsfix.elf $OUT/m3-fh1vsfix.nro --nacp=$OUT/v.nacp
  echo "  m3-fh1vsfix built: $(stat -c%s $OUT/m3-fh1vsfix.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/v.err
fi
