// SPDX-License-Identifier: BSD-3-Clause
// guest_memory_switch.cpp -- Horizon OS multi-view guest memory manager.

#include "guest_memory_switch.h"

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

namespace fh1::switch_mem {

namespace {

constexpr size_t kPageSize = 0x1000;
constexpr size_t kWindowAlign = 0x200000;  // 2 MiB (matches fh1nx.nro 0x69834c & ARM64 L2 block)
// Coarse 1 MiB guest mapping tile prevents Horizon OS KMemoryBlock slab
// exhaustion (0x0000CE01 / KernelError_ResourceExhausted) when Xbox 360 titles
// commit thousands of 4 KiB virtual heap / system heap pages.
constexpr size_t kGuestTileSize = 0x100000;  // 1 MiB
// Contiguous 16 MiB AliasCode backing slabs reduce SVC 0x77 / Heap KMemoryBlock
// splits by ~20-40x (1 slab promotion serves up to 16 MiB of guest chunks).
constexpr size_t kCodeAliasSlabSize = 16ULL * 1024ULL * 1024ULL;
constexpr size_t kMaxChunkSize = kCodeAliasSlabSize;
constexpr size_t kInvalidSlabIdx = SIZE_MAX;

inline size_t AlignDown(size_t v, size_t a) { return v & ~(a - 1); }
inline size_t AlignUp(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

struct LoopbackProcHandleCtx {
  Handle server = INVALID_HANDLE;
  Handle result_handle = INVALID_HANDLE;
  Result recv_rc = 0;
};

void LoopbackProcHandleReceiver(void* arg) {
  auto* ctx = static_cast<LoopbackProcHandleCtx*>(arg);
  void* tls = armGetTls();
  hipcMakeRequestInline(tls);
  s32 idx = -1;
  ctx->recv_rc = svcReplyAndReceive(&idx, &ctx->server, 1, INVALID_HANDLE, UINT64_MAX);
  if (R_SUCCEEDED(ctx->recv_rc)) {
    HipcParsedRequest req = hipcParseRequest(tls);
    if (req.meta.num_copy_handles >= 1u && req.data.copy_handles != nullptr) {
      ctx->result_handle = req.data.copy_handles[0];
    }
    HipcMetadata rmeta{};
    rmeta.type = 0;
    hipcMakeRequest(tls, rmeta);
    s32 dummy = -1;
    svcReplyAndReceive(&dummy, nullptr, 0, ctx->server, 0);
  }
  if (ctx->server != INVALID_HANDLE) {
    svcCloseHandle(ctx->server);
    ctx->server = INVALID_HANDLE;
  }
}

// Zero-initialized POD state safe to touch inside __appInit() BEFORE
// __libc_init_array runs C++ global constructors and BEFORE libnx's
// smInitialize() consumes Horizon OS ResourceLimitGroup_Application's single
// LimitableResource_SessionCountMax (1/1) slot!
// Note: __libnx_init() has already run envSetup, newlibSetup, virtmemSetup,
// __libnx_initheap, and __libnx_init_thread before calling __appInit(), so
// passing stack_mem=nullptr to threadCreate allocates (stack_sz + tls_sz +
// reent_sz) on MemType_Heap automatically regardless of .tbss TLS size.
volatile uint32_t g_early_own_proc_handle = INVALID_HANDLE;
volatile uint32_t g_early_own_proc_ran = 0;
volatile uint32_t g_early_own_proc_from_env = 0;
volatile uint32_t g_early_own_proc_create_rc = 0;
volatile uint32_t g_early_own_proc_thread_rc = 0;
volatile uint32_t g_early_own_proc_send_rc = 0;
volatile uint32_t g_early_own_proc_recv_rc = 0;

bool RunLoopbackOwnProcExchange(void* stack_mem, size_t stack_size,
                                Handle* out_handle,
                                Result* out_create_rc,
                                Result* out_thread_rc,
                                Result* out_send_rc,
                                Result* out_recv_rc) {
  *out_handle = INVALID_HANDLE;
  *out_create_rc = 0;
  *out_thread_rc = 0;
  *out_send_rc = 0;
  *out_recv_rc = 0;

  Handle server = INVALID_HANDLE;
  Handle client = INVALID_HANDLE;
  const Result rc_sess = svcCreateSession(&server, &client, 0, 0);
  *out_create_rc = rc_sess;
  if (R_FAILED(rc_sess)) {
    return false;
  }

  LoopbackProcHandleCtx lctx{};
  lctx.server = server;
  Thread thr{};
  const Result rc_thr =
      threadCreate(&thr, LoopbackProcHandleReceiver, &lctx, stack_mem, stack_size, 0x2C, -2);
  if (R_FAILED(rc_thr)) {
    *out_thread_rc = rc_thr;
    svcCloseHandle(client);
    svcCloseHandle(server);
    return false;
  }
  const Result rc_start = threadStart(&thr);
  if (R_FAILED(rc_start)) {
    *out_thread_rc = rc_start;
    threadClose(&thr);
    svcCloseHandle(client);
    svcCloseHandle(server);
    return false;
  }

  HipcMetadata smeta{};
  smeta.type = 4;  // CmifCommandType_Request
  smeta.num_copy_handles = 1;
  HipcRequest req = hipcMakeRequest(armGetTls(), smeta);
  req.copy_handles[0] = CUR_PROCESS_HANDLE;
  const Result rc_send = svcSendSyncRequest(client);
  *out_send_rc = rc_send;

  // Close client BEFORE joining receiver so both ends of the loopback KSession
  // are synchronously finalized and LimitableResource_SessionCountMax returns
  // to 0/1 immediately before smInitialize() runs!
  svcCloseHandle(client);
  threadWaitForExit(&thr);
  threadClose(&thr);
  if (lctx.server != INVALID_HANDLE) {
    svcCloseHandle(lctx.server);
    lctx.server = INVALID_HANDLE;
  }
  *out_recv_rc = lctx.recv_rc;

  if (lctx.result_handle != INVALID_HANDLE && lctx.result_handle != CUR_PROCESS_HANDLE) {
    *out_handle = lctx.result_handle;
    return true;
  }
  return false;
}

std::atomic<uint32_t> g_cached_own_proc{0};
std::mutex g_own_proc_mutex;
bool g_own_proc_probed = false;

inline Handle OwnProcessHandle() {
  Handle h = static_cast<Handle>(AcquireOwnProcessHandle());
  return h ? h : CUR_PROCESS_HANDLE;
}

inline uint32_t ToHorizonPerm(rex::memory::PageAccess access) {
  using rex::memory::PageAccess;
  switch (access) {
    case PageAccess::kNoAccess:
      return Perm_None;
    case PageAccess::kReadOnly:
      return Perm_R;
    case PageAccess::kReadWrite:
      return Perm_Rw;
    case PageAccess::kExecuteReadOnly:
      return Perm_Rx;
    case PageAccess::kExecuteReadWrite:
      // Horizon does not allow W+X simultaneously on standard memory.
      return Perm_Rw;
  }
  return Perm_None;
}

struct GuestView {
  uintptr_t base = 0;
  size_t file_offset = 0;
  size_t length = 0;
};

struct FreeRange {
  size_t offset = 0;
  size_t length = 0;
};

struct CodeAliasSlab {
  // On Horizon OS, MemType_Heap (std::aligned_alloc) lacks
  // MemState_MapProcessAllowed (BIT(23)), so svcMapProcessMemory (SVC 0x74)
  // rejects raw heap pointers with 0xD401 (InvalidMemoryState).
  // Promoting a contiguous 16 MiB slab ONCE via svcMapProcessCodeMemory
  // (SVC 0x77) + svcSetProcessMemoryPermission(..., Perm_Rw) (SVC 0x73)
  // produces a single MemType_ModuleCodeMutable AliasCode KMemoryBlock that
  // can be sliced into 4 KiB-aligned chunks and aliased simultaneously across
  // all 5 Xbox 360 views via SVC 0x74 without exhausting KMemoryBlock slabs!
  // While code_alias != 0, host_backing is unmapped/borrowed by Horizon OS and
  // MUST NOT be read, written, or flushed until svcUnmapProcessCodeMemory.
  void* host_backing = nullptr;
  uintptr_t code_alias = 0;
  size_t size = 0;
  std::vector<FreeRange> free_ranges;  // sorted by offset, disjoint & coalesced
};

struct BackingChunk {
  size_t file_offset = 0;
  size_t length = 0;
  size_t slab_idx = kInvalidSlabIdx;
  size_t slab_offset = 0;
  uintptr_t code_alias = 0;
};

struct MappedKey {
  size_t view_index = 0;
  uintptr_t dst_addr = 0;
  bool operator<(const MappedKey& o) const {
    if (view_index != o.view_index) return view_index < o.view_index;
    return dst_addr < o.dst_addr;
  }
};

struct MappedSpan {
  uintptr_t dst_addr = 0;
  void* host_backing = nullptr;
  size_t length = 0;
  size_t chunk_file_offset = 0;
  rex::memory::PageAccess access = rex::memory::PageAccess::kReadWrite;
};

struct State {
  std::mutex mutex;
  uintptr_t window_base = 0;
  size_t window_size = 0;
  VirtmemReservation* reservation = nullptr;

  std::vector<GuestView> views;
  // Contiguous 16 MiB AliasCode backing slabs (indices remain stable via
  // tombstones when an empty slab is reclaimed).
  std::vector<CodeAliasSlab> slabs;
  // Backing chunks indexed by starting file_offset (disjoint intervals).
  std::map<size_t, BackingChunk> chunks;
  // Active (view_index, dst_addr) -> disjoint mapped sub-span.
  std::map<MappedKey, MappedSpan> mapped;
  // Pages explicitly protected with kNoAccess / kReadOnly when SVC 0x73 is
  // unavailable (unmap fallback) or tracked for QueryProtect.
  std::map<uintptr_t, rex::memory::PageAccess> page_access;

  uint64_t committed_bytes = 0;
  uint64_t mapped_bytes = 0;
  uint32_t last_svc_error = 0;
  std::atomic<uint32_t> perm_mode{static_cast<uint32_t>(PermMode::kUnknown)};
};

State& GetState() {
  static State s;
  return s;
}

// Atomic fast-path cache for lock-free IsInGuestWindow checks.
std::atomic<uintptr_t> g_fast_win_base{0};
std::atomic<size_t> g_fast_win_size{0};
// Opt-in eager multi-view aliasing for emulators without Data Abort dispatch
// (default false so physical Switch keeps its lazy KMemoryBlock budget).
std::atomic<bool> g_eager_mirror_map{false};

extern "C" void fh1_switch_boot_log_line(const char* line);

size_t CountLiveSlabsLocked(const State& s) {
  size_t n = 0;
  for (const auto& slab : s.slabs) {
    if (slab.code_alias != 0) ++n;
  }
  return n;
}

void LogGuestMemError(const char* tag, uintptr_t addr, size_t len,
                      uint32_t svc_err, uint64_t committed_bytes,
                      size_t chunk_count, size_t slab_count,
                      size_t span_count) {
  char buf[288];
  std::snprintf(buf, sizeof(buf),
                "[fh1-switch] gm.error tag=%s addr=0x%016llX len=0x%llX "
                "svc=0x%08X committed_mb=%.1f chunks=%zu slabs=%zu spans=%zu",
                tag, static_cast<unsigned long long>(addr),
                static_cast<unsigned long long>(len), svc_err,
                static_cast<double>(committed_bytes) / (1024.0 * 1024.0),
                chunk_count, slab_count, span_count);
  fh1_switch_boot_log_line(buf);
}

}  // namespace

extern "C" void fh1_acquire_own_process_handle_early() {
  if (g_early_own_proc_ran) return;
  g_early_own_proc_ran = 1;

  const Handle env_h = envGetOwnProcessHandle();
  if (env_h != INVALID_HANDLE) {
    g_early_own_proc_from_env = 1;
    g_early_own_proc_handle = static_cast<uint32_t>(env_h);
    return;
  }

  Handle h = INVALID_HANDLE;
  Result create_rc = 0, thread_rc = 0, send_rc = 0, recv_rc = 0;
  if (RunLoopbackOwnProcExchange(nullptr, 0x10000,
                                 &h, &create_rc, &thread_rc, &send_rc, &recv_rc)) {
    g_early_own_proc_handle = static_cast<uint32_t>(h);
  }
  g_early_own_proc_create_rc = static_cast<uint32_t>(create_rc);
  g_early_own_proc_thread_rc = static_cast<uint32_t>(thread_rc);
  g_early_own_proc_send_rc = static_cast<uint32_t>(send_rc);
  g_early_own_proc_recv_rc = static_cast<uint32_t>(recv_rc);
}

EarlyOwnProcProbe GetEarlyOwnProcProbe() {
  EarlyOwnProcProbe p{};
  p.ran = (g_early_own_proc_ran != 0);
  p.from_env = (g_early_own_proc_from_env != 0);
  p.handle = g_early_own_proc_handle;
  p.create_rc = g_early_own_proc_create_rc;
  p.thread_rc = g_early_own_proc_thread_rc;
  p.send_rc = g_early_own_proc_send_rc;
  p.recv_rc = g_early_own_proc_recv_rc;
  return p;
}

uint32_t AcquireOwnProcessHandle() {
  const uint32_t fast = g_cached_own_proc.load(std::memory_order_acquire);
  if (fast != INVALID_HANDLE) {
    return fast;
  }

  std::lock_guard<std::mutex> lock(g_own_proc_mutex);
  const uint32_t again = g_cached_own_proc.load(std::memory_order_relaxed);
  if (again != INVALID_HANDLE) {
    return again;
  }
  if (g_early_own_proc_handle != INVALID_HANDLE) {
    const uint32_t eh = g_early_own_proc_handle;
    g_cached_own_proc.store(eh, std::memory_order_release);
    return eh;
  }
  const Handle env_h = envGetOwnProcessHandle();
  if (env_h != INVALID_HANDLE) {
    g_cached_own_proc.store(static_cast<uint32_t>(env_h), std::memory_order_release);
    return static_cast<uint32_t>(env_h);
  }
  if (g_own_proc_probed) {
    return INVALID_HANDLE;
  }
  g_own_proc_probed = true;

  // Fallback path (when called without __wrap___appInit, e.g. selftest NRO/NSO):
  // If sm: currently occupies ResourceLimitGroup_Application's single
  // SessionCountMax (1/1) slot and svcCreateSession returns 0x00010801
  // (ResultLimitReached), temporarily release sm via smExit(), acquire the real
  // KProcess handle, synchronously close both session ends, then re-open sm!
  Handle h = INVALID_HANDLE;
  Result rc_create = 0, rc_thr = 0, rc_send = 0, rc_recv = 0;
  bool ok = RunLoopbackOwnProcExchange(nullptr, 0x10000, &h, &rc_create, &rc_thr, &rc_send, &rc_recv);
  bool released_sm = false;
  if (!ok && rc_create == static_cast<Result>(0x00010801u)) {
    smExit();
    released_sm = true;
    for (int retry = 0; retry < 15 && !ok; ++retry) {
      if (retry > 0) svcSleepThread(2'000'000ULL);
      ok = RunLoopbackOwnProcExchange(nullptr, 0x10000, &h, &rc_create, &rc_thr, &rc_send, &rc_recv);
      if (rc_create != static_cast<Result>(0x00010801u)) break;
    }
  }
  if (released_sm) {
    const Result rc_sm = smInitialize();
    if (R_FAILED(rc_sm)) {
      char sbuf[128];
      std::snprintf(sbuf, sizeof(sbuf),
                    "[fh1-switch] gm.own_proc.loopback sm_reinit_failed rc=0x%08X",
                    static_cast<unsigned>(rc_sm));
      fh1_switch_boot_log_line(sbuf);
    }
  }

  if (ok && h != INVALID_HANDLE) {
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "[fh1-switch] gm.own_proc.loopback ok=1 handle=0x%X released_sm=%d "
                  "create_rc=0x%08X send_rc=0x%08X recv_rc=0x%08X",
                  static_cast<unsigned>(h), released_sm ? 1 : 0,
                  static_cast<unsigned>(rc_create),
                  static_cast<unsigned>(rc_send),
                  static_cast<unsigned>(rc_recv));
    fh1_switch_boot_log_line(buf);
    g_cached_own_proc.store(static_cast<uint32_t>(h), std::memory_order_release);
    return static_cast<uint32_t>(h);
  }

