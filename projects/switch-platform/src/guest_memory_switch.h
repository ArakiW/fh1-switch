// SPDX-License-Identifier: BSD-3-Clause
// guest_memory_switch.h -- Horizon OS multi-view guest memory manager for FH1-Switch.
//
// Implements the backing architecture behind rex::memory::* on Nintendo Switch:
//   - Reserves a contiguous 4+ GiB guest virtual window via virtmemFindAslr(..., 2 MiB)
//     (requires Title Takeover / Application mode; Applet mode has no room).
//   - Tracks registered guest views (e.g. virtual 0x0 and physical mirror views
//     0xA0000000 / 0xC0000000 / 0xE0000000 / 0x100000000) mapped over a shared
//     file-offset space.
//   - Commits 4 KiB-aligned backing chunks on demand and maps them into guest views
//     using svcMapProcessMemory (SVC 0x74) with envGetOwnProcessHandle(), which
//     supports true simultaneous multi-view aliasing (unlike svcMapMemory / SVC 0x04).
//   - Supports lazy fault-in (RexGmFaultIn) when guest code accesses a committed
//     chunk through a mirror view that has not yet been mapped, and write-watch /
//     protection changes via svcSetProcessMemoryPermission (SVC 0x73).

#pragma once

#include <cstddef>
#include <cstdint>

#include <rex/memory/utils.h>

namespace fh1::switch_mem {

enum class PermMode : uint32_t {
  kUnknown = 0,
  kSvc73Supported = 1,
  kUnmapFallback = 2,
};

struct GuestMemoryStats {
  uint64_t window_base = 0;
  uint64_t window_size = 0;
  uint64_t committed_bytes = 0;
  uint64_t mapped_bytes = 0;
  uint32_t backing_chunks = 0;
  uint32_t registered_views = 0;
  uint32_t last_svc_error = 0;
  PermMode perm_mode = PermMode::kUnknown;
  uint32_t code_alias_slabs = 0;
  uint32_t mapped_spans = 0;
};

// Returns a real KProcess handle for this process suitable for SVC 0x73-0x78
// (svcMapProcessMemory / svcMapProcessCodeMemory / svcSetProcessMemoryPermission).
// Under Title Takeover (hbmenu NRO), returns envGetOwnProcessHandle().
// Under standalone installed NSP (envGetOwnProcessHandle() == 0), acquires a
// real handle once via the nx-hbloader loopback session IPC trick
// (svcCreateSession + CUR_PROCESS_HANDLE copy handle) BEFORE smInitialize()
// consumes the single Application LimitableResource_SessionCountMax (1/1) slot,
// and caches it. Returns 0 (INVALID_HANDLE) if unavailable (e.g. Applet mode).
uint32_t AcquireOwnProcessHandle();

// Diagnostics snapshot of the pre-SM __wrap___appInit loopback probe.
struct EarlyOwnProcProbe {
  bool ran = false;
  bool from_env = false;
  uint32_t handle = 0;
  uint32_t create_rc = 0;
  uint32_t thread_rc = 0;
  uint32_t send_rc = 0;
  uint32_t recv_rc = 0;
};
EarlyOwnProcProbe GetEarlyOwnProcProbe();

extern "C" void fh1_acquire_own_process_handle_early();

// Reserve (or return existing) contiguous guest virtual window in ASLR space.
// Returns nullptr if reservation fails (e.g. Applet mode).
void* ReserveGuestWindow(size_t window_size);
void ReleaseGuestWindow();

void* GuestWindowBase();
size_t GuestWindowSize();
bool IsInGuestWindow(const void* addr, size_t length = 1);

// Register / unregister a guest view mapping [view_base, view_base + length)
// to [file_offset, file_offset + length) in the shared backing space.
bool RegisterGuestView(void* view_base, size_t length, size_t file_offset);
bool UnregisterGuestView(void* view_base, size_t length);

// Commit / decommit / protect ranges inside a registered guest view.
void* CommitGuestRange(void* base_address, size_t length,
                       rex::memory::PageAccess access);
bool DecommitGuestRange(void* base_address, size_t length);
bool ProtectGuestRange(void* base_address, size_t length,
                       rex::memory::PageAccess access,
                       rex::memory::PageAccess* out_old_access);

// Called from exception_handler_switch.cpp on a Data Abort inside the guest
// window. If `fault_address` belongs to a registered view whose backing offset
// is already committed, maps that chunk into the faulting view on demand and
// returns true so the faulting instruction can be retried cleanly.
bool RexGmFaultIn(uint64_t fault_address);

// Emulator QA opt-in (default false): eagerly alias committed chunks into all
// overlapping registered views (e.g. 0xA0000000 / 0xC0000000 / 0xE0000000 /
// 0x100000000) for emulators that do not dispatch Horizon Data Abort handlers.
void SetEagerMirrorMapping(bool enable);

GuestMemoryStats GetStats();

}  // namespace fh1::switch_mem
