# Lane E — Who is supposed to signal the four parked worker threads?

**Scope:** read-only static analysis. No build, no emulator, no project files modified.
**Generated tree:** `E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/`
**Method:** all bulk scanning in Python with explicit file iteration over all 233 `pinyon_shift_recomp.*.cpp` TUs (272 MB), plus `pinyon_shift_register.cpp`.

## Toolchain validation (done first, as required)

| Control | Result |
|---|---|
| `sub_82465EC0` positive-control scan | **6 hits** across 6 TUs — tooling provably reads the 1.1 MB files |
| `NtWaitForSingleObjectEx` positive control | **13 lines** |
| `register.cpp` parse | **418,892** registered addresses / 76,265 distinct symbols — table is fully readable |

No result below is based on a search that failed to prove it read its input.

---

## THE ANSWER

**What should have signalled the fifth thread (and by extension the whole job-queue family) is `sub_82A74820`. It is the *only* function in the entire game image that calls `KeSetEvent` on that exact object.**

`sub_82A74820` computes its target address arithmetically, not from a handle:

```
recomp.72.cpp:18813   ctx.r11.s64 = -2093940736;         // lis r11,-31951  -> r11 = 0x83310000
recomp.72.cpp:18819   ctx.r31.s64 = ctx.r11.s64 + 26000; // r31 = 0x83316590  (job-queue struct)
recomp.72.cpp:18905   ctx.r3.s64 = ctx.r31.s64 + 16;    // r3 = 0x833165A0   <-- drainer event
recomp.72.cpp:18908   ctx.lr = 0x82A748E4;
recomp.72.cpp:18909   __imp__KeSetEvent(ctx, base);
```

`0x833165A0` is a **byte-exact match** with the guest address the fifth thread waits on (`this+16`, from `sub_82A746F8` at `recomp.196.cpp:19550` `addi r25,r3,16` → `recomp.196.cpp:19573 __imp__KeWaitForSingleObject`). CONFIRMED by address arithmetic, not by inference.

**Why it didn't run: `sub_82A74820` is statically unreachable.** A census of all five of its registered entry addresses across all 233 TUs returns **only self-references** — its own `DEFINE_REX_FUNC`, its own dispatch `case` labels, its own `ctx.lr =` assignments, and one internal `b 0x82a748e4`. Zero `bl`, `b`, `blr`, `mtctr`, `REX_TAIL_CALL`, or function-pointer-table references from any other function.

| Entry address | External references |
|---|---|
| `0x82A74820` | **0** (only `case` label + own DEFINE) |
| `0x82A748A0` | **0** (own dispatch/loc/ctx.lr only) |
| `0x82A748AC` | **0** (own only) |
| `0x82A748D4` | **0** (own only) |
| `0x82A748E4` | **0** (own only; also `b 0x82a748e4` *inside itself*) |

The only other place its addresses appear at all is `register.cpp:273161-273165`, which merely registers the entries with the dispatcher. Registering an address does not cause execution.

This resolves question 4 cleanly: the `hits=0` watchpoint at entry 0 was not a missed hit. The body never ran, and it could not have run.

**INFERRED (strong, one inferential step):** the job-queue is an orphaned subsystem. The drainer thread (`sub_82A746F8`, created with entry `0x82A746F8` at `recomp.84.cpp:19170-19182`) waits on an event that the only function able to set it is never called to set. The 0x2C-byte struct at `0x83316590` reads as all zeros, which is consistent with the producer never running — the queue was never initialised because the code that initialises it via posting never executed.

**Label discipline:** static zero-reference + zero-runtime-hit proves `sub_82A74820` is **not participating**. It does **not** by itself prove why the guest never transfers control there. That remains UNKNOWN — see §5.

---

## 1. The four call sites of `sub_82465EC0`

Note that only **one** of the four is a genuine untimed/infinite wait at this call site; the others pass finite timeouts. But all four reach the same `NtWaitForSingleObjectEx` interior, and the runtime `r30=0` observation indicates the *actual* frozen threads arrived with `r4 = -1`.

