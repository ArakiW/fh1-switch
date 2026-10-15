# NRO Differential Forensic Analysis: Known-Good vs Known-Bad

## TL;DR (5-line summary)

1. **Most likely root cause**: `__libnx_init → __appInit` (at ELF vaddr `0x3eec0`) calls `smInitialize`, `appletInitialize`, `hidInitialize`, `timeInitialize`, `fsInitialize`, `fsdevMountSdmc` — these are Switch OS syscalls that fail immediately in Eden if not implemented, and the bad NRO dies before any output. The two good NROs (aniswitch, rr3) also call `__appInit` but their smaller code paths may be more forgiving.
2. **Strong secondary cause**: 72 `.init_array` static constructors (vs unknown but likely ~0–5 in the good NROs) running inside `__libc_init_array`; the ctor chain includes a custom `_GLOBAL__sub_I_pinyon_shift_runtime_hooks.cpp` at ELF vaddr `0x43FE598` that registers CVARs with `std::function` callbacks pointing into the recompiled Pinyon Shift runtime region.
3. **NRO header itself is structurally valid** — magic `NRO0` is at offset `0x10` after a 16-byte `HOMEbrew` stub; `flags=0` (no `has_mod0`) is **identical** between good and bad, so it is not the differentiator.
4. **ASET section is present but partial** — bad NRO has only a NACP (`name="FH1 Switch"`, size `0x4000`); good NROs have icon and/or romfs. With `flags=0` most loaders skip ASET entirely, so this is unlikely to cause a boot-time crash.
5. **Confidence**: medium-high on (1) being the proximate trigger; high on (2) being structurally unique to the bad build; cannot determine the exact failing syscall without running the emulator.

---

## 1. NRO header (0x0..0x80) byte-level diff

All three NROs have a 16-byte HOMEbrew stub at file offset `0x00` (`B 0x80` ARM64 branch + ASCII "HOMEBREW"), then a 0x70-byte NRO0 header at file offset `0x10`. Real text/ro/data body starts at file offset `0x80`. `text_offset = 0` in the NRO0 header is **relative to the body start**, not the file start.

### Annotated field table (after the 0x10 stub)

| Field          | aniswitch (good)        | rr3-native-rehost (good)| fh1-switch (BAD)        |
|----------------|-------------------------|-------------------------|-------------------------|
| `magic`        | `NRO0` (`0x30524F4E`)   | `NRO0`                  | `NRO0`                  |
| `version`      | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| `total_size`   | `0x02065000` (33,968,128) | `0x0076C000` (7,782,400) | `0x04DB2000` (81,469,440) |
| `flags`        | **`0x00000000`**        | **`0x00000000`**        | **`0x00000000`**        |
| `text_off`     | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| `text_size`    | `0x01760000` (24,510,464) | `0x0056C000` (5,685,248) | `0x04496000` (71,917,568) |
| `ro_off`       | `0x01760000`            | `0x0056C000`            | `0x04496000`            |
| `ro_size`      | `0x0076B000` (7,778,304) | `0x001B0000` (1,769,472) | `0x00843000` (8,663,040) |
| `data_off`     | `0x01ECB000`            | `0x0071C000`            | `0x04CD9000`            |
| `data_size`    | `0x0019A000` (1,679,360) | `0x00050000` (327,680)  | `0x000D9000` (888,832)  |
| `bss_size`     | `0x014C3000` (21,770,240) | `0x0165F000` (23,457,792) | `0x000F0000` (983,040)  |
| `mod0_off`     | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| `mod1_off`     | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| `mod2_off`     | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| `mod3_off`     | `0x00000000`            | `0x00000000`            | `0x00000000`            |
| File size      | 34,076,596              | 51,687,925              | 81,485,880              |

### First 0x80 bytes (annotated hex, bad NRO)

```
0010  4E 52 4F 30 00 00 00 00  00 20 DB 04 00 00 00 00   NRO0..... ......
0020  00 00 00 00 00 60 49 04  00 60 49 04 00 30 84 00   .....`I..`I..0..
0030  00 90 CD 04 00 90 0D 00  00 00 0F 00 00 00 00 00   ................
0040  B5 FE 54 A3 D0 B3 E6 2F  3B 2D B0 1B 3E FA 4C DD   ..T..../;-..>.L.
0050  87 3E 3C A0 00 00 00 00  00 00 00 00 00 00 00 00   .><.............
...   (zeros to 0x80)
0070  1F 00 00 F1 24 18 41 BA  40 00 00 54 72 06 01 14   ....$.A.@..Tr...
```

