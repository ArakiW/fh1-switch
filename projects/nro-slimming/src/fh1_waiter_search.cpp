// fh1_waiter_search.cpp -- locate the struct a blocked guest thread reads its wait
// handle from, using a value the running context gives us rather than an address
// computed by hand.
//
// WHY THE PREVIOUS TWO PROBES FAILED
//
// vtable_dump: read the vtable at offset 0 of the kernel objects. They are
//   X_DISPATCH_HEADERs -- 01000000 00000000 52455800 F80004xx, where 0x52455800 is
//   "REX\0" -- so there is no vtable. Measured, negative.
//
// struct_hunt: scan blocked threads' stacks for a struct base whose +52 held a
//   handle. Zero hits across 1,045 thread-passes, correctly: the waiter
//   recomputes its base (`ctx.r11.s64 = -2093940736; ctx.r31.s64 = ... + 25648`)
//   and a recomputed constant is never spilled, so it can never be on a stack.
//
// deadlock_struct: hard-coded a base transcribed from that same constant and
//   hand-decoded the assembly comment rather than reading the emitted value. It
//   printed 87 passes of "SELF-TEST FAIL: OFFSET APPEARS WRONG" with both +16 and
//   +52 reading zero, which is the honest reading: the address is unverified.
//   One more hand-transcription would have been a third guess in the same place.
//
// WHAT THIS DOES INSTEAD
//
// A thread frozen inside the wait wrapper has the handle it is waiting on in
// r31, because the wrapper's first statement is `ctx.r31 = ctx.r3` and r3 is the
// handle. That value comes from the live guest context -- it is not computed by
// anyone, including this file. And the struct that holds the handle must contain
// it at +52 (that is what the waiter's `lwz r3,52(r31)` means).
//
// So: take the handle from a frozen thread, search the guest's committed memory
// for that exact 32-bit value, and dump what surrounds every hit. A hit IS the
// struct. No address is transcribed anywhere in this file, and there is nothing
// to get wrong except the search itself.
//
// If no hit is found, that is a real result and it says the struct is not a
// simple stored value -- the handle may be reached through a chain, or the field
// may be computed. The log says which.
//
// Output is raw write(2) to its own fd, no stdio, no atexit, no signal handler:
// the harness ends runs with taskkill and on Windows TerminateProcess does none
// of those three, which is how a 420-second run produced zero lines from a
// counter wired that way.

#include <rex/memory.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

