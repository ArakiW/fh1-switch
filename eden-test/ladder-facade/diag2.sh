#!/bin/bash
# diag2.sh -- decisive check of the DEFINE_REX_FUNC expansion and of whether a
# weak `sub_<addr>` alias symbol actually exists in the facade objects.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
OUT=/work/out/fh1-facade
T=/tmp/aliastest
mkdir -p "$T"

echo "=== A. macro definitions (verbatim from the SDK) ==="
grep -n 'define REX_FUNC\|define REX_EXTERN' "$SDK/include/rex/ppc/func.h"

echo ""
echo "=== B. preprocessed expansion of DEFINE_REX_FUNC(sub_TEST) under the XMEDIA pch ==="
cat > "$T/probe.cpp" <<'EOF'
#include "pinyon_shift_pch.h"
DEFINE_REX_FUNC(sub_TEST)
{
  (void)ctx; (void)base;
}
EOF
cd "$GEN/xmedia" || exit 1
aarch64-none-elf-g++ -std=gnu++23 -E -P -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -I. -I"$SDK/include" -I"$SDK/thirdparty/fmt/include" \
  -I"$SDK/thirdparty/spdlog/include" -I"$SDK/thirdparty/xxHash" \
  -I"$SDK/thirdparty/o1heap" -I"$SDK/thirdparty/stb" \
  -I"$SDK/thirdparty/simde" -I"$SDK/thirdparty/utfcpp" \
  -I"$SDK/thirdparty/inja/include" "$T/probe.cpp" 2>/dev/null \
  | grep -v '^#' | grep -A2 -B2 'sub_TEST' | head -20

echo ""
echo "=== C. compile it and list the symbols, ALL type letters ==="
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$T/probe.cpp" \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto \
  -mtune=cortex-a57 -mtp=soft -I. -I"$SDK/include" \
  -I"$SDK/thirdparty/fmt/include" -I"$SDK/thirdparty/spdlog/include" \
  -I"$SDK/thirdparty/xxHash" -I"$SDK/thirdparty/o1heap" \
  -I"$SDK/thirdparty/stb" -I"$SDK/thirdparty/simde" \
  -I"$SDK/thirdparty/utfcpp" -I"$SDK/thirdparty/inja/include" \
  -o "$T/probe.o" 2>"$T/probe.err"
echo "  compile rc=$?  err bytes=$(stat -c%s "$T/probe.err")"
echo "  --- ALL symbols containing sub_TEST (every type letter) ---"
aarch64-none-elf-nm "$T/probe.o" | grep 'sub_TEST' | sed 's/^/    /'
echo "  --- count of each type letter for sub_TEST ---"
aarch64-none-elf-nm "$T/probe.o" | awk '/sub_TEST/ {print "    type=" $2, "name=" $NF}' | sort | uniq -c

echo ""
echo "=== D. same probe against the MAIN title's pch (generated/default) ==="
cat > "$T/probe_main.cpp" <<'EOF'
#include "pinyon_shift_pch.h"
DEFINE_REX_FUNC(sub_TEST)
{
  (void)ctx; (void)base;
}
EOF
cd "$GEN/default" || exit 1
aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$T/probe_main.cpp" \
  -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto \
  -mtune=cortex-a57 -mtp=soft -I. -I"$SDK/include" \
  -I"$SDK/thirdparty/fmt/include" -I"$SDK/thirdparty/spdlog/include" \
  -I"$SDK/thirdparty/xxHash" -I"$SDK/thirdparty/o1heap" \
  -I"$SDK/thirdparty/stb" -I"$SDK/thirdparty/simde" \
  -I"$SDK/thirdparty/utfcpp" -I"$SDK/thirdparty/inja/include" \
  -o "$T/probe_main.o" 2>"$T/probe_main.err"
echo "  compile rc=$?"
aarch64-none-elf-nm "$T/probe_main.o" | grep 'sub_TEST' | sed 's/^/    /'

echo ""
echo "=== E. full census of the REAL facade objects, keyed on \$NF, ALL type letters ==="
for m in xmedia speech; do
  [ -d "$OUT/obj-$m" ] || { echo "  $m: objects absent (rebuild needed)"; continue; }
  echo "  --- $m: type-letter histogram for bare sub_<hex> ---"
  aarch64-none-elf-nm --defined-only "$OUT/obj-$m"/*.o 2>/dev/null \
    | awk 'NF>=2 && $NF ~ /^sub_[0-9A-Fa-f]+$/ {print $(NF-1)}' | sort | uniq -c | sed 's/^/      /'
  echo "  --- $m: type-letter histogram for __imp__sub_<hex> ---"
  aarch64-none-elf-nm --defined-only "$OUT/obj-$m"/*.o 2>/dev/null \
    | awk 'NF>=2 && $NF ~ /^__imp__sub_[0-9A-Fa-f]+$/ {print $(NF-1)}' | sort | uniq -c | sed 's/^/      /'
  echo "  --- $m: does bare sub_88050000 exist anywhere, and with what type? ---"
  aarch64-none-elf-nm --defined-only "$OUT/obj-$m"/*.o 2>/dev/null \
    | grep -w 'sub_88050000' | sed 's/^/      /' || echo "      NOT DEFINED ANYWHERE"
done

echo ""
echo "=== F. archive-form nm (parent's point: member.o: header lines appear) ==="
for m in xmedia speech; do
  A="$OUT/librex-facade-$m.a"
  [ -f "$A" ] || { echo "  $m: archive absent"; continue; }
  echo "  --- $m: first 6 raw lines of nm on the ARCHIVE ---"
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null | head -6 | sed 's/^/      /'
  echo "  --- $m: \$NF-keyed bare sub_* histogram from the ARCHIVE ---"
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=2 && $NF ~ /^sub_[0-9A-Fa-f]+$/ {print $(NF-1)}' | sort | uniq -c | sed 's/^/      /'
done
echo "DONE"
