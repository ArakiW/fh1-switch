# Lane H — GPU / deko3d / NVDRV host-pointer hunt

**Scope:** find any place where a host address is written into guest-visible memory via the GPU path.
**Run:** `eden-test/runs/fnwatch-20261007-150118/`
**Verdict:** the GPU path is a clean negative (b). A stronger reframing of the observation is offered at the end.

## Method note (positive controls)

`grep` was pointed at explicit paths under
`.local/pinyon-shift/.local/rexglue/` only, never at the stale decoy `.local/rexglue-sdk/`.
Every zero below is backed by a control:

| Search | Scope | Control | Result |
|---|---|---|---|
| `TranslateVirtual` | `src/` | — | **248 hits / 39 files** |
| `TranslateVirtual` | `src/graphics/` | same control | 0 |
| `ppc_ptr_t\|MappedPtr\|mapped_u32\|mapped_void\|mapped_ptr` | `src/graphics/` | — | 0 |
| `shared_memory\|memory_` | `src/graphics/shared_memory.cpp` | — | **40 hits** (file is read) |
| `TranslateVirtual\|store_and_swap\|memcpy\|Fill` | `src/system/mmio_handler.cpp` | — | 0 |
| `MMIO\|RegisterRange\|CheckStore` | `src/system/mmio_handler.cpp` | — | **20+ hits** (file is read) |

All hex math below was done in Python, not PowerShell (values exceed Int32).

---

## 1. CONFIRMED (b) — the deko3d backend never hands a host pointer to the guest

`SetupGuestGpu` is the *only* hook where a backend registers guest GPU services, and ours is a
complete no-op:

- `projects/m3-deko3d-backend-skeleton/source/deko3d_graphics_system.cpp:80-89`
  ```cpp
  rex::X_STATUS SwitchGraphicsSystem::SetupGuestGpu(
      rex::runtime::FunctionDispatcher* function_dispatcher,
      rex::system::KernelState* kernel_state) {
    if (!initialised_) { if (!Initialize(/*headless=*/true)) return kStatusUnsuccessful; }
    (void)function_dispatcher;
    (void)kernel_state;
    return kStatusSuccess;
  }
  ```
  Both parameters are explicitly discarded. No `dk*` handle, no host buffer, nothing.

- `deko3d_graphics_system.h:52-61` — `SwitchGraphicsSystem` overrides **only**
  `SetupPresentation`, `SetupGuestGpu`, `has_presentation`, `Shutdown`. It does **not** override
  `SetInterruptCallback`, `InitializeRingBuffer`, or `EnableReadPointerWriteBack`.

- `include/rex/system/interfaces/graphics.h:61-72` — those three are no-op defaults
  (`(void)ptr; (void)size_log2;`). **So brief item 4 (host ring-buffer address surfaced to the guest)
  is answered: it never happens on this build — the ring buffer is never set up at all.**

- The `Vd*` exports that would feed those callbacks are not even linked:
  `src/kernel/xboxkrnl/xboxkrnl_video.cpp:328-338` (`VdInitializeRingBuffer_entry`) and `:349`
  (`VdEnableRingBufferRPtrWriteBack_entry`) correctly pass `ptr.guest_address()`, but the object
  `kernel_xboxkrnl_xboxkrnl_video.o` is **excluded from the archive** by
  `.local/pinyon-shift/.local/generated/ladder/link-trace.sh:119`.

### The `dk*` handles never leave the host

- `deko3d_init.h:47-60` — `BackendResources` embeds the handles **by value** in a host-global
  `g_storage` (`DkDevice`, `DkMemBlock`, `DkCmdBuf`, `DkQueue`, …). Nothing exports them.
- `deko3d_init.cpp:394-398` (`CopyIntoCode`) — the only `memcpy` into deko3d memory:
  ```cpp
  std::memcpy(reinterpret_cast<uint8_t*>(
                  dkMemBlockGetCpuAddr(g_storage.codeMemBlock)) + offset, src, size);
  ```
  `dkMemBlockGetCpuAddr()` is the **destination**, and the payload is shader code. **Brief item 3
  (a `dkMemBlock` backing pointer stored into a guest-visible struct) is answered: no.** That
  address is never *stored as a value* anywhere — only used to write bytes into GPU memory.
- `deko3d_init.cpp:152-283` — every handle is only printed (`%p`) into the trace log.

### NVDRV

- `fh1_nv_errnotify_wrap.cpp:101` — `*notif = NvNotification{};` zeroes a **host stack buffer** in
  libdeko3d's `checkError()` frame (disassembly quoted at lines 16-30). No guest memory.
- Moreover this run is headless: `fh1_deko3d.log:36` —
  `step7 dkQueueCreate SKIPPED (headless: ...)`. There is no fault-poll thread, so **this wrapper
  never executes in this run.**

---

## 2. CONFIRMED (b) — the Xenos `src/graphics` command processor is not in the shipped binary

This was the strongest available lever, and it is closed:

- `link-trace.sh:52` excludes `graphics_plugin_main.o` (the Xenos plugin factory).
- The only `GraphicsSystem` / `CommandProcessor` factories in the whole tree are
  `src/graphics/d3d12/graphics_system.cpp:47` and `src/graphics/vulkan/graphics_system.cpp:31`,
  both gated behind `REX_HAS_D3D12` / `REX_HAS_VULKAN` (`plugin_main.cpp:17-22, 41-49`) and not
  compiled for Switch. Under static-archive semantics they are never pulled in.
- Corroborating: `out/fh1-trace/` contains **no `graphics_*.o`** at all.

Independent of linkage, that code is clean. Where it *does* write to guest memory it writes
guest-derived values through `TranslatePhysical` — never a host pointer:

