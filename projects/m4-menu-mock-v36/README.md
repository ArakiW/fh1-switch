# m4-menu-mock-v36

FH1-Switch M4 menu mock, **v36-pattern dual path** edition. Architecture
lifted from `E:\AI\AC-SWITCH\release\v36\` source (nro SHA
`8A7C7067B662909202094A86FEEC9DDCC3BFCAFDBE3F1E6268E8C3166BFC585E`).

## Architecture

```
main()
  ├─ consoleInit(nullptr)
  ├─ try_full_deko3d_init(...)              ← with try/catch (v36 line 386)
  │    ├─ success → consoleExit() → run_deko3d_menu()
  │    └─ failure → run_console_menu()       ← console still alive
  └─ consoleExit()  [only if not yet released]
```

Mirrors `ac_switch_main.cpp:362` (consoleExit BEFORE deko3d swapchain) and
`ac_switch_main.cpp:386-401` (try/catch around renderer init).

## Why this differs from upstream v36

Upstream v36 releases the console **unconditionally** before the renderer
probe because their demo loop only writes to `sdmc:/switch/ac_switch_run.log`
via `freopen`. Our fallback path needs the libnx console framebuffer
alive so the menu is **visible on Eden** — so we only release the console
once `try_full_deko3d_init` returns true.

## Build

```sh
./build.sh
```

Outputs:

| File | Size | SHA-256 |
|---|---|---|
| `build/m4-menu-mock-v36.elf` | ~3.9 MB | debug symbols |
| `build/m4-menu-mock-v36.nro` | 270 KB | TBD per build |

Toolchain: `ac-switch-builder:latest` docker image (aarch64-none-elf-g++ +
deko3d headers + libnx).

## Where it runs

### Real Switch (HBL)
- **deko3d path** activates
- Hue-animated background rendered via `dkQueuePresentImage`
- Drive / Tune / Quit menu on top
- D-Pad / + button to navigate

### Eden 0.2.1
- **Same NVDRV stub limitation** as every other deko3d .nro we've built
- deko3d hits an unmapped memory address on Eden and the .nro data-aborts
  (Switch OS calls `svcBreak` → userspace PANIC → emulator terminates
  with `Cannot execute instruction at unmapped address 0x1`)
- Even with `try/catch`, this can't be caught because it's a hardware-level
  data abort, not a C++ exception

For Eden visual verification of the same menu, use
`projects/m4-menu-mock-console/` (the console-only build that we proved
runs at 40 FPS with the menu visible).

## v36 references used

| Reference | What it told us |
|---|---|
| `ac_switch_nro.cpp` lines 42-46 | `init_console()` pattern |
| `ac_switch_main.cpp` lines 362-368 | consoleExit BEFORE deko3d swapchain |
| `ac_switch_main.cpp` lines 386-401 | try/catch around renderer init |
| `runtime/platform/switch/CMakeLists.txt` | `-specs=switch.specs`, `-lnx -ldeko3d`, `-z nopack-relative-relocs` |
| `runtime/platform/switch/ac_switch_nro.cpp` `g_ac_switch_console_released` | cross-block guard flag pattern |

## Pitfalls fixed during this build

1. **C API, not C++ wrapper** — `deko3d.h` provides the C interface
   (`dkDeviceCreate`, `dkSwapchainMaker`, …). The `deko3d.hpp` wrapper
   uses different names; stick with the C API to match v36's
   `switch_renderer.cpp`.
2. **Link order matters** — `nvGpuChannel*` symbols live in `libnx.a`.
   `-lnx -ldeko3d` leaves them unresolved because libnx is processed
   before deko3d's references are seen. Use **`-ldeko3d -lnx`**.
3. **deko3d throws on Eden, doesn't return null** — wrap init in
   `try/catch (std::exception&)` per v36's `ac_switch_main.cpp:386-401`.
4. **consoleInit can't be re-called after consoleExit** on Eden. So the
   fallback path must run before console is released.
5. **Linker flags** — `-Wl,--defsym=__nx_heap_size=0x20000000` (gcc
   driver doesn't recognise `--defsym` directly; needs the `-Wl,`
   prefix to forward to ld).