#if FH1_WAITER_SEARCH
namespace {

std::atomic<int> g_fd{-1};

int WsFd() {
  int fd = g_fd.load(std::memory_order_acquire);
  if (fd >= 0) {
    return fd;
  }
  int expected = -1;
  if (!g_fd.compare_exchange_strong(expected, -2, std::memory_order_acq_rel)) {
    return expected >= 0 ? expected : -1;
  }
  const int opened = ::open("sdmc:/fh1_waiter_search.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  g_fd.store(opened, std::memory_order_release);
  return opened;
}

void Wsf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

void Wsf(const char* fmt, ...) {
  const int fd = WsFd();
  if (fd < 0) {
    return;
  }
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) {
    ssize_t ignored =
        ::write(fd, buf, static_cast<size_t>(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1));
    (void)ignored;
  }
}

bool IsHandle(std::uint32_t v) { return v >= 0xF8000000u && v <= 0xF8FFFFFFu; }

// Guest-visible regions worth searching, taken from what the run's own logs
// already show as populated: the main image's code+data (0x82000000-0x86000000),
// the low heap (0x02E00000-0x04000000) and the kernel-object cluster at
// 0x30000000. These are SIZES, not addresses of a struct -- the search finds the
// address.
struct Region {
  std::uint32_t lo;
  std::uint32_t hi;
  const char* name;
};
constexpr Region kRegions[] = {
    {0x82A60000u, 0x83400000u, "image.data"},  // .data/.bss of the main XEX
    {0x30000000u, 0x30200000u, "kernel.objects"},
    {0x02E00000u, 0x04000000u, "low.heap"},
};
constexpr int kRegionCount = static_cast<int>(sizeof(kRegions) / sizeof(kRegions[0]));

constexpr int kMaxHits = 24;

// The vtables of the worker classes, read at runtime because they cannot be
// reached statically.
//
// The whole 0x82A7xxx worker/job family is vtable-dispatched: sub_82A746F8 (the
// drainer's entry), sub_82A7A280 (the other frozen entry) and sub_82A74820 (the
// "hand work to a worker" primitive) ALL have zero direct call sites, so no amount
// of static analysis connects them. Their vtables live in the XEX's compressed
// data segment, which is why this was parked as unwinnable for weeks.
//
// It is not unwinnable at runtime. A polymorphic object stores its vtable pointer
// at offset 0 on the PowerPC ABI, and the thread census already prints each
// thread's guest object address (e.g. F800043C -> 30065018). So: read one word at
// the object, and if it lands in the guest image, dump the entries. Those entries
// are guest function addresses that resolve-guest-addr.py already knows how to
// name, which turns "the vtable is in a segment I cannot read" into a list.
//
// The implementation is at the end of this file, OUTSIDE the anonymous namespace,
// because the title calls it across translation units. A forward declaration of
// the vtable-shaped signature is not enough on its own -- the linker complains
// about an undefined reference, which does not point at linkage.

// The job-queue singleton, read out of the generated code, not guessed.
//
// sub_82A74820 (pinyon_shift_recomp.72.cpp:18786) is the "hand work to a worker"
// primitive.  Its prologue, verbatim:
//
//     // lis r11,-31951
//     ctx.r11.s64 = -2093940736;          // low 32 bits = 0x83310000
//     // addi r31,r11,26000
//     ctx.r31.s64 = ctx.r11.s64 + 26000;  // 0x83310000 + 0x6590 = 0x83316590
//     // lwz r11,32(r31)                   // 0x833165B0
//     if (r11 != 0) { r3 = 0xC000026E; return; }        // busy -> give up
//     ...
//     KfAcquireSpinLock(r31 + 4);                      // 0x83316594
//     *(r30+48) = r31+8; *(r30+52) = *(r31+12);        // 0x83316598 / 0x8331659C
//     *(r31+12) = r30+48; KfReleaseSpinLock(r31+4);
//     KeSetEvent(r31+16, 1, 0);                        // 0x833165A0
//     return 259;                                      // 0x103
//
// Layout, all of it read off those instructions:
//     +0  0x83316590  owner token (compared against r13+256)
//     +4  0x83316594  spinlock
//     +8  0x83316598  queue head
//     +12 0x8331659C  queue tail
//     +16 0x833165A0  the event the drainer waits on -- KeSetEvent target
//     +32 0x833165B0  busy flag
//
// CORRECTION, and it matters: an earlier revision of this file had the base as
// 0x83316540, which is 0x50 too low, and reported "0xC000029E" for the busy
// return.  Both were wrong.  The wrong base is the more dangerous of the two,
// because 0x83316540 + 0x60 happens to equal 0x833165A0, so the EVENT address
// came out right while every other field was read from 0x50 below the real
// structure -- and that window is all zeros, so the dump printed a confident
// "+32 = 00000000  <== not busy" that was never a reading of the busy flag at all.
// The base here is derived from the two instructions above, in this comment, so
// the arithmetic can be rechecked without opening the file.
//
// If +32 is still nonzero at the end of a run, the queue is stuck marked busy
// and no drainer will ever be woken.  This is the one number that separates
// "the producer gave up because the queue was busy" from "the producer was
// never called at all", and nothing in the logs reports it.
constexpr std::uint32_t kQueueBase = 0x83316590u;
constexpr std::uint32_t kQueueBusy = 32;
constexpr std::uint32_t kQueueEvent = 16;
constexpr std::uint32_t kQueueFields[] = {0, 4, 8, 12, 16, 20, 32, 36, 40, 48, 52, 60, 64, 80, 96};
constexpr int kQueueFieldCount =
    static_cast<int>(sizeof(kQueueFields) / sizeof(kQueueFields[0]));

// Sweep on every 5th heartbeat, forever.
//
// The pass limit this replaces was wrong in both directions. Threads freeze at
// DIFFERENT times: the first build sampled heartbeat 1 and found one handle,
// because at heartbeat 1 only one thread had a handle-shaped r31 -- the two
// threads blocked on the never-issued handles had not stopped yet. A budget of
// "6 passes" therefore guaranteed the two most interesting threads were never
// sampled. The cost that forced a cap is gone (one TranslateVirtual per 4 KiB
// page instead of one per word: ~3,600 per sweep instead of ~1.2 million), so
// there is nothing left to ration.
constexpr int kPassStride = 5;
std::atomic<int> g_pass{0};
// Separate counter for the heartbeat-driven queue dump, so its "pass=" number means
// "heartbeat N" rather than "stall-report N".  Conflating them would make the header
// of a terminal-state block look like a startup one.
std::atomic<int> g_job_queue_pass{0};

}  // namespace

