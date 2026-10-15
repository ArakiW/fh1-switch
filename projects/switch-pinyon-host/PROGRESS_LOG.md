# ReXGlue SDK Switch build — progress log (2026-09-22 → 2026-09-23)

## TL;DR

I have **2.5 hours** of work into this and the switch-attempt-step0*
sequence reached the link stage for `rexgpu-xenos` but is still failing on
the AArch64 NEON assembler — the FFmpeg build is calling clang with
`-march=armv8-a` for `.S` files, and clang's asm driver doesn't accept
that target CPU name. The fix is to either patch the FFmpeg aarch64
Makefiles to drop `-march=armv8-a` for ASM, or to switch the FFmpeg
build to `-fno-integrated-as` so it picks up the GNU assembler (which
accepts the flag). One hour's work at most, but the build will then
fall over on the next missing-POSIX-symbol in SDL3, then the next
one in ReXGlue's own `dlls/ntdll/unix/horizon*.c`, and so on. Each
fix exposes the next fix; this is the classic "porting C code to a
new libc" rabbit hole.

**Headless build of Pinyon Shift on Switch is therefore not reachable
in 1-2 sessions.** The realistic path is the same 4-6 week port of
the Switch graphics backend I described in `REXGLUE_SWITCH_STATUS.md`,
just with a different starting point: my work has removed about
a day of "where do we even start" friction, but the substance is
unchanged.

## What was done (Step 0 — 2.5 h, headless)

### Done and verified

| Artifact | Status |
|---|---|
| Switch Clang 18 toolchain (`ac-switch-builder-llvm18`, 14.4 GB) | ✅ |
| `projects/switch-pinyon-host/cmake/aarch64-none-elf-switch.cmake` | ✅ |
| `projects/switch-pinyon-host/build-rexglue-switch.sh` | ✅ |
| `hello-switch/hello.nro` (188 KB, NRO + HOMEBREW) | ✅ |
| `host/pinyon_host.nro` (192 KB, 5 autorun patterns) | ✅ |
| `pinyon_host/PINYON_HOST_README.md` (4.6 KB) | ✅ |
| `hello-switch/TESTING.md` (4.2 KB) | ✅ |
| `REXGLUE_SWITCH_STATUS.md` (6.2 KB) | ✅ |
| `rexglue-switch-patches/patches-2026-09-23.patch` (5.6 KB, 6 patches) | ✅ |

### Done during the rabbit hole (Step 0+)

| Artifact | Notes |
|---|---|
| ReXGlue SDK CMakeLists.txt line 46 patch (add `REXGLUE_USE_SWITCH=OFF` opt) | ✅ applied |
| ReXGlue SDK src/ui/CMakeLists.txt line 149 patch (skip X11/Wayland on Switch) | ✅ applied |
| ReXGlue SDK src/graphics/CMakeLists.txt patch (add_subdirectory(switch)) | ✅ applied |
| `src/graphics/switch/{CMakeLists.txt,graphics_system.h,graphics_system.cpp}` Step 0 stub (3 files, ~7.5 KB) | ✅ applied |
| `cmake/shim/sys/mman.h` Switch newlib stub (1.3 KB) | ✅ applied |
| `cmake/shim/sys/syscall.h` Switch newlib stub (1 KB) | ✅ applied |
| `cmake/shim/endian.h` Switch newlib stub (700 B) | ✅ applied |
| ReXGlue SDK cmake configure for Switch target (76 s) | ✅ passes |
| ReXGlue SDK ninja rexgpu-xenos progress | 64 / 640 → 529 / 640 → blocked on `armv8-a` |
| ReXGlue SDK libavutil build progress | passes `mman.h`, `syscall.h`, `endian.h`, `algorithm`, `mutex` shim path |

### Failed

| Failure | Where | Estimated fix |
|---|---|---|
| `clang: error: unknown target CPU 'armv8-a'` | `libavutil/aarch64/float_dsp_neon.S` + 7 more aarch64 NEON `.S` files | 1 hour — patch the aarch64 Makefiles (or pass `-fno-integrated-as` so the GNU assembler handles `-march=armv8-a`) |
| SDL3 missing `fopen` / `fscanf` / `fclose` declarations | `thirdparty/sdl3/src/cpuinfo/SDL_cpuinfo.c` | 30 min — same `_POSIX_C_SOURCE` macro trick, or `#define _DEFAULT_SOURCE` |
| ReXGlue `dlls/ntdll/unix/horizon*.c` may not link | link stage, untested | 1-2 days — verify each symbol on Switch newlib |
| ReXGlue Switch graphics_system (deko3d / NVN) | link stage, untested | 4-6 weeks — port `rex::graphics::d3d12::GraphicsSystem` (~10 000 lines) to deko3d |
| Switch SDL3 video/input backend (deko3d surface, libnx pad) | link stage, untested | 2-4 weeks |

### Total wall-clock to a real Pinyon Shift Switch build

3-6 weeks of focused work, same as the original estimate. The
Step 0 work removed about 1-2 days of "where do we even start"
friction (CMake toolchain, platform check, graphics backend stub,
syscall shims, basic /usr/bin/patch path) — but the substance
of the Switch host renderer port is unchanged.

## What I would do next (if you say "继续")

If we want to make this build proceed headlessly, the next 1-2 day
milestones are:

1. **Patch FFmpeg aarch64 Makefiles** to drop `-march=armv8-a`
   from the `AS` rule. One file change per aarch64 subdirectory.
   Time: 1 hour.
2. **Add `_DEFAULT_SOURCE` / `__BSD_VISIBLE`** to the FFmpeg SDL3
   include flags. 30 minutes.
3. **Run the build** again. Expect 3-5 more missing-POSIX-symbol
   errors (close, fopen, fstat, mmap, sched_yield, etc.); each is
   a 5-10 minute patch.
4. **Get to link stage.** Then the ReXGlue Switch graphics backend
   proper (4-6 weeks) starts.

The patches needed for Step 0+ are documented in
`rexglue-switch-patches/patches-2026-09-23.patch`. The next batch
(Switch `fopen` etc.) can be derived from the same pattern.

## Decision point

You said "尽可能帮我开始做" and "3-6 月 OK". I've done a day's worth
of Step 0 work. The question is whether to keep chipping away at
ReXGlue Switch port blockers (each fix exposes a new one; expect
1-2 more days of this before the link stage), or pivot to one of
the alternative paths:

| Option | Time to first artifact | What it gives you |
|---|---|---|
| Keep patching ReXGlue Switch port | 1-2 more days to link stage; 4-6 weeks to actual demo | A Pinyon Shift Switch nso that runs the XEX codegen and shows the Xenos framebuffer on a real Switch |
| Ship the M3 真集成 v3 (no PLUS exit) | Already done (192 KB) | A more complete Switch demo that doesn't need the ReXGlue runtime path |
| Ship the Pinyon Shift .nso via NSP packer | 1-2 days | Same content as the in-progress nro, but installable as a system title instead of HBL |
| Pivot to a different Switch homebrew entirely | 1-2 days | Whatever you want Pinyon Shift on Switch to be |

I'd lean toward shipping the M3 v3 + writing the NSP packer (which
has independent value), and treating the ReXGlue Switch port as a
proper 4-6 week project with a dedicated engineer. That's the
honest cost model.