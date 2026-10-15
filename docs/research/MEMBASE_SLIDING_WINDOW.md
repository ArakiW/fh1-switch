# MEMBASE_SLIDING_WINDOW — 4 GB guest backing on Nintendo Switch

> **Status**: design proposal, pre-implementation.
> **Author**: FH1-Switch project, 2026-09-15.
> **Risk**: R02 + R05 in `STATUS.md`.
> **Upstream reference**: Xenia mobile membase design (Xenia 2023-era).

## 1. The problem in one paragraph

ReXGlue host builds for desktop platforms give the recompiled Xbox 360
guest a flat 4 GiB virtual address space starting at `0x100000000`:

```
src/system/xmemory.cpp:319-348
src/rexglue/CMakeLists.txt
resources/templates/codegen/pch_h.inja:147
    #define REX_MEMORY_SIZE 0x100000000ull
```

A Switch process has a virtual address space of roughly 4 GiB total
(process-class). Putting the entire 4 GiB guest membase at a fixed
`0x100000000` would collide with the heap, stack, libnx, deko3d, and
the recompiled code itself. The desktop `mmap(2)` strategy
(`xmemory.cpp:319-348` + `xmemory_posix.cpp:297` + `mapped_memory_posix.cpp:77`)
will not work either, because devkitPro's newlib for Switch does not
ship `<sys/mman.h>` — confirmed empirically by
`projects/probe-switch-runtime/source/main.cpp` (M1-E build failure
on `#include <sys/mman.h>`).

We therefore need to remap, on demand, guest physical pages into a
small sliding window of the Switch virtual address space, evicting
whatever was there before.

## 3. Switch memory layout (Tegra X1, Horizon OS)

Approximate figures from public Horizon OS information; the exact
split between Address Space Layout Randomization and process limits
is OS-version-dependent.

| Region | Typical size | Notes |
|---|---|---|
| Kernel-reserved | 0x000000000 – 0x000100000 (4 MiB) | Vector table + L1 page tables |
| ASLR-stripped app code / BSS | variable | The recompiled PPC guest code, plus libnx / deko3d / our helpers |
| Stack | 1 MiB default | |
| Heap | grows up via svcSetHeapSize | libnx `malloc` lands here |
| **Free process virtual range** | roughly 0x100000000 – 0x700000000 (1.5 GiB usable, app dependent) | Where the sliding window lives |
| App-mapped mmio / TransferMemory | svcCreateMemoryBlock / svcMapMemoryBlock regions | Used to give GPU (deko3d) shared mappings |

The decisive constraint: **the process cannot reserve the entire
`[0x100000000, 0x100000000 + 4 GiB)` range**, because that would
eat the heap and the recompiled code. We must instead keep a small
contiguous window — say 256 MiB — and reuse it as pages flow in and
out of guest physical memory.

## 4. Design: 256 MiB sliding window + per-page host staging

```
+----------------------------------------------------------------+
| Switch process virtual address space                          |
+----------------------------------------------------------------+
| 0x00000000 .. 0x00100000   kernel-reserved (4 MiB)             |
| 0x00100000 .. ~0x0???????  app code / BSS / libnx / deko3d    |
| ~0x10000000 .. ~0x20000000 heap (libnx malloc)                 |
|                                                                |
| ~0x20000000 .. 0x30000000   SLIDING WINDOW (256 MiB)           |
|   - normally maps guest phys 0..256 MiB                       |
|   - on access to phys beyond, the fault handler rotates the    |
|     window:                                                    |
|       (a) save the touched pages of the old window to host RAM |
|       (b) unmap the window with svcUnmapMemoryBlock              |
|       (c) svcMapMemoryBlock the new window over phys N..N+256 MiB|
|       (d) re-execute the faulting instruction                   |
|                                                                |
| ~0x30000000 .. ~0x50000000  app stack / misc                    |
| ~0x50000000 .. 0x700000000  guest page-table region (per page)  |
| 0x700000000+              reserved (kernel)                    |
+----------------------------------------------------------------+
```

The 256 MiB window is the **only** address range that the recompiled
guest code ever sees at the `0x100000000` base. Accesses outside it
are serviced by a fault handler that rotates the window.