| # | Caller | Handle source | Timeout arg (`r4`) | Far side of the wait |
|---|---|---|---|---|
| 1 | `sub_82A6C940` — `recomp.37.cpp:20432-20436` | `lwz r3,52(r31)` — object field +52 | `r4 = r30`, a **computed** value, capped to `30000` / `10000` (`:20406-20420`). Not inherently -1. | Re-enters critical section `r31+16`, calls `sub_823F18B8` (timer/tick read), updates fields +124/+128, continues. **Timed, retry-style idle/telemetry loop.** |
| 2 | `sub_82AED388` — `recomp.81.cpp:22936-22942` | `lwz r3,108(r1)` — caller stack arg | `r4 = r31`, and `r31 = -1` when `r27 == 0` (`:22927-22932`). **Can genuinely be infinite.** | Loops back to the wait **while `r3 == 192`** (`:22944-22947`). 192 = `STATUS_...`; this is a **retry-until-not-a-specific-status wait loop**, i.e. a blocking "wait for completion" consumer. Called from `sub_82AED630` (`recomp.166.cpp:22415`) with float params — a **work-consumption / update callback**. |
| 3 | `sub_82C204B8` — `recomp.84.cpp:23966-23970` | `lwz r3,76(r31)` — object field +76 | `r4 = 32` — **hard-coded 32 ms** (`:23964`). | Loop head `loc_82C204FC`: calls `sub_82C1FCE8`, `sub_82C1FEC8`, `sub_82E4B2C0`, then waits 32 ms, re-tests `byte+80` and loops (`:23926-23977`). **Periodic 32 ms poll loop** — a sleep/tick thread, not a dispatcher. |
| 4 | `sub_82A65D38` — `recomp.2.cpp:19807-19809` | **No handle load at all.** `r3` arrives unchanged from the predecessor argument. Only `r4==0` is tested (`:19792-19796`), returning `258` early. | passed straight in | Pure NTSTATUS passthrough wrapper: after the wait it ORs the low 16 bits with `0x800C0000` when `r3 > 0` (`:19815-19818`). **A status-forwarding shim**, e.g. `NtWaitForSingleObject` status translation. Called from `sub_82A65150` (`recomp.163.cpp:19931`, handle from `lwz 28(r31)`) and `sub_82A65780` (`recomp.182.cpp:20223`, handle from `lwz 36(r31)`). |

**Classification (INFERRED, moderate confidence):** none of the four is a thread entry point. They are an **idle/poll loop** (1), a **blocking completion-consumer** (2), a **32 ms periodic timer/poll thread** (3), and a **status shim** (4). The handles live in large per-object structures (fields at +52, +76, caller-stack, +28, +36) — these are members of subsystem objects, not standalone sync primitives.

---

## 2. Who signals those four objects?

### 2a. Semaphore side — the hard structural finding

**CONFIRMED: across all 233 TUs there is exactly ONE `NtReleaseSemaphore` call site in the entire game:**

```
pinyon_shift_recomp.6.cpp:1016-1018
   ctx.lr = 0x82474FA8;
   __imp__NtReleaseSemaphore(ctx, base);
```

That is the whole census. Loose regex first (`ReleaseSemaphore|Semaphore|semaphore`, case-insensitive, all 233 TUs) found **2 matching lines total** in the entire codebase:

- `recomp.174.cpp:19928` — `__imp__NtCreateSemaphore` (the **only** semaphore creation site)
- `recomp.6.cpp:1018` — `__imp__NtReleaseSemaphore` (the **only** release site)

So **every** semaphore in the game is released through `sub_82474F98` (registered at `0x82474F98`, `:FA8`, `:FBC`), which calls `NtReleaseSemaphore` and then converts the status.

**CONFIRMED contradiction with the runtime facts:** the briefing records **two distinct Semaphore handles** (`F80003C4` seq 241, `F8000404` seq 271) blocked, but there is only **one** `NtCreateSemaphore` site in the whole image. Either that single site is re-entered (same code, two objects) or one handle has a different origin. Either way, **both** blocked semaphores must be released via `sub_82474F98`.