// Defined OUTSIDE the anonymous namespace, unlike everything above it, because
// the title calls it across translation units. Leaving it inside gave it internal
// linkage and the link failed with
//   undefined reference to `fh1_worker_vtable_dump(rex::memory::Memory*, unsigned int,
//                                                 unsigned int, char const*)'
// which reads like a missing definition rather than a linkage mistake.
//
// Wsf is private to the anonymous namespace, so this file-local shim is how the
// out-of-line function reaches the one writer. The alternative -- duplicating the
// fd/lazy-open logic -- is how the two copies drift apart.
namespace {
void emitf_note(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

void emitf_note(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  char buf[256];
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) {
    const int fd = WsFd();
    if (fd < 0) {
      return;
    }
    ssize_t ignored =
        ::write(fd, buf, static_cast<size_t>(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1));
    (void)ignored;
  }
}
}  // namespace

void fh1_worker_vtable_dump(rex::memory::Memory* mem, std::uint32_t guest_obj,
                            std::uint32_t thread_id, const char* entry_name) {
  if (!mem || guest_obj == 0) {
    return;
  }
  const std::uint8_t* op = mem->TranslateVirtual(guest_obj);
  if (!op) {
    return;
  }
  const std::uint32_t vt = rex::memory::load_and_swap<std::uint32_t>(op);
  // Five conversions, five arguments, and every label names the value it prints.
  //
  // This line was wrong twice over and shipped for 533 heartbeats producing
  // nothing but noise. The format string had SIX conversions but only five
  // arguments, so every value after the first was shifted one slot and the
  // sixth read whatever happened to sit above the call's stack frame. The
  // comment above it already claimed "six conversions, six arguments" -- the
  // diagnosis was written down and the code was never changed to match, so the
  // next reader believed it was fixed.
  //
  // What it printed, against what it meant:
  //     %s        -> ""            entry_name, empty for these threads
  //     (%08X)    -> F8000014      thread_id
  //     thread=   -> 30012018      guest_obj      <- label was wrong
  //     object=   -> 06000000      vt             <- label was wrong
  //     field0=   -> 876A6578      a const char* read as hex
  //     %s        -> SFCI          MISSING ARG, stack garbage
  // and every one of the 533 lines read identically, across seven different
  // thread objects, which is the tell: a real reading cannot be constant.
  //
  // Count conversions mechanically, not by eye. See eden-test/_scratch/
  // fmtarg-audit.py, which reproduces the mismatch and the mapping.
  emitf_note("WORKER-VTABLE %s thread_handle=%08X guest_obj=%08X field0=%08X %s\n", entry_name,
             thread_id, guest_obj, vt,
             (vt >= 0x82000000u && vt < 0x86000000u) ? "(in guest image)"
                                                      : "(NOT a vtable: these are"
                                                        " X_DISPATCH_HEADER kernel objects,"
                                                        " offset 0 is the type word)");
  if (!(vt >= 0x82000000u && vt < 0x86000000u)) {
    return;
  }
  for (int e = 0; e < 24; ++e) {
    const std::uint8_t* p = mem->TranslateVirtual(static_cast<std::uint32_t>(vt + e * 4));
    const std::uint32_t fn = p ? rex::memory::load_and_swap<std::uint32_t>(p) : 0xDEADBEEFu;
    emitf_note("      vtable[%2d] = %08X\n", e, fn);
  }
}

