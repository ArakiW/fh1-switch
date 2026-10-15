# Lane C — adversarial attack on FH1 deadlock conclusions

Run dir: `E:/AI/FH1_SWITCH/eden-test/runs/guestaddr-20261007-20261007-132304/`
ReXGlue: `E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/rexglue/src/`
Generated: `E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/`

Read-only. No emulator run, no project file modified. Only this notes file written.

## Positive controls (tool actually read the big files)

| file | lines read | control |
|---|---|---|
| `pinyon_shift_register.cpp` (21.9 MB) | 496,422 | `0x82A7DE0C -> __savegprlr_29` matched, as the parent stated |
| all `pinyon_shift_recomp.*.cpp` (233 files) | 9,852,816 | 13 `__imp__NtWaitForSingleObjectEx` + 4 `sub_82465EC0` sites found |
| `fh1_guest_gap.log` | 796 | read; watched-addr hits genuinely 0 |
| `fh1_call_census.log` | 145,390 | read; `82A74820 hits=0` confirmed at L2, L846, L1708, L2588 |
| `fh1_handle_census.log` | 538 | read; both `NEVER-ISSUED` and `ISSUED/LIVE` found |

---

# Q-A / Q-B — the mechanism

## Q-A `0x82465EF8` = return address of `__imp__NtWaitForSingleObjectEx`

`pinyon_shift_register.cpp:9347` — `registrar->SetFunction(0x82465EF8, sub_82465EC0);`
So `0x82465EF8` is an **interior entry** of `sub_82465EC0`, not its head.

`pinyon_shift_recomp.24.cpp:823` `DEFINE_REX_FUNC(sub_82465EC0)`, dispatch table `recomp.24.cpp:833`
`case 0x82465EF8: goto loc_82465EF8;`

Reading backwards from that label:

- `recomp.24.cpp:848-849` `mr r31,r3` — r31 = the handle (arg 1). Matches `r31=<handle>` in the census.
- `recomp.24.cpp:852-853` `mr r28,r5` — r28 = guest timeout (arg 5).
- `recomp.24.cpp:854-856` `bl 0x82a7c200` / `ctx.lr = 0x82465EDC; sub_82A7C200(ctx, base);`
- `recomp.24.cpp:858-859` `mr r30,r3` — r30 = return of the timeout thunk.
- `recomp.24.cpp:860-861` `clrlwi r29,r28,24` → `r29 = r28 & 0xFF`
- `recomp.24.cpp:869-873` `mr r3,r31` / `ctx.lr = 0x82465EF8; __imp__NtWaitForSingleObjectEx(ctx, base);`
- `loc_82465EF8:` `recomp.24.cpp:874-886` — `cmpwi r3,0` / `blt` / `cmpwi cr6,r3,257` / `beq cr6,0x82465ee4`, and `0x82465EE4` is the `mr r6,r30` reload that re-issues the same call. **Unbounded retry on STATUS_TIMEOUT(257).**

CONFIRMED. The parent's Q-B framing is correct and I independently reproduced every step.

## Q-B — the parent's answer is right, and here is the additional part

Q-B is answered as instructed. My independent confirmations:

- `xboxkrnl_threading.cpp:1138` `NtWaitForSingleObjectEx_entry(u32 object_handle, u32 wait_mode, u32 alertable, mapped_u64 timeout_ptr)` — signature exists.
- `export_table.inc:267` `XE_EXPORT(xboxkrnl, 0x000000FD, NtWaitForSingleObjectEx, kFunction)` — exported as ordinal 0xFD.
- Call-site counts: **13** sites for `__imp__NtWaitForSingleObjectEx`, **4** for `sub_82465EC0` — matches the parent exactly.

### Q-B1. Is the timeout scaled by 100 ns?

**Two independent 10000 factors, and they cancel. Net effect: the value is treated as MILLISECONDS, and the `& 0xFF` mask destroys it first.**

Chain, in order:

1. **Generated code, guest side** — `sub_82A7C200` (`pinyon_shift_recomp.91.cpp:19152`):
   - `recomp.91.cpp:19155-19158` `cmpwi cr6,r4,-1` / `bne` — **if r4 == -1, return r3 = 0** (`recomp.91.cpp:19159-19162`).
   - else `recomp.91.cpp:19164-19169`: `clrldi r11,r4,32` then `mulli r11,r11,-10000`, then `std r11,0(r3)`.
   So the guest thunk writes **-10000 × timeout** into a stack slot and returns that slot's address in r3.

