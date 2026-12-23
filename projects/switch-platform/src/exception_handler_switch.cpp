// SPDX-License-Identifier: BSD-3-Clause
// exception_handler_switch.cpp -- Horizon OS rex::arch::ExceptionHandler backend.
//
// Connects the NEON-safe two-phase __libnx_exception_entry trampoline
// (exception_entry_neon.s) to:
//   1. fh1::switch_mem::RexGmFaultIn (lazy multi-view guest memory mapping)
//   2. rex::arch::ExceptionHandler registered callbacks (MMIOHandler, write-watch)

#include <rex/exception_handler.h>
#include <rex/memory/utils.h>

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

#include "guest_memory_switch.h"

extern "C" void fh1_switch_boot_log_line(const char* line);
extern "C" char _start[];

namespace {

// Must match exception_entry_neon.s byte-for-byte.
struct alignas(16) Fh1ExceptionFrame {
  uint32_t error_desc;
  uint32_t slot_id;
  uint32_t fpcr;
  uint32_t fpsr;
  uint64_t x[29];
  uint64_t fp;
  uint64_t lr;
  uint64_t sp;
  uint64_t pc;
  uint64_t padding;
  uint8_t q[32][16];
  uint32_t pstate;
  uint32_t afsr0;
  uint32_t afsr1;
  uint32_t esr;
  uint64_t far;
};

static_assert(offsetof(Fh1ExceptionFrame, fpcr) == 0x008);
static_assert(offsetof(Fh1ExceptionFrame, fpsr) == 0x00C);
static_assert(offsetof(Fh1ExceptionFrame, x) == 0x010);
static_assert(offsetof(Fh1ExceptionFrame, fp) == 0x0F8);
static_assert(offsetof(Fh1ExceptionFrame, lr) == 0x100);
static_assert(offsetof(Fh1ExceptionFrame, sp) == 0x108);
static_assert(offsetof(Fh1ExceptionFrame, pc) == 0x110);
static_assert(offsetof(Fh1ExceptionFrame, q) == 0x120);
static_assert(offsetof(Fh1ExceptionFrame, pstate) == 0x320);
static_assert(offsetof(Fh1ExceptionFrame, esr) == 0x32C);
static_assert(offsetof(Fh1ExceptionFrame, far) == 0x330);

constexpr size_t kMaxHandlers = 8;
std::pair<rex::arch::ExceptionHandler::Handler, void*> g_handlers[kMaxHandlers] = {};

// Horizon ThreadExceptionDesc values (switch/arm/thread_context.h).
constexpr uint32_t kDescInstructionAbort = ThreadExceptionDesc_InstructionAbort;  // 0x100
constexpr uint32_t kDescDataAbort        = ThreadExceptionDesc_Other;             // 0x101 (Data Abort, EC 0x24/0x25)
constexpr uint32_t kDescUnalignedPc      = ThreadExceptionDesc_MisalignedPC;      // 0x102
constexpr uint32_t kDescUnalignedSp      = ThreadExceptionDesc_MisalignedSP;      // 0x103
constexpr uint32_t kDescTrap             = ThreadExceptionDesc_Trap;              // 0x104 (Uncategorized / UDF / IllegalState)

void WriteCrashDump(const Fh1ExceptionFrame* f) {
  if (!f) return;
  const uintptr_t nro_base = reinterpret_cast<uintptr_t>(_start);
  const uint64_t pc_off = (f->pc >= nro_base) ? (f->pc - nro_base) : 0ULL;
  const uint64_t lr_off = (f->lr >= nro_base) ? (f->lr - nro_base) : 0ULL;
  const uintptr_t gbase = reinterpret_cast<uintptr_t>(fh1::switch_mem::GuestWindowBase());
  const size_t gsize = fh1::switch_mem::GuestWindowSize();
  const bool far_in_guest = (gbase && f->far >= gbase && f->far < gbase + gsize);
  const uint64_t guest_off = far_in_guest ? (f->far - gbase) : 0ULL;

  char dbg[320];
  const int n = std::snprintf(
      dbg, sizeof(dbg),
      "[fh1-exc] unhandled desc=0x%08X esr=0x%08X ec=0x%02X far=0x%016llX "
      "pc=0x%016llX(+0x%llX) lr=0x%016llX(+0x%llX) goff=0x%llX\n",
      f->error_desc, f->esr, (f->esr >> 26) & 0x3Fu,
      static_cast<unsigned long long>(f->far),
      static_cast<unsigned long long>(f->pc),
      static_cast<unsigned long long>(pc_off),
      static_cast<unsigned long long>(f->lr),
      static_cast<unsigned long long>(lr_off),
      static_cast<unsigned long long>(guest_off));
  if (n > 0) {
    svcOutputDebugString(dbg, static_cast<u64>(std::min<int>(n, static_cast<int>(sizeof(dbg) - 1))));
  }
  char sbuf[320];
  std::snprintf(sbuf, sizeof(sbuf),
                "[fh1-switch] fatal.exception desc=0x%08X esr=0x%08X ec=0x%02X "
                "far=0x%016llX guest=%d:0x%09llX pc_off=0x%llX lr_off=0x%llX sp=0x%016llX",
                f->error_desc, f->esr, (f->esr >> 26) & 0x3Fu,
                static_cast<unsigned long long>(f->far),
                far_in_guest ? 1 : 0,
                static_cast<unsigned long long>(guest_off),
                static_cast<unsigned long long>(pc_off),
                static_cast<unsigned long long>(lr_off),
                static_cast<unsigned long long>(f->sp));
  fh1_switch_boot_log_line(sbuf);

  std::FILE* cf = std::fopen("sdmc:/switch/fh1/logs/fh1_crash.log", "w");
  if (!cf) {
    cf = std::fopen("sdmc:/fh1_crash.log", "w");
  }
  if (cf) {
    std::fprintf(cf, "=== FH1-Switch Unhandled Horizon Exception ===\n");
    std::fprintf(cf, "error_desc=0x%08X esr=0x%08X ec=0x%02X far=0x%016llX\n",
                 f->error_desc, f->esr, (f->esr >> 26) & 0x3Fu,
                 static_cast<unsigned long long>(f->far));
    std::fprintf(cf, "pc=0x%016llX (nro+0x%llX) lr=0x%016llX (nro+0x%llX) sp=0x%016llX fp=0x%016llX pstate=0x%08X\n",
                 static_cast<unsigned long long>(f->pc),
                 static_cast<unsigned long long>(pc_off),
                 static_cast<unsigned long long>(f->lr),
                 static_cast<unsigned long long>(lr_off),
                 static_cast<unsigned long long>(f->sp),
                 static_cast<unsigned long long>(f->fp),
                 f->pstate);
    std::fprintf(cf, "guest_window=0x%016llX..+0x%llX",
                 static_cast<unsigned long long>(gbase),
                 static_cast<unsigned long long>(gsize));
    if (far_in_guest) {
      std::fprintf(cf, " guest_offset=0x%09llX\n",
                   static_cast<unsigned long long>(guest_off));
    } else {
      std::fprintf(cf, " (outside guest window)\n");
    }
    for (int r = 0; r < 29; r += 2) {
      if (r + 1 < 29) {
        std::fprintf(cf, "X%02d=0x%016llX  X%02d=0x%016llX\n",
                     r, static_cast<unsigned long long>(f->x[r]),
                     r + 1, static_cast<unsigned long long>(f->x[r + 1]));
      } else {
        std::fprintf(cf, "X%02d=0x%016llX\n",
                     r, static_cast<unsigned long long>(f->x[r]));
      }
    }
    std::fflush(cf);
    std::fclose(cf);
  }
}

}  // namespace

