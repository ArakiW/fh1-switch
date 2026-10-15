#!/bin/bash
# Minimal link probe: does libdeko3d_backend.a resolve cleanly against
# libnx + libdeko3dd + libstdc++ alone (no librexglue)? That confirms the
# archive's own undefineds (dk*, nwindow*, operator new/delete, typeinfo,
# printf/puts/memcpy/memset, gxx_personality) are all provided by the
# toolchain -- i.e. nothing missing at the architecture layer. Whether it
# *also* fits inside the big librexglue.a is a separate question that
# only matters once an actual IGraphicsSystem* is constructed and called
# from rexguest code (which we do not have yet, by design -- this is the
# skeleton).
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/sdk
OUT=/work/projects/switch-posix-shim/stage1
BACKEND="$OUT/libdeko3d_backend.a"
[ -f "$BACKEND" ] || { echo "missing backend .a"; exit 1; }

# Tiny stub TU that calls rex_gpu_create, casts to IGraphicsSystem*, calls
# every pure virtual, then deletes. If the backend's vtable matches the
# host IGraphicsSystem, every call here resolves to a real function --
# there is no "look like a virtual but jump to garbage" hazard left.
cat > /tmp/stub.cc <<'EOF'
#include <cstdint>
#include <cstdio>
#include <switch.h>

#include <rex/system/interfaces/graphics.h>
#include <rex/system/gpu_plugin.h>

// Real SDK plugin ABI (rex/system/gpu_plugin.h:47).
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
extern "C" uint32_t rex_gpu_abi_version();

int main(int argc, char** argv) {
  (void)argc; (void)argv;
  uint32_t abi = rex_gpu_abi_version();
  std::printf("[probe] ABI 0x%08x (expect %u)\n", abi, rex::system::kGpuPluginAbiVersion);

  rex::system::GpuCreateInfo info{};
  info.struct_size = sizeof(info);
  info.backend     = "any";

  auto* gs = rex_gpu_create(abi, &info);
  if (!gs) { std::printf("[probe] create returned null\n"); return 1; }

  // Exercise every pure virtual + a few defaults to prove the vtable is
  // the real one. If any pointer is wrong, this crashes at runtime --
  // which is exactly the silent corruption hazard the hand-built ABI
  // had.
  auto s1 = gs->SetupPresentation(nullptr);
  auto s2 = gs->SetupGuestGpu(nullptr, nullptr);
  std::printf("[probe] SetupPresentation=0x%08x SetupGuestGpu=0x%08x\n", s1, s2);
  std::printf("[probe] has_presentation=%d\n", (int)gs->has_presentation());
  std::printf("[probe] provider=%p presenter=%p\n",
              (void*)gs->provider(), (void*)gs->presenter());
  gs->SetInterruptCallback(0, 0);
  gs->InitializeRingBuffer(0, 0);
  gs->EnableReadPointerWriteBack(0, 0);
  gs->InitializeShaderStorage({}, 0, false);
  gs->Shutdown();
  return 0;
}
EOF

echo "=== compile stub ==="
aarch64-none-elf-g++ -std=gnu++23 -O2 -w \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
  -D__SWITCH__ \
  -I$SDK/include -I$SDK/include/rex/platform/switch_posix \
  -isystem $DEVKITPRO/libnx/include \
  -isystem $DEVKITPRO/portlibs/switch/include \
  -c /tmp/stub.cc -o "$OUT/stub.o" > "$OUT/stub_compile.log" 2>&1
if [ ! -s "$OUT/stub.o" ]; then
  echo "  COMPILE FAIL"
  sed -n '1,30p' "$OUT/stub_compile.log"
  exit 1
fi
echo "  OK"

echo ""
echo "=== link stub + backend + libnx + libdeko3dd ==="
aarch64-none-elf-g++ \
  -specs=$DEVKITPRO/libnx/switch.specs \
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
  -Wl,--nx-module-name=fh1-probe \
  -Wl,-z,nopack-relative-relocs \
  -L $DEVKITPRO/libnx/lib \
  -o "$OUT/probe.elf" \
  "$OUT/stub.o" "$BACKEND" \
  -Wl,--start-group -lnx -ldeko3dd -lm -Wl,--end-group 2>"$OUT/probe_link.err"
RC=$?
if [ $RC -eq 0 ]; then
  echo "  LINK OK"
  aarch64-none-elf-size "$OUT/probe.elf" | sed 's/^/    /'
else
  echo "  LINK FAILED (rc=$RC)"
  sed -n '1,40p' "$OUT/probe_link.err"
fi

echo ""
echo "=== elf2nro ==="
if [ -f "$OUT/probe.elf" ]; then
  elf2nro "$OUT/probe.elf" "$OUT/probe.nro" \
    --nacp=/dev/null 2>"$OUT/probe_elf2nro.err" \
    && echo "  NRO OK  $(stat -c%s $OUT/probe.nro 2>/dev/null || echo 0) B" \
    || { echo "  elf2nro FAILED"; head -5 "$OUT/probe_elf2nro.err"; }
fi

echo ""
echo "=== confirm symbols in the linked ELF ==="
if [ -f "$OUT/probe.elf" ]; then
  aarch64-none-elf-nm -C "$OUT/probe.elf" 2>/dev/null \
    | grep -E "rex_gpu|fh1::deko3d::SwitchGraphicsSystem|IGraphicsSystem::(Setup|Shutdown|has_presentation|provider|presenter|SetInterruptCallback|InitializeRingBuffer|EnableReadPointerWriteBack|InitializeShaderStorage)" \
    | sort -u | sed 's/^/    /'
fi
echo "DONE"