2. **Host entry** — `xboxkrnl_threading.cpp:1168` `uint64_t timeout = timeout_ptr ? (uint64_t)*timeout_ptr : 0u;` then `:1191` `object->Wait(3, wait_mode, alertable, timeout_ptr ? &timeout : nullptr);`

3. **Host conversion** — `xobject.cpp:336-338`:
   `timeout_ms = opt_timeout ? ms(Clock::ScaleGuestDurationMillis(TimeoutTicksToMs(*opt_timeout))) : ms::max();`
   `xobject.cpp:280-292` `TimeoutTicksToMs`: if `<0` (relative) → `(uint32_t)(-timeout_ticks / 10000)`.

Guest multiplies by 10000, host divides by 10000. **They cancel exactly.** The round trip is identity, so the `TimeoutTicksToMs` name is misleading but the arithmetic is self-consistent for the value that reaches it.

**However** — and this is the real defect — the value that reaches `TimeoutTicksToMs` is **already `& 0xFF`-truncated** (step 4), so it is at most 255. `(-x)/10000` for `|x| <= 255` is **always 0**. So every non-infinite wait through this call site computes `timeout_ms = 0`.

4. **The mask itself** — `recomp.24.cpp:860-861` `clrlwi r29,r28,24` → `ctx.r29.u64 = ctx.r28.u32 & 0xFF;`
   Then `recomp.24.cpp:865-866` `mr r5,r29` — the masked value is passed as **arg 5 = `alertable`**, not as the timeout.

**Q-B1 answer: the `& 0xFF` is NOT applied to the timeout.** It is applied to the guest's arg 5 and then passed as the `alertable` parameter (`recomp.24.cpp:866` → `xboxkrnl_threading.cpp:1138` arg 3 `alertable`). The timeout reaches the host intact from `sub_82A7C200`. The parent's hypothesis that the mask turns `-1` into 255 and thereby corrupts the timeout is **WRONG** — I could not confirm it, and the code says otherwise.

Correct reading of `& 0xFF`: it is an ordinary PPC idiom for `((r28 >> 24) & 0xFF)`-style byte extraction (same shape as `sub_82A6D8B8` `recomp.26.cpp:20138-20139` `clrlwi r6,r30,24`), i.e. **the guest is extracting the alertable byte from a packed flags word**. That is normal and not a ReXGlue bug.

### Q-B2. Infinite vs small timeouts

- **Infinite:** the guest passes `r4 == -1` into `sub_82A7C200`, which returns `r3 = 0` (`recomp.91.cpp:19159-19162`). `mr r30,r3` (`recomp.24.cpp:859`) then makes **r30 = 0**, and `mr r6,r30` (`recomp.24.cpp:864`) passes a **NULL timeout pointer**. Host: `xobject.cpp:338` `opt_timeout == nullptr` → `timeout_ms = milliseconds::max()` → `INT64_MAX`.
  **This is correct behaviour and it exactly explains the observed `timeout_ms=9223372036854775807` and `r30=00000000`.** `r30=0` is not corruption — it is the infinite-timeout encoding.
- **Positive timeout:** `TimeoutTicksToMs` takes the `>0` branch, hits `assert_always()` and **returns 0** (`xobject.cpp:281-285`, comment `TODO(benvanik): convert time to relative time`). Absolute-time timeouts therefore become 0 ms.
- **Relative timeout:** `(-x)/10000` → ms. Correct for 100 ns ticks, *provided* the input is a real negative tick count.

So: infinite works, relative works in principle, absolute silently becomes zero. Given `r30=0` in the census, the four blocked threads took the **infinite** path.

### Q-B3. The `& 0xFF` mask — in generated code, does the host re-truncate?

- The mask is in the **generated guest code** (`recomp.24.cpp:860-861`), one instruction, `clrlwi`.
- The host does **not** re-truncate: `xboxkrnl_threading.cpp:1168` reads the full `uint64_t`.
- **255 does not mean 25.5 µs here.** Because of the arg mapping, 255 is the `alertable` field. And the log confirms `alertable=0` on all four blocked waits.

**Net Q-B finding: no unit bug on the infinite path, and no mask-induced timeout corruption. The waits are genuinely untimed waits.** The retry loop therefore does **not** re-spin on timeout (an infinite wait never returns `257`); the threads are **parked inside the kernel wait**, which is why `lr` is frozen at the return address. The parent's "spin, not a park" wording is correct for the *code shape* but the observed state is a park, because the timeout is infinite.

