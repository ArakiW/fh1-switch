// SPDX-License-Identifier: BSD-3-Clause
// memory_switch.cpp -- Switch (Horizon OS) implementation of rex::memory::*.

#include <rex/memory/utils.h>

#include <switch.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

#include "guest_memory_switch.h"

namespace rex::memory {

namespace {

constexpr size_t kSwitchPageSize = 0x1000;

PageAccess FromHorizonPerm(u32 perm) {
  const bool r = (perm & Perm_R) != 0;
  const bool w = (perm & Perm_W) != 0;
  const bool x = (perm & Perm_X) != 0;
  if (x && w) return PageAccess::kExecuteReadWrite;
  if (x && r) return PageAccess::kExecuteReadOnly;
  if (r && w) return PageAccess::kReadWrite;
  if (r) return PageAccess::kReadOnly;
  return PageAccess::kNoAccess;
}

}  // namespace

size_t page_size() { return kSwitchPageSize; }

size_t allocation_granularity() { return kSwitchPageSize; }

bool IsWritableExecutableMemorySupported() { return false; }

void* AllocFixed(void* base_address, size_t length,
                 AllocationType allocation_type, PageAccess access) {
  if (length == 0) return nullptr;
  const size_t aligned = (length + kSwitchPageSize - 1) & ~(kSwitchPageSize - 1);

  if (base_address == nullptr) {
    // Unfixed reserve of the guest window or ordinary heap allocation.
    if (allocation_type == AllocationType::kReserve && aligned >= 0x40000000ULL) {
      return fh1::switch_mem::ReserveGuestWindow(aligned);
    }
    void* p = std::aligned_alloc(kSwitchPageSize, aligned);
    if (p) std::memset(p, 0, aligned);
    return p;
  }

  if (!fh1::switch_mem::IsInGuestWindow(base_address, aligned)) {
    // Horizon does not allow fixing arbitrary addresses outside the reserved window.
    return nullptr;
  }

  if (allocation_type == AllocationType::kReserve) {
    return base_address;
  }

  return fh1::switch_mem::CommitGuestRange(base_address, aligned, access);
}

bool DeallocFixed(void* base_address, size_t length,
                  DeallocationType deallocation_type) {
  if (!base_address) return false;
  if (fh1::switch_mem::IsInGuestWindow(base_address, 1)) {
    if (deallocation_type == DeallocationType::kRelease &&
        base_address == fh1::switch_mem::GuestWindowBase()) {
      fh1::switch_mem::ReleaseGuestWindow();
      return true;
    }
    if (length == 0) return true;
    return fh1::switch_mem::DecommitGuestRange(base_address, length);
  }
  if (deallocation_type == DeallocationType::kRelease) {
    std::free(base_address);
    return true;
  }
  return true;
}

bool Protect(void* base_address, size_t length, PageAccess access,
             PageAccess* out_old_access) {
  if (!base_address || length == 0) return false;
  if (!fh1::switch_mem::IsInGuestWindow(base_address, length)) {
    return false;
  }
  return fh1::switch_mem::ProtectGuestRange(base_address, length, access,
                                            out_old_access);
}

bool QueryProtect(void* base_address, size_t& length, PageAccess& access_out) {
  MemoryInfo info{};
  u32 page_info = 0;
  Result rc = svcQueryMemory(&info, &page_info,
                             reinterpret_cast<u64>(base_address));
  if (R_FAILED(rc)) {
    length = 0;
    access_out = PageAccess::kNoAccess;
    return false;
  }
  const u64 addr = reinterpret_cast<u64>(base_address);
  length = static_cast<size_t>((info.addr + info.size) - addr);
  access_out = FromHorizonPerm(info.perm);
  return true;
}

bool IsHostReadable(const void* address) {
  if (!address) return false;
  MemoryInfo info{};
  u32 page_info = 0;
  Result rc = svcQueryMemory(&info, &page_info, reinterpret_cast<u64>(address));
  if (R_FAILED(rc)) return false;
  return (info.type != MemType_Unmapped) && ((info.perm & Perm_R) != 0);
}

FileMappingHandle CreateFileMappingHandle(const std::filesystem::path& /*path*/,
                                          size_t length, PageAccess /*access*/,
                                          bool /*commit*/) {
  // On Switch, a guest file mapping reserves the contiguous guest window if
  // not already reserved and returns a non-negative token.
  if (fh1::switch_mem::GuestWindowBase() == nullptr) {
    // Reserve at least 4.5 GiB (virtual 4 GiB + 512 MiB physical mirror).
    const size_t win_sz = (length > 0x120000000ULL) ? length : 0x120000000ULL;
    if (!fh1::switch_mem::ReserveGuestWindow(win_sz)) {
      return kFileMappingHandleInvalid;
    }
  }
  return 1;
}

void CloseFileMappingHandle(FileMappingHandle handle,
                            const std::filesystem::path& /*path*/) {
  if (handle != kFileMappingHandleInvalid) {
    fh1::switch_mem::ReleaseGuestWindow();
  }
}

void* MapFileView(FileMappingHandle handle, void* base_address, size_t length,
                  PageAccess /*access*/, size_t file_offset) {
  if (handle == kFileMappingHandleInvalid) {
    return nullptr;
  }
  // Query helper used by Switch Memory::Initialize(): nullptr + length==0
  // returns the base of the reserved Horizon guest virtual window.
  if (base_address == nullptr && length == 0) {
    return fh1::switch_mem::GuestWindowBase();
  }
  if (!base_address || length == 0) {
    return nullptr;
  }
  if (!fh1::switch_mem::RegisterGuestView(base_address, length, file_offset)) {
    return nullptr;
  }
  return base_address;
}

bool UnmapFileView(FileMappingHandle handle, void* base_address,
                   size_t length) {
  if (handle == kFileMappingHandleInvalid || !base_address) {
    return false;
  }
  return fh1::switch_mem::UnregisterGuestView(base_address, length);
}

bool MapFileViewOffsetsAreExact() {
  // Horizon OS has 4 KiB native pages and SVC 0x74 accepts any 4 KiB offset.
  return true;
}

}  // namespace rex::memory

extern "C" int posix_memalign(void** memptr, size_t alignment, size_t size) {
  if (alignment < sizeof(void*) || (alignment & (alignment - 1)) != 0) {
    return EINVAL;
  }
  void* p = memalign(alignment, size ? size : 1);
  if (!p) return ENOMEM;
  *memptr = p;
  return 0;
}
