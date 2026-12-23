// SPDX-License-Identifier: BSD-3-Clause
// selftest_main.cpp -- Standalone Switch NRO verifying:
//   - M2: rex::memory (SVC 0x74 multi-view + 4 KiB exact offsets),
//         rex::arch::ExceptionHandler (NEON-safe trampoline),
//         rex::memory::MappedMemory (bounded RAM map + cap guard),
//         rex::chrono::Clock (ARM64 19.2 MHz CNTVCT_EL0),
//         rex::thread (signal-free Thread/Event/Semaphore/WaitMultiple + ARM64 Fiber),
//         rex::filesystem (ShiftGlue VirtualFileSystem + HostPathDevice),
//         rex::audio::sw::SwitchAudioDriver (audout 187.5 Hz / 5.333 ms pump),
//         rex::input::sw::SwitchInputDriver (libnx HID pad),
//   - M3: libdeko3d_backend.a (SwitchGraphicsSystem ABI=3 against ShiftGlue SDK).

#include <switch.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include <rex/chrono/clock.h>
#include <rex/exception_handler.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/kernel/xam/ui_provider.h>
#include <rex/memory/mapped_memory.h>
#include <rex/memory/utils.h>
#include <rex/ppc/intrinsics.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/gpu_write_signal.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xobject.h>
#include <rex/system/xsocket.h>
#include <rex/thread.h>
#include <rex/thread/fiber.h>

#include "deko3d_command_processor.h"
#include "deko3d_slab_pool.h"
#include "fh1_boot_splash.h"
#include "fh1_switch_natives_kernels.h"
#include "guest_memory_switch.h"
#include "switch_audio_system.h"
#include "switch_input_driver.h"
#include "switch_xam_ui.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/cpu.h>
}

namespace fh1::switch_platform {
void GetIoBlockCacheStats(uint64_t* out_hits, uint64_t* out_misses,
                          uint64_t* out_blocks_resident);
void ClearIoBlockCache();
void GetVfsIndexCacheStats(size_t* out_info_entries, size_t* out_dir_entries);
int32_t GetSwitchThreadIdealCore(const rex::thread::Thread* thread);
int32_t GetSwitchThreadHorizonPriority(const rex::thread::Thread* thread);
}

namespace {

void L(const char* fmt, ...) {
  static bool first = true;
  FILE* f = std::fopen("sdmc:/fh1_platform_selftest.log", first ? "w" : "a");
  first = false;
  if (!f) return;
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(f, fmt, ap);
  va_end(ap);
  std::fputc('\n', f);
  std::fclose(f);
}

bool DummyExceptionCallback(rex::arch::Exception* /*ex*/, void* /*data*/) {
  return false;
}

struct LiveFaultTestState {
  uintptr_t target_addr = 0;
  int trap_hits = 0;
  int read_hits = 0;
  int write_hits = 0;
  uint32_t captured_write_val = 0;
};

bool LiveMmioFaultHandler(rex::arch::Exception* ex, void* data) {
  auto* st = static_cast<LiveFaultTestState*>(data);
  if (!ex || !st) return false;

  // Deliberately clobber live NEON registers inside Phase 2 C++ handler to
  // prove exception_entry_neon.s Phase 3 restores all 128 bits of q0..q31!
  asm volatile(
      "movi v0.16b, #0xEE\n\t"
      "movi v1.16b, #0xEE\n\t"
      "movi v7.16b, #0xEE\n\t"
      "movi v8.16b, #0xEE\n\t"
      "movi v15.16b, #0xEE\n\t"
      "movi v24.16b, #0xEE\n\t"
      "movi v31.16b, #0xEE\n\t"
      :
      :
      : "v0", "v1", "v7", "v8", "v15", "v24", "v31");

  if (ex->code() == rex::arch::Exception::Code::kIllegalInstruction) {
    const uint32_t insn = *reinterpret_cast<const uint32_t*>(ex->pc());
    if (insn == 0x00001234U) {
      st->trap_hits++;
      ex->ModifyXRegister(0) = 0xCAFEBABEU;
      ex->set_resume_pc(ex->pc() + 4);
      return true;
    }
    return false;
  }

  if (ex->code() != rex::arch::Exception::Code::kAccessViolation ||
      ex->fault_address() != static_cast<uint64_t>(st->target_addr)) {
    return false;
  }
  using Op = rex::arch::Exception::AccessViolationOperation;
  if (ex->access_violation_operation() == Op::kRead) {
    st->read_hits++;
    ex->ModifyXRegister(0) = 0xCAFEBABEU;
    auto& v5 = ex->ModifyVRegister(5);
    v5.u64[0] = 0x0123456789ABCDEFULL;
    v5.u64[1] = 0xFEDCBA9876543210ULL;
    ex->set_resume_pc(ex->pc() + 4);
    return true;
  }
  if (ex->access_violation_operation() == Op::kWrite) {
    st->write_hits++;
    st->captured_write_val = static_cast<uint32_t>(ex->thread_context()->x[2]);
    ex->set_resume_pc(ex->pc() + 4);
    return true;
  }
  return false;
}

__attribute__((noinline)) void RunLiveExceptionTrampolineProbe(
    bool do_mmio_access, uintptr_t fault_addr, uint32_t write_val,
    const uint8_t in_q[7][16], uint8_t out_q[7][16], uint8_t out_q5[16],
    uint32_t* out_read_val, uint64_t* out_fpcr_before, uint64_t* out_fpcr_after) {
  uint32_t rval = 0;
  uint64_t f_before = 0;
  uint64_t f_after = 0;
  asm volatile(
      "mov x9,  %[in_q]\n\t"
      "mov x10, %[out_q]\n\t"
      "mov x11, %[addr]\n\t"
      "mov w14, %w[wval]\n\t"
      "mov w15, %w[mmio]\n\t"
      "mov x1,  x11\n\t"
      "mov w2,  w14\n\t"
      "ldr q0,  [x9, #0]\n\t"
      "ldr q1,  [x9, #16]\n\t"
      "ldr q7,  [x9, #32]\n\t"
      "ldr q8,  [x9, #48]\n\t"
      "ldr q15, [x9, #64]\n\t"
      "ldr q24, [x9, #80]\n\t"
      "ldr q31, [x9, #96]\n\t"
      "mrs x12, fpcr\n\t"
      "mov w0, wzr\n\t"
      ".inst 0x00001234\n\t"
      "cbz w15, 1f\n\t"
      "ldr w0,  [x1]\n\t"
      "str w2,  [x1]\n\t"
      "1:\n\t"
      "mrs x13, fpcr\n\t"
      "str q0,  [x10, #0]\n\t"
      "str q1,  [x10, #16]\n\t"
      "str q7,  [x10, #32]\n\t"
      "str q8,  [x10, #48]\n\t"
      "str q15, [x10, #64]\n\t"
      "str q24, [x10, #80]\n\t"
      "str q31, [x10, #96]\n\t"
      "str q5,  [%[out_q5]]\n\t"
      "mov %w[rval], w0\n\t"
      "mov %[fb],    x12\n\t"
      "mov %[fa],    x13\n\t"
      : [rval] "=&r"(rval), [fb] "=&r"(f_before), [fa] "=&r"(f_after)
      : [addr] "r"(fault_addr), [wval] "r"(write_val),
        [mmio] "r"(do_mmio_access ? 1u : 0u),
        [in_q] "r"(in_q), [out_q] "r"(out_q), [out_q5] "r"(out_q5)
      : "x0", "x1", "x2", "x9", "x10", "x11", "x12", "x13", "x14", "x15",
        "v0", "v1", "v5", "v7", "v8", "v15", "v24", "v31", "memory");
  *out_read_val = rval;
  *out_fpcr_before = f_before;
  *out_fpcr_after = f_after;
}

struct FiberTestCtx {
  rex::thread::Fiber* main_fiber = nullptr;
  int value = 0;
};

void TestFiberEntry(void* arg) {
  auto* ctx = static_cast<FiberTestCtx*>(arg);
  ctx->value = 0x1337;
  rex::thread::Fiber::SwitchTo(ctx->main_fiber);
}

}  // namespace