// Job-queue snapshot, split out so the title heartbeat can drive it independently.
//
// It used to live inside fh1_waiter_search_tick, which is only reached from the wait
// STALL path.  Measured: a real 300-second run produced exactly 1 JOB-QUEUE block,
// because the dump is a startup snapshot and never a terminal state.  A probe whose
// only output is the first second of the run cannot answer "what was the flag at the
// end", which is the entire question.  So this is its own entry point now, driven
// every beat from the heartbeat like every other instrument here.
void fh1_waiter_search_job_queue_tick(rex::memory::Memory* mem) {
  if (!mem) {
    return;
  }
  const int fd = WsFd();
  if (fd < 0) {
    return;
  }
  const int pass = ++g_job_queue_pass;

  // The queue snapshot prints on EVERY pass, unconditionally and independently of
  // whether any thread has frozen yet -- the queue can go busy before the first
  // blocked thread appears, and a report that only prints for blocked threads would
  // miss exactly that.
  //
  // It used to print on pass 1 and every 30th, which was wrong in a way only a
  // progress-normalised run could reveal: a real 420-second run reached pass 13
  // (runs/queuevt-20261004-044830, 13 `alive` lines in fh1_trace.log), so the
  // "every 30th" branch never ran and the only line that reached disk was pass 1 --
  // a startup snapshot.  Its "+32 = 00000000  <== not busy" is therefore not a
  // terminal-state reading and must not be quoted as one.  Fifteen dwords once a
  // second is nothing; the budget is the whole run.
  {
    // A TranslateVirtual that returns non-null does NOT mean the page is backed.  The
    // arena is one big file mapping, so a page that is reserved-but-never-committed
    // still translates and still reads as 0.  Measured consequence: the first version
    // of this dump printed "not busy" off a queue whose event, spinlock and head were
    // ALL zero, which is equally consistent with "this memory was never written".
    // QueryRegionInfo's commit and protect bits are what separate those, so the dump
    // asks for them and refuses to issue a verdict without them.
    auto* heap = mem->LookupHeap(kQueueBase);
    bool in_heap = heap && kQueueBase >= heap->heap_base() &&
                   (kQueueBase - heap->heap_base()) < heap->heap_size();
    rex::memory::HeapAllocationInfo info = {};
    bool have_info = in_heap && heap->QueryRegionInfo(kQueueBase, &info);
    const bool committed =
        have_info && (info.state & rex::memory::kMemoryAllocationCommit) != 0;
    const bool readable =
        have_info && (info.protect & rex::memory::kMemoryProtectRead) != 0;

    Wsf("JOB-QUEUE pass=%d base=%08X busy@%08X event@%08X\n"
        "  (sub_82A74820: r31 = 0x83310000 + 26000 = %08X; if [r31+32] != 0 it returns"
        " 0xC000026E and gives up, else it enqueues and calls KeSetEvent(r31+16, 1, 0)"
        " then returns 259)\n",
        pass, kQueueBase, kQueueBase + kQueueBusy, kQueueBase + kQueueEvent, kQueueBase);
    Wsf("  PAGESTATE in_heap=%d state=%08X protect=%08X commit=%d read=%d region=%08X+%08X\n",
        in_heap ? 1 : 0, have_info ? info.state : 0u, have_info ? info.protect : 0u,
        committed ? 1 : 0, readable ? 1 : 0, have_info ? info.base_address : 0u,
        have_info ? info.region_size : 0u);

    for (int i = 0; i < kQueueFieldCount; ++i) {
      const std::uint32_t off = kQueueFields[i];
      const std::uint8_t* p = mem->TranslateVirtual(kQueueBase + off);
      const bool mapped = p != nullptr;
      const std::uint32_t v =
          mapped ? rex::memory::load_and_swap<std::uint32_t>(p) : 0xDEADBEEFu;
      const char* note = "";
      if (off == kQueueBusy) {
        // Three states, never two.  A zero read from an uncommitted page is not
        // "not busy"; it is "no information".
        if (!in_heap) {
          note = "   <== NOT-IN-HEAP: base is wrong, this is NOT a busy reading";
        } else if (!committed) {
          note = "   <== UNCOMMITTED: reads as 0 because nothing was ever backed here,"
                 " this is NOT a busy reading";
        } else if (!readable) {
          note = "   <== NOT-READABLE: this is NOT a busy reading";
        } else if (v != 0) {
          note = "   <== BUSY: queue marked busy, sub_82A74820 gives up";
        } else {
          note = "   <== not busy (page is committed and readable, so this is a real 0)";
        }
      } else if (off == kQueueEvent) {
        note = "   <== drainer event, KeSetEvent target";
      } else if (off == 4) {
        note = "   <== spinlock, KfAcquireSpinLock/KfReleaseSpinLock";
      }
      Wsf("    +%-4u %08X = %08X%s\n", off, kQueueBase + off, v, note);
    }

    // ---------------------------------------------------------------------
    // The SECOND ring, the one two guest threads are actually parked in.
    //
    // sub_82C010A0 (recomp.84.cpp:23323) opens a critical section, then:
    //     r11 = <literal>            // "lis r11,-31932", emitted as -2092695552
    //     r10 = r11 - 26284          // ring COUNT, compared against 512
    //     r7  = r11 - 26240          // ring BASE, indexed as count*8
    //     if (byte[r10-11] != 0) goto loc_82C01110;   // spin
    // and the setter sub_82C01290 (recomp.224.cpp:24350) does, under the same
    // critical section:  stb 1, (r10-11).
    //
    // The addresses are DERIVED from that literal rather than written as constants,
    // because hand-computing `lis` sign-extension has been wrong three times in this
    // project.  The derivation is checked against itself at compile time and printed
    // every pass, so a wrong value is visible in the log rather than silent.
    //
    // Why it matters: the blocked threads' stack frames (0x82C010E4) are inside
    // sub_82C010A0, and byte[0x83439949] is the single value they are spinning on --
    // and it has never been read by anything.
    {
      const std::uint32_t kLis = static_cast<std::uint32_t>(-2092695552);
      const std::uint32_t kR2Count = kLis - 26284u;
      const std::uint32_t kR2Base = kLis - 26240u;
      const std::uint32_t kR2Flag = kR2Count - 11u;
      // self-check: the three must be one small window, and the flag must sit 11
      // bytes below the count exactly as the generated code computes it.
      static_assert(kR2Flag == kR2Count - 11u, "flag offset must be -11 from count");
      // count = kLis - 26284 and base = kLis - 26240, so BASE sits 44 ABOVE count.
      // (Written the other way round the assert fires at compile time, which is
      // exactly what it is for -- this file had the sign backwards once already.)
      static_assert(kR2Base - kR2Count == 44u, "base must sit 44 above count");

      auto* h2 = mem->LookupHeap(kR2Count);
      const bool in2 = h2 && kR2Count >= h2->heap_base() &&
                       (kR2Count - h2->heap_base()) < h2->heap_size();
      rex::memory::HeapAllocationInfo i2 = {};
      const bool have2 = in2 && h2->QueryRegionInfo(kR2Count, &i2);
      const bool c2 = have2 && (i2.state & rex::memory::kMemoryAllocationCommit) != 0;
      const bool r2 = have2 && (i2.protect & rex::memory::kMemoryProtectRead) != 0;

      auto rd8 = [&](std::uint32_t a) -> int {
        const std::uint8_t* p = mem->TranslateVirtual(a);
        return p ? (int)*p : -1;
      };
      auto rd32 = [&](std::uint32_t a) -> std::uint32_t {
        const std::uint8_t* p = mem->TranslateVirtual(a);
        return p ? rex::memory::load_and_swap<std::uint32_t>(p) : 0xDEADBEEFu;
      };

      Wsf("RING2 pass=%d  derived: lis=%08X count=%08X base=%08X flag=%08X\n"
          "  (sub_82C010A0 spins while byte[flag] != 0; sub_82C01290 stores 1 there)\n",
          pass, kLis, kR2Count, kR2Base, kR2Flag);
      Wsf("  PAGESTATE in_heap=%d state=%08X protect=%08X commit=%d read=%d region=%08X+%08X\n",
          in2 ? 1 : 0, have2 ? i2.state : 0u, have2 ? i2.protect : 0u, c2 ? 1 : 0,
          r2 ? 1 : 0, have2 ? i2.base_address : 0u, have2 ? i2.region_size : 0u);
      const int flag = rd8(kR2Flag);
      Wsf("  SPIN-FLAG %08X = %d%s\n", kR2Flag, flag,
          flag < 0 ? "   <== UNMAPPED" : (flag == 0 ? "   <== 0: producers may proceed"
                                                  : "   <== NONZERO: producers spin here"));
      Wsf("  RING-COUNT %08X = %u%s\n", kR2Count, rd32(kR2Count),
          (rd32(kR2Count) >= 512u) ? "   <== >= 512: full, producer took the 'full' exit"
                                    : "");
      // The slots.  From the generated code:
      //   r8 = count*8 ; r7 = base ; r9 = count+1 ; r11 = r7 + r8
      //   stwx r30, r8, r7     ->  [base + count*8]     = r30   (the job)
      //   stw  r6, 4(r11)     ->  [base + count*8 + 4] = r6    (its length)
      // So slot i is { job = [base + i*8], len = [base + i*8 + 4] }.
      //
      // Note the printed "RING-BASE" line above is [0x83439980], which is base+0*8,
      // i.e. slot 0's job -- NOT a pointer.  That is why it reads as a small number.
      const std::uint32_t cnt = rd32(kR2Count);
      const std::uint32_t show = cnt < 16u ? cnt : 16u;
      for (std::uint32_t i = 0; i < show; ++i) {
        const std::uint32_t job = rd32(kR2Base + i * 8u);
        const std::uint32_t len = rd32(kR2Base + i * 8u + 4u);
        Wsf("  SLOT[%u] job=%08X len=%08X%s\n", i, job, len,
            (job >= 0x82000000u && job < 0x84000000u)
                ? "   <== points into the main image (a guest function)"
                : ((job & 0xF0000000u) == 0xF0000000u ? "   <== looks like an object handle"
                                                        : ""));
      }
      if (cnt > show) {
        Wsf("  (%u more slots not shown)\n", cnt - show);
      }
    }
  }
}

