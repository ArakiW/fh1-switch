# Lane F — Adversarial static investigation: guest dereferencing host pointers

Run: `eden-test/runs/fnwatch-20261007-150118/`
Authoritative tree: `.local/pinyon-shift/.local/rexglue/` (src/ + include/)
Scope: static only. No project file modified, nothing built, emulator not run.
Claims are labelled CONFIRMED / INFERRED / UNKNOWN. Absence of evidence supports only (b)-style negatives.

---

## 0. HEADLINE

**I did NOT find the site where a raw host pointer reaches guest memory.**
Candidate (a) is REFUTED by direct evidence. Candidate (c) is REFUTED. The premise that a host
pointer was leaked into guest memory rests on a probe whose classifier cannot detect the values
in question (see §4). A competing explanation (§6, candidate d) fits the log better and is not
yet excluded.

The single most likely source, stated with appropriate doubt: **UNKNOWN — the link is missing.**
The most probable *family* of cause is (b) a guest-visible container whose elements are host
objects, but I could not locate the code that builds it.

---

## 1. WHO EMITS THE FAULT LINES — the logger is NOT ReXGlue

CONFIRMED. The lines come from a memory unit in the emulator binary, not from the ReXGlue tree:

| Fact | Evidence |
|---|---|
| Log cites `core/memory.cpp:624` (Read) and `:645` (Write) | `eden_log.RUN.txt:2727`, `:2729` |
| ReXGlue's `src/core/memory.cpp` is **316 lines**, and contains **zero** occurrences of "Unmapped" | `src/core/memory.cpp`; Select-String count = 0 |
| ReXGlue's own unmapped probe is a *different* logger with a *different* format | `src/system/xmemory.cpp:654` → `XM_MSG("GUEST-UNMAPPED %s guest=%08X host=%016X lr=%08X disp=%08X r30=%08X r31=%08X", ...)` |
| `GUEST-UNMAPPED` count is **0** in every run log | eden_log.RUN.txt, fh1_crash.log, fh1_trace.log, fh1_guest_gap.log |
| That zero is expected, not a missing build | `xmemory.cpp:606-615` documents the probe "could never fire on this target": `src/core/exception_handler_switch.cpp` is a no-op (devkitA64 has no `<ucontext.h>`; Switch `mmap` has no protection bits), so `ExceptionCallbackThunk` is never invoked, `MMIOHandler` never calls `AccessViolationCallback`, and "Eden catches the fault in its own MMU and logs only the address." |

**Consequence (CONFIRMED):** this run has **no guest-PC attribution channel**. The ReXGlue probe
that would print `lr`/`disp`/`r31` provably cannot work on this target. Any proposal to "just turn
on the existing probe" is a dead end.

Log component census (CONFIRMED, own count) — proves the logger is the emulator, not the SDK:
`HW.Memory 30962`, `Service.FS 4082`, `Service.VI 5`, `Render.Vulkan 2`, `Service.NVDRV 2`,
`Service.AM 1`.

---

## 2. FAULT CENSUS (CONFIRMED — my own recount of eden_log.RUN.txt)

30,962 unmapped access lines total.

