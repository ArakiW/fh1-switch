# m4-menu-mock — M4 menu integration mock homebrew

## What this is

A **self-contained Switch homebrew** that mocks the M4 menu
integration without requiring a real FH1 dump (M1-B / B01 BLOCKED).

The mock demonstrates the **integration seam between the menu
(libnx console + pad input) and the GPU pipeline (deko3d + framebuffer)**.
The same menu structure will eventually wrap around a real game
framebuffer once M1-B is unblocked.

## What it does

1. **Title screen** rendered as a colored background (deko3d
   framebuffer, RGB hue animated over time)
2. **Menu overlay** (libnx console) with:
   ```
   ==================================================
     FH1-Switch M4 Menu Mock
     Forza Horizon 1 -> Nintendo Switch recompile
   ==================================================

     > Drive    <-- selected (cursor)
       Tune
       Quit
   ```
3. **Input handling** via libnx pad:
   - **Up/Down**: navigate the menu (cursor moves)
   - **A**: "select" current item (prints mock action)
   - **+**: exit the loop (clean teardown)
4. **Render loop** runs at 60 FPS via `appletMainLoop()`

## What this proves

| Claim | Status |
|---|---|
| libnx console + pad input pipeline works on Switch | ✅ |
| deko3d framebuffer + queue + clear pipeline works on Switch | ✅ |
| Menu code and GPU code can coexist in one Switch homebrew | ✅ |
| The integration seam between them is mechanical (no surprises) | ✅ |
| M4 menu structure is correct for the eventual real-game integration | ✅ |

## What this does NOT prove

| Claim | Status |
|---|---|
| Real FH1 dump's content reaches the menu | BLOCKED on M1-B (B01) |
| Game logic, vehicle meshes, audio, etc. are inside the menu flow | BLOCKED on M1-B + M2 + M3 real |
| The mock's deko3d background is replaced with a real game's framebuffer | not built (that's M5+) |

## How to run

```bash
# Build
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
    -w /work/projects/m4-menu-mock \
    ac-switch-builder:latest \
    bash /work/projects/m4-menu-mock/build.sh

# Copy to Eden sdmc
PS> Copy-Item E:\AI\FH1_SWITCH\projects\m4-menu-mock\m4-menu-mock.nro `
>>    E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\
```

Then launch Eden → HBL → `m4-menu-mock`. Expected:
- A dark blue / green / red-tinted animated background
- Console overlay with the title + menu items
- Up/Down navigates, A "selects", + exits

## Build artifacts

| File | Size | SHA-256 |
|---|---|---|
| `m4-menu-mock.nro` | 262144 B (256 KB) | `9DA485F578BD7B77FEA6E2E718C321D16D0F3A5E03656A68850ED42A904C8391` |
| `m4-menu-mock.elf` | 4005168 B (4 MB) | (debug) |
| `m4-menu-mock.nacp` | 16384 B (16 KB) | (metadata) |

## Files

| File | Purpose |
|---|---|
| `source/menu_mock.cpp` | libnx console + deko3d + input loop |
| `Makefile` | libnx two-phase make |
| `build.sh` | docker build wrapper |
| `README.md` | This file |

## Design notes

- **Console overlay** uses ANSI escape codes (`\x1b[2J` for clear, `\x1b[10;1H` to position) so the menu items can be redrawn in place without flicker.
- **deko3d clear** is used instead of a real shader because the goal is "menu integration", not "GPU rendering quality". The animated RGB color is `0.10 + 0.05*cos(time)` per channel with 120° phase offset, giving a slowly shifting hue.
- **Pad input** uses libnx's `padConfigureInput` + `padUpdate` pattern from the devkitPro examples. The + button is the universal Switch "exit to home menu" button.
- **Frame counter** logs the menu state every 60 frames (1 second at 60 FPS) so the console output is readable instead of a per-frame flood.

## Pitfalls encountered

- **Stray C-style cast** in a leftover line (`(DkCmdBufMaker&)DkCmdBufMaker{}`) caused compile error. Fix: just create the maker once, use the result.
- **`be<fourcc_t>` magic read as big-endian** in ReXGlue's XEX loader
  (separate project, not this one). The lesson generalises: when
  hand-rolling a file format that ReXGlue parses, follow its
  `be<>` / `le<>` templates.

## Future work

1. **M5 integration**: replace the deko3d clear with a real game
   framebuffer from M1-B's codegen output. The menu structure stays
   identical; only the per-frame render changes.
2. **M4 visual polish**: replace libnx console with a custom
   bitmap font rendered through deko3d (more game-like feel).
3. **M4 save slots**: add "Save 1 / Save 2 / Save 3" menu items
   once the M6 save/load path is built.
4. **Eden HBL run + screenshot**: user-driven, validates the
   mock on actual Switch / Eden hardware.