namespace rex::arch {

extern "C" void __libnx_exception_entry();
extern "C" void fh1_neon_exception_trampoline_anchor();

static volatile uintptr_t g_neon_trampoline_pin = 0;

void ExceptionHandler::Install(Handler fn, void* data) {
  // Pin exception_entry_neon.o out of libfh1_switch_platform.a so its strong
  // __libnx_exception_entry always overrides libnx's weak crt0 default.
  g_neon_trampoline_pin =
      reinterpret_cast<uintptr_t>(&fh1_neon_exception_trampoline_anchor);
  for (size_t i = 0; i < kMaxHandlers; ++i) {
    if (!g_handlers[i].first) {
      g_handlers[i].first = fn;
      g_handlers[i].second = data;
      return;
    }
  }
}

void ExceptionHandler::Uninstall(Handler fn, void* data) {
  for (size_t i = 0; i < kMaxHandlers; ++i) {
    if (g_handlers[i].first == fn && g_handlers[i].second == data) {
      for (; i + 1 < kMaxHandlers; ++i) {
        g_handlers[i] = g_handlers[i + 1];
      }
      g_handlers[kMaxHandlers - 1] = {nullptr, nullptr};
      return;
    }
  }
}

}  // namespace rex::arch

extern "C" bool fh1_exception_trampoline_is_neon_safe() {
  return reinterpret_cast<uintptr_t>(&rex::arch::__libnx_exception_entry) ==
         reinterpret_cast<uintptr_t>(&rex::arch::fh1_neon_exception_trampoline_anchor);
}

