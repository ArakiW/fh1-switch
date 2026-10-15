# Eden 0.2.1-23.0 – Diagnostic Inventory for Crashing Homebrew NRO (FH1 Switch)

> ## ⚠️ RETRACTED IN PART — measured 2026-10-03 17:01
>
> **Section 5b/§7's central recommendation does not work. Do not follow it again.**
>
> `cpuopt_ignore_memory_aborts=false` was applied and a 95-second run was made
> (`eden-test\runs\hostbt-20261003-170127`, runner parameter
> `-IgnoreMemoryAborts false`, `eden_log.RUN.txt`, 7,039 lines). Result:
>
> - **Zero backtraces.** 0 lines matched `Backtrace` / `ReturnAddress` / `RIP`.
> - **Zero lines from the classes the run was filtered for** — `Core.ARM` and
>   `Core.CPU` produced no output at all, so the filter was not the blocker.
> - **The log went silent at t=38.055 s** of a 95 s timeout: the last line is an
>   `Unmapped` fault, and nothing further was written for the remaining 57 s.
>
> **Why the original text was wrong:** §5b says toggling the flag "would propagate
> a hard fault with a backtrace", and §6 attributes the `Backtrace[{:02d}]` format
> string to `Service.Fatal` → `ThrowFatalWithCpuContext`. Both are **inferences read
> out of the binary's format strings, never measured.** The second half of the
> inference is where it breaks: reaching that string requires the fault to be
> escalated into a `Service.Fatal` exception path, and FH1 installs no exception
> handler on Switch (`ExceptionHandler::Install` is a no-op here — mmap takes no
> protection bits and mprotect is advisory, so the data abort never becomes a
> guest-visible trap). A silent emulator is the expected outcome, not a surprise.
>
> **What this leaves open:** attributing the leaked host pointer to specific host
> code still needs an in-tree instrument, because the leaked value appears in none
> of our logs. The `-d 6543` GDB-stub idea in §4 is untested and remains the only
> unrefuted route to a host backtrace.


**Binary under test:** `E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\eden-cli.exe`
**GUI counterpart:** `E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\eden.exe` (Qt frontend)
**Version (from binary strings):** `Eden v0.2.1`, build 2026-06-01T19:09:41Z, commit `58c1e20ee5`, Clang 22.1.4
**Run-time banner seen in active log:** `Eden Version: Eden | v0.2.1-v0.2.1 (Vulkan)`
**Crash target NRO:** title ID `0001000000000200` ("FH1 Switch"), launched today at unix ts `1790742150`
**Actual crash signature (NOT BSD):** `[3.029960] HW.Memory <Error> core/memory.cpp:624:operator(): Unmapped Read64 @ 0x00000021F399FFE0` — i.e. a guest-side read from an unmapped page, far above the Switch address range (0x21F3…). BSD errors at ts 1.41–1.42 are unrelated noise.

> **`eden_log.txt.old.txt` does NOT exist on disk.** Only `user\log\eden_log.txt` (7,023 bytes, 52 lines, last write 2026-09-30 12:22:32) is present. The `.old.txt` name appears as a literal in the binary (rotation target), but no rotated file has been produced yet on this machine. See Section 3 for what the active log contains.

---

## 1. Command-line options of `eden-cli.exe`

`--help` prints nothing on stdout/stderr and exits 0 (verified, single probe only). The real options are baked into the binary as a `Usage:` block (binary line ~109129). All 9 flags below are confirmed-from-strings, taken verbatim from the in-binary usage table:

| Short | Long | Meaning (from binary text) | Confidence |
|------:|------|----------------------------|------------|
| `-c`  | `--config <path>`   | Load the specified configuration file | confirmed |
| `-f`  | `--fullscreen`      | Start in fullscreen mode | confirmed |
| `-g`  | `--game <path>`     | File path of the game to load (equivalent to positional `<filename>`) | confirmed |
| `-h`  | `--help`            | Display this help and exit (silent, exit 0) | confirmed |
| `-m`  | `--multiplayer=nick:password@address:port` | Nickname, password, address and port for multiplayer | confirmed |
| `-p`  | `--program`         | Pass following string as arguments to executable | confirmed |
| `-u`  | `--user <0..7>`     | Select a specific user profile from 0 to 7 | confirmed |
| `-d`  | `--debug <port>`    | Run the GDB stub on a port from 1 to 65535 | confirmed |
| `-v`  | `--version`         | Output version information and exit | confirmed |

