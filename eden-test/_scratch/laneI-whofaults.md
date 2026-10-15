# Lane I — Who is generating the 30,962 bogus memory accesses?

**Verdict: none of our host-side probes. The emitter is recompiled guest code, and the
premise that framed this task is provably false.**

Run analysed: `eden-test/runs/fnwatch-20261007-150118/`
Scope honoured: no build, no emulator run, no project file modified. Scratch scripts only.

---

## The load-bearing premise is wrong

The briefing states: *"every one of those addresses is 38 bits … a 32-bit PowerPC guest
register CANNOT hold them … it is our own aarch64 NRO host code."*

**CONFIRMED — `ctx.rX.s64` is not a 32-bit register, and the emitted arithmetic never
truncates.**

Across all 233 `pinyon_shift_recomp.*.cpp` TUs (`.local/pinyon-shift/.local/generated/default/`):

| pattern | count |
|---|---|
| `ctx.rX.s64 = -N` (negative 64-bit base load) | 143,350 |
| `ctx.rX.s64 = ctx.rY.s64 ± N` (64-bit add) | 416,229 |
| `ctx.rX.s64 = int64_t(…) * int64_t(…)` | 4,747 |
| **any explicit `uint32_t`/`int32_t` truncation** | **0** |
| functions loading a negative base *and* adding | 44,935 |
| functions with ≥3 chained `s64` adds | 28,472 |

So `0x21E0B3BFE0` (= 145,503,797,216 > 2³²) is reachable by ordinary 64-bit accumulation
from a negative base — which is exactly how a `lis`-materialised `0x21E0____` plus
`addi`/`oris` offsets materialises. `& 0xFFFFFFFF` = `0xE0B3BFE0`, non-zero, so it is not a
wrapped value either. **The 38-bit width is a symptom of a missing 32-bit truncation in the
recompiler, not proof that the access came from host code.**

## Why none of our probes can be the emitter — three independent disproofs

**1. CONFIRMED — the logger is not in our code.** `core/memory.cpp:624/645` does not exist
in our tree. `rexglue/src/core/memory.cpp` is **380 lines**; the other two `memory.cpp`
files are 656 and 85. **Zero** occurrences of `Unmapped` in any rexglue file. The emitting
code is inside the **Eden binary**, not our NRO.

**2. CONFIRMED — our probes cannot reach a logging MMU.** Every guest access in the probe
tree goes through `Memory::TranslateVirtual()`
(`rexglue/include/rex/system/xmemory.h:399-406`), which is raw host-pointer arithmetic:

```cpp
uint8_t* host_address = virtual_membase_ + guest_address;
```

No MMU, no logging, no fault reporting. Positive controls on every zero:
`ReadVirtual`/`WriteVirtual`/`Read64`/`Write64` = **0** in our probe tree *and* in the whole
rexglue include tree, while the control token `TranslateVirtual` was found in 5 probe files
and in `xmemory.h`.

**3. CONFIRMED — our probes never write guest memory, but the stream is 77% writes.**
All 20 write-shaped matches across the 7 probe files are `std::atomic::store` on our own
globals (`fh1_handle_census.cpp:571,615`) or `*p` scanning of our own cfg buffer
(`fh1_handle_census.cpp:248,251`). Not one guest write. The stream is
**22,710 writes / 8,252 reads**, with **16,323 hits on the single address `0x21E0B3BFE0`**.
A read-only probe cannot produce that.

## Cadence does not match any heartbeat probe — CONFIRMED

| quantity | value |
|---|---|
| heartbeat beats in run (`fh1_crash.log` `THREADS (`) | 71 |
| fault cycles | 665 |
| **cycles per heartbeat** | **9.50 — non-integer** |
| fault onset | **t = 21.317 s** (not heartbeat 1) |
| sustained fault rate, t=21→100 | **~400/s** |
| heartbeat rate | 1 Hz |

A 1 Hz probe cannot emit a flat 400/s stream. Cycle-marker gaps are
min 0.054 / median 0.080 / mean 0.119 / max 1.211 s — the "every 150-160 ms" figure is the
*cycle* spacing, not a heartbeat. Fault rate is also independent of SD-card activity: the
ratio to `GetFileTimeStampRaw` climbs 4.7 → 29 and then holds flat at ~29, i.e. faults
persisted *after* probe logging wound down to ~70 warnings/5 s.

## The 9-slot walk is real but it is a guest struct — CONFIRMED shape

Per cycle, the offsets touched are exactly:

- band: `+0x00, +0x10, +0x28, +0x30, +0x38, +0x40, +0x48`
- NULL-relative reads at absolute `0x8`, `0x10`, `0x20` — **665 of each, exactly 3 per cycle**