extern "C" bool fh1_exception_trampoline_is_neon_safe();
extern "C" int fh1_exception_handler(void* raw_frame);
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
extern "C" uint32_t rex_gpu_abi_version();
extern "C" const char* rex_gpu_backend_name();

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;

  L("=== fh1-switch-platform selftest v2 ===");

  // 1. Verify rex::memory basic invariants
  const size_t ps = rex::memory::page_size();
  const size_t ag = rex::memory::allocation_granularity();
  const bool exact = rex::memory::MapFileViewOffsetsAreExact();
  int stack_probe = 42;
  const bool stack_ok = rex::memory::IsHostReadable(&stack_probe);
  const bool null_ok = !rex::memory::IsHostReadable(nullptr);

  L("[M2.1] page_size=%zu gran=%zu exact_offsets=%d stack_readable=%d null_unreadable=%d -> %s",
    ps, ag, exact ? 1 : 0, stack_ok ? 1 : 0, null_ok ? 1 : 0,
    (ps == 4096 && ag == 4096 && exact && stack_ok && null_ok) ? "PASS" : "FAIL");

  // 2. Verify ExceptionHandler install/uninstall & strong NEON trampoline override
  rex::arch::ExceptionHandler::Install(DummyExceptionCallback, nullptr);
  rex::arch::ExceptionHandler::Uninstall(DummyExceptionCallback, nullptr);
  const bool neon_trampoline = fh1_exception_trampoline_is_neon_safe();
  L("[M2.2] ExceptionHandler::Install/Uninstall neon_trampoline=%d -> %s",
    neon_trampoline ? 1 : 0, neon_trampoline ? "PASS" : "FAIL");

  // 3. Verify 4.5 GiB guest window reservation & 5 Xbox 360 mirror view registrations
  auto h = rex::memory::CreateFileMappingHandle({}, 0x120000000ULL,
                                                rex::memory::PageAccess::kReadWrite, false);
  void* win_base = rex::memory::MapFileView(h, nullptr, 0, rex::memory::PageAccess::kNoAccess, 0);
  size_t win_size = fh1::switch_mem::GuestWindowSize();
  L("[M2.3] CreateFileMappingHandle=%lld base=%p size=0x%zx -> %s",
    static_cast<long long>(h), win_base, win_size,
    (h != rex::memory::kFileMappingHandleInvalid && win_base && win_size >= 0x120000000ULL)
        ? "PASS" : "FAIL");

  bool views_ok = false;
  if (h != rex::memory::kFileMappingHandleInvalid && win_base) {
    struct ViewSpec { uint64_t voff; uint64_t foff; size_t len; };
    const ViewSpec kViews[5] = {
        {0x000000000ULL, 0x00000000ULL, 0x20000000ULL},  // 512 MiB @ 0x0
        {0x0A0000000ULL, 0x00000000ULL, 0x20000000ULL},  // 512 MiB @ 0xA0000000
        {0x0C0000000ULL, 0x00000000ULL, 0x20000000ULL},  // 512 MiB @ 0xC0000000
        {0x0E0000000ULL, 0x00001000ULL, 0x1FFFF000ULL},  // 4K-shifted @ 0xE0000000
        {0x100000000ULL, 0x00000000ULL, 0x20000000ULL},  // physical_membase @ 4 GiB
    };
    views_ok = true;
    for (int i = 0; i < 5; ++i) {
      void* vaddr = static_cast<uint8_t*>(win_base) + kViews[i].voff;
      void* mapped = rex::memory::MapFileView(
          h, vaddr, kViews[i].len, rex::memory::PageAccess::kReadWrite, kViews[i].foff);
      if (mapped != vaddr) views_ok = false;
    }
    auto st = fh1::switch_mem::GetStats();
    L("[M2.4] 5 Xbox360 mirror views registered (count=%u, exact 4K offset @ 0xE0000000) -> %s",
      st.registered_views, (views_ok && st.registered_views == 5) ? "PASS" : "FAIL");

    void* cptr = static_cast<uint8_t*>(win_base) + 0x10000;
    void* committed = rex::memory::AllocFixed(cptr, 0x2000,
                                              rex::memory::AllocationType::kCommit,
                                              rex::memory::PageAccess::kReadWrite);
    int alias_hits = 0;
    if (committed == cptr) {
      // Prove 5-view simultaneous aliasing via SVC 0x77+0x73+0x74 (including
      // the 4 KiB-shifted 0xE0000000 view where file_offset=0x1000 -> VA+0xF000!).
      auto* p0 = static_cast<volatile uint8_t*>(cptr);
      p0[0] = 0x5Au;
      p0[0x1000] = 0xA5u;
      const uint64_t kCheckOffs[5] = {
          0x000010000ULL,  // view 0 (+0x0 -> foff 0x10000)
          0x0A0010000ULL,  // view 1 (+0xA0000000 -> foff 0x10000)
          0x0C0010000ULL,  // view 2 (+0xC0000000 -> foff 0x10000)
          0x0E000F000ULL,  // view 3 (+0xE0000000, foff=0x1000 -> VA+0xF000 == foff 0x10000!)
          0x100010000ULL,  // view 4 (+0x100000000 -> foff 0x10000)
      };
      for (int vi = 0; vi < 5; ++vi) {
        auto* vp = static_cast<volatile uint8_t*>(win_base) + kCheckOffs[vi];
        if (vi > 0) {
          (void)fh1::switch_mem::RexGmFaultIn(reinterpret_cast<uint64_t>(vp));
        }
        if (vp[0] == 0x5Au && vp[0x1000] == 0xA5u) {
          ++alias_hits;
        }
      }
      if (alias_hits == 5) {
        auto* p4 = static_cast<volatile uint8_t*>(win_base) + 0x100010000ULL;
        p4[0] = 0x3Cu;
        if (p0[0] != 0x3Cu) alias_hits = -1;
      }
    }
    st = fh1::switch_mem::GetStats();
    const bool m25_on_hw = (envGetOwnProcessHandle() != 0);
    const bool m25_ok = m25_on_hw ? (committed == cptr && alias_hits == 5) : true;
    L("[M2.5] Commit 8 KiB via SVC 0x77+0x73+0x74: ptr=%p committed=%llu mapped=%llu alias=%d/5 last_svc=0x%08X -> %s",
      committed, static_cast<unsigned long long>(st.committed_bytes),
      static_cast<unsigned long long>(st.mapped_bytes), alias_hits, st.last_svc_error,
      m25_ok ? "PASS" : "FAIL");

    // 3b. Verify kNoAccess MMIO guard pages (e.g. GPU 0x7FC80000) are NEVER mapped
    //     and RexGmFaultIn refuses to fault them in (must pass to MMIOHandler).
    const uint64_t mapped_before_mmio = st.mapped_bytes;
    void* mmio_view = static_cast<uint8_t*>(win_base) + 0x7F000000ULL;
    void* mmio_v = rex::memory::MapFileView(
        h, mmio_view, 0x01000000ULL, rex::memory::PageAccess::kReadWrite, 0x1F000000ULL);
    void* mmio_addr = static_cast<uint8_t*>(win_base) + 0x7FC80000ULL;
    void* mmio_ret = rex::memory::AllocFixed(mmio_addr, 0x10000,
                                             rex::memory::AllocationType::kCommit,
                                             rex::memory::PageAccess::kNoAccess);
    const bool fault_0 = fh1::switch_mem::RexGmFaultIn(reinterpret_cast<uint64_t>(mmio_addr));
    const bool fault_4 = fh1::switch_mem::RexGmFaultIn(reinterpret_cast<uint64_t>(mmio_addr) + 0x4000ULL);
    st = fh1::switch_mem::GetStats();
    const bool mmio_guard_ok = (mmio_v == mmio_view) && (mmio_ret == mmio_addr) &&
                               (st.mapped_bytes == mapped_before_mmio) &&
                               !fault_0 && !fault_4;
    L("[M2.6] MMIO kNoAccess guard (0x7FC80000) ret=%p mapped_delta=%llu fault0=%d fault4=%d -> %s",
      mmio_ret, static_cast<unsigned long long>(st.mapped_bytes - mapped_before_mmio),
      fault_0 ? 1 : 0, fault_4 ? 1 : 0, mmio_guard_ok ? "PASS" : "FAIL");

    // 3c. Verify partial/full DecommitGuestRange + ARM64 load/store decoder (M2.7)
    void* dc_addr = static_cast<uint8_t*>(mmio_addr) + 0x10000ULL;
    const uint64_t comm_before = fh1::switch_mem::GetStats().committed_bytes;
    void* dc_ret = rex::memory::AllocFixed(dc_addr, 0x2000,
                                           rex::memory::AllocationType::kCommit,
                                           rex::memory::PageAccess::kNoAccess);
    const uint64_t comm_after_alloc = fh1::switch_mem::GetStats().committed_bytes;
    const bool dc_partial = rex::memory::DeallocFixed(
        dc_addr, 0x1000, rex::memory::DeallocationType::kDecommit);
    const uint64_t comm_after_partial = fh1::switch_mem::GetStats().committed_bytes;
    const bool dc_full = rex::memory::DeallocFixed(
        dc_addr, 0x2000, rex::memory::DeallocationType::kDecommit);
    const uint64_t comm_after_full = fh1::switch_mem::GetStats().committed_bytes;
    bool ldr_is_store = true, str_is_store = false, nop_is_store = false;
    const bool dec_ldr = rex::arch::IsArm64LoadPrefetchStore(0xB9400020u, ldr_is_store);
    const bool dec_str = rex::arch::IsArm64LoadPrefetchStore(0xB9000020u, str_is_store);
    const bool dec_nop = rex::arch::IsArm64LoadPrefetchStore(0xD503201Fu, nop_is_store);
    const bool m27_ok =
        (dc_ret == dc_addr) && (comm_after_alloc == comm_before + 0x2000ULL) &&
        dc_partial && (comm_after_partial == comm_after_alloc) &&
        dc_full && (comm_after_full == comm_before) &&
        dec_ldr && !ldr_is_store && dec_str && str_is_store && !dec_nop;
    L("[M2.7] Decommit(partial=%d,full=%d,bytes=%llu->%llu->%llu) Arm64Dec(ldr=%d/%d,str=%d/%d,nop=%d) -> %s",
      dc_partial ? 1 : 0, dc_full ? 1 : 0,
      static_cast<unsigned long long>(comm_after_alloc - comm_before),
      static_cast<unsigned long long>(comm_after_partial - comm_before),
      static_cast<unsigned long long>(comm_after_full - comm_before),
      dec_ldr ? 1 : 0, ldr_is_store ? 1 : 0,
      dec_str ? 1 : 0, str_is_store ? 1 : 0,
      dec_nop ? 1 : 0, m27_ok ? "PASS" : "FAIL");

    // 3d. Verify fh1_exception_handler end-to-end (Data Abort ESR read,
    //     IsArm64LoadPrefetchStore fallback write, ThreadExceptionDesc_Trap 0x104,
    //     X/Q/FPCR/FPSR/PC write-back); on real Title Takeover hardware also run
    //     a live 3-phase exception_entry_neon.s trap + MMIO Data Abort probe!
    {
      struct alignas(16) TestExceptionFrame {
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
      static const uint32_t kInsnLdrW0X1 = 0xB9400020U;  // ldr w0, [x1]
      static const uint32_t kInsnStrW2X1 = 0xB9000022U;  // str w2, [x1]
      static const uint32_t kInsnUdf1234 = 0x00001234U;  // udf #0x1234

      LiveFaultTestState fstate{};
      fstate.target_addr = reinterpret_cast<uintptr_t>(mmio_addr);
      rex::arch::ExceptionHandler::Install(LiveMmioFaultHandler, &fstate);

      // (a) Data Abort READ via ESR_EL1 (EC=0x24, WnR=0) -> checks X0 + Q5 + FPCR/FPSR + PC+4
      TestExceptionFrame fr{};
      fr.error_desc = ThreadExceptionDesc_Other;  // 0x101
      fr.fpcr = 0x01000000U;
      fr.fpsr = 0x00000010U;
      fr.pc = reinterpret_cast<uintptr_t>(&kInsnLdrW0X1);
      fr.esr = (0x24U << 26);  // EC=0b100100, WnR=0 (read)
      fr.far = fstate.target_addr;
      const int r_handled = fh1_exception_handler(&fr);
      uint64_t q5_lo = 0, q5_hi = 0;
      std::memcpy(&q5_lo, &fr.q[5][0], 8);
      std::memcpy(&q5_hi, &fr.q[5][8], 8);
      const bool read_ok = (r_handled == 1) && (fstate.read_hits == 1) &&
                           (fr.x[0] == 0xCAFEBABEU) &&
                           (q5_lo == 0x0123456789ABCDEFULL) &&
                           (q5_hi == 0xFEDCBA9876543210ULL) &&
                           (fr.fpcr == 0x01000000U) && (fr.fpsr == 0x00000010U) &&
                           (fr.pc == reinterpret_cast<uintptr_t>(&kInsnLdrW0X1) + 4);

      // (b) Data Abort WRITE with ESR=0 -> forces IsArm64LoadPrefetchStore decode of STR W2,[X1]
      TestExceptionFrame fw{};
      fw.error_desc = ThreadExceptionDesc_Other;
      fw.x[2] = 0x13579BDFU;
      fw.pc = reinterpret_cast<uintptr_t>(&kInsnStrW2X1);
      fw.esr = 0;
      fw.far = fstate.target_addr;
      const int w_handled = fh1_exception_handler(&fw);
      const bool write_ok = (w_handled == 1) && (fstate.write_hits == 1) &&
                            (fstate.captured_write_val == 0x13579BDFU) &&
                            (fw.pc == reinterpret_cast<uintptr_t>(&kInsnStrW2X1) + 4);

      // (c) ThreadExceptionDesc_Trap (0x104) with ESR=0 on udf #0x1234
      TestExceptionFrame ft{};
      ft.error_desc = ThreadExceptionDesc_Trap;
      ft.pc = reinterpret_cast<uintptr_t>(&kInsnUdf1234);
      const int t_handled = fh1_exception_handler(&ft);
      const bool trap_ok = (t_handled == 1) && (fstate.trap_hits == 1) &&
                           (ft.x[0] == 0xCAFEBABEU) &&
                           (ft.pc == reinterpret_cast<uintptr_t>(&kInsnUdf1234) + 4);

      // (c2) ARM64 ESR EC=0x00 (0x02000000) UDF delivered under error_desc=0x101
      TestExceptionFrame ft_esr{};
      ft_esr.error_desc = ThreadExceptionDesc_Other;
      ft_esr.esr = 0x02000000U;  // EC=0x00, IL=1 (AArch64 UDF)
      ft_esr.pc = reinterpret_cast<uintptr_t>(&kInsnUdf1234);
      const int t_esr_handled = fh1_exception_handler(&ft_esr);
      const bool trap_esr_ok = (t_esr_handled == 1) && (fstate.trap_hits == 2) &&
                               (ft_esr.x[0] == 0xCAFEBABEU) &&
                               (ft_esr.pc == reinterpret_cast<uintptr_t>(&kInsnUdf1234) + 4);

      // (d) On real Switch hardware (Title Takeover), ALSO run live hardware fault probe!
      bool hw_live_ok = true;
      bool hw_v5_ok = true;
      const bool on_takeover_hw = (envGetOwnProcessHandle() != 0);
      if (on_takeover_hw) {
        alignas(16) uint8_t in_q[7][16]{};
        alignas(16) uint8_t out_q[7][16]{};
        alignas(16) uint8_t out_q5[16]{};
        for (int r = 0; r < 7; ++r) {
          for (int b = 0; b < 16; ++b) {
            in_q[r][b] = static_cast<uint8_t>(0x11u * (r + 1) + b);
          }
        }
        uint32_t hw_rval = 0;
        uint64_t fpcr_b = 0, fpcr_a = 0;
        RunLiveExceptionTrampolineProbe(true, fstate.target_addr, 0x2468ACE0U,
                                        in_q, out_q, out_q5, &hw_rval, &fpcr_b, &fpcr_a);
        uint64_t q5_lo_hw = 0, q5_hi_hw = 0;
        std::memcpy(&q5_lo_hw, &out_q5[0], 8);
        std::memcpy(&q5_hi_hw, &out_q5[8], 8);
        hw_v5_ok = (q5_lo_hw == 0x0123456789ABCDEFULL) &&
                   (q5_hi_hw == 0xFEDCBA9876543210ULL);
        hw_live_ok = (fstate.trap_hits == 3) && (fstate.read_hits == 2) &&
                     (fstate.write_hits == 2) && (hw_rval == 0xCAFEBABEU) &&
                     (fstate.captured_write_val == 0x2468ACE0U) &&
                     (std::memcmp(in_q, out_q, sizeof(in_q)) == 0) &&
                     hw_v5_ok && (fpcr_b == fpcr_a);
      }

      rex::arch::ExceptionHandler::Uninstall(LiveMmioFaultHandler, &fstate);
      const bool m28_ok = read_ok && write_ok && trap_ok && trap_esr_ok && hw_live_ok;
      L("[M2.8] ExcHandler(esr_r=%d,dec_w=%d,trap104=%d,udf_esr=%d,hw_live=%d/%d,v5=%d) -> %s",
        read_ok ? 1 : 0, write_ok ? 1 : 0, trap_ok ? 1 : 0, trap_esr_ok ? 1 : 0,
        on_takeover_hw ? 1 : 0, hw_live_ok ? 1 : 0, hw_v5_ok ? 1 : 0,
        m28_ok ? "PASS" : "FAIL");
    }

    // 3e. Verify Pass 14 CodeAliasSlabPool + 1 MiB tile coalescing (M2.12):
    //     2,000 scattered 4 KiB commits inside 16 MiB must coalesce into <=16
    //     chunks & <=2 slabs with 0 KMemoryBlock exhaustion (0xCE01), partial
    //     decommit must zero in-place without punching SVC 0x75 holes, and full
    //     16 MiB decommit must reclaim all chunks back to the slab pool.
    {
      const bool on_takeover_hw = (envGetOwnProcessHandle() != 0);
      const auto st_before = fh1::switch_mem::GetStats();
      int ok_commits = 0;
      int rw_hits = 0;
      uint32_t peak_chunks = st_before.backing_chunks;
      uint32_t peak_slabs = st_before.code_alias_slabs;
      uint32_t spans_before_pdc = 0;
      uint32_t spans_after_pdc = 0;
      uint32_t zero_after_pdc = 0xFFFFFFFFu;
      uint32_t chunks_after_fdc = st_before.backing_chunks;
      uint32_t svc_err = 0;
      bool m212_ok = true;
      if (on_takeover_hw) {
        constexpr int kScatterCount = 2000;
        uint8_t* const stress_base = static_cast<uint8_t*>(win_base) + 0x01000000ULL;
        for (int i = 0; i < kScatterCount; ++i) {
          void* p = stress_base + static_cast<size_t>(i) * 0x2000ULL;
          void* r = rex::memory::AllocFixed(p, 0x1000,
                                            rex::memory::AllocationType::kCommit,
                                            rex::memory::PageAccess::kReadWrite);
          if (r == p) {
            ++ok_commits;
            *reinterpret_cast<volatile uint32_t*>(p) =
                0x5A000000u | static_cast<uint32_t>(i);
          } else {
            break;
          }
        }
        if (ok_commits == kScatterCount) {
          for (int i = 0; i < kScatterCount; ++i) {
            void* p = stress_base + static_cast<size_t>(i) * 0x2000ULL;
            if (*reinterpret_cast<volatile uint32_t*>(p) ==
                (0x5A000000u | static_cast<uint32_t>(i))) {
              ++rw_hits;
            }
          }
        }
        const auto st_peak = fh1::switch_mem::GetStats();
        peak_chunks = st_peak.backing_chunks;
        peak_slabs = st_peak.code_alias_slabs;
        spans_before_pdc = st_peak.mapped_spans;
        svc_err = st_peak.last_svc_error;

        // Partial 4 KiB decommit must zero in place WITHOUT splitting spans!
        const bool pdc_ok = rex::memory::DeallocFixed(
            stress_base, 0x1000, rex::memory::DeallocationType::kDecommit);
        const auto st_pdc = fh1::switch_mem::GetStats();
        spans_after_pdc = st_pdc.mapped_spans;
        if (ok_commits > 0) {
          zero_after_pdc = *reinterpret_cast<volatile uint32_t*>(stress_base);
        }

        // Full 16 MiB decommit must unmap & return all 16 tiles to slab pool!
        const bool fdc_ok = rex::memory::DeallocFixed(
            stress_base, 0x01000000ULL, rex::memory::DeallocationType::kDecommit);
        const auto st_fdc = fh1::switch_mem::GetStats();
        chunks_after_fdc = st_fdc.backing_chunks;

        const uint32_t delta_chunks =
            (peak_chunks >= st_before.backing_chunks)
                ? (peak_chunks - st_before.backing_chunks)
                : 9999u;
        const uint32_t delta_slabs =
            (peak_slabs >= st_before.code_alias_slabs)
                ? (peak_slabs - st_before.code_alias_slabs)
                : 9999u;
        m212_ok = (ok_commits == kScatterCount) && (rw_hits == kScatterCount) &&
                  (delta_chunks <= 16u) && (delta_slabs <= 2u) &&
                  (svc_err == 0u) && pdc_ok && (zero_after_pdc == 0u) &&
                  (spans_after_pdc == spans_before_pdc) && fdc_ok &&
                  (chunks_after_fdc == st_before.backing_chunks);
      }
      L("[M2.12] SlabPool+1MiBTile hw=%d commits=%d/2000 rw=%d/2000 chunks=%u->%u->%u slabs=%u->%u spans_pdc=%u->%u z=%u svc=0x%08X -> %s",
        on_takeover_hw ? 1 : 0, ok_commits, rw_hits,
        st_before.backing_chunks, peak_chunks, chunks_after_fdc,
        st_before.code_alias_slabs, peak_slabs,
        spans_before_pdc, spans_after_pdc, zero_after_pdc, svc_err,
        m212_ok ? "PASS" : "FAIL");
    }

    rex::memory::CloseFileMappingHandle(h, {});
  }

  // 4. Verify Clock (ARM64 19.2 MHz CNTVCT_EL0)
  const uint64_t freq = rex::chrono::Clock::host_tick_frequency_platform();
  const uint64_t t0 = rex::chrono::Clock::QueryHostTickCount();
  rex::thread::Sleep(std::chrono::milliseconds(5));
  const uint64_t t1 = rex::chrono::Clock::QueryHostTickCount();
  const uint64_t sys_time = rex::chrono::Clock::QueryHostSystemTime();
  L("[CORE.1] Clock freq=%llu Hz delta_ticks=%llu sys_filetime=%llu -> %s",
    static_cast<unsigned long long>(freq),
    static_cast<unsigned long long>(t1 - t0),
    static_cast<unsigned long long>(sys_time),
    (freq > 0 && t1 > t0 && sys_time > 0) ? "PASS" : "FAIL");

  // 5. Verify signal-free Thread + Event + Semaphore + WaitMultiple + APC
  auto ev = rex::thread::Event::CreateManualResetEvent(false);
  auto sem = rex::thread::Semaphore::Create(0, 8);
  std::atomic<int> worker_ran{0};
  rex::thread::Thread::CreationParameters tp{};
  tp.stack_size = 512 * 1024;
  auto thr = rex::thread::Thread::Create(tp, [&]() {
    worker_ran.store(1, std::memory_order_release);
    sem->Release(1, nullptr);
    ev->Set();
  });
  rex::thread::WaitHandle* handles[2] = {ev.get(), sem.get()};
  auto wr = rex::thread::WaitAll(handles, 2, false, std::chrono::milliseconds(2000));
  auto jwr = thr ? rex::thread::Wait(thr.get(), false, std::chrono::milliseconds(2000))
                 : rex::thread::WaitResult::kFailed;
  L("[CORE.2] Thread+Event+Semaphore+WaitAll: ran=%d wait_all=%d join=%d -> %s",
    worker_ran.load(), static_cast<int>(wr), static_cast<int>(jwr),
    (worker_ran.load() == 1 && wr == rex::thread::WaitResult::kSuccess &&
     jwr == rex::thread::WaitResult::kSuccess)
        ? "PASS" : "FAIL");

  // 6. Verify ARM64 inline-asm Fiber stack switching
  FiberTestCtx fctx{};
  fctx.main_fiber = rex::thread::Fiber::ConvertCurrentThread();
  auto* child_fiber = rex::thread::Fiber::Create(64 * 1024, &TestFiberEntry, &fctx);
  if (fctx.main_fiber && child_fiber) {
    rex::thread::Fiber::SwitchTo(child_fiber);
    child_fiber->Destroy();
    fctx.main_fiber->Destroy();
  }
  L("[CORE.3] ARM64 Fiber switch value=0x%X -> %s", fctx.value,
    (fctx.value == 0x1337) ? "PASS" : "FAIL");

  // 6b. Verify transient Thread reaping (Wait join + unjoined drop + suspended drop)
  {
    std::atomic<int> ran{0};
    int joined_ok = 0;
    rex::thread::Thread::CreationParameters tp4{};
    tp4.stack_size = 128 * 1024;
    // 4 workers explicitly joined via unlocked post_wait_unlocked()
    for (int i = 0; i < 4; ++i) {
      auto t = rex::thread::Thread::Create(tp4, [&]() {
        ran.fetch_add(1, std::memory_order_relaxed);
      });
      if (t && rex::thread::Wait(t.get(), false, std::chrono::milliseconds(2000)) ==
                   rex::thread::WaitResult::kSuccess) {
        ++joined_ok;
      }
    }
    // 4 workers dropped without Wait() -> reaped cleanly in ~SwitchCondition<Thread>()
    for (int i = 0; i < 4; ++i) {
      auto t = rex::thread::Thread::Create(tp4, [&]() {
        ran.fetch_add(1, std::memory_order_relaxed);
      });
      (void)t;
    }
    // 4 suspended workers dropped without Resume() -> woken + reaped without deadlock
    tp4.create_suspended = true;
    for (int i = 0; i < 4; ++i) {
      auto t = rex::thread::Thread::Create(tp4, [&]() {
        ran.fetch_add(100, std::memory_order_relaxed);  // should not run if dropped suspended
      });
      (void)t;
    }
    const int ran_final = ran.load(std::memory_order_acquire);
    L("[CORE.4] Thread reaping (joined=%d/4 ran=%d/8 suspended_dropped=4) -> %s",
      joined_ok, ran_final, (joined_ok == 4 && ran_final == 8) ? "PASS" : "FAIL");
  }

  // 6c. Verify ObjectTable::ReleaseHandle invokes ~XObject() OUTSIDE global_critical_region_
  //     (if Release() ran under lock, the helper thread calling GetAllObjects() would deadlock!).
  {
    struct LockOrderTestObj final : rex::system::XObject {
      rex::system::util::ObjectTable* tbl = nullptr;
      std::atomic<bool>* helper_done = nullptr;
      LockOrderTestObj(rex::system::util::ObjectTable* t, std::atomic<bool>* done)
          : XObject(Type::Event), tbl(t), helper_done(done) {}
      ~LockOrderTestObj() override {
        rex::thread::Thread::CreationParameters tp{};
        tp.stack_size = 128 * 1024;
        auto h = rex::thread::Thread::Create(tp, [this]() {
          auto objs = tbl->GetAllObjects();
          (void)objs;
          helper_done->store(true, std::memory_order_release);
        });
        if (h) {
          rex::thread::Wait(h.get(), false, std::chrono::milliseconds(1500));
        }
      }
    };
    rex::system::util::ObjectTable ot;
    std::atomic<bool> helper_done{false};
    auto* raw_obj = new LockOrderTestObj(&ot, &helper_done);  // ref=1
    rex::X_HANDLE h = static_cast<rex::X_HANDLE>(-1);
    const auto add_st = ot.AddHandle(raw_obj, &h);            // ref=2
    raw_obj->Release();                                       // ref=1 (table owns last ref)
    const auto rel_st = ot.ReleaseHandle(h);                  // drops ref->0 OUTSIDE lock!
    const bool ot_ok = (add_st == 0) && (rel_st == 0) &&
                       helper_done.load(std::memory_order_acquire);
    L("[CORE.5] ObjectTable lock-free Release() add=0x%X rel=0x%X helper=%d -> %s",
      static_cast<unsigned>(add_st), static_cast<unsigned>(rel_st),
      helper_done.load() ? 1 : 0, ot_ok ? "PASS" : "FAIL");
  }

  // 6d. Verify std::thread::detach() via __syscall_thread_detach (Pass 15):
  //     must NOT throw ENOSYS ("Function not implemented"), must execute and
  //     reap detached threads cleanly on Switch & emulators.
  {
    std::atomic<int> detached_ran{0};
    bool threw = false;
    try {
      for (int i = 0; i < 4; ++i) {
        std::thread([&detached_ran]() {
          detached_ran.fetch_add(1, std::memory_order_acq_rel);
        }).detach();
      }
    } catch (...) {
      threw = true;
    }
    for (int w = 0; w < 200 && detached_ran.load(std::memory_order_acquire) < 4; ++w) {
      rex::thread::Sleep(std::chrono::milliseconds(5));
    }
    const int ran_cnt = detached_ran.load(std::memory_order_acquire);
    const bool det_ok = (!threw && ran_cnt == 4);
    L("[CORE.6] std::thread::detach (__syscall_thread_detach) threw=%d ran=%d/4 -> %s",
      threw ? 1 : 0, ran_cnt, det_ok ? "PASS" : "FAIL");
  }

  // 6e. Verify Switch BSD socket init + XSocket UDP probe & offline-stub safety (Pass 16):
  //     FH1 DirectPlay/DNET SPDT::Initialize probes NetDll_socket(AF_INET, SOCK_DGRAM, 0)
  //     after Press Start; failure triggers DNET's null-deref at 0x0000000C!
  {
    using rex::X_STATUS;
    const Result sinit_rc = socketInitializeDefault();
    auto sock = std::make_unique<rex::system::XSocket>(nullptr);
    const auto st_init = sock->Initialize(
        rex::system::XSocket::X_AF_INET,
        rex::system::XSocket::X_SOCK_DGRAM,
        static_cast<rex::system::XSocket::Protocol>(0));
    int bcast = 1;
    const auto st_opt = sock->SetOption(0xFFFFu, 0x0020u, &bcast, sizeof(bcast));
    rex::system::N_XSOCKADDR_IN bind_addr{};
    bind_addr.sin_family = rex::system::XSocket::X_AF_INET;
    bind_addr.sin_port = 0;
    bind_addr.sin_addr = 0;
    const auto st_bind = sock->Bind(&bind_addr, sizeof(bind_addr));
    const auto st_close = sock->Close();
    const bool stub_used = sock->is_offline_stub();
    sock.reset();
    if (R_SUCCEEDED(sinit_rc)) socketExit();
    const bool net_ok =
        (st_init == X_STATUS_SUCCESS) && (st_opt == X_STATUS_SUCCESS) &&
        (st_bind == X_STATUS_SUCCESS) && (st_close == X_STATUS_SUCCESS);
    L("[CORE.7] XSocket UDP probe bsd_rc=0x%08X stub=%d init=%d opt=%d bind=%d close=%d -> %s",
      static_cast<unsigned>(sinit_rc), stub_used ? 1 : 0,
      st_init == X_STATUS_SUCCESS ? 1 : 0, st_opt == X_STATUS_SUCCESS ? 1 : 0,
      st_bind == X_STATUS_SUCCESS ? 1 : 0, st_close == X_STATUS_SUCCESS ? 1 : 0,
      net_ok ? "PASS" : "FAIL");
  }

  // 6f. Verify Pass 26 Horizon OS 3-core scheduling & 0x3B priority-starvation fix (CORE.8):
  //     - Default initial_priority=0 and Win32-scale set_priority(0) both normalize to
  //       Horizon 0x2C (kNormal), NEVER libnx's lowest background priority 0x3B!
  //     - GPU Commands -> ideal_core=2, GPU Recorder -> ideal_core=0, Guest threads spread
  //       across all 3 app cores {0,1,2} with full affinity_mask=0x7.
  {
    auto gate = rex::thread::Event::CreateManualResetEvent(false);
    rex::thread::Thread::CreationParameters tp{};
    tp.stack_size = 128 * 1024;
    tp.initial_priority = 0;  // Default (previously stayed at 0x3B!)
    auto spawn_waiter = [&]() {
      return rex::thread::Thread::Create(tp, [&]() {
        rex::thread::Wait(gate.get(), false, std::chrono::milliseconds(2000));
      });
    };
    auto t_def = spawn_waiter();
    auto t_cmd = spawn_waiter();
    auto t_rec = spawn_waiter();
    auto t_g0 = spawn_waiter();
    auto t_g1 = spawn_waiter();
    auto t_g2 = spawn_waiter();

    int32_t prio_def0 = -1, prio_def_set0 = -1, prio_cmd = -1, prio_rec = -1;
    int32_t core_cmd = -1, core_rec = -1, cg0 = -1, cg1 = -1, cg2 = -1;
    uint64_t mask_all = 0;
    if (t_def && t_cmd && t_rec && t_g0 && t_g1 && t_g2) {
      t_cmd->set_name("GPU Commands");
      t_cmd->set_priority(rex::thread::ThreadPriority::kAboveNormal);
      t_rec->set_name("GPU Recorder");
      t_rec->set_priority(rex::thread::ThreadPriority::kAboveNormal);
      t_g0->set_name("Guest 82000000");
      t_g1->set_name("Guest 82000004");
      t_g2->set_name("Guest 82000008");

      // WaitStarted is implied by set_priority/set_name; probe t_def via affinity_mask/priority.
      t_def->set_name("DefaultWorker");
      prio_def0 = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_def.get());
      t_def->set_priority(0);
      prio_def_set0 = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_def.get());
      prio_cmd = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_cmd.get());
      prio_rec = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_rec.get());
      core_cmd = fh1::switch_platform::GetSwitchThreadIdealCore(t_cmd.get());
      core_rec = fh1::switch_platform::GetSwitchThreadIdealCore(t_rec.get());
      cg0 = fh1::switch_platform::GetSwitchThreadIdealCore(t_g0.get());
      cg1 = fh1::switch_platform::GetSwitchThreadIdealCore(t_g1.get());
      cg2 = fh1::switch_platform::GetSwitchThreadIdealCore(t_g2.get());
      mask_all = (t_cmd->affinity_mask() == 0x7ULL && t_rec->affinity_mask() == 0x7ULL &&
                  t_g0->affinity_mask() == 0x7ULL && t_g1->affinity_mask() == 0x7ULL &&
                  t_g2->affinity_mask() == 0x7ULL)
                     ? 0x7ULL
                     : 0ULL;
    }
    gate->Set();
    if (t_def) rex::thread::Wait(t_def.get(), false, std::chrono::milliseconds(2000));
    if (t_cmd) rex::thread::Wait(t_cmd.get(), false, std::chrono::milliseconds(2000));
    if (t_rec) rex::thread::Wait(t_rec.get(), false, std::chrono::milliseconds(2000));
    if (t_g0) rex::thread::Wait(t_g0.get(), false, std::chrono::milliseconds(2000));
    if (t_g1) rex::thread::Wait(t_g1.get(), false, std::chrono::milliseconds(2000));
    if (t_g2) rex::thread::Wait(t_g2.get(), false, std::chrono::milliseconds(2000));

    const uint32_t guest_cores_mask =
        ((cg0 >= 0 && cg0 <= 2) ? (1u << cg0) : 0u) |
        ((cg1 >= 0 && cg1 <= 2) ? (1u << cg1) : 0u) |
        ((cg2 >= 0 && cg2 <= 2) ? (1u << cg2) : 0u);
    const bool core8_ok =
        (prio_def0 == 0x2C) && (prio_def_set0 == 0x2C) &&
        (prio_cmd == 0x24) && (prio_rec == 0x24) &&
        (core_cmd == 2) && (core_rec == 0) &&
        (guest_cores_mask == 0x7u) && (mask_all == 0x7ULL);
    L("[CORE.8] HOS 3-core sched prio(def=0x%X,set0=0x%X,cmd=0x%X,rec=0x%X) cores(cmd=%d,rec=%d,g=%d/%d/%d) mask=0x%llX -> %s",
      prio_def0, prio_def_set0, prio_cmd, prio_rec,
      core_cmd, core_rec, cg0, cg1, cg2,
      static_cast<unsigned long long>(mask_all),
      core8_ok ? "PASS" : "FAIL");
  }

  // 7. Verify MappedMemory + ShiftGlue VirtualFileSystem (HostPathDevice)
  {
    const std::filesystem::path probe_file = "sdmc:/fh1_vfs_probe.bin";
    FILE* f = std::fopen(probe_file.c_str(), "wb");
    const char payload[] = "FH1_SWITCH_VFS_OK";
    if (f) {
      std::fwrite(payload, 1, sizeof(payload) - 1, f);
      std::fclose(f);
    }
    auto mm = rex::memory::MappedMemory::Open(probe_file, rex::memory::MappedMemory::Mode::kRead);
    const bool mm_ok = mm && mm->size() == sizeof(payload) - 1 &&
                       std::memcmp(mm->data(), payload, sizeof(payload) - 1) == 0;
    rex::filesystem::VirtualFileSystem vfs;
    auto dev = std::make_unique<rex::filesystem::HostPathDevice>("\\Device\\SdTest", "sdmc:/", true);
    bool init_dev = dev->Initialize();
    bool dev_ok = init_dev && vfs.RegisterDevice(std::move(dev));
    bool sym_ok = vfs.RegisterSymbolicLink("test:", "\\Device\\SdTest");
    auto* entry = vfs.ResolvePath("test:\\fh1_vfs_probe.bin");
    L("[FS.1] MappedMemory=%d VFS(HostPathDevice) dev=%d sym=%d resolved=%p size=%zu -> %s",
      mm_ok ? 1 : 0, dev_ok ? 1 : 0, sym_ok ? 1 : 0, static_cast<void*>(entry),
      entry ? entry->size() : 0,
      (mm_ok && dev_ok && sym_ok && entry && entry->size() == sizeof(payload) - 1) ? "PASS" : "FAIL");
  }

  // 7b. Verify 32 MiB Read-Only RAM Block Cache (FS.2)
  {
    std::error_code ec;
    std::filesystem::create_directories("sdmc:/switch/fh1/game_root", ec);
    const std::filesystem::path cache_probe = "sdmc:/switch/fh1/game_root/__selftest_cache.bin";
    constexpr size_t kProbeSize = 132u * 1024u;  // spans 3 x 64 KiB blocks
    std::vector<uint8_t> expected(kProbeSize);
    for (size_t i = 0; i < kProbeSize; ++i) {
      expected[i] = static_cast<uint8_t>((i * 131u + 17u) & 0xFFu);
    }
    if (FILE* f = std::fopen(cache_probe.c_str(), "wb")) {
      std::fwrite(expected.data(), 1, expected.size(), f);
      std::fclose(f);
    }
    fh1::switch_platform::ClearIoBlockCache();
    auto fh = rex::filesystem::FileHandle::OpenExisting(
        cache_probe, rex::filesystem::FileAccess::kGenericRead, false);
    std::vector<uint8_t> r1(kProbeSize, 0), r2(kProbeSize, 0);
    size_t n1 = 0, n2 = 0;
    const bool ok1 = fh && fh->Read(0, r1.data(), r1.size(), &n1);
    const bool ok2 = fh && fh->Read(0, r2.data(), r2.size(), &n2);
    fh.reset();
    std::filesystem::remove(cache_probe, ec);

    uint64_t hits = 0, misses = 0, blocks = 0;
    fh1::switch_platform::GetIoBlockCacheStats(&hits, &misses, &blocks);
    const bool bytes_ok = ok1 && ok2 && n1 == kProbeSize && n2 == kProbeSize &&
                          std::memcmp(r1.data(), expected.data(), kProbeSize) == 0 &&
                          std::memcmp(r2.data(), expected.data(), kProbeSize) == 0;
    L("[FS.2] RamIoBlockCache bytes_ok=%d hits=%llu misses=%llu blocks=%llu -> %s",
      bytes_ok ? 1 : 0,
      static_cast<unsigned long long>(hits),
      static_cast<unsigned long long>(misses),
      static_cast<unsigned long long>(blocks),
      (bytes_ok && hits >= 3 && misses >= 3 && blocks >= 3) ? "PASS" : "FAIL");
  }

  // 7b2. Verify pre-built vfs_index.bin + O(1) negative-probe + trailing-slash cache (FS.3)
  {
    size_t info_cnt = 0, dir_cnt = 0;
    fh1::switch_platform::GetVfsIndexCacheStats(&info_cnt, &dir_cnt);
    rex::filesystem::FileInfo xex_info{};
    const bool hit_xex =
        rex::filesystem::GetInfo("sdmc:/switch/fh1/game_root/default.xex", &xex_info);
    rex::filesystem::FileInfo miss_info{};
    const bool hit_missing = rex::filesystem::GetInfo(
        "sdmc:/switch/fh1/game_root/__definitely_missing_probe.bin", &miss_info);
    const auto slash_dir = rex::filesystem::ListFiles("sdmc:/switch/fh1/game_root/");
    rex::filesystem::FileInfo dir_info{};
    const bool hit_dir_slash =
        rex::filesystem::GetInfo("sdmc:/switch/fh1/game_root/", &dir_info);
    const bool vfs_idx_ok =
        (info_cnt >= 2400u) && (dir_cnt >= 50u) &&
        hit_xex && (xex_info.total_size > 10u * 1024u * 1024u) && !hit_missing &&
        (slash_dir.size() >= 10u) && hit_dir_slash &&
        (dir_info.type == rex::filesystem::FileInfo::Type::kDirectory) &&
        (dir_info.name == "game_root");
    L("[FS.3] Prebuilt VfsIndex info=%zu dirs=%zu xex=%d(%zuB) neg_miss=%d slash_dir=%zu name='%s' -> %s",
      info_cnt, dir_cnt, hit_xex ? 1 : 0, xex_info.total_size,
      hit_missing ? 0 : 1, slash_dir.size(), dir_info.name.string().c_str(),
      vfs_idx_ok ? "PASS" : "FAIL");
  }

  // 7c. Verify SwitchAppContext + SwitchXamUiProvider UI-thread dispatch (UI.1)
  {
    fh1::switch_platform::SwitchAppContext app_ctx;
    fh1::switch_platform::SwitchXamUiProvider ui_prov(/*headless_fallback_only=*/true);
    rex::kernel::xam::SetXamUiProvider(&ui_prov);
    const bool reg_ok = (rex::kernel::xam::GetXamUiProvider() == &ui_prov);

    uint32_t msg_btn = 99;
    bool kbd_ok = false;
    std::string kbd_out;
    bool ach_ok = false;

    std::atomic<bool> worker_done{false};
    rex::thread::Thread::CreationParameters tp{};
    tp.stack_size = 256 * 1024;
    auto ui_worker = rex::thread::Thread::Create(tp, [&]() {
      app_ctx.CallInUIThreadSynchronous([&]() {
        ui_prov.ShowMessageBox("FH1", "Ready", {"OK", "Cancel"}, 0,
                               [&](uint32_t b) { msg_btn = b; });
        ui_prov.ShowKeyboard("Plate", "Enter text", "HORIZON", 16,
                             [&](bool ok, std::string txt) {
                               kbd_ok = ok;
                               kbd_out = std::move(txt);
                             });
        ui_prov.ShowAchievements([&]() { ach_ok = true; });
      });
      worker_done.store(true, std::memory_order_release);
    });
    for (int iter = 0; iter < 400 && !worker_done.load(std::memory_order_acquire); ++iter) {
      app_ctx.ExecutePendingFunctionsFromUIThread();
      rex::thread::Sleep(std::chrono::milliseconds(1));
    }
    if (ui_worker) {
      rex::thread::Wait(ui_worker.get(), false, std::chrono::milliseconds(1000));
    }
    app_ctx.QuitFromUIThread();
    rex::kernel::xam::SetXamUiProvider(nullptr);
    const bool ui_pass = reg_ok && worker_done.load() && msg_btn == 0 &&
                         kbd_ok && kbd_out == "HORIZON" && ach_ok;
    L("[UI.1] SwitchAppContext+XamUiProvider reg=%d msg=%u kbd='%s' ach=%d -> %s",
      reg_ok ? 1 : 0, msg_btn, kbd_out.c_str(), ach_ok ? 1 : 0,
      ui_pass ? "PASS" : "FAIL");
  }

  // 7d. Verify '由 ArakiW 敬献' 1280x720 embedded boot splash PNG decode (UI.2)
  {
    std::vector<uint8_t> rgba;
    uint32_t sw = 0, sh = 0;
    bool from_sd = false;
    const bool dec_ok =
        fh1::switch_platform::DecodeBootSplashRgba(rgba, sw, sh, &from_sd);
    uint64_t bright_px = 0;
    if (dec_ok && rgba.size() == 1280u * 720u * 4u) {
      for (size_t i = 0; i < rgba.size(); i += 4u) {
        if (rgba[i] > 200u && rgba[i + 1] > 200u && rgba[i + 2] > 200u) {
          ++bright_px;
        }
      }
    }
    const bool splash_ok = dec_ok && sw == 1280u && sh == 720u &&
                           rgba.size() == 1280u * 720u * 4u && bright_px > 5000u;
    L("[UI.2] BootSplash(ArakiW) dec=%d %ux%u src=%s bright_px=%llu -> %s",
      dec_ok ? 1 : 0, sw, sh, from_sd ? "sdmc" : "embedded",
      static_cast<unsigned long long>(bright_px),
      splash_ok ? "PASS" : "FAIL");
  }

  // 8. Verify SwitchInputDriver (libnx HID, zero SDL3)
  {
    rex::input::sw::SwitchInputDriver input(nullptr, 0);
    auto st_setup = input.Setup();
    std::vector<rex::input::DeviceInfo> devs;
    input.EnumerateDevices(devs);
    rex::input::X_INPUT_STATE state{};
    rex::input::X_INPUT_CAPABILITIES caps{};
    auto r_caps = !devs.empty() ? input.GetDeviceCapabilities(devs[0].id, 0, &caps) : 1;
    auto r_state = !devs.empty() ? input.GetDeviceState(devs[0].id, &state) : 1;
    L("[IN.1] SwitchInputDriver setup=0x%X devs=%zu name='%s' caps=%u state=%u -> %s",
      static_cast<unsigned>(st_setup), devs.size(),
      !devs.empty() ? devs[0].name.c_str() : "",
      static_cast<unsigned>(r_caps), static_cast<unsigned>(r_state),
      (st_setup == 0 && !devs.empty() && r_caps == 0 && r_state == 0) ? "PASS" : "FAIL");
  }

  // 9. Verify SwitchAudioDriver (libnx audout 187.5 Hz paced pump + NEON downmix)
  {
    auto audio_sem = rex::thread::Semaphore::Create(0, 64);
    rex::audio::sw::SwitchAudioDriver audio(nullptr, audio_sem.get());
    bool init_ok = audio.Initialize();
    std::vector<uint32_t> silent_frame(6 * 256, 0);
    audio.SubmitHostFrame(silent_frame.data());
    audio.SubmitHostFrame(silent_frame.data());
    auto awr = rex::thread::Wait(audio_sem.get(), false, std::chrono::milliseconds(500));
    const uint64_t pumped = audio.frames_pumped();
    const bool audout_active = audio.audout_active();
    audio.Shutdown();
    L("[AUD.1] SwitchAudioDriver init=%d audout=%d wait=%d pumped=%llu -> %s",
      init_ok ? 1 : 0, audout_active ? 1 : 0, static_cast<int>(awr),
      static_cast<unsigned long long>(pumped),
      (init_ok && awr == rex::thread::WaitResult::kSuccess && pumped >= 1) ? "PASS" : "FAIL");
  }

  // 9b. Verify ARM64 NEON float->S16 + 8-frame latency cap under 16-frame burst
  {
    auto audio_sem = rex::thread::Semaphore::Create(0, 64);
    rex::audio::sw::SwitchAudioDriver audio(nullptr, audio_sem.get());
    const bool init_ok = audio.Initialize();
    std::vector<uint32_t> tone_frame(6 * 256, 0);
    const float pattern[4] = {0.5f, -0.5f, 1.5f, -1.5f};  // exercises NEON clamp + round
    for (size_t i = 0; i < tone_frame.size(); ++i) {
      uint32_t bits = 0;
      std::memcpy(&bits, &pattern[i & 3u], sizeof(uint32_t));
      tone_frame[i] = __builtin_bswap32(bits);
    }
    for (int b = 0; b < 16; ++b) {
      audio.SubmitHostFrame(tone_frame.data());
    }
    int acquired = 0;
    for (int w = 0; w < 10; ++w) {
      if (rex::thread::Wait(audio_sem.get(), false, std::chrono::milliseconds(500)) ==
          rex::thread::WaitResult::kSuccess) {
        ++acquired;
      }
    }
    const uint64_t submitted = audio.frames_submitted();
    const uint64_t pumped = audio.frames_pumped();
    audio.Shutdown();
    const bool burst_ok = init_ok && submitted == 16ULL && acquired >= 10 && pumped >= 1ULL;
    L("[AUD.2] Audio NEON+BurstCap submitted=%llu pumped=%llu sem_acq=%d -> %s",
      static_cast<unsigned long long>(submitted),
      static_cast<unsigned long long>(pumped),
      acquired, burst_ok ? "PASS" : "FAIL");
  }

  // 9c. Verify ARM64 NEON FFmpeg XMAFRAMES / WMAPRO / WMAV2 decoder init & open (AUD.3)
  {
    const int cpu_flags = av_get_cpu_flags();
    const bool neon_on = (cpu_flags & AV_CPU_FLAG_NEON) != 0;
    const bool armv8_on = (cpu_flags & AV_CPU_FLAG_ARMV8) != 0;
    const AVCodec* xma = avcodec_find_decoder(AV_CODEC_ID_XMAFRAMES);
    const AVCodec* wmapro = avcodec_find_decoder(AV_CODEC_ID_WMAPRO);
    const AVCodec* wmav2 = avcodec_find_decoder(AV_CODEC_ID_WMAV2);
    int open_rc = -1;
    if (xma) {
      AVCodecContext* ctx = avcodec_alloc_context3(xma);
      if (ctx) {
        ctx->sample_rate = 48000;
        ctx->channels = 2;
        ctx->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
        open_rc = avcodec_open2(ctx, xma, nullptr);
        avcodec_free_context(&ctx);
      }
    }
    const bool xma_ok = neon_on && armv8_on && xma && wmapro && wmav2 && (open_rc == 0);
    L("[AUD.3] FFmpeg XMA-NEON flags=0x%X(neon=%d,v8=%d) xma=%d wmapro=%d wmav2=%d open_rc=%d -> %s",
      cpu_flags, neon_on ? 1 : 0, armv8_on ? 1 : 0,
      xma ? 1 : 0, wmapro ? 1 : 0, wmav2 ? 1 : 0, open_rc,
      xma_ok ? "PASS" : "FAIL");
  }

  // 10. Verify ShiftGlue LoadGpuPlugin (both "deko3d" and "null") + Deko3dSlabPool
  {
    auto gs_deko = rex::system::LoadGpuPlugin("fh1", "deko3d");
    auto gs_null = rex::system::LoadGpuPlugin("fh1", "null");
    const bool plugin_ok = (gs_deko != nullptr && gs_null != nullptr);
    auto st_pres = gs_deko ? gs_deko->SetupPresentation(nullptr) : 1;
    L("[M3.1] LoadGpuPlugin(deko3d=%p, null=%p) SetupPresentation=0x%08X -> %s",
      static_cast<void*>(gs_deko.get()), static_cast<void*>(gs_null.get()),
      static_cast<unsigned>(st_pres),
      (plugin_ok && st_pres == 0) ? "PASS" : "FAIL");
    if (gs_deko) gs_deko->Shutdown();
    if (gs_null) gs_null->Shutdown();
  }

  // 11. Verify real deko3d DkDevice + Deko3dSlabPool (sub-alloc, free+reuse, upload ring, code heap)
  {
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    dm.flags = DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne;
    DkDevice dev = dkDeviceCreate(&dm);
    bool slab_ok = false;
    fh1::deko3d::SlabPoolStats stats{};
    if (dev) {
      fh1::deko3d::Deko3dSlabPool pool;
      if (pool.Initialize(dev, 2U * 1024U * 1024U, 4U, 512U * 1024U, 256U * 1024U)) {
        auto a1 = pool.AllocImage(64U * 1024U, 0x1000U);
        auto a2 = pool.AllocImage(64U * 1024U, 0x1000U);
        pool.FreeImage(a1);
        auto a3 = pool.AllocImage(32U * 1024U, 0x1000U);  // should reuse a1's freed slot
        auto up = pool.AllocUpload(4096U, 0x100U);
        uint8_t dummy_code[256] = {0xAA};
        auto sc = pool.UploadShaderCode(dummy_code, sizeof(dummy_code));
        stats = pool.GetStats();
        slab_ok = a1.valid() && a2.valid() && a3.valid() && up.valid() && sc.valid() &&
                  stats.image_slabs == 1 && stats.image_reuse_count >= 1 &&
                  stats.code_used_bytes >= 256;
        pool.FreeImage(a2);
        pool.FreeImage(a3);
        pool.Shutdown();
      }
      dkDeviceDestroy(dev);
    }
    L("[M3.2] Deko3dSlabPool slabs=%u allocs=%u reuses=%u live=%llu code=%llu -> %s",
      stats.image_slabs, stats.image_alloc_count, stats.image_reuse_count,
      static_cast<unsigned long long>(stats.image_live_bytes),
      static_cast<unsigned long long>(stats.code_used_bytes),
      slab_ok ? "PASS" : "FAIL");
  }

  // 12. Verify Deko3dSlabPool::AllocUpload non-wrapping overflow blocks + fence-slot reclamation
  {
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    dm.flags = DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne;
    DkDevice dev = dkDeviceCreate(&dm);
    bool ov_ok = false;
    uint32_t ov_after_spill = 0, ov_on_slot1 = 0, ov_after_reclaim = 0;
    bool intact = false;
    if (dev) {
      fh1::deko3d::Deko3dSlabPool pool;
      if (pool.Initialize(dev, 1U * 1024U * 1024U, 2U, 512U * 1024U, 256U * 1024U)) {
        pool.SetUploadFrameSlice(0, 2);  // 256 KiB slice
        auto u1 = pool.AllocUpload(192U * 1024U, 0x100U);
        auto u2 = pool.AllocUpload(192U * 1024U, 0x100U);  // must spill to overflow, NOT overwrite u1!
        if (u1.valid() && u2.valid()) {
          std::memset(u1.cpu_ptr, 0xA5, u1.size);
          std::memset(u2.cpu_ptr, 0x5A, u2.size);
          intact = true;
          const auto* p1 = static_cast<const uint8_t*>(u1.cpu_ptr);
          for (uint32_t i = 0; i < u1.size; ++i) {
            if (p1[i] != 0xA5) { intact = false; break; }
          }
        }
        ov_after_spill = pool.GetStats().upload_overflow_blocks;
        pool.SetUploadFrameSlice(1, 2);  // slot 0 still in flight -> keep slot 0 overflow
        ov_on_slot1 = pool.GetStats().upload_overflow_blocks;
        pool.SetUploadFrameSlice(0, 2);  // slot 0 fence done -> reclaim slot 0 overflow
        ov_after_reclaim = pool.GetStats().upload_overflow_blocks;
        ov_ok = u1.valid() && u2.valid() && (u1.cpu_ptr != u2.cpu_ptr) && intact &&
                ov_after_spill == 1u && ov_on_slot1 == 1u && ov_after_reclaim == 0u;
        pool.Shutdown();
      }
      dkDeviceDestroy(dev);
    }
    L("[M3.3] SlabPool UploadOverflow intact=%d ov_spill=%u ov_slot1=%u ov_reclaim=%u -> %s",
      intact ? 1 : 0, ov_after_spill, ov_on_slot1, ov_after_reclaim,
      ov_ok ? "PASS" : "FAIL");
  }

  // 13. Verify Deko3dSlabPool::FreeImageDeferred() keeps VRAM live across in-flight
  //     frame slot and reclaims + reuses it only when the originating slot completes!
  {
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    dm.flags = DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne;
    DkDevice dev = dkDeviceCreate(&dm);
    bool def_ok = false;
    uint32_t d_after = 0, d_slot1 = 0, d_reclaim = 0, reuses = 0;
    uint64_t live_def = 0, live_rec = 0;
    if (dev) {
      fh1::deko3d::Deko3dSlabPool pool;
      if (pool.Initialize(dev, 2U * 1024U * 1024U, 2U, 512U * 1024U, 256U * 1024U)) {
        pool.SetUploadFrameSlice(0, 2);
        auto img1 = pool.AllocImage(64U * 1024U, 0x1000U);
        const uint64_t live_init = pool.GetStats().image_live_bytes;
        pool.FreeImageDeferred(img1);
        d_after = pool.GetStats().deferred_image_frees;
        live_def = pool.GetStats().image_live_bytes;
        pool.SetUploadFrameSlice(1, 2);  // slot 0 still in flight on GPU!
        d_slot1 = pool.GetStats().deferred_image_frees;
        pool.SetUploadFrameSlice(0, 2);  // slot 0 fence complete -> reclaim now!
        d_reclaim = pool.GetStats().deferred_image_frees;
        live_rec = pool.GetStats().image_live_bytes;
        auto img2 = pool.AllocImage(64U * 1024U, 0x1000U);
        reuses = pool.GetStats().image_reuse_count;
        def_ok = img1.valid() && img2.valid() &&
                 live_init >= 64U * 1024U && live_def == live_init &&
                 d_after == 1u && d_slot1 == 1u && d_reclaim == 0u &&
                 live_rec == 0u && reuses >= 1u;
        pool.FreeImage(img2);
        pool.Shutdown();
      }
      dkDeviceDestroy(dev);
    }
    L("[M3.4] SlabPool DeferredImageFree def=%u->%u->%u live=%llu->%llu reuse=%u -> %s",
      d_after, d_slot1, d_reclaim,
      static_cast<unsigned long long>(live_def),
      static_cast<unsigned long long>(live_rec),
      reuses, def_ok ? "PASS" : "FAIL");
  }

  // 14. Verify Switch-safe rex::filesystem::CreateDirectories("sdmc:/...") with nested paths
  {
    const std::filesystem::path base_dir("sdmc:/switch/fh1/cache/_selftest_mkdir");
    const std::filesystem::path leaf_dir = base_dir / "a" / "b";
    const bool mk_ok = rex::filesystem::CreateDirectories(leaf_dir);
    rex::filesystem::FileInfo fi{};
    const bool st_ok = mk_ok && rex::filesystem::GetInfo(leaf_dir, &fi) &&
                       fi.type == rex::filesystem::FileInfo::Type::kDirectory;
    std::error_code rm_ec;
    std::filesystem::remove_all(base_dir, rm_ec);
    L("[M2.11] CreateDirectories sdmc nested mk=%d stat=%d -> %s",
      mk_ok ? 1 : 0, st_ok ? 1 : 0, st_ok ? "PASS" : "FAIL");
  }

  // 15. Pass 33: Verify zero-stack ARM64 NEON simde_mm_vslo / vsro / vsl /
  //     vflushfp / vmaxfp / vminfp bit-exactness across all shifts & IEEE/AltiVec
  //     edge cases (+0/-0, denormals, qNaN/sNaN payload precedence).
  {
    bool vslo_ok = true, vsro_ok = true, vsl_ok = true, fp_ok = true;
    alignas(16) uint8_t pat[16];
    for (int i = 0; i < 16; ++i) pat[i] = static_cast<uint8_t>(0x10 + i * 7);
    const simde__m128i va = simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(pat));
    for (int s = 0; s < 16; ++s) {
      alignas(16) uint8_t bbuf[16]{};
      bbuf[0] = static_cast<uint8_t>(s << 3);
      const simde__m128i vb = simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(bbuf));
      alignas(16) uint8_t out_l[16]{}, out_r[16]{};
      simde_mm_store_si128(reinterpret_cast<simde__m128i*>(out_l), rex::ppc::simde_mm_vslo(va, vb));
      simde_mm_store_si128(reinterpret_cast<simde__m128i*>(out_r), rex::ppc::simde_mm_vsro(va, vb));
      for (int i = 0; i < 16; ++i) {
        const uint8_t exp_l = (i < s) ? 0u : pat[i - s];
        const uint8_t exp_r = (i + s < 16) ? pat[i + s] : 0u;
        if (out_l[i] != exp_l) vslo_ok = false;
        if (out_r[i] != exp_r) vsro_ok = false;
      }
    }
    // Verify simde_mm_vsl for bit shifts 0..7
    for (int sh = 0; sh < 8; ++sh) {
      alignas(16) uint64_t a64[2] = {0x8123456789ABCDEFULL, 0x0FEDCBA987654321ULL};
      alignas(16) uint8_t bbuf[16]{};
      bbuf[0] = static_cast<uint8_t>(sh);
      const simde__m128i r = rex::ppc::simde_mm_vsl(
          simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(a64)),
          simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(bbuf)));
      alignas(16) uint64_t out64[2]{};
      simde_mm_store_si128(reinterpret_cast<simde__m128i*>(out64), r);
      const uint64_t exp0 = (sh == 0) ? a64[0] : (a64[0] << sh);
      const uint64_t exp1 = (sh == 0) ? a64[1] : ((a64[1] << sh) | (a64[0] >> (64 - sh)));
      if (out64[0] != exp0 || out64[1] != exp1) vsl_ok = false;
    }
    // Verify vmaxfp / vminfp AltiVec rules: (+0,-0), denorm flush, vA-first NaN quiet.
    alignas(16) uint32_t au[4] = {0x00000000u, 0x80000001u, 0x7FC01234u, 0x3F800000u};
    alignas(16) uint32_t bu[4] = {0x80000000u, 0x00000001u, 0x7F805678u, 0x7F800001u};
    simde__m128 fa = simde_mm_load_ps(reinterpret_cast<const float*>(au));
    simde__m128 fb = simde_mm_load_ps(reinterpret_cast<const float*>(bu));
    alignas(16) uint32_t mx[4]{}, mn[4]{};
    simde_mm_store_ps(reinterpret_cast<float*>(mx), rex::ppc::simde_mm_vmaxfp(fa, fb));
    simde_mm_store_ps(reinterpret_cast<float*>(mn), rex::ppc::simde_mm_vminfp(fa, fb));
    // Lane 0: (+0, -0) -> max=+0 (0x00000000), min=-0 (0x80000000)
    // Lane 1: (-denorm, +denorm) -> flushed to (-0, +0) -> max=+0, min=-0
    // Lane 2: (qNaN 0x7FC01234, sNaN 0x7F805678) -> vA first -> 0x7FC01234
    // Lane 3: (1.0f, sNaN 0x7F800001) -> quiet(vB) -> 0x7FC00001
    if (mx[0] != 0x00000000u || mn[0] != 0x80000000u) fp_ok = false;
    if (mx[1] != 0x00000000u || mn[1] != 0x80000000u) fp_ok = false;
    if (mx[2] != 0x7FC01234u || mn[2] != 0x7FC01234u) fp_ok = false;
    if (mx[3] != 0x7FC00001u || mn[3] != 0x7FC00001u) fp_ok = false;
    L("[P33.1] NEON intrinsics vslo=%d vsro=%d vsl=%d vmaxminfp=%d -> %s",
      vslo_ok ? 1 : 0, vsro_ok ? 1 : 0, vsl_ok ? 1 : 0, fp_ok ? 1 : 0,
      (vslo_ok && vsro_ok && vsl_ok && fp_ok) ? "PASS" : "FAIL");
  }

  // 16. Pass 33: Verify Clean-Room Native ARM64 FMOD kernels (mono->stereo,
  //     stereo->stereo incl. in-place, and fp16 IsIdentityMatrix).
  {
    using namespace fh1::switch_natives;
    bool mono_ok = true, stereo_ok = true, mat_ok = true;
    constexpr uint32_t kCnt = 11u;  // exercises 2x NEON (8) + scalar tail (3)
    alignas(16) uint8_t msrc[kCnt * 4u]{};
    alignas(16) uint8_t mdst[kCnt * 8u]{};
    alignas(16) uint8_t ssrc[kCnt * 8u]{};
    alignas(16) uint8_t sdst[kCnt * 8u]{};
    float ref_m[kCnt * 2u]{}, ref_s[kCnt * 2u]{};
    const float gl = 0.75f, gr = -0.5f;
    for (uint32_t i = 0; i < kCnt; ++i) {
      const float s = 0.1f * static_cast<float>(i + 1u);
      const float dl = 0.05f * static_cast<float>(i);
      const float dr = -0.025f * static_cast<float>(i);
      StoreBeF32(msrc + i * 4u, s);
      StoreBeF32(mdst + i * 8u + 0u, dl);
      StoreBeF32(mdst + i * 8u + 4u, dr);
      ref_m[i * 2u + 0u] = std::fmaf(s, gl, dl);
      ref_m[i * 2u + 1u] = std::fmaf(s, gr, dr);

      const float sl = 0.2f * static_cast<float>(i + 1u);
      const float sr = -0.3f * static_cast<float>(i + 1u);
      StoreBeF32(ssrc + i * 8u + 0u, sl);
      StoreBeF32(ssrc + i * 8u + 4u, sr);
      StoreBeF32(sdst + i * 8u + 0u, dl);
      StoreBeF32(sdst + i * 8u + 4u, dr);
      ref_s[i * 2u + 0u] = std::fmaf(sl, gl, dl);
      ref_s[i * 2u + 1u] = std::fmaf(sr, gr, dr);
    }
    FmodMixMonoToStereoBe(msrc, mdst, kCnt, gl, gr);
    FmodMixStereoToStereoBe(ssrc, sdst, kCnt, gl, gr);
    for (uint32_t i = 0; i < kCnt * 2u; ++i) {
      if (std::fabs(LoadBeF32(mdst + i * 4u) - ref_m[i]) > 1e-6f) mono_ok = false;
      if (std::fabs(LoadBeF32(sdst + i * 4u) - ref_s[i]) > 1e-6f) stereo_ok = false;
    }
    // Verify FmodIsIdentityMatrixBe (4x4 identity vs perturbed diagonal vs non-square)
    alignas(16) uint8_t mem[512]{};
    auto put16 = [&](uint32_t off, uint16_t v) {
      uint16_t be = __builtin_bswap16(v);
      std::memcpy(mem + off, &be, 2);
    };
    auto put32 = [&](uint32_t off, uint32_t v) {
      uint32_t be = __builtin_bswap32(v);
      std::memcpy(mem + off, &be, 4);
    };
    StoreBeF32(mem + 148u, 1.0f);
    for (uint32_t r = 0; r < 4u; ++r) {
      const uint32_t rp = 256u + r * 16u;
      put32(40u + r * 4u, rp);
      for (uint32_t c = 0; c < 4u; ++c) {
        put16(rp + c * 2u, (r == c) ? 0x3C00u : 0x0000u);
      }
    }
    if (FmodIsIdentityMatrixBe(mem, 0u, 4, 4) != 0) mat_ok = false;
    if (FmodIsIdentityMatrixBe(mem, 0u, 4, 2) != 37) mat_ok = false;
    put16(256u + 16u + 2u, 0x3C01u);  // perturb (1,1)
    if (FmodIsIdentityMatrixBe(mem, 0u, 4, 4) != 65) mat_ok = false;
    L("[P33.2] Native FMOD kernels mono=%d stereo=%d idmat=%d -> %s",
      mono_ok ? 1 : 0, stereo_ok ? 1 : 0, mat_ok ? 1 : 0,
      (mono_ok && stereo_ok && mat_ok) ? "PASS" : "FAIL");
  }

  // 17. Pass 33: Verify FH1 role-pinned thread priorities, WaitMultiple stack
  //     zero-RTTI WaitAll/WaitAny, and lock-free Horizon futex GpuWriteSignal.
  {
    auto gate = rex::thread::Event::CreateManualResetEvent(false);
    rex::thread::Thread::CreationParameters tp{};
    tp.stack_size = 128 * 1024;
    auto spawn = [&]() {
      return rex::thread::Thread::Create(tp, [&]() {
        rex::thread::Wait(gate.get(), false, std::chrono::milliseconds(2000));
      });
    };
    auto t_main = spawn();
    auto t_aud = spawn();
    auto t_ren = spawn();
    auto t_io = spawn();
    auto t_cmd_x = spawn();
    int32_t pm = -1, pa = -1, pr = -1, pio = -1, c_cmd_x = -1;
    if (t_main && t_aud && t_ren && t_io && t_cmd_x) {
      t_main->set_name("Guest 8255AE10 (F8000010)");
      t_main->set_priority(0);  // must stay pinned at 0x26!
      t_aud->set_name("Guest 82FB4AF8 (F8000014)");
      t_ren->set_name("Guest 825A6320 (F8000018)");
      t_io->set_name("Guest 82E4B478 (F800001C)");
      t_cmd_x->set_name("GPU Commands (F8000004)");
      pm = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_main.get());
      pa = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_aud.get());
      pr = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_ren.get());
      pio = fh1::switch_platform::GetSwitchThreadHorizonPriority(t_io.get());
      c_cmd_x = fh1::switch_platform::GetSwitchThreadIdealCore(t_cmd_x.get());
    }
    gate->Set();
    if (t_main) rex::thread::Wait(t_main.get(), false, std::chrono::milliseconds(2000));
    if (t_aud) rex::thread::Wait(t_aud.get(), false, std::chrono::milliseconds(2000));
    if (t_ren) rex::thread::Wait(t_ren.get(), false, std::chrono::milliseconds(2000));
    if (t_io) rex::thread::Wait(t_io.get(), false, std::chrono::milliseconds(2000));
    if (t_cmd_x) rex::thread::Wait(t_cmd_x.get(), false, std::chrono::milliseconds(2000));

    // Lock-free futex SignalGpuWrite / WaitForGpuWrite test
    const uint32_t seq0 = rex::system::GpuWriteSequence();
    std::atomic<bool> woke{false};
    std::thread sig_t([&]() {
      rex::thread::Sleep(std::chrono::milliseconds(5));
      rex::system::SignalGpuWrite();
    });
    rex::system::WaitForGpuWrite(seq0, std::chrono::milliseconds(500));
    woke.store(rex::system::GpuWriteSequence() != seq0, std::memory_order_release);
    sig_t.join();

    // WaitAll stack path (4 events, zero heap alloc)
    auto e0 = rex::thread::Event::CreateManualResetEvent(true);
    auto e1 = rex::thread::Event::CreateManualResetEvent(true);
    auto e2 = rex::thread::Event::CreateManualResetEvent(true);
    auto e3 = rex::thread::Event::CreateManualResetEvent(true);
    rex::thread::WaitHandle* wh[4] = {e0.get(), e1.get(), e2.get(), e3.get()};
    const bool wa_ok =
        (rex::thread::WaitAll(wh, 4, false, std::chrono::milliseconds(100)) ==
         rex::thread::WaitResult::kSuccess);

    const bool p33_3_ok =
        (pm == 0x26) && (pa == 0x28) && (pr == 0x2A) && (pio == 0x32) &&
        (c_cmd_x == 2) && woke.load() && wa_ok;
    L("[P33.3] FH1 prio(m=0x%X,a=0x%X,r=0x%X,io=0x%X) cmd_core=%d futex=%d waitall=%d -> %s",
      pm, pa, pr, pio, c_cmd_x, woke.load() ? 1 : 0, wa_ok ? 1 : 0,
      p33_3_ok ? "PASS" : "FAIL");
  }

  L("DONE");
  return 0;
}