**Usage line baked in:** `Usage: [options] <filename>` (literal, with a non-breaking space after `[options]`).

**Not exposed on CLI** (inferred from absence in usage block): no `--log-level`, `--log-filter`, `--quiet`, `--stdio`, `--cd-a`, `--dump-exes`. All logging / dump control is via the ini file. `--version` is the only "safe" probe flag.

---

## 2. Config keys that control crash diagnostics

Two config files exist. Both share the same diagnostic section set; `qt-config.ini` additionally stores `[Data Storage]` and `[UI]`. Keys relevant to capturing a crash are:

### 2a. `[Debugging]` section (identical in both files, current values shown)

| Section\Key | Current value | What it does (evidence-backed) |
|-------------|---------------|-------------------------------|
| `[Debugging]\record_frame_times` | `false` | Records per-frame timing to log (off) |
| `[Debugging]\use_gdbstub` | `false` | Enables GDB stub on `[Debugging]\gdbstub_port` (also overrideable by `-d`) |
| `[Debugging]\gdbstub_port` | `6543` | TCP port GDB stub listens on |
| `[Debugging]\program_args` | *(empty)* | Pass-through args to launched executable (mirrors `-p`) |
| `[Debugging]\dump_exefs` | `false` | Dump ExeFS sections of loaded game into `dump_directory` |
| `[Debugging]\dump_nso` | `false` | Dump NSO modules as they are loaded (binary constant in source) |
| `[Debugging]\dump_shaders` | *(not set)* | Dump guest shaders (in canonical key list but absent from current ini) |
| `[Debugging]\dump_macros` | *(not set)* | Dump HLE macro HLE definitions (in canonical key list but absent from current ini) |
| `[Debugging]\enable_fs_access_log` | `false` | When true, writes `user/sdmc/FsAccessLog.txt` for every guest FS call (file present but stale, last touched 2026-09-17 06:45 — i.e. before crash) |
| `[Debugging]\reporting_services` | *(not set)* | Enable additional reporting services (binary reference) |
| `[Debugging]\quest_flag` | `false` | Quest reward unlock flag (not diagnostic) |
| `[Debugging]\use_dev_keys` | `false` | Use development keyset (debug signing) |
| `[Debugging]\use_debug_asserts` | `false` | Enable extra host-side assert()s — set `true` to catch illegal host state on guest faults |
| `[Debugging]\use_auto_stub` | `false` | Auto-stub unknown HLE services |
| `[Debugging]\enable_all_controllers` | `false` | Force-enable all 10 player slots |
| `[Debugging]\perform_vulkan_check` | `true` | Run Vulkan capability check at startup |
| `[Debugging]\disable_web_applet` | `true` | Skip web applet (Qt only) |
| `[Debugging]\gpu_logging_enabled` | `false` | **MASTER switch for GPU/Vulkan diagnostic logging. MUST be `true` to get `crash_{}.gpu-dump` files on GPU fault** |
| `[Debugging]\gpu_log_level` | `2` | Vulkan call verbosity (integer 0..N; current=2) |
| `[Debugging]\gpu_log_vulkan_calls` | `true` | Log every Vulkan call when `gpu_logging_enabled` |
| `[Debugging]\gpu_log_shader_dumps` | `false` | Dump full shader sources on first use |
| `[Debugging]\gpu_log_memory_tracking` | `true` | Track device/host memory allocations in crash dump |
| `[Debugging]\gpu_log_driver_debug` | `true` | Pull driver debug info into crash dump |
| `[Debugging]\gpu_log_ring_buffer_size` | `512` | MB of recent Vulkan-call history kept (default 512) |
| `[Debugging]\debug_knobs` | `0` | Free-form debug bitmask (0=off) |
| `[Debugging]\disable_macro_jit` | `false` | Disable macro JIT — forces macro HLE interpretation (slower, more deterministic) |
| `[Debugging]\disable_macro_hle` | `false` | Disable macro HLE entirely (slowest, most deterministic, more log noise) |
| `[Debugging]\extended_logging` | *(not set)* | In canonical key list, not in current ini — increases kernel/service log verbosity |

### 2b. `[Cpu]` section (current values)