- `src/graphics/command_processor.cpp:1098, 1112, 1173, 1218` — `memory::store(memory_->TranslatePhysical(addr), reg_val)`,
  where `reg_val` came from guest MMIO.
- `src/graphics/command_processor.cpp:247-249` — the read-pointer write-back stores `read_ptr_index_`,
  a guest-visible **index**, not a pointer.
- `src/graphics/command_processor.cpp:369-370` — stores `value` from a guest register into guest scratch.
- `src/system/mmio_handler.cpp` — zero `TranslateVirtual`/`store_and_swap`/`memcpy`; MMIO goes
  through `REX_MM_LOAD/STORE` → `CheckLoad`/`CheckStore` (lines 51-52, 105-124), which return
  values rather than storing pointers.

---

## 3. The reframing — this is almost certainly NOT "a host pointer stored in guest RAM"

Two independent reasons, both arithmetic:

**(a) The faulting instruction cannot be guest code.**
```
0x21E0B3BFE0 = 135.5 GB, 38 bits   0x2122850D20 = 132.5 GB, 38 bits
both >= 2^32  ->  fits_u32 = False for every address and every stored value
guest RAM max = 0x9FFFFFFF
```
A 32-bit PowerPC guest **cannot hold either the faulting address or the written value in a
register**. Guest RAM tops out at `0x9FFFFFFF`. Therefore the store to `0x21E0B3BFE0` of
`0x2122850D20` is issued by **host** code, and Eden's fault logger is logging host CPU accesses.

**(b) The field range is a host struct, and it sits in our own allocator band.**
```
fault span   0x21E0B3BFE0 .. 0x21E0B3C028 = 73 bytes = 10 x 8-byte slots
deko3d band  0x21084036F0 .. 0x2108432FA0 (device, fbMemBlock, codeMemBlock, cmdbuf) = 132.1 GB
delta        0x21E0B3BFE0 - 0x21084036F0 = 3.4 GB   -> same allocator, 3.4 GB later
```
`fh1_deko3d.log:1-2` confirms these handles are **ours**, not Eden's:
`DEKO3D rex_gpu_create entered` / `rex_gpu_create -> CreateGraphicsSystem`. So the brief's
premise — that the guest could have been handed deko3d host objects — is sound about the
*addresses*, but the addresses were never *given* to the guest (see §1).

The 73-byte run of 8-byte slots being repeatedly filled with host pointers, plus NULL reads at
`0x8 / 0x10 / 0x20` every ~150 ms, is the signature of a **host-side periodic walk** over a host
object — not of a leaked pointer field in guest RAM.

**(c) `fh1_hostptr_scan.log` does not localize a writer.** It reads guest RAM as 64-bit BE words
and counts anything `>= 2^32` (`fh1_hostptr_scan.cpp:414-423`). The `host=` peaks (595, 347, 345)
occur on pages with `hits=8192` — i.e. *all 1024 words on the page* have a nonzero high half. That
is a page of ordinary 64-bit data, not 595 leaked pointers. Its `LEAK` lines are `is_suspicious`
hits (truncated-guest-address shaped), which the probe's own source calls "a different bug"
(`fh1_hostptr_scan.cpp:255-271`). The probe cannot currently separate the two cases.

---

## Claim ledger

| # | Claim | Status |
|---|---|---|
| a | deko3d/deko3d-bridge writes a host pointer to guest memory | **does not participate** |
| b | Xenos `src/graphics` writes a host pointer to guest memory | **does not participate** (not linked) |
| c | NVDRV wrapper leaks a host pointer | **does not participate** (host stack; never runs headless) |
| d | GPU path as a whole is the missing link | **UNKNOWN — evidence argues against it** |
| e | The faulting store is issued by host, not guest, code | **CONFIRMED** (38-bit addresses) |
| f | `BackendResources`/`g_storage` is the walked struct | **UNKNOWN — pure speculation, no evidence** |

I did **not** reach claim (c) as the missing link, so I am not asserting it.

## Incidental defect found (not a leak, but real)

`deko3d_init.cpp:418-421`:
```cpp
void SubmitAndPresent(void* cmd_list) {
  if (!g_storage.initialised || g_storage.headless || !cmd_list) return;
  uintptr_t slot = reinterpret_cast<uintptr_t>(cmd_list);
  if (slot >= kFbNum) return;
```
`cmd_list` is a **pointer** cast to an integer and range-checked against `kFbNum == 2`. Any real
pointer is `>= 2`, so this always returns early and never presents. Should be an index passed
alongside the handle. Currently masked because this build is headless anyway.

## What would settle the remaining question

The decisive evidence is **not** in our tree — it is the identity of the host code issuing the
store. Cheapest next steps, in order of cost:

1. **Read the fault frames in `eden_log.RUN.txt` for `21E0B3BF`.** The PC of each fault is a host
   PC. If it resolves inside our NRO, `addr2line` against `fh1-switch.elf` names the function
   outright. This is one command and would close the hunt.
2. **Dump the 73 bytes at `0x21E0B3BFxx` and identify the struct.** If slots 0..9 hold
   `dk*` handles, `BackendResources` is implicated; if they hold something else, the GPU lane is
   definitively closed. A probe reading host memory needs no rebuild if it can be attached to the
   existing heartbeat (the same hook `fh1_hostptr_scan` already uses).
3. **Identify the ~150 ms periodic host thread.** The cadence is the strongest single lead: the
   NULL-offset-`0x8/0x10/0x20` reads imply a loop that walks a list whose head is NULL, and it is
   not the deko3d fault poll (skipped, §1). Timer/`xtimer`/waiter candidates in
   `src/system/xtimer.cpp` and `src/core/timer_queue.cpp` are where a 150 ms host loop would live.

Note that items 1-3 are all **outside the GPU lane**; I am handing them on rather than taking them.