extern "C" int fh1_exception_handler(void* raw_frame) {
  auto* f = static_cast<Fh1ExceptionFrame*>(raw_frame);
  if (!f) return 0;

  // Dispatch primarily on ARM64 ESR_EL1 Exception Class (EC = ESR[31:26]),
  // falling back to Horizon error_desc only when ESR == 0 (synthetic tests).
  // Relying on error_desc alone misclassifies exceptions across Horizon/Mesosphere
  // variants (e.g. UDF EC=0x00 vs Data Abort EC=0x24 both arriving under 0x101/0x104).
  const uint32_t ec = (f->esr >> 26) & 0x3Fu;
  const bool is_esr_data_abort = ((ec & 0x3Eu) == 0x24u);  // 0x24 (EL0) / 0x25 (EL1)
  const bool is_esr_insn_abort = ((ec & 0x3Eu) == 0x20u);  // 0x20 (EL0) / 0x21 (EL1)
  const bool is_esr_illegal    = (f->esr != 0 && ec == 0x00u);  // Uncategorized / UDF
  const bool is_data_abort =
      is_esr_data_abort ||
      (f->esr == 0 && (f->error_desc == kDescDataAbort ||
                       f->error_desc == kDescUnalignedPc ||
                       f->error_desc == kDescUnalignedSp));
  const bool is_insn_abort =
      is_esr_insn_abort || (f->esr == 0 && f->error_desc == kDescInstructionAbort);
  const bool is_illegal =
      is_esr_illegal || (f->esr == 0 && f->error_desc == kDescTrap);

  // 1. Fast-path: demand-map committed guest views via SVC 0x74 before invoking
  //    higher-level access-violation callbacks.
  if (is_data_abort || is_insn_abort) {
    if (fh1::switch_mem::RexGmFaultIn(f->far)) {
      return 1;
    }
  }

  // 2. Populate ShiftGlue's ARM64 HostThreadContext & Exception object.
  rex::arch::HostThreadContext ctx{};
  std::memcpy(ctx.x, f->x, sizeof(f->x));
  ctx.x[29] = f->fp;
  ctx.x[30] = f->lr;
  ctx.sp = f->sp;
  ctx.pc = f->pc;
  ctx.pstate = f->pstate;
  ctx.fpcr = f->fpcr;
  ctx.fpsr = f->fpsr;
  static_assert(sizeof(ctx.v) == sizeof(f->q));
  std::memcpy(ctx.v, f->q, sizeof(ctx.v));

  rex::arch::Exception ex{};
  if (is_data_abort || is_insn_abort) {
    using Op = rex::arch::Exception::AccessViolationOperation;
    Op op = Op::kUnknown;
    if (is_data_abort) {
      if (is_esr_data_abort) {
        op = ((f->esr & (1u << 6)) != 0) ? Op::kWrite : Op::kRead;
      } else if (f->pc != 0 && (f->pc & 3u) == 0 &&
                 rex::memory::IsHostReadable(reinterpret_cast<const void*>(f->pc))) {
        bool is_store = false;
        if (rex::arch::IsArm64LoadPrefetchStore(
                *reinterpret_cast<const uint32_t*>(f->pc), is_store)) {
          op = is_store ? Op::kWrite : Op::kRead;
        }
      }
    } else {
      op = Op::kRead;
    }
    ex.InitializeAccessViolation(&ctx, f->far, op);
  } else if (is_illegal) {
    ex.InitializeIllegalInstruction(&ctx);
  } else {
    WriteCrashDump(f);
    return 0;
  }

  for (size_t i = 0; i < kMaxHandlers && g_handlers[i].first; ++i) {
    if (g_handlers[i].first(&ex, g_handlers[i].second)) {
      // Unconditionally propagate the full ARM64 context back into the frame
      // for Phase 3 restore so both Modify* proxies and direct ctx edits persist.
      std::memcpy(f->x, ctx.x, sizeof(f->x));
      f->fp = ctx.x[29];
      f->lr = ctx.x[30];
      std::memcpy(f->q, ctx.v, sizeof(f->q));
      f->pc = ctx.pc;
      f->sp = ctx.sp;
      f->pstate = static_cast<uint32_t>(ctx.pstate);
      f->fpcr = ctx.fpcr;
      f->fpsr = ctx.fpsr;
      return 1;
    }
  }

  WriteCrashDump(f);
  return 0;
}