// The handle table the main thread spins on, dumped from the host side.
//
// Everything here is read out of the generated code, not computed:
//
//   sub_82C06A58 (recomp.184.cpp:23837) is the initialiser, arg1 = table base:
//     * zeroes 16 x 16 bytes        -> header bytes 0x00..0xFF (16 u32 directory slots)
//     * r30 = base + 256, r31 = 15, 16 iterations of
//       RtlInitializeCriticalSectionAndSpinCount(r30, 256); r30 += 28
//                                   -> 16 locks at 0x100..0x2BF
//     then tail-calls sub_8261E660(base, ...).  It never touches an entry array.
//
//   sub_824E6E48 (recomp.169.cpp:2420) is the lookup:
//     lock   = RtlEnterCriticalSection(base + 256 + ((key>>12)&0xF)*28)
//     dir    = *(u32*)(base + ((key>>8)&0xF0))          16 u32, stride 4
//     slot   = (key & 0xFFF) * 12                      4096 slots, 12 B each
//     return = *(u32*)(dir + slot + 8)
//
//   sub_82C074E8 is a once-init guard returning the global table base 0x83442B48;
//   all 25 direct call sites of sub_824E6E48 pass exactly that pointer and a 16-bit
//   key (callers pass the result of lhz).  Two independent corroborations of the
//   704-byte header: the next global sits at 0x83442E08 = base + 704, and the
//   initialiser's own lock loop ends at 256 + 16*28 = 704.
//
// So the whole table is 16 buckets x 4096 slots x 12 B = 0xC0000 = 768 KiB of entry
// data behind a 704-byte header.  What this function reports is the one thing that
// decides whether the guest is walking off the end of what it was granted: WHERE THE
// SIXTEEN DIRECTORY POINTERS POINT, and for each, whether the host ever backed it.
//
// A directory slot that is still 0x00000000 means the bucket was never allocated at
// all -- and a lookup that lands on it will load from base+0..0x3F and read whatever
// is there, which is precisely the "walks into memory nobody granted" signature.
void fh1_handle_table_dump(rex::memory::Memory* mem) {
  if (!mem) {
    return;
  }
  const int fd = WsFd();
  if (fd < 0) {
    return;
  }
  static const std::uint32_t kTableBase = 0x83442B48u;
  static const std::uint32_t kHeaderBytes = 704u;
  static const std::uint32_t kSlotsPerBucket = 4096u;
  static const std::uint32_t kEntryBytes = 12u;

  auto* heap = mem->LookupHeap(kTableBase);
  const bool in_heap = heap && kTableBase >= heap->heap_base() &&
                       (kTableBase - heap->heap_base()) < heap->heap_size();
  rex::memory::HeapAllocationInfo info = {};
  const bool have_info = in_heap && heap->QueryRegionInfo(kTableBase, &info);
  Wsf("HANDLE-TABLE base=%08X header=%u buckets=16 slots=%u entry=%u total=%u B\n",
      kTableBase, kHeaderBytes, kSlotsPerBucket, kEntryBytes,
      kHeaderBytes + 16u * kSlotsPerBucket * kEntryBytes);
  Wsf("  PAGESTATE in_heap=%d state=%08X protect=%08X commit=%d read=%d region=%08X+%08X\n",
      in_heap ? 1 : 0, have_info ? info.state : 0u, have_info ? info.protect : 0u,
      (have_info && (info.state & rex::memory::kMemoryAllocationCommit)) ? 1 : 0,
      (have_info && (info.protect & rex::memory::kMemoryProtectRead)) ? 1 : 0,
      have_info ? info.base_address : 0u, have_info ? info.region_size : 0u);

  std::uint32_t backed = 0, null_dirs = 0, unbacked = 0;
  for (std::uint32_t b = 0; b < 16; ++b) {
    const std::uint32_t slot_addr = kTableBase + b * 4u;
    const std::uint8_t* p = mem->TranslateVirtual(slot_addr);
    const std::uint32_t dir = p ? rex::memory::load_and_swap<std::uint32_t>(p) : 0xDEADBEEFu;
    // For a non-null directory, ask the host whether the bucket's first page is
    // actually committed, rather than inferring it from a zero/non-zero value.
    const char* state = "n/a";
    if (dir == 0) {
      state = "NULL: bucket never allocated; a lookup here reads base+0..0x3F";
      ++null_dirs;
    } else if (dir == 0xDEADBEEFu) {
      state = "TRANSLATE-FAILED: table header page not mapped";
    } else {
      auto* dh = mem->LookupHeap(dir);
      if (dh && dir >= dh->heap_base() && (dir - dh->heap_base()) < dh->heap_size()) {
        rex::memory::HeapAllocationInfo di = {};
        if (dh->QueryRegionInfo(dir, &di)) {
          const bool c = (di.state & rex::memory::kMemoryAllocationCommit) != 0;
          const bool r = (di.protect & rex::memory::kMemoryProtectRead) != 0;
          if (c && r) {
            state = "committed+readable";
            ++backed;
          } else {
            state = c ? "committed NOT-readable" : "NOT-committed";
            ++unbacked;
          }
        } else {
          state = "QUERY-FAILED";
          ++unbacked;
        }
      } else {
        state = "OUTSIDE-EVERY-HEAP";
        ++unbacked;
      }
    }
    Wsf("    dir[%2u] @%08X = %08X  bucket_span=%u B  %s\n", b, slot_addr, dir,
        kSlotsPerBucket * kEntryBytes, state);
  }
  Wsf("  SUMMARY buckets=16 null=%u committed_readable=%u not_usable=%u\n", null_dirs,
      backed, unbacked);
  if (backed < 16) {
    Wsf("  VERDICT: only %u of 16 buckets are backed. A key whose high nibble selects a\n"
        "        different bucket will fault, and the guest will keep walking.\n",
        backed);
  }
}
void fh1_waiter_search_tick(rex::memory::Memory* mem, std::uint32_t handle,
                            std::uint32_t thread_id) {
  if (!mem || !IsHandle(handle)) {
    return;
  }
  const int fd = WsFd();
  if (fd < 0) {
    return;
  }
  const int pass = ++g_pass;

  // The stall-path copy still dumps the queue, so a run in which threads freeze
  // early still records it; the heartbeat's job_queue_tick is what guarantees a
  // terminal-state block, because this path is only reached when a thread stalls.
  fh1_waiter_search_job_queue_tick(mem);

  if (pass != 1 && (pass % kPassStride) != 0) {
    return;
  }

  Wsf("WAITER-SEARCH pass=%d thread=%08X handle=%08X  (handle taken from the frozen "
      "thread's r31, not computed here)\n",
      pass, thread_id, handle);

  int total = 0;
  for (int ri = 0; ri < kRegionCount && total < kMaxHits; ++ri) {
    const Region& r = kRegions[ri];
    int here = 0;
    // Page at a time. TranslateVirtual goes through the heap lookup, so calling
    // it per WORD cost ~1.2 million lookups per region per pass and the first
    // build that shipped this burned the entire 150 s run budget on the first
    // thread of the first pass. One call per 4 KiB page is ~1,200 per region and
    // gives the same answer, because every word of a mapped page shares the page's
    // host pointer.
    for (std::uint32_t a = r.lo; a + 4 <= r.hi;) {
      const std::uint32_t page = a & ~0xFFFu;
      const std::uint8_t* base = mem->TranslateVirtual(page);
      if (!base) {
        a = page + 0x1000u;   // whole page unmapped: step over it
        continue;
      }
      const std::uint32_t page_end = (page + 0x1000u) < r.hi ? (page + 0x1000u) : r.hi;
      for (; a + 4 <= page_end; a += 4) {
        if (rex::memory::load_and_swap<std::uint32_t>(base + (a - page)) != handle) {
          continue;
        }
        ++total;
        ++here;
        Wsf("  HIT %-13s addr=%08X  (as +52 the base is %08X)\n", r.name, a, a - 52u);
        for (int d = -64; d <= 64; d += 4) {
          const std::uint32_t q = static_cast<std::uint32_t>(a + d);
          const std::uint8_t* qp = mem->TranslateVirtual(q);
          const std::uint32_t v = qp ? rex::memory::load_and_swap<std::uint32_t>(qp) : 0xDEADBEEFu;
          const char* mark = (d == 0) ? "  <== the handle"
                                       : (d == -52 ? "  <== would be +52 of this base" : "");
          Wsf("      %+5d  %08X = %08X%s\n", d, q, v, mark);
        }
        if (total >= kMaxHits) {
          break;
        }
      }
      if (total >= kMaxHits) {
        break;
      }
    }
    if (here > 0) {
      Wsf("  -- %s contributed %d hit(s)\n", r.name, here);
    }
  }

  if (total == 0) {
    Wsf("  NO HIT for %08X in %d region(s). The struct is not a plainly stored\n"
        "  32-bit value, or it lives outside these regions -- both are real\n"
        "  results, and the distinction is which one this line says it is.\n",
        handle, kRegionCount);
  } else {
    Wsf("  total hits: %d\n", total);
  }
}
#endif  // FH1_WAITER_SEARCH

