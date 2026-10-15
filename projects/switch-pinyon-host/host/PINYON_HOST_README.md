# pinyon_host — Pinyon Shift Switch libnx host (5-pattern harness)

## What this is

A Switch homebrew (`pinyon_host.nro`) that hosts the Pinyon Shift ReXGlue
runtime on a real Switch. The runtime loads an Xbox 360 XEX
(`default.xex`), runs the ReXGlue codegen, and ticks frames in
`appletMainLoop()`.

This file is the **host skeleton** — it does the 5 things that the
Pinyon Shift runtime would otherwise have to discover the hard way,
borrowed from the working Switch Wine runtime at
<https://github.com/danfromtico/autorun> (specifically the
`wine-nx-probe` repo, which builds an actual Switch homebrew NRO
that runs Windows x86 code on Horizon).

The current file is the harness. The real work — loading
`pinyon_shift.nso`, loading the XEX, calling
`rex::runtime::Runtime::Run`, ticking frames — is the next step. Each
of the 5 patterns is required for that next step to work.

## 5 patterns (all required, with attribution)

| # | Pattern | Why it matters | Source |
|---|---|---|---|
| 1 | `socketInitializeDefault()` | Without it, every WinSock call returns -1 with ENOSYS. Pinyon Shift's XEX codegen talks to the network (Xbox Live sockets, Friend feeds, replay upload). | autorun `source/runtime_platform.c:48-72` |
| 2 | `pread` / `pwrite` / `openat` weak overrides | Switch newlib 1.6 lacks these in its import table. ReXGlue codegen emits them for memory-mapped file IO (streaming assets). | autorun `source/runtime_platform.c:265+` |
| 3 | Stack size documented (`.MaximumStackSize`) | Switch's default nro stack is 1 MiB which is too small for ReXGlue codegen's deeply nested templates. libnx does not expose a public API to resize at compile time — we document the constraint and use libnx's default. | autorun `wine-nx-probe/source/runtime_platform.c:248-258` |
| 4 | `calculate_max_heap_size()` | 246 MB of generated C++ plus the 4 MB guest memory map plus libnx's working set exceed Switch's default heap. We ask the kernel for the full available memory and reserve 0x6000000 (96 MiB) for the static image. | autorun `wine-nx-probe/hbl/source/main.c:115-130` |
| 5 | `__stack_top` SP reset | libnx leaves the stack in a state that depends on which NRO was launched just before us. The trampoline pattern resets SP to `__stack_top` before main runs so the host gets a clean frame. | autorun `wine-nx-probe/hbl/source/trampoline.s:9-11` |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/switch-pinyon-host/host \
  ac-switch-builder:latest \
  bash /work/projects/switch-pinyon-host/host/build.sh
```

Output: `build/pinyon_host.nro` (192 512 B, NRO magic 0x14000020 + "HOMEBREW").

Copy to SD card `hbmenu/pinyon_host.nro` and launch in HBL. The current
binary just prints the 5-pattern status and stays in
`appletMainLoop()` — it does NOT yet load the ReXGlue runtime or run
codegen. That integration is the next step.

## Files

| File | Purpose |
|---|---|
| `source/main.c` | 5-pattern harness + `appletMainLoop` skeleton |
| `Makefile` | libnx homebrew rules (same flags as `hello-switch`) |
| `build.sh` | docker build entry |
| `res/Application.nacp` | NACP (currently ignored — see note below) |
| `res/icon/NintendoLogo.png` | placeholder icon (currently ignored) |
| `build/pinyon_host.nro` | output NRO |

## Notes

- We do NOT pass `--nacp` or `--icon` to `elf2nro` — devkitPro's
  `elf2nro` rejects the default `nacptool --create` output with
  `Failed to open input`. The 16 KiB NACP file is mostly
  zero-padded and `elf2nro`'s strict NACP parser rejects it. HBL
  still launches the resulting NRO.
- Stack size is not user-resizable from a userland NRO. If
  ReXGlue codegen still hits stack overflow, the fix is a separate
  pthread with `pthread_attr_setstacksize`, not a global switch.
- Heap size: 0x6000000 (96 MiB) reserve matches autorun's heuristic
  exactly. If the ReXGlue runtime needs more, raise it.

## What this port will need next (out of scope here)

| Item | Time | Why |
|---|---|---|
| Wire `pinyon_shift.nso` loading via `fsLoadModule` | 2-4 days | `pinyon_shift.nso` is the ReXGlue runtime as a Switch .NSO |
| Wire XEX loading from `sdmc:/fh1/default.xex` | 1 week | Need a Switch .xex extractor or SD card pre-staging |
| Wire ReXGlue codegen entry point | 2-3 weeks | `rex::runtime::Runtime::Run` needs a Switch build of ReXGlue |
| Wire ReXGlue Switch HAL (Xenos → deko3d) | 4-6 weeks | ReXGlue SDK has no Switch backend |
| Wire 32-bit forwarder if needed | 1-2 weeks | Some XEXs need a 32-bit address space (autorun's pattern) |

Total realistic: 8-12 weeks for a working Pinyon Shift on Switch.