Host-region `0x21E0B3*` — **28,956** (matches the parent's 28,956):

| Address | Hits |
|---|---|
| 0x00000021E0B3BFE0 | 16,985 |
| 0x00000021E0B3C010 | 3,325 |
| 0x00000021E0B3C018 | 2,660 |
| 0x00000021E0B3C028 | 1,995 |
| 0x00000021E0B3BFF0 | 1,330 |
| 0x00000021E0B3C020 | 1,330 |
| 0x00000021E0B3C008 | 1,330 |
| 0x00000021E0B3BFF8 | 1 |
| 0x00000021D6A4FFE0 | 1 (separate, t=3.33s) |

NULL-based — **1,995**, exactly 665 of each: `0x8`, `0x10`, `0x20`.
Plus `0x0110755D70` x10 (early, t=3.39s).

**CORRECTION to the parent's brief.** The parent states the field stride is
"+0x00, then +0x08, +0x10, +0x18, +0x20". Measured offsets from `0x21E0B3BFE0` are
**+0x00, +0x10, +0x18, +0x28, +0x30, +0x38, +0x40, +0x48**. `+0x08`, `+0x20` and `+0x10`… are NOT
touched on the host struct — `+0x08` and `+0x20` are never accessed there at all, even though both
ARE accessed on the NULL base. Any layout argument built on the parent's stride is wrong.

Access widths are **mixed**: `Write8 @ +0x18`, `Write32 @ +0x00 = 0x00000000F8000014`,
`Write64 @ +0x00`, plus `Read64`.

---

## 3. CANDIDATE (a) — XObject guest-struct header scheme: REFUTED

CONFIRMED, three independent ways.

1. **Code.** `StashHandle` (`include/rex/system/xobject.h:224-227`) is the *only* live writer of
   these fields:
   ```
   static void StashHandle(X_DISPATCH_HEADER* header, uint32_t handle) {
     header->wait_list_flink  = kXObjSignature;
     header->wait_list_blink  = handle;
   }
   ```
   Census: `wait_list_flink\s*=|wait_list_blink\s*=` matches **only** this function plus a stale
   `.bak` file (`xboxkrnl_threading.cpp.bak-20261005-1305:1034-1035`, 1048-1049). No live writer
   exists anywhere else in the tree.
   So a host pointer cannot reach the header via this scheme. `native_ptr_` does not exist; the
   member is `guest_object_ptr_` (`xobject.h:245`, a `uint32_t` **guest** address), and
   `SetNativePointer` translates before writing (`xobject.cpp:566`).

2. **Run evidence.** The run's own probe emitted **1,571** `XOBJ` lines
   (`fh1_trace.log`; format defined at `xobject.cpp:649-653`). Post-create:
   `flink=0x52455800` in **all 667** POST lines — `0x52455800` is `kXObjSignature` (ASCII `REX\0`).
   `blink` is always a real handle (`0xf8000018`, `0xf80003a4`, ...). Pre-create shows
   `flink == blink == base+8` — the self-referencing empty wait list, i.e. the guest's own
   `KeInitializeEvent`, not host garbage.

3. **Object table is clean.** `ObjectTable::AddHandle` computes
   `handle = XObject::kHandleBase + (slot << 2)` (`src/system/util/object_table.cpp:156`) — a plain
   32-bit integer. `kHandleBase` occurs in only 2 live places.

**Verdict: (a) does not participate.** It cannot produce a host pointer in guest memory.

---

## 4. THE PROBE'S OWN "HOST POINTER" TEST IS BROKEN — the cited ground truth does not hold

This is the most consequential finding, because it invalidates the premise of the whole hunt.

`fh1_hostptr_scan.cpp:262-264`:
```cpp
bool is_host_pointer(std::uint64_t v) {
  return v >= 0x0000'1000'0000'0000ull && v < 0x0000'8000'0000'0000ull;
}
```
Lower bound `0x1000000000000` = **281,474,976,710,656 (281 TB)**.

The host-range values actually in evidence (computed, CONFIRMED):

| Value | Decimal | `is_host_pointer` |
|---|---|---|
| fault addr `0x21E0B3BFE0` | 145,503,797,216 (145 GB) | **false** |
| written `0x212288ABB0` | 142,313,302,960 | **false** |
| LEAK `3000E028` value `0x4304000023A8` | 73,684,458,939,304 | **false** |
| LEAK `3000E0A8` value `0x22B401620000` | 38,156,512,657,408 | **false** |

Every real host-range value in this run is ~1900x **below** the classifier's floor. Such values fall
into neither `is_host_pointer` nor `is_suspicious` (`fh1_hostptr_scan.cpp:270-276` requires the low
32 bits to be a *plausible guest* address; `0x23A8`/`0x1620000` are not).

**Therefore `>>> HOST POINTERS PRESENT: 8 this pass` does not mean "8 leaked host pointers were
found."** It means "8 words landed in a ~281–2252 TB band." The `LEAK 3000E028`/`3000F000` lines are
`is_suspicious` hits (they carry `susp=` counts), i.e. *truncated-guest-address* shaped, which the
source comments call "a different bug" (`:266-269`). They are not evidence of a host-pointer leak.

**Net: the run contains no valid measurement that a host pointer sits in guest memory.**

---

## 5. CANDIDATE (c) — the probes causing the fault: REFUTED

CONFIRMED for all five probes (`projects/nro-slimming/src/`):
`fh1_hostptr_scan.cpp`, `fh1_waiter_search.cpp`, `fh1_guest_gap_probe.cpp`, `fh1_handle_census.cpp`,
`fh1_deadlock_struct.cpp`.

- Zero occurrences of `Read64` / `Read<` / `->Read(` / `Write64` / `->Write(` in any of them.
- `scan_pages` (`fh1_hostptr_scan.cpp:339`) walks guest pages by **host pointer** (`host_page = 4096`)
  over the ranges in the log, and `note_hit` (`:283`) only *records* a value `v`. It never
  dereferences a pointer read out of guest memory — i.e. no pointer chasing, so it cannot generate a
  fault at a guest-resident bogus address.
- The two log families cannot be confused: probes write `Service.*`/project log files; faults are
  `HW.Memory` from `core/memory.cpp`.

**CORRECTION to the parent's brief.** `GetFileTimeStampRaw` is **not** our probe and has no
`fh1_` prefix. It is Eden's HLE filesystem service:
`Service.FS <Warning> core/hle/service/filesystem/fsp/fs_i_filesystem.cpp:154:GetFileTimeStampRaw:
(Partial Implementation) called. file=/fh1_trace.log`. It appears interleaved only because the guest
polls that file's timestamp on a ~5 ms cadence; it is guest-driven and performs no memory access.
It cannot produce `HW.Memory` lines.

I have not exhaustively audited every non-project host component, so a host-side read elsewhere is
not formally excluded — but within the ReXGlue tree and the probe set, (c) does not participate.

---

## 6. WHAT ACTUALLY WRITES THE FAULTING ADDRESSES — ranked candidates

Note first what the written values actually are (CONFIRMED by arithmetic):
`0x877698B0` = 2,272,913,840 lies **inside the guest XEX-image range 0x80000000-0x8BFFFFFF**. It is a
**valid guest address, not a host pointer.** Meanwhile `0x212288ABB0`, `0x2122859B60` are host-range.
And `0x00000000F8000014` is a **real handle** — `fh1_trace.log` contains `Added handle:F8000014`.

So the writes to `0x21E0B3BFE0` mix **guest pointers, host pointers, and handles**. A clean
"host pointer leaked into guest memory" story does not naturally produce that mixture.

**(d) NEW — the guest is walking a structure whose contents are corrupt/foreign, not a clean host-pointer leak.** UNKNOWN, but currently the best fit: it explains the mixed value classes, the repeated same-address rewrite (8 distinct `0x877xxxxx` values written to the *same* `+0x00` at 3 ms intervals), the self-referential +0x08 stride, and the interleaved NULL-node reads. It requires no leak to exist.

**(b) Guest-visible container handed host elements.** INFERRED, UNPROVEN. The alternating
NULL-node / host-node pattern (665 vs 28,956) is consistent with a walk over a container whose slots
are partly unpopulated (→NULL+0x8/+0x10/+0x20) and partly foreign. I could not find the container.
Answering the parent's specific question — *is any object admitted to the object table / wait list
without passing `GetNativeObject`?* — the **negative** is: every live writer of flink/blink is
`StashHandle`, and `object_table.cpp` has no guest-visible list at all (it is a host `XObject*`
array; the handle is all the guest ever sees). So I found **no** admission path that skips init.

**(a) REFUTED — see §3.**

**(c) REFUTED — see §5.**

### The one API that does hand out a raw host pointer (unverified consequence)
`XObject::CreateNative` returns a **host** pointer:
`return memory()->TranslateVirtual(guest_object_ptr_);` — `src/system/xobject.cpp:557`.
`InitializeNative(void* native_ptr, ...)` likewise receives and casts a raw host pointer
(`xevent.cpp:35`, `xsemaphore.cpp:35`, `xmutant.cpp:33`).
Whether any caller persists that host pointer into guest memory is **UNKNOWN** — I did not complete
a caller census of `CreateNative`.

### Type asymmetry worth noting (not itself a leak)
`GetNativeObject(KernelState*, void* native_ptr, ...)` `reinterpret_cast`s its argument at
`xobject.cpp:671` with **no** `TranslateVirtual`, whereas `SetNativePointer` translates at
`xobject.cpp:566`. This is *consistent* with live callers, which pass already-translated host
pointers (`xboxkrnl_threading.cpp:1209-1210`, `xboxkrnl_ob.cpp:164-165` and `:192-193`), and
`ppc_ptr_t`/`MappedPtr` converts to the host pointer via `operator uint8_t*()`
(`include/rex/types.h:248`, alias at `types.h:419-420`). So it is not a bug — **but it does mean a
bad guest address silently becomes a wild host pointer instead of being caught by a translate check.**
That is the mechanism by which any upstream bad pointer turns into this signature.

Census (CONFIRMED, 1,278 live non-thirdparty files, `.bak` excluded):
`reinterpret_cast<u32|uint32_t|unsigned>(this)` → **0**; `(u32)(uintptr_t)x.host_address()` → **0**.

---

## 7. CHEAPEST DECISIVE NEXT EXPERIMENT

**Primary — attribute the fault to a guest function.** The in-tree probe cannot work (§1), so
instrument the *emulator's* fault handler instead: at `core/memory.cpp:624/645`, additionally dump
`(a)` the guest PC, `(b)` the 16 bytes immediately preceding the faulting address, and `(c)` whether
the faulting word was read or written. Cost: one file, one run. Payoff: (b) shows directly whether
the walk is following a flink/blink pair, which discriminates (b) from (d) immediately; (a) names the
guest function, which is what actually localises this.

**Secondary — get a truthful leak count for free.** The existing `fh1_hostptr_scan` is already wired
up and already sweeps the right ranges; its classifier is simply wrong. Change the floor in
`is_host_pointer` (`fh1_hostptr_scan.cpp:263`) from `0x1000000000000` to `0x0000'0000'8000'0000`
(2 TB, still excludes the 145 GB host band… **no** — use a band that matches this platform, e.g.
`0x0000'0000'0400'0000'` (16 GB) with an explicit exclusion of the guest-mappable range) and re-run.
No new instrumentation, and it converts the currently-meaningless `HOST POINTERS PRESENT: N` into a
real measurement. Do this first if a rebuild is expensive: it can falsify the leak hypothesis outright.

**Do not** spend effort on candidates (a) or (c); both are refuted above.

---

## 8. WHAT WOULD SETTLE IT IF STILL UNKNOWN

A host-side dump of `[0x21E0B3BFxx .. 0x21E0B3C030]` (0x50 bytes, 10 qwords) at fault time.
Resolved against the running binary's symbol table it would identify the structure outright. No log
or probe in this run captures it — `fh1_crash.log`, `fh1_guest_gap.log`, `fh1_waiter_search.log`
contain **zero** references to `21E0B3`, and `XOBJ` appears only in `fh1_trace.log`.

## 9. EXPLICITLY UNRESOLVED

- Identity of the structure at `0x21E0B3BFE0` — UNKNOWN. The +0x08 field stride with gaps at
  +0x08/+0x20 is *consistent with* a host C++ object carrying 64-bit pointer members, but that is
  INFERRED from a stride alone and I decline to assert it.
- Whether the mechanism is a leak at all — UNKNOWN; candidate (d) is live.
- Caller census of `XObject::CreateNative` — not completed.
- Non-project host components beyond the probe set — not exhaustively audited.

Report written read-only. No project file was modified; nothing was built or executed.