  char buf[192];
  std::snprintf(buf, sizeof(buf),
                "[fh1-switch] gm.own_proc.loopback ok=0 released_sm=%d "
                "create_rc=0x%08X thr_rc=0x%08X send_rc=0x%08X recv_rc=0x%08X",
                released_sm ? 1 : 0,
                static_cast<unsigned>(rc_create),
                static_cast<unsigned>(rc_thr),
                static_cast<unsigned>(rc_send),
                static_cast<unsigned>(rc_recv));
  fh1_switch_boot_log_line(buf);
  return INVALID_HANDLE;
}

namespace {

int FindViewLocked(const State& s, uintptr_t addr, size_t len) {
  const uintptr_t end = addr + len;
  if (end < addr) return -1;
  for (size_t i = 0; i < s.views.size(); ++i) {
    const auto& v = s.views[i];
    if (addr >= v.base && end <= v.base + v.length) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool IsPageMappedInViewLocked(const State& s, size_t view_idx, uintptr_t page) {
  auto it = s.mapped.upper_bound(MappedKey{view_idx, page});
  if (it == s.mapped.begin()) return false;
  --it;
  if (it->first.view_index != view_idx) return false;
  const auto& sp = it->second;
  return page >= sp.dst_addr && page < sp.dst_addr + sp.length;
}

bool HasAnyMappedOverlapLocked(const State& s, size_t view_idx,
                               uintptr_t start, uintptr_t end) {
  auto it = s.mapped.lower_bound(MappedKey{view_idx, start});
  if (it != s.mapped.end() && it->first.view_index == view_idx &&
      it->second.dst_addr < end) {
    return true;
  }
  if (it != s.mapped.begin()) {
    auto prev = std::prev(it);
    if (prev->first.view_index == view_idx &&
        prev->second.dst_addr + prev->second.length > start) {
      return true;
    }
  }
  return false;
}

bool HasAnyNoAccessInRangeLocked(const State& s, uintptr_t start, uintptr_t end) {
  for (auto it = s.page_access.lower_bound(start);
       it != s.page_access.end() && it->first < end; ++it) {
    if (it->second == rex::memory::PageAccess::kNoAccess) {
      return true;
    }
  }
  return false;
}

bool MapSubSpanLocked(State& s, size_t view_idx, uintptr_t dst, uintptr_t src,
                      size_t span_len, size_t chunk_file_offset,
                      rex::memory::PageAccess access) {
  if (span_len == 0) return true;
  Result rc = svcMapProcessMemory(reinterpret_cast<void*>(dst),
                                  OwnProcessHandle(), static_cast<u64>(src),
                                  static_cast<u64>(span_len));
  if (R_FAILED(rc)) {
    s.last_svc_error = static_cast<uint32_t>(rc);
    return false;
  }

  s.mapped[MappedKey{view_idx, dst}] = MappedSpan{
      dst, reinterpret_cast<void*>(src), span_len, chunk_file_offset, access};
  s.mapped_bytes += span_len;

  // Horizon OS Mesosphere explicitly disallows SVC 0x73 (SetProcessMemoryPermission)
  // on SVC 0x74 MemState_MappedMemory / ProcessMemory (returns 0xD401 on real
  // Switch and throws InvalidOperationException on Ryujinx). Record
  // kUnmapFallback directly instead of issuing an invalid SVC 0x73.
  if (access != rex::memory::PageAccess::kReadWrite) {
    s.perm_mode.store(static_cast<uint32_t>(PermMode::kUnmapFallback),
                      std::memory_order_release);
  }
  return true;
}

bool ReclaimEmptySlabsLocked(State& s) {
  bool reclaimed = false;
  const Handle proc = OwnProcessHandle();
  for (auto& slab : s.slabs) {
    if (slab.code_alias == 0 || !slab.host_backing || slab.size == 0) continue;
    if (slab.free_ranges.size() == 1 && slab.free_ranges[0].offset == 0 &&
        slab.free_ranges[0].length == slab.size) {
      Result rc = svcUnmapProcessCodeMemory(
          proc, static_cast<u64>(slab.code_alias),
          static_cast<u64>(reinterpret_cast<uintptr_t>(slab.host_backing)),
          static_cast<u64>(slab.size));
      if (R_FAILED(rc)) {
        s.last_svc_error = static_cast<uint32_t>(rc);
        continue;
      }
      std::free(slab.host_backing);
      slab.host_backing = nullptr;
      slab.code_alias = 0;
      slab.size = 0;
      slab.free_ranges.clear();
      reclaimed = true;
    }
  }
  return reclaimed;
}

void ReleaseAllSlabsLocked(State& s) {
  const Handle proc = OwnProcessHandle();
  for (auto& slab : s.slabs) {
    if (slab.code_alias != 0 && slab.host_backing) {
      Result rc = svcUnmapProcessCodeMemory(
          proc, static_cast<u64>(slab.code_alias),
          static_cast<u64>(reinterpret_cast<uintptr_t>(slab.host_backing)),
          static_cast<u64>(slab.size));
      if (R_FAILED(rc)) {
        s.last_svc_error = static_cast<uint32_t>(rc);
      }
      slab.code_alias = 0;
    }
    if (slab.host_backing) {
      std::free(slab.host_backing);
      slab.host_backing = nullptr;
    }
    slab.size = 0;
    slab.free_ranges.clear();
  }
  s.slabs.clear();
}

bool IsCleanHeapRange(const void* ptr, size_t size) {
  const uintptr_t start = reinterpret_cast<uintptr_t>(ptr);
  const uintptr_t end = start + size;
  if (end < start) return false;
  uintptr_t cur = start;
  while (cur < end) {
    MemoryInfo mi{};
    u32 pi = 0;
    if (R_FAILED(svcQueryMemory(&mi, &pi, static_cast<u64>(cur)))) return false;
    if (mi.type != MemType_Heap || mi.perm != Perm_Rw || mi.attr != 0) return false;
    const uintptr_t blk_end = static_cast<uintptr_t>(mi.addr + mi.size);
    if (blk_end <= cur) return false;
    cur = blk_end;
  }
  return true;
}

bool CreateSlabLocked(State& s, size_t min_size, size_t* out_slab_idx) {
  const size_t aligned_min = AlignUp(min_size, kPageSize);
  size_t target_size = std::max(aligned_min, kCodeAliasSlabSize);

  auto try_alloc = [](size_t sz) -> void* {
    void* p = nullptr;
    if (sz >= kWindowAlign && (sz & (kWindowAlign - 1)) == 0) {
      p = std::aligned_alloc(kWindowAlign, sz);
    }
    if (!p) {
      p = std::aligned_alloc(kPageSize, sz);
    }
    return p;
  };

  // Skip any heap blocks straddling DeviceMapped/TransferMemory/Borrowed pages
  // (e.g. left in newlib's free list after early Framebuffer/nvMap or bsd:u
  // TransferMemory init) by temporarily holding tainted blocks while advancing
  // to a clean contiguous MemType_Heap (attr==0, Perm_Rw) region for SVC 0x77.
  std::vector<void*> skipped_tainted;
  auto alloc_clean_heap = [&](size_t sz) -> void* {
    for (int attempt = 0; attempt < 24; ++attempt) {
      void* p = try_alloc(sz);
      if (!p) return nullptr;
      if (IsCleanHeapRange(p, sz)) return p;
      skipped_tainted.push_back(p);
    }
    return nullptr;
  };

  void* backing = alloc_clean_heap(target_size);
  if (!backing && ReclaimEmptySlabsLocked(s)) {
    backing = alloc_clean_heap(target_size);
  }
  if (!backing && target_size > aligned_min) {
    target_size = aligned_min;
    backing = alloc_clean_heap(target_size);
  }
  for (void* p : skipped_tainted) {
    std::free(p);
  }
  skipped_tainted.clear();
  if (!backing) {
    s.last_svc_error =
        static_cast<uint32_t>(MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
    return false;
  }

  const Handle proc = OwnProcessHandle();
  const size_t guard =
      (target_size >= kWindowAlign) ? kWindowAlign : kPageSize;

  virtmemLock();
  void* alias = virtmemFindCodeMemory(target_size, guard);
  if (!alias && guard > kPageSize) {
    alias = virtmemFindCodeMemory(target_size, kPageSize);
  }
  Result rc = 0;
  if (alias) {
    rc = svcMapProcessCodeMemory(
        proc, static_cast<u64>(reinterpret_cast<uintptr_t>(alias)),
        static_cast<u64>(reinterpret_cast<uintptr_t>(backing)),
        static_cast<u64>(target_size));
  }
  virtmemUnlock();

  if (!alias) {
    std::free(backing);
    s.last_svc_error =
        static_cast<uint32_t>(MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
    return false;
  }
  if (R_FAILED(rc)) {
    MemoryInfo mi_src{}, mi_dst{};
    u32 pi = 0;
    svcQueryMemory(&mi_src, &pi, reinterpret_cast<u64>(backing));
    svcQueryMemory(&mi_dst, &pi, reinterpret_cast<u64>(alias));
    char dbuf[288];
    std::snprintf(dbuf, sizeof(dbuf),
                  "[fh1-switch] gm.slab_fail step=svc77 rc=0x%08X proc=0x%X "
                  "src=0x%llX(t=%u p=%u a=%u sz=0x%llX) dst=0x%llX(t=%u p=%u a=%u sz=0x%llX) req=0x%llX",
                  static_cast<unsigned>(rc), static_cast<unsigned>(proc),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(backing)),
                  static_cast<unsigned>(mi_src.type), static_cast<unsigned>(mi_src.perm),
                  static_cast<unsigned>(mi_src.attr), static_cast<unsigned long long>(mi_src.size),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(alias)),
                  static_cast<unsigned>(mi_dst.type), static_cast<unsigned>(mi_dst.perm),
                  static_cast<unsigned>(mi_dst.attr), static_cast<unsigned long long>(mi_dst.size),
                  static_cast<unsigned long long>(target_size));
    fh1_switch_boot_log_line(dbuf);
    std::free(backing);
    s.last_svc_error = static_cast<uint32_t>(rc);
    return false;
  }

  // Transition ModuleCodeStatic (Perm_None) -> ModuleCodeMutable (Perm_Rw),
  // which carries MemState_MapProcessAllowed (BIT(23)) for SVC 0x74 aliasing.
  rc = svcSetProcessMemoryPermission(
      proc, static_cast<u64>(reinterpret_cast<uintptr_t>(alias)),
      static_cast<u64>(target_size), Perm_Rw);
  if (R_FAILED(rc)) {
    char dbuf[192];
    std::snprintf(dbuf, sizeof(dbuf),
                  "[fh1-switch] gm.slab_fail step=svc73 rc=0x%08X proc=0x%X dst=0x%llX req=0x%llX",
                  static_cast<unsigned>(rc), static_cast<unsigned>(proc),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(alias)),
                  static_cast<unsigned long long>(target_size));
    fh1_switch_boot_log_line(dbuf);
    s.last_svc_error = static_cast<uint32_t>(rc);
    (void)svcUnmapProcessCodeMemory(
        proc, static_cast<u64>(reinterpret_cast<uintptr_t>(alias)),
        static_cast<u64>(reinterpret_cast<uintptr_t>(backing)),
        static_cast<u64>(target_size));
    std::free(backing);
    return false;
  }

  CodeAliasSlab slab{};
  slab.host_backing = backing;
  slab.code_alias = reinterpret_cast<uintptr_t>(alias);
  slab.size = target_size;
  slab.free_ranges.push_back(FreeRange{0, target_size});

  // Reuse any tombstoned slot first so s.slabs stays compact without shifting
  // live slab indices.
  for (size_t i = 0; i < s.slabs.size(); ++i) {
    if (s.slabs[i].code_alias == 0 && !s.slabs[i].host_backing) {
      s.slabs[i] = std::move(slab);
      *out_slab_idx = i;
      return true;
    }
  }
  s.slabs.push_back(std::move(slab));
  *out_slab_idx = s.slabs.size() - 1;
  return true;
}

bool AllocSlabSliceLocked(State& s, size_t length, size_t* out_slab_idx,
                          size_t* out_slab_offset, uintptr_t* out_code_alias) {
  const size_t req = AlignUp(length, kPageSize);
  if (req == 0) return false;

  // Best-fit search across existing live slabs keeps internal fragmentation low.
  size_t best_slab = kInvalidSlabIdx;
  size_t best_range = 0;
  size_t best_len = SIZE_MAX;
  for (size_t si = 0; si < s.slabs.size(); ++si) {
    const auto& slab = s.slabs[si];
    if (slab.code_alias == 0) continue;
    for (size_t ri = 0; ri < slab.free_ranges.size(); ++ri) {
      const auto& fr = slab.free_ranges[ri];
      if (fr.length >= req && fr.length < best_len) {
        best_slab = si;
        best_range = ri;
        best_len = fr.length;
        if (best_len == req) break;
      }
    }
    if (best_len == req) break;
  }

  if (best_slab == kInvalidSlabIdx) {
    if (!CreateSlabLocked(s, req, &best_slab)) {
      return false;
    }
    best_range = 0;
  }

  auto& slab = s.slabs[best_slab];
  auto& fr = slab.free_ranges[best_range];
  const size_t off = fr.offset;
  if (fr.length == req) {
    slab.free_ranges.erase(slab.free_ranges.begin() +
                           static_cast<ptrdiff_t>(best_range));
  } else {
    fr.offset += req;
    fr.length -= req;
  }

  const uintptr_t alias_ptr = slab.code_alias + off;
  // Always zero carved slices through the live ModuleCodeMutable alias (never
  // touch host_backing while promoted via SVC 0x77).
  std::memset(reinterpret_cast<void*>(alias_ptr), 0, req);

  *out_slab_idx = best_slab;
  *out_slab_offset = off;
  *out_code_alias = alias_ptr;
  return true;
}

void FreeSlabSliceLocked(State& s, size_t slab_idx, size_t slab_offset,
                         size_t length) {
  if (slab_idx >= s.slabs.size() || length == 0) return;
  auto& slab = s.slabs[slab_idx];
  if (slab.code_alias == 0) return;

  auto& frs = slab.free_ranges;
  auto it = std::lower_bound(
      frs.begin(), frs.end(), slab_offset,
      [](const FreeRange& a, size_t off) { return a.offset < off; });
  it = frs.insert(it, FreeRange{slab_offset, length});

  // Coalesce with next free range if adjacent.
  auto next = std::next(it);
  if (next != frs.end() && it->offset + it->length == next->offset) {
    it->length += next->length;
    frs.erase(next);
  }
  // Coalesce with previous free range if adjacent.
  if (it != frs.begin()) {
    auto prev = std::prev(it);
    if (prev->offset + prev->length == it->offset) {
      prev->length += it->length;
      frs.erase(it);
    }
  }
}

bool EnsureChunkCodeAliasLocked(State& s, BackingChunk& chunk) {
  if (chunk.code_alias != 0) return true;
  if (chunk.length == 0) return false;
  return AllocSlabSliceLocked(s, chunk.length, &chunk.slab_idx,
                              &chunk.slab_offset, &chunk.code_alias);
}

void ReleaseChunkBackingLocked(State& s, BackingChunk& chunk) {
  if (chunk.slab_idx != kInvalidSlabIdx) {
    FreeSlabSliceLocked(s, chunk.slab_idx, chunk.slab_offset, chunk.length);
    chunk.slab_idx = kInvalidSlabIdx;
    chunk.slab_offset = 0;
  }
  chunk.code_alias = 0;
}

bool IsRangeFullyMappedInViewLocked(const State& s, size_t view_idx,
                                    uintptr_t start, uintptr_t end) {
  auto it = s.mapped.upper_bound(MappedKey{view_idx, start});
  if (it == s.mapped.begin()) return false;
  --it;
  return (it->first.view_index == view_idx) && (it->second.dst_addr <= start) &&
         (it->second.dst_addr + it->second.length >= end);
}

bool MapChunkIntoViewLocked(State& s, size_t view_idx,
                            BackingChunk& chunk,
                            rex::memory::PageAccess access) {
  if (access == rex::memory::PageAccess::kNoAccess) {
    // Never map kNoAccess regions; they must remain unmapped so accesses fault
    // into ExceptionHandler / MMIOHandler on Horizon OS.
    return true;
  }

  const auto& v = s.views[view_idx];
  const size_t ov_start = std::max(chunk.file_offset, v.file_offset);
  const size_t ov_end =
      std::min(chunk.file_offset + chunk.length, v.file_offset + v.length);
  if (ov_start >= ov_end) return false;

  const size_t span_len = ov_end - ov_start;
  const uintptr_t dst = v.base + (ov_start - v.file_offset);
  const uintptr_t dst_end = dst + span_len;

  // Fast path: chunk has no kNoAccess guard pages in this view.
  if (!HasAnyNoAccessInRangeLocked(s, dst, dst_end)) {
    if (IsRangeFullyMappedInViewLocked(s, view_idx, dst, dst_end)) {
      return true;  // Already 100% mapped in this view (O(log N) hit).
    }
    if (!HasAnyMappedOverlapLocked(s, view_idx, dst, dst_end)) {
      if (!EnsureChunkCodeAliasLocked(s, chunk)) {
        return false;
      }
      const uintptr_t src = chunk.code_alias + (ov_start - chunk.file_offset);
      return MapSubSpanLocked(s, view_idx, dst, src, span_len,
                              chunk.file_offset, access);
    }
  }

  // Guarded/partial path: map ONLY contiguous runs of 4 KiB pages that are
  // neither kNoAccess nor already mapped in this view. Lazily materialize
  // slab backing only if at least one page is actually eligible (keeps pure
  // kNoAccess chunks such as GPU MMIO / guard pages at 0 slab bytes).
  uintptr_t run_start = 0;
  for (uintptr_t p = dst; p < dst_end; p += kPageSize) {
    auto pit = s.page_access.find(p);
    const bool is_no_access =
        (pit != s.page_access.end() &&
         pit->second == rex::memory::PageAccess::kNoAccess);
    const bool eligible =
        !is_no_access && !IsPageMappedInViewLocked(s, view_idx, p);
    if (eligible) {
      if (run_start == 0) run_start = p;
    } else if (run_start != 0) {
      if (!EnsureChunkCodeAliasLocked(s, chunk)) {
        return false;
      }
      const size_t run_len = p - run_start;
      const uintptr_t src = chunk.code_alias + (ov_start - chunk.file_offset);
      const uintptr_t run_src = src + (run_start - dst);
      if (!MapSubSpanLocked(s, view_idx, run_start, run_src, run_len,
                            chunk.file_offset, access)) {
        return false;
      }
      run_start = 0;
    }
  }
  if (run_start != 0) {
    if (!EnsureChunkCodeAliasLocked(s, chunk)) {
      return false;
    }
    const size_t run_len = dst_end - run_start;
    const uintptr_t src = chunk.code_alias + (ov_start - chunk.file_offset);
    const uintptr_t run_src = src + (run_start - dst);
    if (!MapSubSpanLocked(s, view_idx, run_start, run_src, run_len,
                          chunk.file_offset, access)) {
      return false;
    }
  }
  return true;
}

void UnmapSpanLocked(State& s, const MappedSpan& span) {
  Result rc = svcUnmapProcessMemory(reinterpret_cast<void*>(span.dst_addr),
                                    OwnProcessHandle(),
                                    reinterpret_cast<u64>(span.host_backing),
                                    static_cast<u64>(span.length));
  if (R_SUCCEEDED(rc)) {
    if (s.mapped_bytes >= span.length) {
      s.mapped_bytes -= span.length;
    } else {
      s.mapped_bytes = 0;
    }
  } else {
    s.last_svc_error = static_cast<uint32_t>(rc);
  }
}

void UnmapRangeInViewLocked(State& s, size_t view_idx, uintptr_t range_start,
                            uintptr_t range_end) {
  if (range_start >= range_end) return;
  std::vector<MappedSpan> to_reinsert;

  auto it = s.mapped.lower_bound(MappedKey{view_idx, range_start});
  if (it != s.mapped.begin()) {
    auto prev = std::prev(it);
    if (prev->first.view_index == view_idx &&
        prev->second.dst_addr + prev->second.length > range_start) {
      it = prev;
    }
  }

  while (it != s.mapped.end() && it->first.view_index == view_idx) {
    const MappedSpan sp = it->second;
    const uintptr_t sp_start = sp.dst_addr;
    const uintptr_t sp_end = sp_start + sp.length;
    if (sp_start >= range_end) break;
    if (sp_end <= range_start) {
      ++it;
      continue;
    }

    const uintptr_t ov_s = std::max(sp_start, range_start);
    const uintptr_t ov_e = std::min(sp_end, range_end);
    const size_t ov_len = ov_e - ov_s;
    const uintptr_t sp_src = reinterpret_cast<uintptr_t>(sp.host_backing);
    const uintptr_t ov_src = sp_src + (ov_s - sp_start);

    it = s.mapped.erase(it);

    if (ov_s == sp_start && ov_e == sp_end) {
      UnmapSpanLocked(s, sp);
      continue;
    }

    // Try exact 4 KiB partial unmap first (supported atomically by Horizon OS
    // Mesosphere KPageTableBase::UnmapProcessMemory, keeping sibling pages
    // mapped with zero transient unmap). Fall back to full unmap + remap of
    // left/right remainders if partial unmap fails.
    Result rc = svcUnmapProcessMemory(reinterpret_cast<void*>(ov_s),
                                      OwnProcessHandle(),
                                      static_cast<u64>(ov_src),
                                      static_cast<u64>(ov_len));
    if (R_SUCCEEDED(rc)) {
      if (s.mapped_bytes >= ov_len) {
        s.mapped_bytes -= ov_len;
      } else {
        s.mapped_bytes = 0;
      }
      if (ov_s > sp_start) {
        to_reinsert.push_back(MappedSpan{sp_start, sp.host_backing,
                                         ov_s - sp_start, sp.chunk_file_offset,
                                         sp.access});
      }
      if (ov_e < sp_end) {
        to_reinsert.push_back(MappedSpan{
            ov_e, reinterpret_cast<void*>(sp_src + (ov_e - sp_start)),
            sp_end - ov_e, sp.chunk_file_offset, sp.access});
      }
    } else {
      s.last_svc_error = static_cast<uint32_t>(rc);
      UnmapSpanLocked(s, sp);
      if (ov_s > sp_start) {
        MapSubSpanLocked(s, view_idx, sp_start, sp_src, ov_s - sp_start,
                         sp.chunk_file_offset, sp.access);
      }
      if (ov_e < sp_end) {
        MapSubSpanLocked(s, view_idx, ov_e, sp_src + (ov_e - sp_start),
                         sp_end - ov_e, sp.chunk_file_offset, sp.access);
      }
    }
  }

  for (const auto& rem : to_reinsert) {
    s.mapped[MappedKey{view_idx, rem.dst_addr}] = rem;
  }
}

}  // namespace

void* ReserveGuestWindow(size_t window_size) {
  if (window_size == 0) return nullptr;
  const size_t aligned = AlignUp(window_size, kPageSize);
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  if (s.window_base != 0) {
    return (s.window_size >= aligned) ? reinterpret_cast<void*>(s.window_base)
                                      : nullptr;
  }

  virtmemLock();
  void* base = virtmemFindAslr(aligned, kWindowAlign);
  if (!base) {
    base = virtmemFindCodeMemory(aligned, kWindowAlign);
  }
  VirtmemReservation* resv = nullptr;
  if (base) {
    resv = virtmemAddReservation(base, aligned);
  }
  virtmemUnlock();

  if (!base || !resv) {
    return nullptr;
  }

  s.window_base = reinterpret_cast<uintptr_t>(base);
  s.window_size = aligned;
  s.reservation = resv;
  g_fast_win_base.store(s.window_base, std::memory_order_release);
  g_fast_win_size.store(s.window_size, std::memory_order_release);
  return base;
}

void ReleaseGuestWindow() {
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);