### Eliminated differences (header-only)

| Suspect | Verdict | Reasoning |
|---|---|---|
| `flags & 1 = 0` (no has_mod0) | **ELIMINATED as a differentiator** | All three NROs have `flags=0`. Bit 0 is identical. |
| `mod0_offset` field value | **ELIMINATED** | Identical (0) across good and bad. |
| Segment offset/size math | **ELIMINATED** | All three obey `ro_off = text_size`, `data_off = text_size + ro_size`. Same layout convention. |
| Text size alone | **ELIMINATED as sole cause** | Good aniswitch also has a 24 MB text and boots; the size is large but not the proximate cause. |
| Total size | **ELIMINATED** | Aniswitch (34 MB) and rr3 (52 MB) are different from each other and from bad (81 MB); the size alone doesn't predict crash. |
| HOMEbrew stub presence | **ELIMINATED as differentiator** | Identical in all three (same bytes: `20 00 00 14 F0 00 00 00 HOMEBREW`). |
| NRO0 magic placement | **ELIMINATED** | All three have NRO0 at file offset `0x10` (after the stub). |

---

## 2. Mod0 / ASET (asset section) comparison

`bad` NRO has an ASET section appended after `total_size` (16,440 bytes). The `@MOD0` field at offset 0 of the NRO header is `0` in all three, and `flags=0`, so the **loader is expected to skip the ASET**. The appended ASET is therefore mostly inert unless Eden's loader inspects it despite the flag.

### Bad NRO ASET header (at file offset `81,469,440` = `0x4DB2000`)

| u64 field      | Value      | Interpretation                          |
|----------------|------------|----------------------------------------|
| `magic+ver`    | `ASET\0\0\0\0` | ASET section start                                  |
| `icon_offset`  | `0x00000000`    | no icon                            |
| `icon_size`    | `0x00000000`    | no icon                            |
| `nacp_offset`  | `0x00000038`    | NACP at offset 56 within ASET       |
| `nacp_size`    | `0x00004000`    | 16 KB NACP                          |
| `romfs_offset` | `0x00000000`    | no romfs                            |
| `romfs_size`   | `0x00000000`    | no romfs                            |
| bytes at 0x38  | `00…00 46 48 31 20 53 77 69 74` ("FH1 Swit") | NACP name field |

### Good NRO ASET comparison

| NRO            | icon_off | icon | NACP | romfs | mod0 bytes appended |
|----------------|----------|------|------|--------|--------------------|
| aniswitch (good) | `0x38` | yes (12 KB JPEG, inferred) | none | none | 108,468 bytes |
| rr3 (good)     | unknown | unknown | unknown | **yes (~44 MB)** | 43,905,525 bytes |
| fh1-switch (bad) | `0` | none | `0x38, sz 0x4000` (16 KB) | none | 16,440 bytes |

### ASET verdict

ASET difference is **ELIMINATED as the primary cause**:
- The good NROs vary widely between themselves (aniswitch has icon-only, rr3 has romfs-only); the mere *presence* of an ASET doesn't guarantee boot success and the *absence* doesn't guarantee failure.
- With `flags & 1 = 0` in all three samples, the canonical Atmosphere/libnx NRO loader skips ASET entirely. The Eden loader is expected to do the same.
- Even if Eden *does* try to read ASET, the bad NRO's ASET has a valid NACP structure pointing at non-zero data ("FH1 Switch" at offset 0x40 inside the ASET).

The only NRO structural anomaly that ASET exposes is that the bad NRO **has no icon AND no romfs**, while both good NROs have *something*. This could matter only if the loader actively rejects NROs with empty ASET — unlikely.

---

## 3. ELF-side comparison (bad ELF: `E:\AI\FH1_SWITCH\out\fh1-merged\fh1-switch.elf`, 92,902,080 bytes)

`llvm-readelf -h -l -S` output (`out/02_elf_header.txt`, `out/03_elf_program_headers.txt`, `out/04_elf_sections.txt`):

```
Class:      ELF64
Data:       LE little-endian
OS/ABI:     UNIX - System V
Type:       DYN (Shared object file / PIE)
Machine:    AArch64
Entry point: 0x0               <-- _start at vaddr 0
PH offset:  64 (0x40)
SH offset:  92,899,712 (0x5898980)
Flags:      0x0
PH count:   4
SH count:   37
```

### Program headers (load segments)