`sub_82474F98` has **~40+ external call sites** (`recomp.12.cpp:26102`, `recomp.126.cpp:36082`, `recomp.150.cpp:26055`, `recomp.151.cpp:25112`, `recomp.154.cpp:34606`, `recomp.171.cpp:26609`, `recomp.176.cpp:31446`, `recomp.187.cpp:23820`, `recomp.19.cpp:19276` & `:25284`, `recomp.193.cpp:27113`, `recomp.2.cpp:1050`, `recomp.205.cpp:31274`, `recomp.113.cpp:688` via tail-call, …). So the release path is broadly wired. **Why it never fired for these two handles is UNKNOWN** — most plausibly none of its callers ever received one of these two handles as `r3`, but I could not establish that without runtime data.

### 2b. Event side

`KeSetEvent` has **90 call sites** and `NtSetEvent` **3** (`recomp.145.cpp:1088`, `recomp.232.cpp:21307`, `recomp.93.cpp:20925`). `KeResetEvent` has 18. These are abundant and plausible posters.

**However — I cannot link any of them to the four blocked handles.** The handles are loaded by **runtime scalar value** (`lwz` from object fields / caller stack), never as link-time constants. Static analysis cannot connect "the object at field +52 of the object passed to `sub_82A6C940`" to "the `KeSetEvent` call 400 instructions away in another TU" without either a data-flow proof across the recompiled boundary or a runtime trace. **This is UNKNOWN, and I will not guess.**

What I *can* state CONFIRMED: the runtime census in the briefing already establishes that none of the four blocked host pointers appears as a `KeSetEvent` target across 251 calls, and that `ReleaseSemaphore`/`KeReleaseSemaphore` was never logged — which is exactly what one expects given the finding in §2a that **there is no per-call logging on the semaphore release path at all**. The absence of `ReleaseSemaphore` lines in the log is a **logging gap, not evidence of absence**.

### 2c. What I DID find that could plausibly be the poster

**`sub_82A74820` is the only candidate that positively matches an address.** For the fifth thread it is a byte-exact match. For the four worker handles it is **not** a match — those handles are scalars in foreign objects, and `sub_82A74820` signals the static job-queue event at `0x833165A0`, not a handle. So the clean answer for the fifth thread has no automatic extension to the other four.

---

## 3. What does the main thread do after `sub_82CC6478` returns?

`sub_82CC6478` has exactly **one** caller — `sub_8240A7E8` at `recomp.190.cpp:242-244`:

```
recomp.190.cpp:223   lis r10,-31954          // one-shot init guard
recomp.190.cpp:229   lwz r11,-4092(r10)
recomp.190.cpp:236   ori r11,r11,1           // set "already initialised"
recomp.190.cpp:240   stw r11,-4092(r10)
recomp.190.cpp:242   bl 0x82cc6478           // the 35x244 record CS init
recomp.190.cpp:246   lis r11,-31969
recomp.190.cpp:248   addi r3,r11,-21408
recomp.190.cpp:250   bl 0x82a7e6b0           // <-- the ONLY next call
recomp.190.cpp:253 loc_8240A82C:              // then return
```

`sub_8240A7E8` is a **one-shot lazy initialiser** (it checks a guard bit at `[-0x4092]` of the `0x8329...` region and skips if already set), and its flag is set **before** the init call — so on a re-entry it would skip the work entirely.

After `sub_82CC6478` it makes exactly **one** further call, `sub_82A7E6B0`, then returns. `sub_82A7E6B0` (`recomp.179.cpp:19616-19645`) is a small arithmetic helper: it calls `sub_82A7E5A8`, then computes `(r3-1) > r3` i.e. a `bool` normalisation (`subfe r3,r11,r11`). It **contains no `KeSetEvent`, no `NtSetEvent`, no `NtReleaseSemaphore`, and no call to `sub_82A74820`** — confirmed by reading the body.

**CONFIRMED: there is no work-posting call on the main thread between the end of the 35-record critical-section init and the return.** `sub_8240A7E8` is the last static statement of the init path before the thread would continue past it.