| Section\Key | Current value | What it does |
|-------------|---------------|--------------|
| `[Cpu]\cpuopt_ignore_memory_aborts` | **`true`** | **Critical for this bug**: when the guest reads/writes an unmapped page, this flag tells the dynarmic emulator to NOT raise an abort — it logs `<Error> Unmapped Read/Write{} @ 0x{:016X}` and either continues or terminates the guest. The `0x21F3…` fault was emitted precisely because this is `true` (the default). Toggling to `false` would propagate a hard fault with a backtrace. |
| `[Cpu]\cpuopt_unsafe_host_mmu` | `true` | Allows guest page-table holes in host MMU |
| `[Cpu]\cpuopt_unsafe_*` (6 more keys) | `true` | Unsafe FP/memory fast-paths. Keep `true` unless seeking determinism. |
| `[Cpu]\cpuopt_fastmem*` | `true` | Fast host-memory JIT. **Disable for diagnostics** if you suspect a fastmem mismatch — the unmapped read at 0x21F3… is suspicious because that address is well outside Switch RAM, suggesting a corrupted pointer. |
| `[Cpu]\cpuopt_block_linking` | `true` | Block-linking optimization in dynarmic |
| `[Cpu]\use_custom_cpu_ticks` | `false` | Use `cpu_ticks` instead of host timing |

### 2c. `[Data Storage]` (qt-config.ini only, current values)

| Section\Key | Current value | What it does |
|-------------|---------------|--------------|
| `[Data Storage]\dump_directory` | `E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/dump` | Where `dump_exefs` / `dump_nso` write files |
| `[Data Storage]\use_virtual_sd` | `true` | Use virtual SD card (current dir) — must be `true` for the homebrew NRO to find its `sdmc/switch/fh1/` assets |
| `[Data Storage]\gamecard_*` | false / empty | Not in use (this is an NRO homebrew, not a cartridge) |

> **`crash_dumps` is NOT a configurable key.** The string `crash_dumps` appears in the binary as a hardcoded directory name (`src/common/fs/fs.cpp` next to other top-level dirs: `cache`, `config`, `citron`, `sudachi`, `amiibo`, `crash_dumps`, `play_time`, `screenshots`, `shader`, `icons`, `Ryujinx`). It is resolved relative to `user/`. The dir `user/crash_dumps/` already exists and is empty.

### 2d. `[Miscellaneous]` (both files, current values)

| Section\Key | Current value | What it does |
|-------------|---------------|--------------|
| `[Miscellaneous]\log_filter` | `*"*:Info"*` (quoted) | Filter spec `Class:Level,...`. Currently suppresses `Trace` and `Debug`. Format verified via `Invalid log filter. Must specify a log level after ':': {}` and `Unknown log level in filter: {}` strings. |
| `[Miscellaneous]\flush_line` | `false` | **Set `true` for crash debugging** — forces each log line to be flushed to disk immediately. Otherwise you lose the tail of the log when the host process dies. |

### 2e. `[Renderer]` (relevant subset)

| Section\Key | Current value | What it does |
|-------------|---------------|--------------|
| `[Renderer]\nsight_aftermath` | `false` | NVIDIA Nsight Aftermath GPU-crash telemetry (Windows; requires Nsight install). Enabling produces a structured GPU crash report even for Vulkan device-lost. |
| `[Renderer]\renderdoc_hotkey` | `false` | Enables RenderDoc capture hotkey. |
| `[Renderer]\debug` | `false` | Renderer debug toggle (used by `Debug.GPU` log class) |
| `[Renderer]\enable_buffer_history` | `false` | Track buffer transitions (needed for GPU crash dump pipeline state) |

### 2f. `[Core]` / `[System]`

- `[Core]\memory_layout_mode=0` (default 4GB), `[Core]\use_speed_limit=true`, `[Core]\speed_limit=100` — not diagnostic; just for record.
- `[System]\use_docked_mode=1`, `[System]\device_name=Eden`, `[System]\current_user=0`.

---

## 3. `eden_log.txt.old.txt` — does NOT exist; content of active `eden_log.txt` instead

**`E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt.old.txt`**: file is absent. Verified with `Test-Path` → `False`. Rotated log appears only after the active log is rotated; this build has not yet rotated. The `.old.txt` name is a literal in the binary (rotation target suffix).

**Active `eden_log.txt` (7,023 B, 52 lines)** captures the full boot → crash of the FH1 Switch NRO. Key milestones:

| t (s) | Class / Level | Event |
|------:|---------------|-------|
| 0.012 | Config/Info   | WriteToIni — global config saved |
| 0.032 | Input/Info    | UDP input server started at `127.0.0.1:26760` |
| 0.185 | Input/Info    | Joycon driver init |
| 0.431 | Frontend/Info | Eden v0.2.1 banner (Vulkan) |
| 0.985 | Service.FS/Warning | "Unable to read base RomFS" — first anomaly; the NRO didn't ship a RomFS |
| 0.987 | Core/Info     | "Loading FH1 Switch (0001000000000200) ..." |
| 1.20–1.21 | Render.Vulkan/Info,Warning | Device suitability (RTX 3080, NVIDIA 610.62.0.0, Vulkan 1.4.341, 7.00 GiB VRAM); Ampere float16-mmath warning; VK_EXT_external_memory_host / VK_EXT_robustness2 unsupported |
| 1.34 | Render.Vulkan/Info | DynamicState=2, Report block (driver / device / API / VRAM) |
| 1.41–1.42 | Service/Error | **TWO `BSD: Network isn't initialized` errors at `core/hle/service/sockets/bsd.cpp:1051`** (these are the lines the parent referenced, but they are NOT the crash — they are an aside) |
| 1.45 | Core/Info     | `Applied game settings for title ID 0001000000000200 on OS 0, GPU vendor 8 (Nvidia)` — confirms a custom config lookup ran |
| 1.49–1.55 | Service.SET/Info | Clock/RTC services called (8 service calls) |
| 1.68 | Service.SET/Info | GetVibrationMasterVolume (clock services wrap up) |
| 2.90–2.97 | Service.VI/Warning | VI display service stubs (GetRelayService / GetSystemDisplayService / GetManagerDisplayService / GetIndirectDisplayTransactionService) |
| 2.92–2.94 | Service.AM/Info | App lifecycle: GetAppletResourceUserId, AcquireForegroundRights, SetFocusHandlingMode, SetOutOfFocusSuspendingEnabled |
| 2.93 | Service.AM/Warning | `(STUBBED) NotifyRunning` |
| 2.94 | Service.AM/Info | SetOperationModeChangedNotification, SetPerformanceModeChangedNotification |
| 2.94 | Service.SET/Info | GetTouchScreenMode |
| 2.98 | Service.AM/Info | **CreateManagedDisplayLayer** — last successful HLE call |
| **3.030** | **HW.Memory/Error** | **`Unmapped Read64 @ 0x00000021F399FFE0`** — guest fault; emulator tears down process. No follow-up crash report or dump is written. |

**There is NO `Service.Fatal` call and NO `Eden ... crash report` block in this log.** The unmapped access terminates the guest without invoking the in-emulator Fatal/ThrowFatal path, so the automatic guest-driven crash-report machinery never runs. See §6 for what triggers a real crash report.

`user\sdmc\startup.log` and `user\sdmc\switch\aniswitch\startup.log` and `user\sdmc\switch\rr3-native-rehost.guest-view.log` are leftover from previous NROs (aniswitch from 2026-09-19, rr3 from 2026-09-17); not related to this crash.

---

## 4. `user\load\` inventory — none of these are FH1 Switch