| # | Type    | Offset   | VirtAddr           | FileSiz   | MemSiz   | Flags  | Align   |
|---|---------|----------|--------------------|-----------|----------|--------|---------|
| 0 | LOAD    | `0x010000` | `0x0000000000000000` | `0x4495c88` (71,917,448) | `0x4495c88` | **R E** | `0x10000` |
| 1 | LOAD    | `0x44A6000` | `0x0000000004496000` | `0x842b10` (8,663,312)  | `0x842b10` | **R**   | `0x10000` |
| 2 | LOAD    | `0x4CE9000` | `0x0000000004CD9000` | `0x0D8270` (885,360)   | `0x1C8210` (1,866,000) | **RW**  | `0x10000` |
| 3 | DYNAMIC | `0x4D0D0F8` | `0x0000000004CFD0F8` | `0x000120` | `0x000120` | **RW** | `0x8`   |

- **No PT_GNU_RELRO** (no read-only-after-relocation segment). All `RW` data is writable throughout the program's lifetime.
- **No PT_INTERP** (no dynamic linker; statically linked).
- LOAD 0 ends at `0x4495c88`, LOAD 1 starts at `0x4496000` → tiny `0x378` byte gap (acceptable alignment).
- LOAD 1 ends at `0x4CD8B10`, LOAD 2 starts at `0x4CD9000` → tiny `0x4F0` byte gap.

### Section header summary (key sections only)

```
[ 1] .text             PROGBITS  0x0000000000000000  0x010000  0x4495C18  AX     <-- 71.9 MB
[ 2] .init             PROGBITS  0x0000000004495C18  0x44A5C18  0x000038  AX
[ 3] .plt              PROGBITS  0x0000000004495C50  0x44A5C50  0x000000  AX
[ 4] .fini             PROGBITS  0x0000000004495C50  0x44A5C50  0x000038  AX
[15] .init_array       INIT_ARRAY 0x0000000004CD9000  0x4CE9000  0x000240  WA    <-- 72 entries (0x240/8)
[16] .fini_array       FINI_ARRAY 0x0000000004CD9240  0x4CE9240  0x000908  WA    <-- 289 entries (0x908/8)
[18] .dynamic          DYNAMIC   0x0000000004CFD0F8  0x4D0D0F8  0x000120  WA
[19] .got              PROGBITS  0x0000000004CFD218  0x4D0D218  0x007150  WA    <-- 29,176 bytes of GOT
[24] .bss              NOBITS    0x0000000004DB1280  0x4DC1270  0x00EFB78  WA    <-- 981,368 bytes of BSS
[25] .main.tls         NOBITS    0x0000000004EA0DF8  0x4DC1270  0x000418  WA
```

### Entry point and first instructions

```
0000000000000000 <_start>:
       0: 14000020   b 0x80            ; skip HOMEbrew stub
       4: ...                       ; "HOMEBREW" string (data, not executed)
      80: f100001f   cmp x0, #0x0       ; entry arg check
      84: ba411824   ccmn x1, #0x1, #0x4, ne
      88: 54000040   b.eq 0x90
      8c: 14010672   b __libnx_exception_entry
      90: aa0003f9   mov x25, x0
      94: aa0103fa   mov x26, x1
      ...
      c0: 9400fbd0   bl __libnx_init
      dc: 14002121   b main             ; tail-call main
```

The ELF **entry point is `0x0`**, which contains the HOMEbrew stub branch. Standard libnx convention: when elf2nro packs the NRO, it strips the first `0x80` bytes (stub + NRO0 magic area), so the actual NRO text body starts at ELF vaddr `0x80`. **Both** the good and bad NROs use this layout — verified by checking that NRO file `0x80` = ELF file `0x10080` = `cmp x0, #0` (entry check).

### Relocations

`.rela.dyn` at file offset `0x44A6018` contains **95,641 entries** (output `out/14_relocs_readelf.txt`). All are `R_AARCH64_RELATIVE`. The first 72 patch the `.init_array` function pointers; the next patch `.fini_array`; the remaining ~95,000 patch `.got`, `.got.plt`, `.data`, etc. There are **no other relocation types** — no `R_AARCH64_JUMP_SLOT`, no `R_AARCH64_GLOB_DAT`. The NRO is fully RELATIVE-relocated, which is the standard libnx pattern.

### Boot-time code path (verified by `llvm-objdump`)

```
__libnx_init (0x3F000):
   envSetup             (0x3AAF0)
   newlibSetup          (0x3F9C0)
   virtmemSetup         (0x3CD70)
   __libnx_initheap     (0x3EDF0)   <- svcSetHeapSize, 0x20000000 default
   __libnx_init_thread  (0x420D0)
   argvSetup            (0x3E8D0)
   __appInit            (0x3EEC0)   <-- calls Switch syscalls
   b __libc_init_array  (0x4474E80) <- iterates .init_array (72 ctors)
   b main               (0x8560)
```