663 of 665 cycles have that identical offset set. `0x0, 0x8, 0x10, 0x20, 0x28, 0x30, 0x38,
0x40, 0x48` is **9 eight-byte members with a hole at `+0x18`** — the 73-byte/9-slot shape
the briefing predicted. The per-cycle sequence (verbatim from cycle 1, t=21.468):

```
Write64 @ +0x10 = 1                      <- refcount / lock acquire
Read64  @ +0x30, +0x38, Read32 @ +0x28  <- walk a small header
Read64  @ 0x8 / 0x10, Read32 @ 0x20     <- base pointer is NULL: reads base+8,+0x10,+0x20
Write64 @ +0x38, +0x30, +0x40 = 0x21228598C0   <- one host pointer into 3 slots
Write64 @ +0x48 = 1
Write64 @ +0x00 = 0x8770DB18, 0x8775A410, 0x87771508, ...  <- 7-9 guest fn addresses
Write64 @ +0x38, +0x40 = 0x21E0B3BFE0   <- relink
Write64 @ +0x48 = 0
```

That is a **freelist/slab node manipulation with a NULL base**, i.e. recompiled guest code
operating on a guest structure whose pointer it computed wrongly. The values written at
`+0x00` are guest code addresses (`0x8776_`, `0x8781_` — inside `0x80000000-0x8FFFFFFF`).

## Ranked candidates

1. **INFERRED (strong) — recompiled guest code doing `+0x10`-atomic freelist push/pop with a
   NULL/wrong base, because the recompiler emits 64-bit `s64` arithmetic with zero 32-bit
   truncation.** Fits all measured facts: 38-bit addresses, 77% writes, 9-slot struct, flat
   400/s rate independent of heartbeats, NULL-offset reads.
2. **UNKNOWN — a specific guest function.** Not isolated. Naming one requires a recompiled-PC
   trace, which needs a run.
3. **RULED OUT — all six host-side probes**, on the three disproofs above. They are read-only
   over guest memory via `TranslateVirtual`, cannot emit `Unmapped`, and run at 1 Hz.

## Control-run switches (asked for; now moot)

| probe | switch | file:line |
|---|---|---|
| `fh1_hostptr_scan::tick` | `-DFH1_HOSTPTR_SCAN=1` / `FH1_HOSTPTR_SCAN` env | `fh1_hostptr_scan.cpp:101` |
| `fh1_handle_census::tick` | `-DFH1_HANDLE_CENSUS=1` / `FH1_HANDLE_CENSUS` env | `fh1_handle_census.cpp:114` |
| `fh1_guest_gap::tick` | `-DFH1_GUEST_GAP=1` | `fh1_switch_main_extdata.cpp:3126` |
| `fh1_waiter_search_*` | `-DFH1_WAITER_SEARCH=1` | `fh1_switch_main_extdata.cpp:3151` |
| call census family | `-DFH1_CALL_CENSUS=1` | `fh1_switch_main_extdata.cpp:3135` |

All are compile-time `-D` macros defaulting to 0, confirmed by the run's own headers
(`HOSTPTR-SCAN-INIT enabled=1 … env=FH1_HOSTPTR_SCAN`,
`HANDLE-CENSUS-INIT enabled=1 … env=FH1_HANDLE_CENSUS`). **Turning any of them off will not
remove the fault stream** — they contribute no writes to guest memory. A control run that
disables all five is still worth running as a negative control, but it will not localise
anything.

## What would actually localise it

The fault stream carries no backtrace. `eden_log.RUN.txt` gives address, width, value and
timestamp only. Attribution needs Eden to dump the PC/BBID at `core/memory.cpp:624`, or a
recompiled-PC ring capturing the guest address at fault time. Note the earlier `fh1_*`
probes deliberately did **not** write synchronously from capture paths — `probe-sweep-pc.ps1`
and `final-pc-ring.py` already exist in `_scratch/` for that pattern, and
`test-faultlogcost.ps1` measures the logging cost that killed the previous attempt.

## Reproduce

`eden-test/_scratch/laneI-counts.py` (address/value census, 10 distinct addresses),
`laneI-seq.py` (per-offset kinds), `laneI-cadence2.py` (cadence + onset),
`laneI-groups.py` (665 cycles, verbatim), `laneI-fsrate.py` (fault/FS decoupling),
`laneI-accum.py` (the s64 no-truncation census), `laneI-threads.py`, `laneI-live.py`,
`laneI-s64.py`, `laneI-ctx.py`.

Every zero in this report carries a positive control: `TranslateVirtual` found in 5 probe
files and in `xmemory.h`; `DEFINE_REX_FUNC` = 321 in TU0; 233 recompile TUs enumerated;
`FH1_HOSTPTR_SCAN` found in 3 files.