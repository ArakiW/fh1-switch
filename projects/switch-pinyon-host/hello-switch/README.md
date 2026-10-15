# Switch Hello — minimal homebrew compiled to Switch .nro

## Status

| 项 | 状态 | 证据 |
|---|---|---|
| Build pipeline | ✅ PASS | `build/hello.nro` 188 416 B, NRO magic 0x14000020 + "HOMEBREW" string |
| Copied to Eden sdmc | ✅ | `E:\Eden\user\sdmc\switch\hello-switch.nro` (188 416 B) |
| Run in Eden HBL | ⏳ Pending user desktop session | needs user to launch HBL in Eden |

## Key design decision: PLUS button is reserved for game-start

The Joy-Con / Pro Controller **PLUS** button is the same physical button
HBL uses to launch homebrew in Eden. On a real game, PLUS is the
START button (open pause menu / start a new round). Treating PLUS as
"quit" would force a design conflict when this template grows into a
real game. The demo therefore:

- **Does NOT** break on `HidNpadButton_Plus`.
- **Does NOT** consume any other buttons.
- Lets `appletMainLoop()` return false when HOS signals exit
  (HOME button, sleep, focus loss, ...).
- Calls `padUpdate(nullptr)` each frame so the OS knows we are still
  alive (without it, the kernel may mark the applet as stuck and
  suspend / kill it after a short timeout).

To exit, the user presses **HOME** on the Joy-Con.

## How it builds

`build-loop.sh` runs inside `ac-switch-builder:latest` docker image:

```
# 1. Compile (aarch64-none-elf PIE)
aarch64-none-elf-gcc -fPIE -O2 -Wall \
    -isystem /opt/devkitpro/libnx/include \
    -c /tmp/hello.c -o /tmp/hello.o

# 2. Link with switch.specs + libdeko3d + libnx
aarch64-none-elf-gcc -specs=/opt/devkitpro/libnx/switch.specs -fPIE \
    -L /opt/devkitpro/portlibs/switch/lib -L /opt/devkitpro/libnx/lib \
    -Wl,--nx-module-name=hello \
    /tmp/hello.o -ldeko3d -lnx -o build/hello.elf

# 3. elf2nro wrap (no NACP, no icon)
elf2nro /tmp/hello.elf build/hello.nro
```

## Two non-obvious pitfalls (documented in build-loop.sh comments)

1. **Do NOT add `-L portlibs/aarch64-none-elf/lib` or
   `-L devkitA64/aarch64-none-elf/lib` at link time.** Those paths make
   the linker pick the non-PIC libgcc.a from gcc 15.2.0, which
   produces `read-only segment has dynamic relocations` against
   `switch.specs`. Use only `-L portlibs/switch/lib` and `-L libnx/lib`
   at link time.

2. **Do NOT pass `--nacp=` or `--icon=` to elf2nro here.** devkitPro's
   elf2nro rejects the default `nacptool --create` output with
   `Failed to open input` (the 16 KiB NACP is mostly zero-padded and
   elf2nro's parser is strict). The resulting .nro will have a
   default-zero NACP. HBL still launches it (HBL only needs the .nro
   magic + the .text / .rodata / .data segments). To embed a real NACP
   later, use nstool or the devkitPro NRO tooling chain directly.

## Run in Eden HBL (user desktop session)

1. `E:\Eden\user\sdmc\switch\hello-switch.nro` exists (build-loop.sh
   copies it automatically).
2. Launch Eden GUI in your desktop session.
3. Use HBL (hold **R** while launching a title) → select
   `hello-switch.nro`.
4. Expected: console displays
   `hello from switch-pinyon-host demo`
   `press HOME to exit (PLUS is reserved for game start)`.
5. Press **HOME** to exit back to HOS home menu.

## Future work (out of scope for this minimal demo)

| Item | Time | Why |
|---|---|---|
| Real NACP + icon embedding (nstool, hactoolnet) | 0.5 d | Currently the .nro has a zero NACP. HBL still launches it. |
| Pinyon Shift host (libnx harness for Win32 API) | 4–8 wk | To run the full FH1 XEX, not just a hello world |
| ReXGlue Switch HAL (deko3d backend) | 4–6 wk | To render Pinyon Shift's Xenos-shader-derived visuals on Switch |
| ROMFS + NSP packaging | 1 wk | To install on a real Switch without HBL |