## Q-B side finding — the real signal-side gap

`fh1_trace.log` census (3,272 lines total):

```
NTWAIT ENTER                     4
NTWAIT PRE-WAIT                  4
WAIT in                          7
WAIT out                         2
stall:                           6
released from                    0     <-- ZERO
NtCreateEvent: MADE              9
KeSetEvent (total lines)       251
KeSetEvent hostptr==833165a0     0     <-- ZERO
```

- `WAIT in = 7` matches the 7 frozen threads exactly (`xobject.cpp:395`).
- `WAIT out = 2` — only 2 of 7 ever returned. The other 5 never emitted an out-line.
- **`released from handle` = 0** (`xobject.cpp:417`). The stall reporter emits this on release; zero occurrences means **not one of the 6 stalled waits ever returned.** This is the direct, in-band proof of permanence, independent of the heartbeat argument.
- `KeSetEvent` fired 251 times across **237 distinct hostptrs**, and **`833165a0` — the object the drainer waits on — was signalled 0 times.** No KeSetEvent hostptr is in the blocked set `{26ffed20, 28033d00, 28099f40, 29328080}`.

**Claim (a) participates:** signalling infra works — 251 KeSetEvent calls landed on 237 objects.
**Claim (b) does not participate:** the four blocked objects were never a KeSetEvent target, and `833165a0` never was either.
**Claim (c) is the missing link — UNKNOWN.** Absence of a signal is not proof of the missing producer. That gap is not established by this evidence.

---

# Q-C — `KeCreateEvent` writing a host handle

## Verdict: **FALSIFIED.** It is correct handle-based design, not a bug.

### 1. The function at `xboxkrnl_threading.cpp:747-757` is `NtCreateEvent_entry`, and its first parameter is a handle out-pointer

`xboxkrnl_threading.cpp:708`:
```cpp
u32 NtCreateEvent_entry(mapped_u32 handle_ptr, ppc_ptr_t<X_OBJECT_ATTRIBUTES> obj_attributes_ptr,
                        u32 event_type, u32 initial_state)
```
`xboxkrnl_threading.cpp:755-757`:
```cpp
  if (handle_ptr) {
    *handle_ptr = ev->handle();
  }
```
`handle_ptr` is `mapped_u32` — **an out-parameter of handle type by construction**. The value written is `ev->handle()`, i.e. the object's own handle. This is the documented handle-token contract, and the parameter name says so.

### 2. The guest does NOT dereference the value — it loads it as a 32-bit scalar