  for (const auto& kv : s.mapped) {
    UnmapSpanLocked(s, kv.second);
  }
  s.mapped.clear();

  s.chunks.clear();
  // Unmap and free all 16 MiB AliasCode slabs AFTER every SVC 0x74 mapping is
  // removed, preventing hbloader 0xD401 errors on process exit.
  ReleaseAllSlabsLocked(s);
  s.views.clear();
  s.page_access.clear();
  s.committed_bytes = 0;
  s.mapped_bytes = 0;

  if (s.reservation) {
    virtmemLock();
    virtmemRemoveReservation(s.reservation);
    virtmemUnlock();
    s.reservation = nullptr;
  }
  s.window_base = 0;
  s.window_size = 0;
  g_fast_win_base.store(0, std::memory_order_release);
  g_fast_win_size.store(0, std::memory_order_release);
}

void* GuestWindowBase() {
  return reinterpret_cast<void*>(g_fast_win_base.load(std::memory_order_acquire));
}

size_t GuestWindowSize() {
  return g_fast_win_size.load(std::memory_order_acquire);
}

bool IsInGuestWindow(const void* addr, size_t length) {
  const uintptr_t base = g_fast_win_base.load(std::memory_order_acquire);
  const size_t size = g_fast_win_size.load(std::memory_order_acquire);
  if (!base || !size) return false;
  const uintptr_t p = reinterpret_cast<uintptr_t>(addr);
  if (p < base) return false;
  const size_t off = p - base;
  return off < size && length <= (size - off);
}

bool RegisterGuestView(void* view_base, size_t length, size_t file_offset) {
  if (!view_base || length == 0) return false;
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  const uintptr_t base = reinterpret_cast<uintptr_t>(view_base);
  const size_t aligned_len = AlignUp(length, kPageSize);
  if (s.window_base == 0 || base < s.window_base ||
      (base - s.window_base) + aligned_len > s.window_size) {
    return false;
  }

  for (const auto& existing : s.views) {
    if (existing.base == base && existing.length == aligned_len &&
        existing.file_offset == file_offset) {
      return true;
    }
    const uintptr_t e_end = existing.base + existing.length;
    const uintptr_t n_end = base + aligned_len;
    if (base < e_end && existing.base < n_end) {
      return false;
    }
  }

  s.views.push_back(GuestView{base, file_offset, aligned_len});
  if (g_eager_mirror_map.load(std::memory_order_acquire)) {
    const size_t new_vi = s.views.size() - 1;
    const size_t v_end = file_offset + aligned_len;
    for (auto& kv : s.chunks) {
      auto& c = kv.second;
      if (c.file_offset < v_end && c.file_offset + c.length > file_offset &&
          c.code_alias != 0) {
        (void)MapChunkIntoViewLocked(s, new_vi, c, rex::memory::PageAccess::kReadWrite);
      }
    }
  }
  return true;
}

bool UnregisterGuestView(void* view_base, size_t length) {
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  const uintptr_t base = reinterpret_cast<uintptr_t>(view_base);
  int idx = -1;
  for (size_t i = 0; i < s.views.size(); ++i) {
    if (s.views[i].base == base &&
        (length == 0 || s.views[i].length == AlignUp(length, kPageSize))) {
      idx = static_cast<int>(i);
      break;
    }
  }
  if (idx < 0) return false;

  for (auto it = s.mapped.begin(); it != s.mapped.end();) {
    if (it->first.view_index == static_cast<size_t>(idx)) {
      UnmapSpanLocked(s, it->second);
      it = s.mapped.erase(it);
    } else {
      ++it;
    }
  }
  s.views[static_cast<size_t>(idx)].length = 0;
  return true;
}

void* CommitGuestRange(void* base_address, size_t length,
                       rex::memory::PageAccess access) {
  if (!base_address || length == 0) return nullptr;
  const uintptr_t req_start = AlignDown(reinterpret_cast<uintptr_t>(base_address), kPageSize);
  const uintptr_t req_end = AlignUp(reinterpret_cast<uintptr_t>(base_address) + length, kPageSize);
  const size_t req_len = req_end - req_start;

  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  const int view_idx = FindViewLocked(s, req_start, req_len);
  if (view_idx < 0) return nullptr;

  const auto& view = s.views[static_cast<size_t>(view_idx)];
  const size_t file_start = view.file_offset + (req_start - view.base);
  const size_t file_end = file_start + req_len;

  // Record requested page access BEFORE mapping so MapChunkIntoViewLocked
  // respects kNoAccess pages immediately (e.g. GPU MMIO at 0x7FC80000 inside
  // an already-committed 2 MiB physical chunk). Absent entries default to
  // kReadWrite, so only non-kReadWrite pages are stored in s.page_access
  // (avoids allocating hundreds of thousands of RB-tree nodes on big commits).
  std::vector<std::pair<uintptr_t, std::pair<bool, rex::memory::PageAccess>>>
      prev_access;
  if (access == rex::memory::PageAccess::kReadWrite) {
    for (auto it = s.page_access.lower_bound(req_start);
         it != s.page_access.end() && it->first < req_end;) {
      prev_access.push_back({it->first, {true, it->second}});
      it = s.page_access.erase(it);
    }
  } else {
    prev_access.reserve(req_len / kPageSize);
    for (uintptr_t p = req_start; p < req_end; p += kPageSize) {
      auto pit = s.page_access.find(p);
      if (pit != s.page_access.end()) {
        prev_access.push_back({p, {true, pit->second}});
        pit->second = access;
      } else {
        prev_access.push_back({p, {false, rex::memory::PageAccess::kReadWrite}});
        s.page_access[p] = access;
      }
    }
  }
  std::vector<size_t> created_offsets;
  auto rollback_all = [&]() {
    for (size_t off : created_offsets) {
      for (auto mit = s.mapped.begin(); mit != s.mapped.end();) {
        if (mit->second.chunk_file_offset == off) {
          UnmapSpanLocked(s, mit->second);
          mit = s.mapped.erase(mit);
        } else {
          ++mit;
        }
      }
      auto cit = s.chunks.find(off);
      if (cit != s.chunks.end()) {
        if (s.committed_bytes >= cit->second.length) {
          s.committed_bytes -= cit->second.length;
        }
        ReleaseChunkBackingLocked(s, cit->second);
        s.chunks.erase(cit);
      }
    }
    for (const auto& entry : prev_access) {
      if (entry.second.first) {
        s.page_access[entry.first] = entry.second.second;
      } else {
        s.page_access.erase(entry.first);
      }
    }
  };

  if (access == rex::memory::PageAccess::kReadWrite &&
      IsRangeFullyMappedInViewLocked(s, static_cast<size_t>(view_idx),
                                     req_start, req_end)) {
    // Ultra-fast path: requested range is already backed and mapped in this
    // view (e.g. subsequent 4 KiB commits inside an existing 1 MiB tile).
    return base_address;
  }

  if (access == rex::memory::PageAccess::kNoAccess) {
    // Unmap any already-mapped overlapping sub-range in this view so MMIO /
    // guard pages immediately fault into ExceptionHandler.
    UnmapRangeInViewLocked(s, static_cast<size_t>(view_idx), req_start, req_end);
  }

  // For accessible commits, expand backing coverage to 1 MiB guest tiles
  // (clamped to the view bounds and never crossing downwards into Xbox 360
  // page 0 [0x00000000, 0x00010000) protect_zero). This coalesces thousands of
  // 4 KiB virtual/system heap commits into a handful of contiguous tiles,
  // avoiding Horizon OS KMemoryBlock slab exhaustion (0x0000CE01).
  // kNoAccess commits stay exact-sized with lazy (zero-slab) backing.
  size_t commit_file_start = file_start;
  size_t commit_file_end = file_end;
  if (access != rex::memory::PageAccess::kNoAccess) {
    commit_file_start =
        std::max(AlignDown(file_start, kGuestTileSize), view.file_offset);
    commit_file_end =
        std::min(AlignUp(file_end, kGuestTileSize), view.file_offset + view.length);
    if (view.base == s.window_base &&
        file_start >= view.file_offset + static_cast<size_t>(0x10000)) {
      commit_file_start =
          std::max(commit_file_start,
                   view.file_offset + static_cast<size_t>(0x10000));
    }
  }
  const bool tile_expanded =
      (commit_file_start < file_start) || (commit_file_end > file_end);
  const rex::memory::PageAccess map_access =
      tile_expanded ? rex::memory::PageAccess::kReadWrite : access;

  // Fill any uncovered gaps in [commit_file_start, commit_file_end) with
  // zeroed slices from the 16 MiB CodeAliasSlabPool, then ensure every
  // covering chunk is mapped into the requested view (skipping kNoAccess).
  size_t cursor = commit_file_start;
  while (cursor < commit_file_end) {
    auto it = s.chunks.upper_bound(cursor);
    if (it != s.chunks.begin()) {
      auto prev = std::prev(it);
      if (prev->second.file_offset + prev->second.length > cursor) {
        if (access != rex::memory::PageAccess::kNoAccess) {
          if (!MapChunkIntoViewLocked(s, static_cast<size_t>(view_idx),
                                      prev->second, map_access)) {
            LogGuestMemError("map_existing", req_start, req_len, s.last_svc_error,
                             s.committed_bytes, s.chunks.size(),
                             CountLiveSlabsLocked(s), s.mapped.size());
            rollback_all();
            return nullptr;
          }
          if (g_eager_mirror_map.load(std::memory_order_acquire)) {
            const size_t cs = prev->second.file_offset;
            const size_t ce = cs + prev->second.length;
            for (size_t vi = 0; vi < s.views.size(); ++vi) {
              if (vi == static_cast<size_t>(view_idx) || s.views[vi].length == 0) continue;
              if (cs < s.views[vi].file_offset + s.views[vi].length &&
                  s.views[vi].file_offset < ce) {
                (void)MapChunkIntoViewLocked(s, vi, prev->second, map_access);
              }
            }
          }
        }
        cursor = std::min(commit_file_end,
                          prev->second.file_offset + prev->second.length);
        continue;
      }
    }

    size_t gap_end = commit_file_end;
    if (it != s.chunks.end()) {
      gap_end = std::min(gap_end, it->second.file_offset);
    }
    const size_t gap_len = std::min(gap_end - cursor, kMaxChunkSize);
    gap_end = cursor + gap_len;

    BackingChunk chunk{cursor, gap_len, kInvalidSlabIdx, 0, 0};
    if (access != rex::memory::PageAccess::kNoAccess) {
      if (!AllocSlabSliceLocked(s, gap_len, &chunk.slab_idx, &chunk.slab_offset,
                                &chunk.code_alias)) {
        LogGuestMemError("slab_alloc", req_start, gap_len, s.last_svc_error,
                         s.committed_bytes, s.chunks.size(),
                         CountLiveSlabsLocked(s), s.mapped.size());
        rollback_all();
        return nullptr;
      }
    }

    auto [inserted_it, ok] = s.chunks.emplace(cursor, chunk);
    if (!ok) {
      ReleaseChunkBackingLocked(s, chunk);
      rollback_all();
      return nullptr;
    }
    created_offsets.push_back(cursor);
    s.committed_bytes += gap_len;

    if (access != rex::memory::PageAccess::kNoAccess) {
      if (!MapChunkIntoViewLocked(s, static_cast<size_t>(view_idx),
                                  inserted_it->second, map_access)) {
        LogGuestMemError("map_new", req_start, gap_len, s.last_svc_error,
                         s.committed_bytes, s.chunks.size(),
                         CountLiveSlabsLocked(s), s.mapped.size());
        rollback_all();
        return nullptr;
      }
      if (g_eager_mirror_map.load(std::memory_order_acquire)) {
        const size_t cs = inserted_it->second.file_offset;
        const size_t ce = cs + inserted_it->second.length;
        for (size_t vi = 0; vi < s.views.size(); ++vi) {
          if (vi == static_cast<size_t>(view_idx) || s.views[vi].length == 0) continue;
          if (cs < s.views[vi].file_offset + s.views[vi].length &&
              s.views[vi].file_offset < ce) {
            (void)MapChunkIntoViewLocked(s, vi, inserted_it->second, map_access);
          }
        }
      }
    }
    cursor = gap_end;
  }

  if (tile_expanded && access != rex::memory::PageAccess::kReadWrite &&
      access != rex::memory::PageAccess::kNoAccess) {
    // SVC 0x73 is disallowed on SVC 0x74 ProcessMemory on Horizon OS / Ryujinx.
    s.perm_mode.store(static_cast<uint32_t>(PermMode::kUnmapFallback),
                      std::memory_order_release);
  }

  return base_address;
}

bool DecommitGuestRange(void* base_address, size_t length) {
  if (!base_address || length == 0) return false;
  const uintptr_t req_start = AlignDown(reinterpret_cast<uintptr_t>(base_address), kPageSize);
  const uintptr_t req_end = AlignUp(reinterpret_cast<uintptr_t>(base_address) + length, kPageSize);
  const size_t req_len = req_end - req_start;

  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  const int view_idx = FindViewLocked(s, req_start, req_len);
  if (view_idx < 0) return false;

  const auto& view = s.views[static_cast<size_t>(view_idx)];
  const size_t file_start = view.file_offset + (req_start - view.base);
  const size_t file_end = file_start + req_len;

  // Clear tracked non-default page protections in [file_start, file_end) across
  // all aliasing views. Partial decommits of live tile chunks are zeroed in
  // place via code_alias WITHOUT punching 4 KiB SVC 0x75 holes (preventing
  // KMemoryBlock fragmentation on alloc/free churn).
  for (size_t vi = 0; vi < s.views.size(); ++vi) {
    const auto& v = s.views[vi];
    if (v.length == 0) continue;
    const size_t ov_fs = std::max(file_start, v.file_offset);
    const size_t ov_fe = std::min(file_end, v.file_offset + v.length);
    if (ov_fs < ov_fe) {
      const uintptr_t v_start = v.base + (ov_fs - v.file_offset);
      const uintptr_t v_end = v.base + (ov_fe - v.file_offset);
      for (auto pit = s.page_access.lower_bound(v_start);
           pit != s.page_access.end() && pit->first < v_end;) {
        pit = s.page_access.erase(pit);
      }
    }
  }

  // Release chunks wholly contained in [file_start, file_end), and zero the
  // overlapped byte slice of any partially-overlapping chunk in place via
  // code_alias so a subsequent CommitGuestRange always observes zeroed pages.
  std::vector<size_t> to_remove;
  auto cit = s.chunks.upper_bound(file_start);
  if (cit != s.chunks.begin()) {
    auto prev = std::prev(cit);
    if (prev->second.file_offset + prev->second.length > file_start) {
      cit = prev;
    }
  }
  for (; cit != s.chunks.end() && cit->second.file_offset < file_end; ++cit) {
    const auto& c = cit->second;
    const size_t c_end = c.file_offset + c.length;
    if (c.file_offset >= file_start && c_end <= file_end) {
      to_remove.push_back(c.file_offset);
    } else if (c.file_offset < file_end && c_end > file_start) {
      const size_t ov_s = std::max(c.file_offset, file_start);
      const size_t ov_e = std::min(c_end, file_end);
      if (ov_s < ov_e && c.code_alias != 0) {
        std::memset(
            reinterpret_cast<uint8_t*>(c.code_alias) + (ov_s - c.file_offset),
            0, ov_e - ov_s);
      }
    }
  }

  for (size_t off : to_remove) {
    for (auto it = s.mapped.begin(); it != s.mapped.end();) {
      if (it->second.chunk_file_offset == off) {
        UnmapSpanLocked(s, it->second);
        it = s.mapped.erase(it);
      } else {
        ++it;
      }
    }
    auto rit = s.chunks.find(off);
    if (rit != s.chunks.end()) {
      if (s.committed_bytes >= rit->second.length) {
        s.committed_bytes -= rit->second.length;
      } else {
        s.committed_bytes = 0;
      }
      ReleaseChunkBackingLocked(s, rit->second);
      s.chunks.erase(rit);
    }
  }
  return true;
}

bool ProtectGuestRange(void* base_address, size_t length,
                       rex::memory::PageAccess access,
                       rex::memory::PageAccess* out_old_access) {
  if (!base_address || length == 0) return false;
  const uintptr_t req_start = AlignDown(reinterpret_cast<uintptr_t>(base_address), kPageSize);
  const uintptr_t req_end = AlignUp(reinterpret_cast<uintptr_t>(base_address) + length, kPageSize);
  const size_t req_len = req_end - req_start;

  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  const int view_idx = FindViewLocked(s, req_start, req_len);
  if (view_idx < 0) return false;

  if (out_old_access) {
    auto it = s.page_access.find(req_start);
    *out_old_access = (it != s.page_access.end())
                          ? it->second
                          : rex::memory::PageAccess::kReadWrite;
  }

  auto update_page_access = [&]() {
    if (access == rex::memory::PageAccess::kReadWrite) {
      for (auto it = s.page_access.lower_bound(req_start);
           it != s.page_access.end() && it->first < req_end;) {
        it = s.page_access.erase(it);
      }
    } else {
      for (uintptr_t p = req_start; p < req_end; p += kPageSize) {
        s.page_access[p] = access;
      }
    }
  };

  // Horizon OS disallows SVC 0x73 on SVC 0x74 MemState_MappedMemory (returns
  // 0xD401 on real Switch and throws InvalidOperationException on Ryujinx).
  // Use unmap-on-kNoAccess / lazy-remap-on-kReadWrite directly so guard pages
  // & MMIO ranges fault cleanly into fh1_exception_handler with zero invalid SVCs.
  s.perm_mode.store(static_cast<uint32_t>(PermMode::kUnmapFallback),
                    std::memory_order_release);
  update_page_access();
  if (access == rex::memory::PageAccess::kNoAccess) {
    // Unmap ONLY the exact [req_start, req_end) sub-range, splitting any
    // enclosing 2 MiB span so sibling pages stay mapped.
    UnmapRangeInViewLocked(s, static_cast<size_t>(view_idx), req_start, req_end);
    return true;
  }

  // If upgrading from kNoAccess -> readable/writable under kUnmapFallback,
  // eagerly remap covering backing chunks (so OS/FS IPC reads don't fault).
  const auto& view = s.views[static_cast<size_t>(view_idx)];
  const size_t file_start = view.file_offset + (req_start - view.base);
  const size_t file_end = file_start + req_len;
  for (auto it = s.chunks.upper_bound(file_start); ;) {
    if (it != s.chunks.begin()) {
      auto prev = std::prev(it);
      if (prev->second.file_offset + prev->second.length > file_start) {
        it = prev;
      }
    }
    while (it != s.chunks.end() && it->second.file_offset < file_end) {
      (void)MapChunkIntoViewLocked(s, static_cast<size_t>(view_idx),
                                   it->second, access);
      if (g_eager_mirror_map.load(std::memory_order_acquire)) {
        const size_t cs = it->second.file_offset;
        const size_t ce = cs + it->second.length;
        for (size_t vi = 0; vi < s.views.size(); ++vi) {
          if (vi == static_cast<size_t>(view_idx) || s.views[vi].length == 0) continue;
          if (cs < s.views[vi].file_offset + s.views[vi].length &&
              s.views[vi].file_offset < ce) {
            (void)MapChunkIntoViewLocked(s, vi, it->second, access);
          }
        }
      }
      ++it;
    }
    break;
  }
  return true;
}

bool RexGmFaultIn(uint64_t fault_address) {
  if (!IsInGuestWindow(reinterpret_cast<const void*>(fault_address), 1)) {
    return false;
  }
  const uintptr_t page = AlignDown(static_cast<uintptr_t>(fault_address), kPageSize);
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);