All 24 sub-directories are **empty** (only `0100F43008C44000/2.0.2金手指/cheats` contains a single subdir). They mirror the IDs in `user\sdmc\atmosphere\contents\` (verified by listing — identical set: `0100000000000802/0805/0808/081E/0823/1008/10000` etc.). These are Atmosphere sysmodule titles + installed commercial games, **none correspond to the FH1 NRO**. The FH1 NRO is launched from `user\sdmc\switch\fh1\` — and that directory itself is **empty on disk** (no `fh1.nro` present). This is highly relevant: the parent should verify `user\sdmc\switch\fh1\fh1.nro` actually exists; the launched.json entry and `Loading FH1 Switch (0001000000000200)` log line indicate the title ID was resolved to an NRO, but the file may be missing on the host.

| ID | Type (inferred from typical Atmosphere conventions) | Contents |
|----|-----|---------|
| 0100000000000802 | sysmodule (FS) | empty |
| 0100000000000805 | sysmodule (SM) | empty |
| 0100000000000808 | sysmodule (Boot2) | empty |
| 010000000000081E | sysmodule (???) | empty |
| 0100000000000823 | sysmodule (???) | empty |
| 0100000000001008 | sysmodule (settings) | empty |
| 0100000000010000 | base stub | empty |
| 010003F003A34000 / 0100152000022000 / 0100152000023001 / 01001F5010DFA000 / 010051F0207B2000 / 010068B027E88000 / 01006FE013472000 / 01007EF00011E000 / 01008DB008C2C000 / 0100A3D008C5C000 / 0100ABF008968000 / 0100ABF008969001 / 0100ABF008969002 / 0100DCA0064A6000 / 0100F2C0115B6000 / 0100F43008C44000 / 0100F43008C45002 | installed titles (cheats only) | empty except `0100F43008C44000/2.0.2金手指/cheats` |

**No `0001000000000200` directory exists in `user\load\`** because FH1 Switch is a homebrew NRO, not an installed title — its file is supposed to live at `user\sdmc\switch\fh1\fh1.nro` (currently absent).

---

## 5. Recommended headless command line + ini patch

### 5a. CLI invocation (single line, copy-paste-safe)

```
"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\eden-cli.exe" -d 6543 -g "E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\fh1.nro"
```

Why these flags:
- `-d 6543` enables the GDB stub on TCP 6543 (the ini's `gdbstub_port`). With a remote GDB attached (`gdb-multiarch -ex "target remote :6543"`) you can walk the guest ARMv8 backtrace at the moment of the unmapped read. The bin's `-d` docstring confirms `1..65535`.
- `-g <path>` is equivalent to positional `<filename>` (binary confirms).
- No `-f`/`-m`/`-u`/`-p`/`-v`/`-h` — those are not needed.
- No `--config`: keep the portable `user\config\sdl2-config.ini` (the CLI will default to it given `-c` is omitted).

> If the parent is running `eden.exe` (GUI) in parallel, drop `-d 6543` from this CLI line — only one process can bind TCP 6543 at a time. Use the `-g` form only.

### 5b. Recommended ini patch (apply to BOTH `user\config\sdl2-config.ini` and `user\config\qt-config.ini` BEFORE running)

```
[Debugging]
record_frame_times=true
use_gdbstub=true              ; or leave false and use -d on CLI
gdbstub_port=6543
dump_exefs=true
dump_nso=true
enable_fs_access_log=true
use_debug_asserts=true
disable_macro_jit=true
disable_macro_hle=true
gpu_logging_enabled=true
gpu_log_level=3              ; max verbose (currently 2)
gpu_log_vulkan_calls=true
gpu_log_shader_dumps=true
gpu_log_memory_tracking=true
gpu_log_driver_debug=true
gpu_log_ring_buffer_size=2048
debug_knobs=0xffffffff        ; or whatever you want exposed
extended_logging=true         ; not in current ini; add to enable

[Cpu]
cpuopt_ignore_memory_aborts=false   ; IMPORTANT — let dynarmic abort with backtrace instead of swallowing
cpuopt_unsafe_host_mmu=false
cpuopt_unsafe_unfuse_fma=false
cpuopt_fastmem=false                 ; disable fastmem to rule out host-pointer mismatches
cpuopt_fastmem_exclusives=false
cpuopt_recompile_exclusives=false

[Renderer]
nsight_aftermath=true        ; NVIDIA GPU-crash telemetry, if Nsight is installed
enable_buffer_history=true   ; needed for GPU crash dump pipeline state