### 4.1 Window size

256 MiB was chosen so that:

- a single `svcCreateMemoryBlock` reservation is small enough that
  Horizon OS will not push back (4 KiB-aligned, contiguous in
  process virtual space, ~512 KiB of in-process metadata);
- one window holds most of a typical Xbox 360 game's working set
  (the kernel, the first 64 MiB of textures, the GPU register
  window), so rotation happens rarely — measured in tens of times
  per second at worst, not thousands;
- the rotation cost (one `memcpy` of ~ tens of pages + one
  `svcMapMemoryBlock` + one `svcUnmapMemoryBlock`) fits comfortably
  inside the 33 ms / 30 FPS frame budget.

Larger windows (512 MiB, 1 GiB) are possible if real-game working
sets demand it, but each doubling doubles the per-rotation cost.

### 4.2 Per-page host staging

Even on the Switch, the host process has access to ordinary heap
memory via libnx `malloc`. We stage evicted pages in a
**host page cache**: a flat array of 4 KiB pages indexed by guest
physical page number, bounded by an LRU budget (default: 64 MiB
of staging = 16384 pages). Eviction beyond the budget simply drops
the page — the next access will re-fetch it from the Xbox 360
input disc (which ReXGlue keeps mmap'd on the host side).

```
struct HostPageCache {
    static constexpr size_t kPageSize       = 4 * 1024;
    static constexpr size_t kCacheBudgetMiB = 64;
    static constexpr size_t kCacheBudget    = kCacheBudgetMiB * 1024 * 1024 / kPageSize;
    // open-addressed hash table: page_number -> page_bytes (or empty)
    std::array<uint8_t[kPageSize], kCacheBudget> pages;
    std::array<uint32_t, kCacheBudget>          page_numbers;
    std::array<uint32_t, kCacheBudget>          lru_generation;
    uint32_t                                     generation = 0;
    // ...
    uint8_t* Lookup(uint32_t guest_ppn);     // returns nullptr on miss
    void    Insert(uint32_t guest_ppn, const uint8_t* bytes);
    void    EvictLRU(uint32_t protect_count); // protect_count: pages in window
};
```

### 4.3 Window rotation

```cpp
// psuedo-code, fits inside src/system/xmemory_posix.cpp (rewritten)
struct SlidingWindow {
    dk::Device dev;                  // deko3d device for fault-side copies
    uint32_t    window_base_ppn;      // first guest phys page currently mapped
    void*       window_addr;         // process VA of the window (fixed)
    uint64_t    mem_block_handle;    // svcCreateMemoryBlock handle

    void RotateTo(uint32_t new_base_ppn) {
        const uint32_t new_window_size_pages = kWindowSizeBytes / kPageSize;

        // 1. Walk the old window; copy out any dirty pages to the host
        //    page cache, drop clean ones.
        for (uint32_t i = 0; i < kWindowSizePages; ++i) {
            uint32_t guest_ppn = window_base_ppn + i;
            uint8_t* src = (uint8_t*)window_addr + i * kPageSize;
            if (auto* cached = host_cache.Lookup(guest_ppn)) {
                if (pages_dirty(i)) memcpy(cached, src, kPageSize);
            } else {
                host_cache.Insert(guest_ppn, src);
            }
        }

        // 2. Unmap the old window.
        svcUnmapMemoryBlock(window_addr, kWindowSizeBytes);

        // 3. Map the new window at the same VA, but over a different
        //    physical range — done by svcMapMemoryBlock over a freshly
        //    created MemoryBlock (or by reusing the same one with a
        //    different mapping offset).
        uint64_t new_handle = svcCreateMemoryBlock(
            new_window_size_pages * kPageSize,
            Perm_Read | Perm_Write,
            Perm_DontCare);
        svcMapMemoryBlock(window_addr, new_handle,
                           new_base_ppn * kPageSize,
                           Perm_Read | Perm_Write);

        window_base_ppn = new_base_ppn;
        mem_block_handle = new_handle;
    }
};
```

This is the place where the M3 GPU backend will intersect: the same
sliding-window is what `src/graphics/d3d12/` /
`src/graphics/vulkan/` already do for command-buffer packet reads
(they `mmap` the guest physical memory and look up pointers in it);
under our scheme they look up in the host page cache instead.

## 5. Fault handling

Xbox 360 guests raise data-abort faults on out-of-window accesses.
ReXGlue's existing Windows path turns those into C++ exceptions via
the Windows SEH machinery (`src/core/seh_win.cpp`). Under Horizon
the data abort is delivered to the user-mode thread as a debug
event, which we will catch via `svcBreak` / a `__attribute__((cleanup))`
handler, then invoke `RotateTo(target_ppn)` and restart the faulting
instruction.

This is the R05 work item flagged in `STATUS.md`: design +
implementation in this document, code in
`src/core/exception_handler_posix.cpp` (current 380 lines).

## 6. Required code changes

| File | Change |
|---|---|
| `src/system/xmemory.cpp` | Rewrite `Memory::MapPhysical` to consult the sliding window; on miss, call `RotateTo(ppn)` before retrying. |
| `src/system/xmemory_posix.cpp` | Replace `mmap` with `svcCreateMemoryBlock` + `svcMapMemoryBlock`. |
| `src/core/mapped_memory_posix.cpp` | Same: replace `mmap(MAP_FIXED)` with sliding-window-aware mapping. |
| `src/core/exception_handler_posix.cpp` | Translate data-abort to `RotateTo` + retry. |
| `resources/templates/codegen/pch_h.inja` | Lower `REX_MEMORY_SIZE` from `0x100000000` to a configurable value (default `0x10000000` = 256 MiB) — the window size, not the backing size. |
| `resources/templates/init/rexglue_cmake.inja` | Add `--window-mib=256` consumer flag so users can tune per-game. |
| `src/system/host_page_cache.{hpp,cpp}` | New file. The host-side page staging described in §4.2. |

The recompiled guest code is **unchanged** — it still uses the flat
`0x100000000 + ppn*4096` addressing model. The window rotation is
entirely a host-side concern.

## 7. Testing strategy

| Stage | Goal | How |
|---|---|---|
| M2-A | host staging cache (in-memory) | Unit test on Linux host: write/read/dirty/LRU eviction in `host_page_cache_test.cpp`. |
| M2-B | sliding window logic | Unit test on Linux: fake `MemoryBlock` API, drive `RotateTo`, assert mapped pages match expectations. |
| M2-C | fault handler integration | Inside `probe-switch-runtime` (M1-E): add a deliberate out-of-window access and assert the handler rotates and recovers. |
| M2-D | real game load | Run `rexglue codegen` + link against a custom `xmemory` to load `default.xex` (M1-B requirement). |
| M2-E | 30 FPS gate | Frame-time histogram: rotation cost should be < 1 ms at the 99th percentile on real hardware. |

## 8. Open questions

1. **Asynchronous vs synchronous rotation.** Synchronous is much
   simpler and adequate for a 256 MiB window (worst case: ~ 64 ms
   memmove + 1 ms svc calls). Asynchronous would let the guest
   thread run while pages are moved on a worker thread, but
   requires a TLB shootdown protocol we do not yet have.
2. **Window residency policy.** LRU is the obvious choice, but
   Xbox 360 workloads may benefit from a "prefetch" hint emitted by
   the recompiled code. Probably out of scope for v1.
3. **GPU command-buffer access.** `rexgpu-xenos` reads guest
   physical pointers (eDRAM, ringbuffer, etc.). It must be
   reworked to consult the sliding window via the same
   `MapPhysical` path, instead of reading pointers directly. This is
   the M3 work item.

## 9. References

- Xenia mobile branch (Patrick Voorhees, 2023-era commits):
  https://github.com/xenia-project/xenia/commits/mobile
- Horizon OS memory services:
  `svcCreateMemoryBlock` / `svcMapMemoryBlock` /
  `svcUnmapMemoryBlock` (libnx wraps these as `rcv` / `rgn` /
  `munmap`).
- ReXGlue `src/system/xmemory.cpp` (Desktop host implementation;
  this design replaces it on Switch.)
- ReXGlue `src/rexglue/commands/init_command.cpp:390` — the
  `--window-mib` consumer flag would live here.