  const int view_idx = FindViewLocked(s, page, kPageSize);
  if (view_idx < 0) return false;

  // Never silently re-map a page explicitly protected with kNoAccess (let it
  // pass through to registered ExceptionHandler callbacks such as MMIOHandler).
  if (auto pit = s.page_access.find(page);
      pit != s.page_access.end() && pit->second == rex::memory::PageAccess::kNoAccess) {
    return false;
  }

  if (IsPageMappedInViewLocked(s, static_cast<size_t>(view_idx), page)) {
    return false;  // Already mapped -> permission fault (e.g. write-watch), pass to handlers.
  }

  const auto& view = s.views[static_cast<size_t>(view_idx)];
  const size_t file_off = view.file_offset + (page - view.base);

  auto it = s.chunks.upper_bound(file_off);
  if (it != s.chunks.begin()) {
    auto prev = std::prev(it);
    if (file_off >= prev->second.file_offset &&
        file_off < prev->second.file_offset + prev->second.length) {
      return MapChunkIntoViewLocked(s, static_cast<size_t>(view_idx), prev->second,
                                    rex::memory::PageAccess::kReadWrite);
    }
  }

  // Demand-zero fallback for the raw GPU physical view (0x100000000..+512 MiB):
  // replaces xmemory.cpp's eager 512 MiB pre-commit on Switch with 1 MiB
  // slab-backed on-demand zero tiles so GPU TranslatePhysical reads never fault.
  if (view.base == s.window_base + 0x100000000ULL &&
      file_off >= 0x100000000ULL && file_off < 0x120000000ULL) {
    constexpr size_t kDemandZeroGran = kGuestTileSize;
    size_t dz_start = std::max(AlignDown(file_off, kDemandZeroGran), view.file_offset);
    size_t dz_end = std::min(dz_start + kDemandZeroGran, view.file_offset + view.length);
    if (it != s.chunks.begin()) {
      auto prev = std::prev(it);
      dz_start = std::max(dz_start, prev->second.file_offset + prev->second.length);
    }
    if (it != s.chunks.end()) {
      dz_end = std::min(dz_end, it->second.file_offset);
    }
    if (dz_start <= file_off && dz_end > file_off) {
      const size_t dz_len = dz_end - dz_start;
      BackingChunk chunk{dz_start, dz_len, kInvalidSlabIdx, 0, 0};
      auto [ins_it, ok] = s.chunks.emplace(dz_start, chunk);
      if (!ok) {
        return false;
      }
      s.committed_bytes += dz_len;
      if (!MapChunkIntoViewLocked(s, static_cast<size_t>(view_idx), ins_it->second,
                                  rex::memory::PageAccess::kReadWrite)) {
        if (s.committed_bytes >= dz_len) {
          s.committed_bytes -= dz_len;
        } else {
          s.committed_bytes = 0;
        }
        ReleaseChunkBackingLocked(s, ins_it->second);
        s.chunks.erase(ins_it);
        return false;
      }
      return true;
    }
  }

  return false;  // Not committed -> real access violation.
}

void SetEagerMirrorMapping(bool enable) {
  g_eager_mirror_map.store(enable, std::memory_order_release);
}

GuestMemoryStats GetStats() {
  State& s = GetState();
  std::lock_guard<std::mutex> lock(s.mutex);
  GuestMemoryStats out;
  out.window_base = s.window_base;
  out.window_size = s.window_size;
  out.committed_bytes = s.committed_bytes;
  out.mapped_bytes = s.mapped_bytes;
  out.backing_chunks = static_cast<uint32_t>(s.chunks.size());
  out.registered_views = static_cast<uint32_t>(s.views.size());
  out.last_svc_error = s.last_svc_error;
  out.perm_mode = static_cast<PermMode>(s.perm_mode.load(std::memory_order_acquire));
  out.code_alias_slabs = static_cast<uint32_t>(CountLiveSlabsLocked(s));
  out.mapped_spans = static_cast<uint32_t>(s.mapped.size());
  return out;
}

}  // namespace fh1::switch_mem