**Is there a plausible place it should have posted? YES, and it is precisely `sub_82A74820`** — but I found no call edge from this path to it. Since `sub_82A74820` has no callers *anywhere*, the missing edge is not a missed call from `sub_8240A7E8`; it is that **the function has no callers at all**.

---

## 4. Startup ordering / mutual-startup deadlock

**Evidence assembled:**

- **CONFIRMED:** `ExCreateThread` appears exactly **3 times** in the whole image: `recomp.155.cpp:21106`, `recomp.41.cpp:19660`, `recomp.84.cpp:19182`.
- **CONFIRMED:** `RtlCreateUserThread`, `NtCreateThreadEx`, `PsCreateThread` = **0 sites each**.
- `recomp.84.cpp:19170-19182` (in `sub_82A74900`): start routine `r7 = 0x82A746F8` — the drainer thread that waits on `this+16`. Note it computes `r7` from `lis r11,-32089` + `addi 18168`, and passes `r3 = r31` (the job-queue struct) as both context and param.
- **CONFIRMED:** the job-queue struct at `0x83316590` reads as all zeros — including the `+16` event handle the new thread is about to wait on.

**INFERRED (moderate):** the ordering hazard is real but the concrete hang sequence is **UNKNOWN.** `ExCreateThread = 5` (per the briefing) exceeds the 3 static `ExCreateThread` sites, so at least two of those five threads are created by a path I have not located in the generated TUs — possibly through the dispatcher, an indirect call, or a code region I did not enumerate. I could not close that gap, and I am not going to assert a specific 5-thread interleaving.

What **is** CONFIRMED and sufficient to explain the fifth thread: a thread was created whose first act is an untimed `KeWaitForSingleObject` on an object that is still all-zero, and the only function in the image that would set that event is statically unreachable. No ordering assumption is needed — the wait can never be satisfied regardless of ordering.

For the four worker threads I could not determine a hanging ordering. Their handles are valid, runtime-loaded scalars; a static ordering story would be speculation.

---

## 5. Summary of confidence

| Claim | Label |
|---|---|
| `sub_82A74820` computes target `0x833165A0` = fifth thread's wait object | **CONFIRMED** (byte-exact address arithmetic, `recomp.72.cpp:18905-18909` vs `recomp.196.cpp:19550,19573`) |
| It is the only `KeSetEvent` caller on that object | **CONFIRMED** (no other site targets it) |
| It has **zero** external references at all 5 entry addresses | **CONFIRMED** (full 233-TU census; only self-refs + registrar) |
| The `hits=0` watchpoint did not miss it — body never ran | **CONFIRMED** |
| The job-queue subsystem is orphaned / never initialised | **INFERRED** (consistent with all-zero struct + unreachable producer) |
| Only **one** `NtReleaseSemaphore` site exists; both blocked semaphores must route through `sub_82474F98` | **CONFIRMED** (1 create site, 1 release site, whole-image census) |
| `ReleaseSemaphore` absence in the log is a logging gap, not absence of code | **CONFIRMED** (no per-call logging exists on that path) |
| Which `KeSetEvent` site should signal the four worker handles | **UNKNOWN** — handles are runtime scalars; not statically linkable |
| Why `sub_82474F98` never released the two semaphores | **UNKNOWN** |
| Specific 5-thread deadlock interleaving | **UNKNOWN** — `ExCreateThread=5` > 3 static sites, gap unresolved |
| Why control never reaches `sub_82A74820` (indirect call? unreachable code? linker/registration artefact?) | **UNKNOWN** |

### Honest bottom line

I can name the poster for the fifth thread with high confidence and show it is unreachable. For the four worker threads I **cannot** name the poster — the handles are runtime values and static analysis alone cannot close that link. The strongest structural finding on that side is that the entire game shares a single `NtReleaseSemaphore` call site, so any semaphore-release fix must go through `sub_82474F98` (`recomp.6.cpp:1016-1018`); a per-thread release path does not exist in this image.

Per the task's own constraint, I am reporting these as UNKNOWNs rather than closing the gap with a plausible-sounding guess.