// ---------------------------------------------------------------------------
// WHO POINTS AT A STATIC DISPATCH TABLE, 2026-10-18.
//
// The last open question about the stale-handle deadlock: guest slot 0x832E6404 is
// written by exactly one function, sub_82C00E10, whose only caller that passes the
// slot is sub_8315E8A8. sub_8315E8A8 has ZERO direct branch sites tree-wide, so it
// is dispatched indirectly -- and in the decrypted image its pointer sits at guest
// 0x823C93B0, slot 239 of the static table that starts at 0x823C8C38.
//
// A static table is not enough: something must hold a pointer to it. This scans the
// same three regions for a small FIXED list of table-start pointers and prints where
// each one is stored, which names the object.
//
// ONE pass only (guarded by a std::atomic_flag), and only on the first heartbeat:
// a vtable pointer is established at construction and never changes, so re-scanning
// it every beat would be pure cost -- the same reasoning that made the sweep ring
// budgeted. The regions are page-at-a-time for the reason documented above
// (per-WORD TranslateVirtual burned an entire 150 s run budget on the first build).
// ---------------------------------------------------------------------------
#if FH1_WAITER_SEARCH
// Plain C++ linkage, NOT extern "C": the sibling entry points in this file
// (fh1_waiter_search_job_queue_tick, fh1_handle_table_dump) are declared that way in
// fh1_switch_main_extdata.cpp with a comment explaining that main.o's undefined list
// carries their mangled names. An extern "C" definition here would mangle differently
// and fail to link -- which the -fsyntax-only gate cannot catch, so it is worth
// saying out loud rather than rediscovering in a 25-minute build.
void fh1_table_ptr_scan_once(rex::memory::Memory* mem) {
  static std::atomic_flag done = ATOMIC_FLAG_INIT;
  if (!mem || done.test_and_set(std::memory_order_relaxed)) {
    return;
  }
  // { pointer we are looking for, what it is }
  //
  // TARGETING, corrected 2026-10-18 after the first build of this scan reported
  // NO HIT for both of its original targets (the ordinal-table starts
  // 0x823C8C38 / 0x823687F0). That was my error, not a negative result: those
  // 2400-slot runs are the XEX module's ordinal function table -- what
  // ppc_func_mappings.bin encodes -- and NOTHING stores a pointer to its base,
  // because it is indexed by ordinal, not referenced by an object.
  //
  // What is referenced is the real vtable, and it lives in .bss: the image contains
  // 0x8315E8A8 at guest 0x831F780C, with 0x8315E870 immediately before it, zeros
  // all around, and ZERO pointers to 0x831F7808/0x831F780C anywhere in the image.
  // That is the signature of a vtable the XEX loader fills in at load time.
  //
  // So scan for the FUNCTION POINTERS themselves. A hit is then the address of a
  // vtable slot inside some object, which is what names the object.
  struct Want {
    std::uint32_t ptr;
    const char* what;
  };
  static const Want kWant[] = {
      {0x8315E8A8u, "sub_8315E8A8 -> sub_82C00E10 (THE SLOT WRITER)"},
      {0x8255AE10u, "sub_8255AE10 (worker thread entry)"},
      {0x8255AE80u, "sub_8255AE80 (main thread: spawn then wait forever)"},
  };
  const int fd = g_fd.load(std::memory_order_acquire);
  if (fd < 0) {
    return;
  }
  Wsf("TABLE-PTR-SCAN one-shot over %d region(s), %d target(s)\n", kRegionCount,
      static_cast<int>(sizeof(kWant) / sizeof(kWant[0])));
  for (const Want& want : kWant) {
    int total = 0;
    for (int ri = 0; ri < kRegionCount && total < kMaxHits; ++ri) {
      const Region& r = kRegions[ri];
      int here = 0;
      for (std::uint32_t a = r.lo; a + 4 <= r.hi;) {
        const std::uint8_t* page = mem->TranslateVirtual(a);
        if (!page) {
          a = (a & ~0xFFFu) + 0x1000u;
          continue;
        }
        const std::uint32_t words = 0x1000u - (a & 0xFFFu);
        for (std::uint32_t k = 0; k + 4 <= words; k += 4) {
          if (rex::memory::load_and_swap<std::uint32_t>(page + k) == want.ptr) {
            Wsf("  HIT %-20s addr=%08X  (in %s)  <== %s\n", r.name, a + k, r.name,
                want.what);
            ++here;
            ++total;
            if (total >= kMaxHits) {
              break;
            }
          }
        }
        a += words;
      }
      if (here > 0) {
        Wsf("  -- %s contributed %d hit(s) for %08X\n", r.name, here, want.ptr);
      }
    }
    if (total == 0) {
      Wsf("  NO HIT for %08X (%s). It is not stored as a plainly aligned 32-bit\n"
          "      value inside these three regions -- a real result, and it does NOT\n"
          "      mean the table is unreachable.\n",
          want.ptr, want.what);
    } else {
      Wsf("  total hits for %08X: %d\n", want.ptr, total);
    }
  }
}
#endif  // FH1_WAITER_SEARCH
