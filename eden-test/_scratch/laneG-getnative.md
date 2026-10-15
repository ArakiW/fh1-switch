# Lane G — `XObject::GetNativeObject(...)` argument-provenance census

Tree: `E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/rexglue` (authoritative; the
`.local/rexglue-sdk/` decoy tree was never read). Static only — nothing built or run.

## Question

Does any live caller of `XObject::GetNativeObject(...)` pass a **guest address**
instead of an already-translated **host** pointer?

## VERDICT — CONFIRMED NEGATIVE

**No. All 16 live call sites pass an already-translated host pointer. There is no
offending site.** This line of inquiry is closed: the missing-`TranslateVirtual`
inside `GetNativeObject` is a latent API hazard, but no caller actually exercises it.

## Load-bearing facts (each cited)

| Fact | Evidence |
|---|---|
| `GetNativeObject` does **not** translate; bare reinterpret | `src/system/xobject.cpp:671` `auto header = reinterpret_cast<X_DISPATCH_HEADER*>(native_ptr);` |
| Reads host memory unguarded | `xobject.cpp:679` (`header->type`), `:682` (`header->wait_list_flink`) |
| Asymmetry with `SetNativePointer` is real | `xobject.cpp:566` `TranslateVirtual<X_DISPATCH_HEADER*>(native_ptr)` |
| Only **one** implementation exists | `xobject.h:200` (decl), `xobject.cpp:656` (def) |
| Template overload adds no translation | `xobject.h:373-378` forwards straight to the non-template impl |
| `TranslateVirtual` returns a HOST address | `include/rex/system/xmemory.h:399-406` → `virtual_membase_ + guest_address` (+heap offset) |
| `ppc_ptr_t<T>` = `MappedPtr<T>`, converts to HOST ptr | `include/rex/types.h:420`, `:181` `operator T*() const { return host_ptr_; }` |
| `mapped_void` = `MappedPtr<void>`, converts to HOST ptr | `include/rex/types.h:408`, `:247` `operator void*() const { return host_ptr_; }` |

The `MappedPtr` pair is what makes the whole thing safe: the translation happened when
the wrapper was **constructed** (import boundary), and the implicit conversion hands
`GetNativeObject` the host half. Note the trap that does *not* fire anywhere:
`explicit operator u32()` (`types.h:195`, `:250`) yields the **guest** address — no
site casts to it.

## Census — 16 live sites, all host pointers

Loose census (`GetNativeObject`, all forms): **24 lines** total → 16 call sites +
1 definition (`xobject.cpp:656`) + 2 declarations (`xobject.h:200`, `:203`) +
1 template body (`xobject.h:377`) + 4 comment/trace strings (`xobject.cpp:595`, `:623`,
`:744`, `xobject.h:374`). Only two live source files contain call sites.

### `xboxkrnl_threading.cpp` — 13

| Line | Second argument | Provenance |
|---|---|---|
| 225, 339, 357, 370 | `mapped_void thread_ptr` | `types.h:247` → HOST |
| 1752 | `mapped_void kthread_ptr` | `types.h:247` → HOST |
| 504, 667, 699 | `ppc_ptr_t<X_KEVENT> event_ptr` | `types.h:181` → HOST |
| 830 | `ppc_ptr_t<X_KSEMAPHORE> semaphore_ptr` | `types.h:181` → HOST |
| 596 | raw `X_KEVENT*` (param of `xeKeSetEvent`) | callers traced below → HOST |
| 840 | raw `X_KSEMAPHORE*` (param of `xeKeReleaseSemaphore`) | callers traced below → HOST |
| 1093 | raw `void*` (param of `xeKeWaitForSingleObject`) | callers traced below → HOST |
| **1210** | `REX_KERNEL_MEMORY()->TranslateVirtual(objects_ptr[n])` | **explicit translate — CONFIRMED** |

### `xboxkrnl_ob.cpp` — 3

| Line | Second argument | Provenance |
|---|---|---|
| 60 | `mapped_void object_ptr` | `types.h:247` → HOST |
| **164-165** | `REX_KERNEL_MEMORY()->TranslateVirtual(native_ptr)` | **explicit translate — CONFIRMED** |
| **192-193** | `REX_KERNEL_MEMORY()->TranslateVirtual(native_ptr)` | **explicit translate — CONFIRMED** |

