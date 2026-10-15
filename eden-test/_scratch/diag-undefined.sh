#!/bin/bash
# Are the 10 undefined symbols absent because the PREBUILT SDK objects are stale,
# or because the reimplementation invented references?
#
# The link reported exactly 10 undefined references from fh1_switch_main.o. The SDK
# source does declare KernelState::SnapshotThreads (kernel_state.h:299) and defines it
# (kernel_state.cpp:1260), yet ld says it is undefined. Those two facts can only both
# hold if the compiled objects predate the source, i.e. sdk-obj is STALE.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated
SDKOBJ=$GEN/sdk-obj
AR=$OUT/librexglue-slim-extdata.a

echo "=== SDK object inventory ==="
echo "  sdk-obj/*.o count : $(ls -1 "$SDKOBJ"/*.o 2>/dev/null | wc -l)"
echo "  newest .o         : $(ls -1t "$SDKOBJ"/*.o 2>/dev/null | head -1)"
echo "  oldest .o         : $(ls -1t "$SDKOBJ"/*.o 2>/dev/null | tail -1)"

echo ""
echo "=== is SnapshotThreads defined in any prebuilt SDK object? ==="
hit=0
for o in "$SDKOBJ"/*.o; do
  if aarch64-none-elf-nm "$o" 2>/dev/null | grep -q 'SnapshotThreads'; then
    echo "  FOUND in $(basename "$o")"
    hit=1
  fi
done
[ "$hit" -eq 0 ] && echo "  NOT FOUND in any of the $(ls -1 "$SDKOBJ"/*.o | wc -l) prebuilt objects -> sdk-obj IS STALE"

echo ""
echo "=== same question for the facade host tables ==="
for s in kHostTable g_xmedia g_speech; do
  n=$(aarch64-none-elf-nm "$GEN"/obj-aarch64/*.o 2>/dev/null | grep -c "$s" || true)
  echo "  '$s' occurrences across guest objects: $n"
done
echo "  xmedia / speech guest objects on disk:"
ls -1 "$GEN"/obj-aarch64/*.o 2>/dev/null | grep -ciE 'xmedia|speech' || echo "    0"

echo ""
echo "=== deko3d backend: is rex_gpu_backend_name in the SDK objects? ==="
hit=0
for o in "$SDKOBJ"/*.o "$GEN"/obj-aarch64/*.o; do
  if aarch64-none-elf-nm "$o" 2>/dev/null | grep -q 'rex_gpu_backend_name'; then
    echo "  FOUND in $(basename "$o")"; hit=1
  fi
done
[ "$hit" -eq 0 ] && echo "  NOT FOUND anywhere -> the deko3d backend object is simply not in this build"

echo ""
echo "=== what IS in the slim sdk archive (top 25 defined text symbols it carries) ==="
[ -f "$AR" ] && aarch64-none-elf-nm --defined-only "$AR" 2>/dev/null | grep -E ' [TtWw] ' | wc -l | sed 's/^/  defined text symbols: /'
