# M1-D Eden runbook — running FH1-Switch nros on Eden 0.2.1

## Status

Eden CLI 0.2.1 on this machine crashes with ACCESS_VIOLATION (0xC0000005)
when launched headless. Switch emulators on Windows generally need a GPU
surface (Vulkan / SDL2) to boot, which a headless process cannot provide.

M1-D is therefore **a manual test on `eden.exe` GUI**, not an
automated one. Everything else is prepared.

## What was set up automatically

```
E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\
├── keys\prod.keys                (16 B; SHA-256 verified against user-provided copy)
├── firmware\23.0.0\               (Switch 23.0.0 NCA dump, extracted from
│                                   23.0.0固件.zip; see Eden's own load path)
└── user\sdmc\switch\
    ├── skeleton.nro              (196 608 B; M1-C: deko3d device probe)
    └── probe-switch-runtime.nro   (192 512 B; M1-E: pthread/atomic/memory probe)
```

`E:\AI\FH1_SWITCH\projects\skeleton-nro\skeleton-nro.nro` and
`E:\AI\FH1_SWITCH\projects\probe-switch-runtime\probe-switch-runtime.nro`
were copied into Eden's virtual SD card at `user/sdmc/switch/` so the
Homebrew Launcher picks them up automatically on next boot.

## How to run them in Eden GUI

1. Launch `eden.exe` (not `eden-cli.exe`).
2. Configure once:
   - Settings → System → `Firmware Path` = `firmware` (本机实测: NCA files 在 `firmware/` 根下, 不在 `firmware\23.0.0\` 子目录)
     (Eden expects the directory of NCAs, which is the extracted
     `firmware\23.0.0`).
   - Settings → System → `Keys` = the path to `keys\prod.keys`
     (`eden.exe` will display "prod.keys" as a detected key file).
3. Boot into the HOS (Heures Operation System) and wait for the home
   menu.
4. Hold **R** while launching a title to enter **HBL (Homebrew
   Launcher)** — or install a forwarder (e.g. the
   `nx-hbmenu` NRO or Atmosphere's title redirection) so HBL boots
   automatically.
5. In HBL, select `skeleton.nro` → the screen prints
   `Hello FH1-Switch` + `ReXGlue host build: PASS at <date>` +
   `deko3d device created: yes`, then `Press PLUS to exit`.
6. Return to HBL, select `probe-switch-runtime.nro` → prints
   the pthread/atomic/memory probe results including the line
   `Switch user-mode mmap is NOT available (devkitPro newlib omits
   <sys/mman.h>)` confirming R05.

If `eden.exe` does not boot because of a Vulkan initialization error
(typical on headless Windows Server / RDP / no-GPU VMs), this
runbook does not apply — see "Limitations" below.

## Output verification

All nro output is sent to the Switch system log, which Eden
mirrors to `user\log\eden_log.txt` on shutdown. To read it without
shutting Eden down, use `eden.exe` with the `Logging` overlay
(View → Logs), or grep the post-shutdown file:

```bash
# After the guest has been powered off:
grep -E "Hello FH1|deko3d device|pthread_create|user-mode mmap" \
    "E:\AI\【Eden】\user\log\eden_log.txt"
```

Expected lines (M1-C skeleton):
```
Hello FH1-Switch
ReXGlue host build: PASS at <date>
deko3d device created: yes
```

Expected lines (M1-E probe):
```
[pthread]
  pthread_create(thread=0..3): ok
  atomic counter: expected=40000 got=40000 ok
[atomic_flag lock-free path]
  uncontended test_and_set: ok
[Switch heap probe (malloc / free)]
  malloc 16 MiB: ok (head=0xa5 tail=0xa5)
[Switch runtime info]
  Switch user-mode mmap is NOT available (devkitPro newlib omits
  <sys/mman.h>) — confirms R05 in PLATFORM_DEPENDENCIES.md.
```

## Limitations

| Limitation | Workaround |
|---|---|
| `eden-cli.exe` crashes on this Windows host (ACCESS_VIOLATION; needs a GPU surface). | Use `eden.exe` GUI. |
| `eden.exe` also crashes if no Vulkan-capable GPU is present (common on Windows Server / RDP / no-graphics VMs). | M1-D then cannot be done on this host; do it on your local gaming PC. |
| `probe-switch-runtime.nro` only ever calls `malloc(16 MiB)` (not `mmap`) because R05 was confirmed upstream. | The nro exercises a path that *would* fail with `mmap` on Switch, so its `ok` line for `malloc` is the expected good outcome. |
| `skeleton.nro` only creates a `dk::Device` and prints; it does **not** render anything. | This is intentional: M1-C's goal is to prove the toolchain produces a valid nro that can enter HBL and reach `dk::DeviceMaker::create()`. Full rendering is M3+. |

## Next steps after a successful run

| Outcome | Action |
|---|---|
| Both nros print their expected output and return to HBL cleanly | Mark M1-D PASS in `STATUS.md`. Move to M2-C (real Switch fault handler), then M3-C (real Xenos→GLSL translator on actual hardware). |
| One nro panics / faults | The corresponding `STATUS.md` row is BLOCKED; capture the `eden_log.txt` panic + register dump and update the relevant `docs/research/` doc with the new finding. |
| Eden can't boot at all | M1-D remains BLOCKED; do it later on a real Switch or on a different host. |