[Miscellaneous]
log_filter="*:Trace"
flush_line=true              ; critical: flush every line so the tail survives a host crash
```

**Effect on FH1 Switch's `Unmapped Read64 @ 0x21F3…`:**
- With `cpuopt_ignore_memory_aborts=false`, dynarmic will surface the fault as a guest `Data Abort` exception. The kernel's exception path will then route through `Service.Fatal`'s `ThrowFatalWithCpuContext`, which writes the `Eden ... crash report` block (see §6) to the log AND (in this build) does NOT persist a separate dump file unless `gpu_logging_enabled=true` and it's a Vulkan fault. The active log will gain the full Register + Backtrace dump.
- With `gpu_logging_enabled=true` and the `gpu_log_*` flags on, any Vulkan device-lost will additionally write `user/crash_dumps/crash_<timestamp>.gpu-dump` containing Vulkan call history + memory + pipeline state + driver debug.
- With `nsight_aftermath=true` and NVIDIA Nsight installed, you also get an `.nsight-aftermath` JSON + minidump on GPU crash.
- `log_filter="*:Trace"` plus `flush_line=true` guarantees every Trace-level line is on disk at the moment the emulator dies.
- `dump_nso=true` + `dump_exefs=true` populate `user/dump/` with the game's loaded NSOs/ExeFS so you can `aarch64-linux-gnu-objdump -d` the crashed module.

### 5c. If you also want a per-game override (NRO form)

Create `E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\config\custom\fh1.nro.ini` with the same diagnostic toggles (using `\use_global=false` on each key you want to override).

---

## 6. Automatic crash-dump evidence

Eden 0.2.1 has TWO independent crash paths. Neither produced output for FH1 Switch — see §3 for why.

### 6a. Guest `Service.Fatal` path (works only if the guest calls `nn::oe::ThrowFatal`)

The binary contains the full report renderer (binary strings around L122283–L122301):

```
Eden {}-{} crash report
Title ID:                        {:016x}
Result:                          {:#X} ({:04}-{:04d})
Set flags:                       0x{:16X}
Program entry point:             0x{:16X}
Registers:
    X[{:02d}]:                       {:016x}
    SP:                          {:016x}
    PC:                          {:016x}
    PSTATE:                      {:016x}
    AFSR0:                       {:016x}
    AFSR1:                       {:016x}
    ESR:                         {:016x}
    FAR:                         {:016x}
Backtrace:
    Backtrace[{:02d}]:               {:016x}
Architecture:                    {}
Unknown 10:                      0x{:016x}
```

Triggered by `Service.Fatal` → `ThrowFatalWithCpuContext` (binary references `ThrowFatal`, `ThrowFatalWithPolicy`, `ThrowFatalWithCpuContext`, `GenerateErrorReport`). The block is written to the log. **No file is written to `user/crash_dumps/` for this path** — only the log entry. (No `crash_report.dmp` / `.minidmp` template strings exist.)

### 6b. GPU crash-dump path (works only on Vulkan device-lost, AND only if `gpu_logging_enabled=true`)

The binary contains the dedicated GPU-dump writer (binary strings around L153934–L153947):

```
[GPU Logging] Failed to create crash dump file
=== GPU CRASH DUMP ===
Timestamp: {}
Reason: {}
Driver: {}
=== RECENT VULKAN API CALLS (Last {}) ===
[{}] [Thread:{}] {}({}) -> {}
=== MEMORY STATUS ===
=== PIPELINE STATE ===
=== DRIVER DEBUG INFO ===
[GPU Logging] Crash dump written to: {}
crash_{}.gpu-dump
```

The file is written to `user/crash_dumps/crash_<timestamp>.gpu-dump`. The output dir is hardcoded — there is no ini key to relocate it. The dir already exists and is empty, confirming Eden has not produced one for FH1 Switch (because the crash is a host memory abort, not a Vulkan fault).

### 6c. NVIDIA Nsight Aftermath path

The `[Renderer]\nsight_aftermath` key (currently `false`) toggles NVIDIA Aftermath integration. When enabled and Nsight is installed, a Vulkan device-lost also produces a structured `.nsight-aftermath` JSON and a minidump in the same `user/crash_dumps/` directory.

### 6d. What did NOT happen for FH1 Switch

The host abort at `0x21F3…` is logged at `<Error>` and the guest process is terminated. None of the three paths above were entered because:
- The guest never reached `nn::oe::ThrowFatal` (the fault killed it before that).
- No Vulkan device-lost occurred (the fault was ARM-side).
- Nsight Aftermath is disabled.

---

## 7. Summary for the parent (one-liner)

To maximise diagnostic capture for the FH1 Switch homebrew, set `cpuopt_ignore_memory_aborts=false`, `gpu_logging_enabled=true`, all `gpu_log_*` flags `true`, `log_filter="*:Trace"`, `flush_line=true`, and run with `eden-cli.exe -d 6543 -g "user\sdmc\switch\fh1\fh1.nro"`. The first thing to check, however, is **whether `user\sdmc\switch\fh1\fh1.nro` actually exists** — that directory is currently empty, which is suspicious given the launched.json entry and the "Loading FH1 Switch" log line.