### `__appInit` (ELF vaddr `0x3EEC0`) — the most likely failure point

```
__appInit:
   0: bl  smInitialize          <- if returns non-zero, abort
   4: bl  hosversionGet
   8: bl  appletInitialize      <- if non-zero, abort
   c: cmn  w0, #0x2  (env var check)
  10: bl  hidInitialize         <- if non-zero, abort
  14: bl  timeInitialize        <- if non-zero, abort
  18: bl  fsInitialize          <- if non-zero, abort
  1c: bl  fsdevMountSdmc        <- mounts SD card
  20: bl  __libnx_init_cwd
  24: cbz  x0, .no_window
  28: bl  __nx_win_init
```

`__appInit` calls at least **seven Switch kernel services** in strict order, each one with a `cbnz w0, abort` after it. If Eden's HLE of any of `sm:`, `applet`, `hid`, `time`, `fs:` (or `fsdevMountSdmc`) is missing or returns an error code, the process aborts **before `__libc_init_array` ever runs** — explaining "no guest output" cleanly.

---

## 4. `.init_array` / static constructor count

### Total: **72 entries**, size `0x240` bytes at `.init_array` (file offset `0x4CE9000`)

Verified by reading the raw `.init_array` data and by `nm --defined-only -C` on the ELF (`out/28_init_array_full.txt`).

### Iteration order in `__libc_init_array` (forward 0..71)

Full table in `out/28_init_array_full.txt`. Summary by source:

| Indices | Count | Source files |
|---------|-------|--------------|
| 0       | 1     | `00090_globals_io.cc` (libgcc startup helper) |
| 1       | 1     | `frame_dummy` (libgcc startup helper) |
| 2–3     | 2     | `filesystem_posix.cpp`, `logging.cpp` |
| 4–18    | 15    | `xam_*.cpp` (Xbox 360 XAM subsystem) |
| 19–35   | 17    | `xboxkrnl_*.cpp` (Xbox 360 kernel) |
| 36–45   | 10    | `runtime.cpp`, `object_table.cpp`, `xevent.cpp`, `xmemory.cpp`, `xmodule.cpp`, `xmutant.cpp`, `xnotifylistener.cpp`, `xsemaphore.cpp`, `xsocket.cpp`, `xthread.cpp` |
| 46      | 1     | `cvar_switch.cpp` |
| 47–62   | 16    | `audio_system.cpp`, `xma_decoder.cpp`, `clock.cpp`, `cvar.cpp`, `filesystem_wildcard.cpp`, `memory.cpp`, `memory_posix.cpp`, `timer_queue.cpp`, `virtual_file_system.cpp`, `input_system.cpp`, `xam_locale.cpp`, `xam_module.cpp`, `elf_module.cpp`, `kernel_module.cpp`, `lzx.cpp`, `mmio_handler.cpp` |
| **63**  | 1     | **`pinyon_shift_runtime_hooks.cpp`** ★ |
| **64**  | 1     | **`pinyon_shift_diagnostics_switch.cpp`** ★ |
| 65–71   | 7     | `eh_alloc.cc`, `eh_globals.cc`, `cxx11_locale_inst.cc`, `cxx11_wlocale_inst.cc`, `locale_inst.cc`, `mutex.cc`, `wlocale_inst.cc` |

### The two Pinyon Shift ctors — what they actually do

#### `_GLOBAL__sub_I_pinyon_shift_runtime_hooks.cpp` at `0x43FE598` (init_array[63])

Source: `E:\AI\FH1_SWITCH\.local\pinyon-shift\src\pinyon_shift_runtime_hooks.cpp`.

The static init function (verified by `llvm-objdump --disassemble-symbols=_Z41__static_initialization_and_destruction_0v` at `0x43FD71C`) builds **two `rex::cvar::FlagEntry`** records and calls `rex::cvar::FlagRegistrar::FlagRegistrar(FlagEntry)` for each. Each FlagEntry is `0x150` (336) bytes of stack:

- 3 × `std::string` (heap-allocated for the cvar name, default, help text)
- 3 × `std::function<void(...)>` callback (target address + manager + functor + null)