`sub_82A6D8B8` = the guest wrapper, registered at `0x82A6D90C` (`register:272429`, matching the log's `NtCreateEvent: from lr=0x82a6d90c`).

- `recomp.26.cpp:20142-20146`: `addi r3,r1,80` / `bl 0x831edbac` / `ctx.lr = 0x82A6D90C; __imp__NtCreateEvent(ctx, base);`
  → **`r3` is a pointer to a guest stack slot**, which is exactly the `handle_ptr` out-param. Argument order confirms it: `r4 = r1+88` (attributes), `r6 & 0xFF` (type/initial packing, `:20138-20139`).
- `recomp.26.cpp:20167-20168`: **`lwz r3,80(r1)`** — a 32-bit **load** of the out-param.

`lwz`, not `lwz`+dereference. The guest takes the token and returns it (`sub_82453098` at `:20163-20165` presumably wraps it). **At no point is the returned value used as a pointer.** In PPC terms `lwz` cannot produce a dereference; a dereference would need `lwzx` with an index register.

### 3. The value round-trips into the wait path as a handle

The log closes the loop on the four blocked handles:

```
NtCreateEvent: MADE handle=0xf8000370
NTWAIT ENTER seq=654510049 handle=0xf8000370 lr=0x82465ef8
WAIT in obj=26FFED20 handle=F8000370 guest=3001A018 timeout_ms=9223372036854775807
```
`F8000370` is created by `NtCreateEvent`, is written into the guest's out-param, is loaded back by the guest with `lwz`, and is later passed straight back into `NtWaitForSingleObjectEx` where the host resolves it via `xboxkrnl_threading.cpp:1166` `REX_KERNEL_OBJECTS()->LookupObject<XObject>(object_handle)` — a **handle-table lookup, not a dereference**. Same for the other three (03C4, 03F8, 0404, each with a matching `MADE` line and a matching `NTWAIT` line).

All four resolve to real objects with the right type: `F8000370 type=2` (Event), `F80003C4 type=8` (Semaphore), `F80003F8 type=2`, `F8000404 type=8`.

### 4. `guest_object_ptr_` is NOT always 0 — the Conclusion-2 premise is factually wrong

Conclusion 2 asserted "the event's `guest_object_ptr_` is always 0". `xobject.cpp:577` `guest_object_ptr_ = native_ptr;` inside `SetNativePointer`, and `xobject.cpp:575` `StashHandle(header, handle())` writes the handle **into the guest's own dispatch header**. The census shows non-zero guest pointers on the blocked objects at later passes:

```
L400 PROBE F80003F8 ... ISSUED kind=Event(2) host=0000002128099F40 guest=3003F018 alloc_seq=268
L410 PROBE F8000404 ... ISSUED kind=Semaphore(8) host=0000002129328080 guest=30049018 alloc_seq=271
```
And the `WAIT in` lines carry `guest=3001A018 / 30024018 / 3003F018 / 30049018` — **non-zero**, i.e. `guest_object()` returned a real guest address. (This is the *live* `guest_object_ptr_` at wait time, not the void `ALLOC`-time field the parent correctly retracted.)

### 5. `xevent.cpp` `Query` comment — by design

`xevent.cpp:64-69`:
```cpp
    // Query the live host event, not the stale guest header
    auto result = rex::thread::Wait(event_.get(), false, std::chrono::milliseconds(0));
    if (result == rex::thread::WaitResult::kSuccess) {
      *out_state = 1;
      // Re-signal since we consumed the signal by waiting
      event_->Set();
```
By design, and self-consistent: the host `event_` is the single source of truth for signal state, `Query` reads it live, and because a 0 ms wait on an auto-reset event *consumes* the signal, it re-signals. The guest's `X_DISPATCH_HEADER::signal_state` is deliberately never trusted. `Set/Pulse/Reset/Clear` (`xevent.cpp:76-93`) touching only `event_` is the intended single-source-of-truth design, consistent with #4 where the handle — not a guest struct pointer — is the guest's currency.

### Conclusion 2 is falsified on all three of its claims
- "writes a host handle instead of a guest KEVENT address" → **wrong contract**; `handle_ptr` is `mapped_u32`, an opaque handle out-param.
- "`guest_object_ptr_` is always 0" → **factually false**; census shows `guest=3003F018`/`30049018` and `WAIT in` shows four non-zero guest pointers.
- "so the event's guest can never signal it" → **unsupported**; the guest never dereferences, it passes the token back, and the host resolves it by handle lookup. No evidence the guest cannot signal.

---

# Conclusion 1 — SUPPORTED (I could not break it)

The strongest single piece of evidence is not the heartbeat argument at all — it is the in-band `released from handle` counter:

- `xobject.cpp:404-418`: on a wait that outlives 3 s the probe logs `stall:` (`:414`), re-waits untimed (`:416`), and logs `released from handle` (`:417`) **only if the wait returns**.
- `fh1_trace.log` contains **6 `stall:` lines and 0 `released from` lines.**

Zero releases across 6 stalls, in the same log, from the same code path. The "idle worker thread" false positive the comment at `xobject.cpp:59-62` explicitly warns about is excluded by exactly this discriminator.

Corroborating, all independent:
- `WAIT in = 7`, `WAIT out = 2` — 5 waits never returned.
- Heartbeat: 86 blocks, up to 7 threads, 534 thread records, 7 distinct F-handles, `lr` distribution matching 4× `82465EF8` + 3 singletons.
- All 4 blocked handles are genuinely allocated with real host pointers and correct types (census `ALLOC seq=220/241/268/271`, and `ISSUED ... -> STILL-LIVE`).

The "NEVER-ISSUED ... alloc_seq=0" census lines are **not** a contradiction: they are from **early passes (L42-L79), before allocation**. Later passes (L400+) show `ISSUED`. The census is a time series, not a snapshot. I initially treated the `NEVER-ISSUED` lines as alarming and that reading is wrong.

### Attack that failed
**The "only one thread is alive" attack.** The parent retracted it after reading only the first 40 lines. I verified independently: block thread-counts run `1,1,1,...,3,4,5,7,7,...,7`. The heartbeat enumerates **7**, and enumerates them the same way as the stall report (host XThread objects via `KernelState::SnapshotThreads`). There is no population mismatch. I report this as a failed attack — my own first grep for `THREADS (heartbeat)` returned 0 because I passed a regex-shaped pattern to `-SimpleMatch`, which is a tooling artifact, not evidence.

# Conclusion 2 — FALSIFIED
See Q-C above.

---

# What this means

Both prior conclusions resolve as: **deadlock real, proposed cause wrong.** The surviving explanation, at CONFIRMED level:

Four worker threads reached `sub_82465EC0` and issued **untimed** (`timeout_ptr = NULL`, `r30 = 0`) waits on four distinct kernel objects — two Events, two Semaphores — and each is parked inside `NtWaitForSingleObjectEx` with `lr` frozen at its return address. The guest produced **251 `KeSetEvent` calls, none of which targeted any of the four blocked objects**, and `833165a0` was signalled **zero** times. The last import was `RtlTryEnterCriticalSection` (`xboxkrnl_rtl.cpp:598`), which does not increment `g_cs_enter` (`:594` is `RtlEnterCriticalSection`; the try path at `:606/:613` bumps `g_cs_reentrant`/`g_cs_try_fail` instead), so a successful try-enter is invisible to the enter/leave ratio — consistent with the ratio carrying no signal.

So the shape is a **missing producer, not a broken consumer**: the signalling side that should set those four objects never ran. What is NOT established is *why*. Zero signals is only claim (b) — it cannot identify the missing producer (claim (c)).

Also note the guest stopped *short* of the job queue: `82A74820`/`82A746F8`/`82A73840`/`82A75328` all `hits=0` (confirmed at 4 separate census passes), and the graphics bring-up addresses are `hits=0` too. The freeze happens **before** the engine ever reached its job queue — which is why `lr=0x82A74744`/`0x82A7A388` sit in `KeWaitForSingleObject` wrapper code rather than in the drainer.

# What would settle it next

**Single cheapest decisive experiment:** instrument `XEvent::Set` and `XSemaphore::Release` with a **non-per-thread, non-capped** probe that logs `handle()` + `guest_object()` on **every** call, and run for ~10 s past the freeze point, then diff the signalled-handle set against the four blocked ones.

Rationale: the single measurement that would move claim (b) toward claim (c). Today the only signal-side log is `KeSetEvent` (`xobject.cpp` / `xboxkrnl_threading.cpp`), which is capped and `thread_local`-deduped — exactly the two properties that let a real producer hide. A semaphore release is the most likely missing producer and I have **no** per-call log for it at all; `ReleaseSemaphore` appears **0 times** in `fh1_trace.log`. One uncapped line per call on the release path is ~4 lines of instrumentation and converts the entire question from "who should have set these" to a direct observation.

Cheap runner-up, if the above is already known-good: the `0x82A74744` thread has `r30=83316594`, and `fh1_crash.log` dumps that struct as `STUCK-STRUCT 83316594` with **every field `00000000`**, including `+0x00C 833165A0 <-- the object the guest waits on`. A guest struct that is entirely zero at the moment of a wait is not normal. Reading what the guest is *supposed* to have written there before waiting would explain why nothing ever signals it.

# Claim status ledger

| claim | status |
|---|---|
| C1: 6+ threads permanently deadlocked on XObject waits | **SUPPORTED** (CONFIRMED — 0 `released from` lines) |
| C2: `KeCreateEvent` writes a wrong-kind value / `guest_object_ptr_` always 0 | **FALSIFIED** (CONFIRMED — handle out-param, `lwz` round-trip, non-zero guest ptrs) |
| Q-B1: timeout scaled by 100 ns, `&0xFF` corrupts it | **FALSIFIED** — mask is on `alertable`, not the timeout |
| Q-B3: mask is in generated code, host re-truncates | **PARTLY** — generated code yes, host does not re-truncate |
| `NtWaitForSingleObjectEx` is implemented and exported | **CONFIRMED** (`threading.cpp:1138`, `export_table.inc:267`) |
| infinite timeout encodes as NULL ptr -> `ms::max()` | **CONFIRMED** (`recomp.91.cpp:19159`, `xobject.cpp:338`) |
| absolute (positive) timeout silently becomes 0 ms | **CONFIRMED** (`xobject.cpp:281-285`, `assert_always()`) |
| missing producer identity | **UNKNOWN** — only claim (b) is supported |