Both prior-lane "safe" claims are independently **confirmed**: `xboxkrnl_threading.cpp:1210`
(and `:1209`) and `xboxkrnl_ob.cpp:164-165` / `:192-193` really do translate inline.
At ob.cpp:157 and :173 the parameter is a raw guest `u32` (`native_ptr`) — the exact
shape that would be an offender — and it is translated before use.

### Struct-field sites (brief item 4) — the highest-risk shape, all clear

- `threading.cpp:1209` — `objects_ptr[n]` is a guest array of dispatch-header pointers
  read out of guest memory. **This is the one genuine smuggle risk, and it is translated.**
- `threading.cpp:1565-1568` — `&lock_ptr->writer_event` / `&lock_ptr->reader_semaphore`,
  where `lock_ptr` is `ppc_ptr_t<X_ERWLOCK>` (`threading.cpp:1559`), so `operator->`
  (`types.h:183`) yields the host mapping and `&` gives a **host** address. The
  accompanying wrappers at 1565/1567 build `ppc_ptr_t` from `(&member, guest_address())`
  — host first, guest address tracked alongside. Consistent.
- `xboxkrnl_rtl.cpp:653` — `xeKeSetEvent(reinterpret_cast<X_KEVENT*>(cs.host_address()), 1, 0)`:
  explicitly the host pointer. **HOST.**

### Raw-pointer wrapper callers (cross-TU, all host)

`xeKeSetEvent` callers: `threading.cpp:661` (`ppc_ptr_t`→host), `:1672`
(`&lock_ptr->writer_event`→host), `xboxkrnl_rtl.cpp:653` (`cs.host_address()`→host).
`xeKeReleaseSemaphore`: `threading.cpp:857` (`ppc_ptr_t`), `:1659` (`&lock_ptr->…`).
`xeKeWaitForSingleObject`: `threading.cpp:1132` (`mapped_void`, from
`KeWaitForSingleObject_entry` sig at `:1110`), `:1587`, `:1620` (`&lock_ptr->…`).
Declared `threading.h:29,31`; **no other caller anywhere in the tree.**

## Positive controls (a zero is never trusted unproven)

1. **`SetNativePointer` = 3 hits** (`xobject.cpp:545,560`, `xobject.h:216`) on the same
   10,555-file census that returned `GetNativeObject` = 24. Tool proven live.
   *(`TranslateVirtual` = 220, `RtlLeaveCriticalSection_entry` = 2 as further controls.)*
2. **Generated recomp layer searched separately and is a real negative.** Those
   233 files (~271 MB, `E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/`)
   live **outside** the rexglue tree, so the rexglue-only scan would have missed them.
   Controls: `DEFINE_REX_FUNC` = **76,502**, `REX_LOAD_U32` = **491,008** (files read).
   Target `GetNativeObject` = **0**; also 0 for `SetNativePointer`, `CreateNative`,
   `TranslateVirtual`, `XObject::`, `kXObjSignature`, `X_DISPATCH_HEADER`. They are
   recompiled guest functions and never call kernel object APIs. **CONFIRMED ZERO.**
3. First census attempt reported a *bogus* zero for the positive control — I had passed
   `A|B` with `-SimpleMatch`, which searches the literal string `A|B`. Caught and re-run;
   the corrected control is the 3-hit run above.

## Scope notes / caveats (do not change the verdict)

- **Latent hazard, not a live bug.** `GetNativeObject` accepts `void*` and does zero
  validation of its provenance, and `assert_not_null` (`xobject.cpp:658`) is the only
  check. Any future caller passing a guest address reproduces the predicted
  "always create new" pathology silently. A defensive `assert` on the mapping would
  convert a silent corruption into a clean assert — optional hardening, out of scope here.
- **Stale comment, not a defect.** `threading.cpp:605` points at
  `xboxkrnl_rtl.cpp:634` for the critical-section `xeKeSetEvent` call; the real call is
  at `xboxkrnl_rtl.cpp:653` (`:634` is now an unrelated owner check).
- **On this run's symptom (INFERRED, out of scope).** The reported `0x21E0B3BFxx` band is
  ~40 bits wide, so it cannot be a 32-bit guest address (guest space tops out at
  `0x9FFFFFFF`) — it is a *host* address. Since every site above correctly passes host
  pointers, this lane does **not** explain that band; the guest is holding host pointers,
  which these APIs legitimately produce. Do not treat this report as closing the
  `0x21E0B3BFxx` investigation.