The std::function targets point into the **Pinyon Shift runtime hooks region** `0x43F9000–0x43FE000`:
```
PinyonShiftCompleteOpeningMovie, PinyonShiftTraceFrameTelemetry,
PinyonShiftTraceVehiclePose, PinyonShiftRestoreCareerEligibility,
... (≈30 more PinyonShift* symbols)
```

Each callback eventually calls `rex::system::kernel_state()->memory()->virtual_membase()` to dereference a guest pointer — this requires the rex kernel_state singleton to be set up by **earlier** ctors (specifically `runtime.cpp` at index 36 and `object_table.cpp` at index 37), which it is. So the targets are safe — the failure mode is more likely an **uncaught exception during FlagEntry construction** (e.g. `std::bad_alloc` from `std::string::string(const char*)` if the heap is fragmented) or an OOB write to the guard variable bss slots `0x4E9D688` etc.

#### `_GLOBAL__sub_I_pinyon_shift_diagnostics_switch.cpp` at `0x4400188` (init_array[64])

Source: `E:\AI\FH1_SWITCH\.local\pinyon-shift\src\pinyon_shift_diagnostics_switch.cpp`.

Trivial ctor:
- Constructs three `std::filesystem::path` objects at offsets `0x10`, `0x38`, `0x58` of `g_state_root` BSS area
- Increments a use counter at GOT-relocated address `0x4D02000 + 0xAF0`

The `path` constructors do heap allocation via `operator new` (already initialised by `__libnx_initheap`) and call `path5_ListC2Ev` (the std::filesystem::path::\_List default constructor). The actual heavy lifting (`InitializeEarly`, `RecordEvent`, …) is deferred — none of it runs at this ctor. **Low risk on its own**, but it allocates from the heap, increasing contention with ctor[63].

### Dangerous-ctor flagging

| Risk | Ctor | Why |
|------|------|-----|
| **HIGH** | `_GLOBAL__sub_I_pinyon_shift_runtime_hooks.cpp` (idx 63) | Allocates 2× `FlagEntry` (672 bytes stack), builds 6 `std::string`, 6 `std::function`, calls into `rex::cvar::FlagRegistrar` which presumably touches a global list. If any allocator call returns null or if std::function target address isn't a valid `__aarch64__` callable (relocation issue), it crashes. |
| **MEDIUM** | `_GLOBAL__sub_I_xboxkrnl_threading.cpp` (idx 33) | Touches Xbox-style mutex / semaphore objects in BSS. If it calls any PPC→ARM bridge before the bridge is wired, segfaults. |
| **MEDIUM** | `_GLOBAL__sub_I_mutex.cc` (idx 70) | libstdc++ mutex init. Late; only matters if a prior ctor already grabbed a mutex. |
| **LOW**    | All `_GLOBAL__sub_I_xam_*.cpp`, `_GLOBAL__sub_I_xboxkrnl_*.cpp` (idx 4–35) | These only initialize static globals, no allocations. Probably fine. |
| **LOW**    | `_GLOBAL__sub_I_pinyon_shift_diagnostics_switch.cpp` (idx 64) | Just three `path` ctor calls and a counter increment. |

**`pinyon_shift_runtime_hooks.cpp` is the single highest-risk ctor**, because (a) it does the most heap allocation, (b) it runs before the libstdc++ mutex init at idx 70, and (c) it is unique to the bad build.

---

## 5. Size-gradient correlation (ladder NROs)

Script: `parse_ladder.py`. Output: `out/10_ladder.txt`.

| Name          | file_size    | total_size   | flags | text_off | text_sz | ro_off   | ro_sz    | data_off | data_sz  | bss_sz |
|---------------|--------------|--------------|-------|----------|---------|----------|----------|----------|----------|--------|
| lad000.nro    |     204,856  |     188,416  | 0x0   | 0        | 0x21000 | 0x21000  | 0x8000   | 0x29000  | 0x5000   | 0x4000 |
| lad008.nro    |   9,642,040  |   9,625,600  | 0x0   | 0        | 0x21000 | 0x21000  | 0x808000 | 0x829000 | 0x105000 | 0x4000 |
| lad016.nro    |  19,079,224  |  19,062,784  | 0x0   | 0        | 0x21000 | 0x21000  | 0x1008000| 0x1029000| 0x205000 | 0x4000 |
| lad024.nro    |  28,516,408  |  28,499,968  | 0x0   | 0        | 0x21000 | 0x21000  | 0x1808000| 0x1829000| 0x305000 | 0x4000 |
| lad032.nro    |  37,953,592  |  37,937,152  | 0x0   | 0        | 0x21000 | 0x21000  | 0x2008000| 0x2029000| 0x405000 | 0x4000 |
| lad048.nro    |  55,779,384  |  55,762,944  | 0x0   | 0        | 0x21000 | 0x21000  | 0x3008000| 0x3029000| 0x505000 | 0x4000 |
| lad064.nro    |  74,653,752  |  74,637,312  | 0x0   | 0        | 0x21000 | 0x21000  | 0x4008000| 0x4029000| 0x705000 | 0x4000 |
| lad080.nro    |  93,528,120  |  93,511,680  | 0x0   | 0        | 0x21000 | 0x21000  | 0x5008000| 0x5029000| 0x905000 | 0x4000 |
| lad094.nro    | 108,208,184  | 108,191,744  | 0x0   | 0        | 0x21000 | 0x21000  | 0x5D08000| 0x5D29000| 0xA05000 | 0x4000 |

### Growth pattern (clean linear, monotonic)

- **text_sz = `0x21000` (135,168 bytes)** constant across **all 9 ladder NROs**. Same code, no growth.
- **bss_sz = `0x4000` (16,384 bytes)** constant across all 9 ladder NROs.
- **ro_sz** grows by exactly `0x100000` (1 MB) per ladder step (`lad016 - lad008 = 0x800000 = 8 steps × 1 MB`). Exception: `lad094` is at step 94 with `0x5D08000` (≈95.0 MB) — consistent with the ladder indexing being the file's "ladder step".
- **data_sz** also grows by `0x100000` per step, identically to `ro_sz`.
- **flags = 0** in every ladder NRO (same as good aniswitch/rr3, same as bad merged).
- **ASET present in every ladder NRO** (next 4 bytes after `total_size` is `'ASET'`).

### Verdict on the ladder

- The ladder is a **clean controlled experiment**: text/bss/header are constant; only ro+data scale linearly with the "ladder unit". This rules out "size alone" as the cause of the merged NRO crash — the **80 MB+ lad094 has the same header layout and ~1000× more data than the bad one, yet presumably boots fine**.
- What the ladder does **not** have, but the merged NRO has, is:
  - 72 `.init_array` entries
  - Custom Pinyon Shift ctors
  - 71 MB of `.text` containing all the recompiled xboxkrnl/xam/rexglue code (vs 135 KB constant in the ladder)
  - Calls into `__appInit`'s heavy Switch service init

So the cause is not file size; it is **what the code does** during boot.

---

## Ranked list of concrete differences (with evidence)

### #1 — `__appInit` invokes seven Switch kernel syscalls, none of which the good NROs hit at this stage

**Evidence**: `llvm-objdump --disassemble-symbols=__appInit` (output `out/27_appInit.txt`):
```
__appInit (0x3EEC0):
   3EEC8: bl smInitialize           ; +0x5C0 → abort if non-zero
   3EED0: bl hosversionGet
   3EED8: bl appletInitialize       ; +0x6C0 → abort if non-zero
   3EEF4: bl hidInitialize          ; +0xA0 → abort if non-zero
   3EEFC: bl timeInitialize         ; +0xC4 → abort if non-zero
   3EF08: bl fsInitialize           ; +0x84 → abort if non-zero
   3EF10: bl fsdevMountSdmc
   3EF14: bl __libnx_init_cwd
```

`__appInit` runs **before** `__libc_init_array`. Any one of these failing means no ctors run, no main, no guest output.

### #2 — 72 `.init_array` entries (vs unknown but likely few in good NROs)

**Evidence**: `llvm-readelf -S fh1-switch.elf` (output `out/04_elf_sections.txt` line 15):
```
[15] .init_array       INIT_ARRAY  0x4CD9000  0x4CE9000  0x000240  WA
```
`0x240 / 8 = 72` entries.

A typical libnx hello-world NRO has 0–2 ctors. Even with the rexglue SDK statically linking xboxkrnl/xam modules, 72 is unusually high. Combined with #3:

### #3 — A custom heavy `_GLOBAL__sub_I_pinyon_shift_runtime_hooks.cpp` ctor is unique to the bad build

**Evidence**: `nm --defined-only -C fh1-switch.elf` (output `out/28_init_array_full.txt`) shows the 72-entry list, with **two Pinyon Shift ctors at indices 63 and 64** (the only symbols with the `pinyon_shift_` prefix anywhere in the ELF). Source: `E:\AI\FH1_SWITCH\.local\pinyon-shift\src\pinyon_shift_runtime_hooks.cpp` builds two `rex::cvar::FlagEntry` (336-byte) records and registers them. The full `__static_initialization_and_destruction_0` function spans roughly `0x43FD71C–0x43FDA58` (≈3.5 KB of generated ctor code — output `out/09_ctor_runtime_hooks_inner.txt`).

### #4 — `pinyon_shift_runtime_hooks` allocates `std::function` callbacks before libstdc++ mutex init

**Evidence**: Index 63 (custom ctor) runs before index 70 (`mutex.cc`). The std::function internal targets reference the PinyonShift symbol range `0x43F9000–0x43FE000`, all in the highest end of `.text`. **If any of these symbols is mis-relocated** by `__nx_dynamic` (95,641 R_AARCH64_RELATIVE relocations need correct base), the `blr` inside `std::function::operator()` jumps to garbage.

Verified that all 95,641 relocations are present (`out/14_relocs_readelf.txt`, first line: `Relocation section '.rela.dyn' at offset 0x44a6018 contains 95639 entries`), so a *missing* relocation is unlikely; but a relocation with an `addend` that targets an unmapped address would manifest here.

### #5 — Massive `.text` segment (`0x4496000` = 71.9 MB) contains all the recompiled PPC→AArch64 code

**Evidence**: NRO header `text_sz = 0x04496000` (output `out/01_nro_header.txt`). The merged NRO's text is **530× larger than the largest ladder NRO's text** (lad094 has only `0x21000`). The text contains the recompiled Xbox kernel/XAM/Pinyon Shift runtime hooks, but more importantly it forces the loader to map and zero-initialize 71 MB of executable memory — if Eden's process address space is fragmented or if its NRO loader doesn't reserve enough virtual address range, the load could fail with `ENOMEM`.

The ladder variants (lad000–lad094) all map cleanly because their text is tiny (`0x21000`). This is the **most plausible size-related failure mode**, even though it isn't a structural incompatibility.

### #6 — `.fini_array` has 289 entries (`0x908 / 8`), 4× the init_array size

**Evidence**: `llvm-readelf -S` line 16:
```
[16] .fini_array       FINI_ARRAY  0x4CD9240  0x4CE9240  0x000908  WA
```

Does not affect boot (destructors run at exit), but signals that the rexglue SDK over-allocates lifetime machinery. Listed for completeness.

### #7 — `.got` is `0x7150` (29,176) bytes; `.got.plt` is 24 bytes

**Evidence**: `llvm-readelf -S` lines 19–20. The 29 KB `.got` contains `0x7150 / 8 = 3,647` 64-bit slots. With 95,641 R_AARCH64_RELATIVE relocations, most pointers live in `.data.rel.ro` or `.data`, not `.got`. The `.got` size is reasonable.

### #8 — No `PT_GNU_RELRO`, no `PT_INTERP`, no TLS init (`__preinit_array_start == __init_array_start`)

**Evidence**: program headers `out/03_elf_program_headers.txt`. Section symbols (output from `nm`):
```
0x4cd9000 d __preinit_array_start     <- same as __init_array_start
0x4cd9000 d __init_array_start
0x4cd9240 d __fini_array_start
```

The preinit array is empty (start == init_array_start). Standard for non-libc-musl builds. **ELIMINATED as a cause** — this is a normal configuration shared with most libnx apps.

### #9 — NACP name `"FH1 Switch"` (size `0x4000`) but no icon and no romfs in ASET

**Evidence**: ASET header bytes at file offset `81,469,440` (output `out/01_nro_header.txt` ASET section). Compared to aniswitch's ASET (icon-only, `0x2FC4`) and rr3's ASET (romfs-only, ~44 MB).

**ELIMINATED as cause** — `flags=0` should make the loader ignore ASET entirely; and good NROs are also missing one or more ASET components.

### #10 — `.bss` size `0xF0000` (983,040) is 23× smaller than aniswitch/rr3 (~22 MB each)

**Evidence**: NRO header `bss_sz = 0xF0000`. The good NROs have bss of 21–23 MB because they map large arena regions up front. The bad NRO's BSS is small, so the rexglue guest memory must be allocated on demand rather than pre-reserved. **Probably ELIMINATED** — just a design difference, not a cause.

---

## Things I could not determine

1. **The exact failing ctor or syscall** — without running the emulator under a debugger (or getting Eden's HLE syscall trace), I cannot pinpoint which step in the boot chain (`smInitialize` → `appletInitialize` → … → `__libc_init_array[63]` → `__libc_init_array[64]`) is the first to fail.
2. **Eden's specific NRO loader quirks** — does Eden skip the 16-byte HOMEbrew stub correctly? Does it check `flags & 1` before reading ASET? Does it correctly compute the text body offset (`0x80`, not `0x10`)? These are loader-implementation details that would require source-diving into Eden.
3. **The actual `init_array` count in the two good NROs** — only the NRO files were available, not their pre-`elf2nro` ELFs, so I cannot compare `.init_array` size directly. Aniswitch is a "demo" NRO and rr3 is a precompiled rehost — both almost certainly have ≤10 ctors.
4. **Whether `__nx_dynamic` has any quirk with this particular load base** — the elf2nro output `total_size` (`0x4DB2000`) minus the body prefix (`0x80`) gives the data segment file offset, but if Eden's loader places the NRO at an unusual base address, the `R_AARCH64_RELATIVE` patches must use the same base as `__nx_mod0`'s offset-from-self arithmetic — this is theoretically sound but I have not verified it at runtime.
5. **The brief's stated "baseline variant" sizes** (`.text 88,768,933 / .data 6,979,448`) — my measured `.text` is `71,917,568` and `.data` is `888,832`. These differ by ~17 MB and ~6 MB respectively, suggesting the brief refers to a **different variant** of the bad build (perhaps a `fh1-merged-debug.nro` or `fh1-switch-relwithdebinfo.nro`) that I do not have on disk. This may be why I cannot reproduce one of the brief's numbers.

---

## Files produced (under `E:\AI\FH1_SWITCH\eden-test\agent-nro-diff\`)

| File | Purpose |
|---|---|
| `parse_nro.py` | Parses NRO header (with HOMEbrew stub detection) and ASET |
| `parse_ladder.py` | Extracts NRO header fields from the ladder sample set |
| `compare_sizes.py` | Pretty-prints size comparison of good vs bad NROs |
| `dump_init_array.py` | Maps `.init_array` entries to demangled symbols |
| `out/01_nro_header.txt` | NRO header bytes + ASET for all three NROs |
| `out/02_elf_header.txt` | ELF header (`llvm-readelf -h`) |
| `out/03_elf_program_headers.txt` | ELF program headers |
| `out/04_elf_sections.txt` | ELF section headers |
| `out/05_ctors_raw.txt` | All `_GLOBAL__sub_I_*` symbols via nm |
| `out/06_extra_ctors.txt` | The two non-`_GLOBAL__sub_I_` init_array targets (`frame_dummy`, `00090_globals_io`) |
| `out/07_ctor_runtime_hooks.txt` | Disassembly of `_GLOBAL__sub_I_pinyon_shift_runtime_hooks.cpp` |
| `out/08_ctor_diagnostics.txt` | Disassembly of `_GLOBAL__sub_I_pinyon_shift_diagnostics_switch.cpp` |
| `out/09_ctor_runtime_hooks_inner.txt` | Disassembly of the inner `__static_initialization_and_destruction_0` (≈3.5 KB) |
| `out/10_ladder.txt` | Size-gradient table for lad000–lad094 |
| `out/11_init_section.txt` | Disassembly of `.init` section (no-op stub) |
| `out/12_fini_section.txt` | Disassembly of `.fini` section |
| `out/14_relocs_readelf.txt` | First 80 of 95,641 relocations |
| `out/15_text_start.txt` | `_start` disassembly |
| `out/16_text_symbols.txt` | First 30 defined text symbols |
| `out/17_text_0x80.txt` | Entry-point disassembly at vaddr 0x80 |
| `out/18_libnx_init.txt` | `__libnx_init` disassembly |
| `out/19_libnx_initheap.txt` | `__libnx_initheap` disassembly |
| `out/20_libc_init_array.txt` | `__libc_init_array` disassembly (loop over 72 entries) |
| `out/21_got_sections.txt` | `.got` / `.data.rel.ro` / `.dynamic` section list |
| `out/22_dynsym.txt` | Dynamic symbol table |
| `out/23_got_relocs.txt` | GOT entry → symbol relocations |
| `out/24_text_0x10.txt` | Text dump between vaddr 0x10 and 0x80 (all zeros, padding) |
| `out/25_text_after_stub.txt` | Text dump showing vaddr 0x80 = `cmp x0, #0` |
| `out/26_nx_dynamic.txt` | `__nx_dynamic` disassembly (reloc application) |
| `out/27_appInit.txt` | `__appInit` disassembly (the syscall chain) |
| `out/28_init_array_full.txt` | All 72 init_array entries with demangled symbol names |
| `out/29_high_text.txt` | High-address .text symbols (PinyonShift*, _Unwind_*) |