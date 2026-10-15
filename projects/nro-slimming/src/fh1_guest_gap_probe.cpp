// fh1_guest_gap_probe.cpp -- find out who is pointing at the unbacked guest gap.
//
// What it answers
// ---------------
// Eden reports ~35,000 unmapped guest accesses per 180 s.  Cross-checking the host's
// own "MMAN place" log against Eden's fault log (eden-test/crosscheck-place-vs-touch.py,
// self-checked) gives an unambiguous, measured split:
//
//   host placed exactly 36 view0 pages  = guest virtual 0x30000000..0x30023FFF
//   guest faulted on exactly 62 pages    = guest virtual 0x30026000..0x30069FFF
//   overlap                             = 0 pages
//
// in three contiguous runs (64 KiB, 48 KiB, 136 KiB), first faulted at t=24.9 / 26.8 /
// 30.5 s.  The dominant motion is a +4 forward sweep at exactly 1024 faults per 4 KiB
// page -- a full page read one dword at a time -- running from t=30.5 s to t=176.5 s.
// The same loop interleaves writes to host addresses 0x21E12E3FF0..0x28, storing
// self-referential interior pointers (0x21E12E4008), i.e. the guest is walking an
// intrusive list whose nodes are HOST addresses.
//
// So the guest believes it owns memory in 0x30026000..0x3006A000 that the host never
// backed.  This file answers the next question: WHAT DOES THE GUEST THINK IS THERE?
//
// Two independent measurements, so neither can be a restatement of the other:
//
//   1. PAGETABLE -- the host's own truth about the gap: per page, the allocation state
//      and protection bits from BaseHeap::QueryRegionInfo, plus whether the page is
//      inside a heap at all.  No inference.
//   2. POINTERS -- every committed+readable dword in the guest heaps whose value lands
//      inside the gap.  A hit names the guest FIELD that holds the bad pointer, and
//      from there the code that fills that field.
//
// Deliberate design rules, all of which are there because a previous revision of this
// tree got them wrong:
//
//   * The gap is not a constant I computed.  It is a compile-time-overridable pair of
//     bounds whose defaults are the MEASURED values, and the probe prints the values it
//     actually used in every header line so a stale default can never be misread.
//   * Zero hits is a FAILURE, not a finding.  A scan that finds nothing must say
//     "SELFCHECK FAIL: no pointer into the gap; either the gap is reached by computed
//     arithmetic rather than a stored pointer, or the scan ranges are wrong" -- it must
//     never print a clean "no references" and let that be read as an answer.  The
//     project's own history is that a checker which cannot fail is how a false
//     "0 functions" survived several rounds of analysis.
//   * Raw write(2) with a lazy O_TRUNC open guarded by compare_exchange.  The harness
//     stops the emulator with taskkill; on Windows TerminateProcess runs no atexit
//     handler and delivers no signal, so anything on that path writes zero lines.
//     The only mechanism proven to fire on every run is the title's 1 Hz heartbeat,
//     so the report is emitted there.
//   * No host lock anywhere.  A std::mutex on a guest-facing path deadlocked 2 of 4
//     threads in an earlier revision of this tree.  QueryRegionInfo takes the heap's
//     own mutex internally, which is pre-existing and fine.
//
// Bounded: at most kMaxHitLines pointer hits are printed, and the counters past that
// stay exact because they are derived from counting, not from the printed lines.

#include <fcntl.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <atomic>

#ifndef FH1_GUEST_GAP
#define FH1_GUEST_GAP 0
#endif

#if FH1_GUEST_GAP

#include <rex/platform.h>
#include <rex/types.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>

namespace {

// ---------------------------------------------------------------------------
// The gap.  Defaults are the values measured in
// eden-test/runs/queuevt-20261004-044830, cross-checked by
// eden-test/crosscheck-place-vs-touch.py (placed & faulted = 0 pages).
// ---------------------------------------------------------------------------
#ifndef FH1_GUEST_GAP_LO
// WINDOW MOVED, 2026-10-05.  Was 0x30026000-0x3006A000, which was measured from a
// single TRUNCATED run and is therefore a snapshot, not a range -- a later 300 s run
// had the guest at guest 0x300F3204, well past it.  After pre-committing
// 0x30000000-0x31000000 the sweep there vanished entirely (0 unmapped accesses inside
// it) and the SAME pattern turned up immediately afterwards, over
// 0x02E00000-0x02E16000: one contiguous +4 run of 22,590 Read32s, 1024 per 4 KiB
// page.  That range is the FIRST page of a block the host reported placing
// successfully:
//   AR grant base=2E000000 size=02000000 pages=8192 asked_size=02000000
//   MMAN place addr=0x12e000000 want=0x2000000 got=0x2000000 rc=0
// So the question this probe now answers is sharp: does QueryRegionInfo say that
// page is committed, and if it does, can it actually be read?  "place reported
// rc=0" and "the memory is there" are different claims and nothing so far has
// tested the second.
#define FH1_GUEST_GAP_LO 0x02E00000u
#endif
#ifndef FH1_GUEST_GAP_HI
#define FH1_GUEST_GAP_HI 0x02E20000u
#endif
#ifndef FH1_GUEST_GAP_CTRL_LO
// Control window moved with the target: same size, next 128 KiB up, still inside
// the same heap and still unallocated, so the chance-rate arithmetic still applies.
#define FH1_GUEST_GAP_CTRL_LO 0x02E20000u
#endif
#ifndef FH1_GUEST_GAP_CTRL_HI
#define FH1_GUEST_GAP_CTRL_HI 0x02E40000u
#endif

// Slices to sweep for pointers into the gap.  Same four slices the host-pointer scan
// uses, because they are the only guest-heap regions worth reading, and the host-pointer
// scan already established which of them are actually committed.
struct ScanRange {
  const char* name;
  std::uint32_t lo;
  std::uint32_t hi;
};
const ScanRange kScanRanges[] = {
    {"v00000000.heap", 0x02E00000u, 0x04000000u},
    {"v40000000.heap", 0x40000000u, 0x48000000u},
    {"v80000000.heap", 0x80000000u, 0x8C000000u},
    {"v90000000.heap", 0x90000000u, 0x94000000u},
};

// A second window of identical size, elsewhere in guest virtual space, used as a
// CONTROL.  Without it this probe cannot tell a real pointer from a coincidence, and
// that is not hypothetical: the first revision of this file scanned 155,904 pages
// (~638 million dwords) for values inside a 272 KiB window and reported 4,920 hits
// as "stored pointer(s) into the gap" with a SELFCHECK PASS.
//
//   expected by chance alone = dwords_scanned * window_dwords / 2^32
//                           = 638e6 * 69632 / 4.295e9  ~=  10,340
//
// The measured 4,920 is BELOW that.  So the hits were noise, and the honest report
// is "indistinguishable from chance", not "5412 pointers".  The control makes that
// comparison a measurement instead of an argument: if the control window yields a
// similar count, there is nothing here.
//
// The window values themselves moved up to the gap header, where the same
// explanation applies to a control 128 KiB above the target.  These two lines used
// to be here; leaving them would be a second #ifndef for the same macro, so the
// first definition would win and this comment would describe nothing.

// Cost control, added after the first revision was measured starving the heartbeat.
// The four ranges above total ~402 MiB ~= 103,000 pages, and doing that on the 1 Hz
// title heartbeat held a 300-second run to 13 heartbeats -- the probe had become the
// bottleneck it was built to diagnose.  One page in FH1_GAP_PAGE_STRIDE is scanned
// per pass, and the pass itself only runs every FH1_GAP_PASS_STRIDE beats, which
// brings the steady-state cost to ~57 pages/second.
#ifndef FH1_GAP_PAGE_STRIDE
#define FH1_GAP_PAGE_STRIDE 64u
#endif
#ifndef FH1_GAP_PASS_STRIDE
#define FH1_GAP_PASS_STRIDE 10u
#endif

constexpr std::uint32_t kPage = 4096u;
constexpr std::size_t kMaxHitLines = 400;

std::atomic<int> g_fd{-1};

int OpenOnce() {
  int expected = -1;
  if (!g_fd.compare_exchange_strong(expected, -2)) {
    return expected == -2 ? -1 : expected;  // -2 means another thread is opening
  }
  int fd = ::open("sdmc:/fh1_guest_gap.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  int want = fd;
  g_fd.store(want);
  return want;
}

void Emit(const char* fmt, ...) {
  int fd = g_fd.load(std::memory_order_acquire);
  if (fd < 0) {
    fd = OpenOnce();
    if (fd < 0) {
      return;
    }
  }
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) {
    if (n > static_cast<int>(sizeof(buf))) {
      n = static_cast<int>(sizeof(buf));
    }
    (void)!write(fd, buf, static_cast<size_t>(n));
  }
}

// Two independent counter sets: the gap window and an equally sized control window
// elsewhere in guest virtual space.  A hit count is only meaningful next to its
// control, because scanning hundreds of megabytes for values inside a few hundred
// KiB finds coincidences at a predictable rate.
struct Counters {
  std::uint32_t scanned_pages = 0;
  std::uint32_t skipped_pages = 0;
  std::uint32_t dwords = 0;
  std::uint32_t hits = 0;   // values inside the window being searched
  std::uint32_t lines = 0;  // lines actually printed
  std::uint32_t truncated = 0;
};

Counters g_gap[4];
Counters g_ctrl[4];
constexpr std::uint32_t kNumScanRanges = sizeof(kScanRanges) / sizeof(kScanRanges[0]);

std::uint32_t Sum(const Counters* c, std::uint32_t hits_or_pages) {
  std::uint32_t n = 0;
  for (std::uint32_t i = 0; i < kNumScanRanges; ++i) {
    n += hits_or_pages == 0 ? c[i].scanned_pages : c[i].hits;
  }
  return n;
}
std::uint32_t SumLines(const Counters* c) {
  std::uint32_t n = 0;
  for (std::uint32_t i = 0; i < kNumScanRanges; ++i) n += c[i].lines;
  return n;
}
std::uint32_t SumTrunc(const Counters* c) {
  std::uint32_t n = 0;
  for (std::uint32_t i = 0; i < kNumScanRanges; ++i) n += c[i].truncated;
  return n;
}

// Readback counters, 2026-10-05: how many pages the heap called committed+readable
// could actually be dereferenced, and of those how many were non-zero.  A non-zero
// count on a page Eden calls unmapped is the contradiction stated as numbers.
std::uint32_t readback_ok = 0, readback_null = 0, readback_nonzero = 0, readback_zero = 0;

// Step 1: the host's own truth about the gap.  Printed once per pass, per page, but
// bounded -- a gap this size is 62 pages, which is well inside the budget.
void ReportGapPageTable(rex::memory::Memory* mem) {
  Emit("GAP-PAGETABLE lo=%08X hi=%08X pages=%u\n", FH1_GUEST_GAP_LO, FH1_GUEST_GAP_HI,
       (FH1_GUEST_GAP_HI - FH1_GUEST_GAP_LO) / kPage);

  std::uint32_t in_heap = 0, committed = 0, readable = 0, other = 0;
  for (std::uint32_t a = FH1_GUEST_GAP_LO; a < FH1_GUEST_GAP_HI; a += kPage) {
    auto* heap = mem->LookupHeap(a);
    if (!heap || a < heap->heap_base() || (a - heap->heap_base()) >= heap->heap_size()) {
      ++other;
      Emit("  %08X  NOT-IN-HEAP\n", a);
      continue;
    }
    ++in_heap;
    rex::memory::HeapAllocationInfo info = {};
    if (!heap->QueryRegionInfo(a, &info)) {
      ++other;
      Emit("  %08X  QUERY-FAILED\n", a);
      continue;
    }
    const bool c = (info.state & rex::memory::kMemoryAllocationCommit) != 0;
    const bool r = (info.protect & rex::memory::kMemoryProtectRead) != 0;
    if (c) ++committed;
    if (r) ++readable;
    // READBACK, 2026-10-05.  "QueryRegionInfo says this page is committed and
    // readable" and "the page can actually be read" are different claims, and a run
    // produced exactly that contradiction:  AR grant base=2E000000 size=02000000
    // followed by  MMAN place addr=0x12e000000 want=0x2000000 got=0x2000000 rc=0,
    // yet the FIRST page of that very range was read 22,590 times in a row and Eden
    // logged every one as an unmapped access.  So for any page the heap claims is
    // committed+readable, read the first dword and print it.  A page that claims to
    // be there and cannot be read is the finding; a page that reads back is fine and
    // the Eden line is then about something else entirely.
    //
    // Only committed+readable pages are touched.  Reading an unbacked one would fault
    // the NRO itself, and this probe's job is to report on the arena, not to join it.
    std::uint32_t rb = 0xDEADBEEFu;
    bool rb_ok = false;
    if (c && r) {
      const std::uint8_t* p = mem->TranslateVirtual(a);
      if (p) {
        rb = rex::memory::load_and_swap<std::uint32_t>(p);
        rb_ok = true;
        ++readback_ok;
      } else {
        ++readback_null;
      }
    }
    Emit("  %08X  state=%08X protect=%08X commit=%d read=%d region=%08X+%08X"
         "  readback=%s\n",
         a, info.state, info.protect, c ? 1 : 0, r ? 1 : 0, info.base_address,
         info.region_size, rb_ok ? "ok" : (c && r ? "NULL-PTR" : "n/a"));
    if (rb_ok && rb != 0u && rb != 0xFFFFFFFFu) {
      Emit("           first dword = %08X  (page claims committed and is non-zero)\n", rb);
      ++readback_nonzero;
    } else if (rb_ok) {
      ++readback_zero;
    }
  }
  Emit("GAP-PAGETABLE TOTALS in_heap=%u committed=%u readable=%u not_in_heap=%u\n", in_heap,
       committed, readable, other);
  // The number that matters most, and the one no earlier instrument produced: of the
  // pages this heap calls committed+readable, how many could actually be read, and
  // whether they held anything.  committed > 0 with readback_ok == 0 means the page
  // table is describing memory that is not there.
  Emit("GAP-PAGETABLE READBACK claimed_committed=%u readback_ok=%u readback_null=%u"
       " non_zero=%u zero=%u\n",
       committed, readback_ok, readback_null, readback_nonzero, readback_zero);
}

// Step 2: who points at it -- measured against a control window of the same size.
//
// $lo/$hi are the window to search; the caller runs this once for the gap and once
// for the control, so the two counts are directly comparable.  Only one page in
// FH1_GAP_PAGE_STRIDE is visited, which is what keeps this affordable on the
// heartbeat; the stride is reported so the reader can scale the numbers.
void ScanWindowForPointers(rex::memory::Memory* mem, std::uint32_t index,
                           std::uint32_t lo, std::uint32_t hi, Counters* c,
                           const char* window_tag) {
  const ScanRange& r = kScanRanges[index];
  Counters& st = c[index];

  rex::memory::HeapAllocationInfo info = {};
  std::uint32_t info_end = 0;
  rex::memory::BaseHeap* info_heap = nullptr;

  std::uint32_t page_index = 0;
  for (std::uint32_t a = r.lo; a < r.hi; a += kPage, ++page_index) {
    if ((page_index % FH1_GAP_PAGE_STRIDE) != 0) {
      continue;  // stride: deliberately not every page, see FH1_GAP_PAGE_STRIDE
    }
    auto* heap = mem->LookupHeap(a);
    if (!heap || a < heap->heap_base() || (a - heap->heap_base()) >= heap->heap_size()) {
      ++st.skipped_pages;
      continue;
    }
    if (heap != info_heap || a >= info_end) {
      if (!heap->QueryRegionInfo(a, &info)) {
        ++st.skipped_pages;
        info_end = 0;
        info_heap = nullptr;
        continue;
      }
      info_end = info.base_address + info.region_size;
      info_heap = heap;
    }
    if ((info.state & rex::memory::kMemoryAllocationCommit) == 0 ||
        (info.protect & rex::memory::kMemoryProtectRead) == 0) {
      ++st.skipped_pages;
      continue;
    }

    const std::uint8_t* page = mem->TranslateVirtual(a);
    ++st.scanned_pages;
    for (std::uint32_t w = 0; w + 4u <= kPage; w += 4u) {
      const std::uint32_t v = rex::memory::load_and_swap<std::uint32_t>(page + w);
      ++st.dwords;
      if (v < lo || v >= hi) {
        continue;
      }
      ++st.hits;
      if (st.lines >= kMaxHitLines) {
        ++st.truncated;
        continue;
      }
      ++st.lines;
      Emit("PTR-HIT window=%s range=%s at=%08X+%03X value=%08X  (window+%06X)\n",
           window_tag, r.name, a, w, v, v - lo);
    }
  }
}

int g_pass = 0;

}  // namespace

namespace fh1_guest_gap {

// Called from the 1 Hz title heartbeat.  Reached on every run, proven.
void tick(rex::memory::Memory* mem, const char* why) {
  if (!mem) {
    return;
  }
  const int pass = ++g_pass;

  // The page-table dump is the one measurement that does not need a control: it
  // reports the host's own commit/protect bits for the gap.  Print it on pass 1 and
  // every 5th so a long run still ends with a terminal state, not just a startup
  // snapshot.  Cadence changed 2026-10-05 from every 30th: at 1 Hz that lands the
  // second table at t=30 s, which is exactly where the 0x02E00000 sweep begins, and
  // the one run that mattered had a SINGLE table taken at t=1 s -- before any of the
  // allocations this probe exists to inspect.
  if (pass == 1 || pass % 5 == 0) {
    Emit("\n===== PASS %d why=%s (page table shown on pass 1 and every 5) =====\n", pass,
         why ? why : "?");
    ReportGapPageTable(mem);
  }

  // The pointer scan is the expensive part, so it only runs every
  // FH1_GAP_PASS_STRIDE beats.  Running it every beat is what starved the heartbeat
  // in the first revision: 103,000 pages per beat held a 300-second run to 13 beats.
  const bool do_scan = (pass % FH1_GAP_PASS_STRIDE) == 1;
  if (do_scan) {
    for (std::uint32_t i = 0; i < kNumScanRanges; ++i) {
      ScanWindowForPointers(mem, i, FH1_GUEST_GAP_LO, FH1_GUEST_GAP_HI, g_gap, "GAP");
      ScanWindowForPointers(mem, i, FH1_GUEST_GAP_CTRL_LO, FH1_GUEST_GAP_CTRL_HI, g_ctrl,
                            "CTRL");
    }
  }

  const std::uint32_t gap_hits = Sum(g_gap, 1);
  const std::uint32_t gap_pages = Sum(g_gap, 0);
  const std::uint32_t ctrl_hits = Sum(g_ctrl, 1);
  const std::uint32_t ctrl_pages = Sum(g_ctrl, 0);

  Emit("POINTERS-TOTALS pass=%d page_stride=%u gap=%08X-%08X ctrl=%08X-%08X "
       "gap_pages=%u gap_hits=%u ctrl_pages=%u ctrl_hits=%u lines=%u truncated=%u\n",
       pass, (unsigned)FH1_GAP_PAGE_STRIDE, FH1_GUEST_GAP_LO, FH1_GUEST_GAP_HI,
       FH1_GUEST_GAP_CTRL_LO, FH1_GUEST_GAP_CTRL_HI, gap_pages, gap_hits, ctrl_pages,
       ctrl_hits, SumLines(g_gap) + SumLines(g_ctrl),
       SumTrunc(g_gap) + SumTrunc(g_ctrl));

  if (!do_scan) {
    return;
  }

  // Expected count from chance alone, for equal-size windows over equal dword
  // counts:  rate = window_dwords / 2^32.  Printed so a reader never has to trust
  // this file's arithmetic.
  const std::uint32_t window_dwords = (FH1_GUEST_GAP_HI - FH1_GUEST_GAP_LO) / 4u;
  const std::uint64_t expected = (std::uint64_t)gap_pages * 1024ull * window_dwords / 4294967296ull;
  Emit("CHANCE-EXPECTED window_dwords=%u gap_pages=%u expected_hits~%llu\n", window_dwords,
       gap_pages, (unsigned long long)expected);

  if (gap_pages == 0 || ctrl_pages == 0) {
    Emit("SELFCHECK FAIL: nothing was actually scanned (gap_pages=%u ctrl_pages=%u), so any\n"
         "  hit count below is meaningless.\n",
         gap_pages, ctrl_pages);
    return;
  }

  // The verdict is a COMPARISON, never a bare hit count.  The first revision printed
  // "SELFCHECK PASS: 4920 stored pointer(s) into the gap" from a run whose expected
  // count by chance was ~10,340, i.e. it reported noise as a finding.
  //
  // It then printed "SELFCHECK POSITIVE: gap_hits=6 vs control 2" from a scan whose
  // expected-by-chance count was ~3.  A 3x ratio on six events is not evidence of
  // anything: the ratio of two counts this small is dominated by sampling noise, and
  // the threshold `gap > control*2` has no statistical content at n=6.  That verdict
  // is why the six printed hits sat in this log looking like a lead for two rounds.
  //
  // So the threshold now has three independent requirements, and missing ANY of them
  // refuses to call it a finding:
  //   1. an absolute floor on gap_hits, so small samples can never qualify;
  //   2. gap_hits must exceed the control by a wide factor;
  //   3. gap_hits must exceed the chance expectation by a wide factor.
  // Requirement 3 is the one that matters most: the chance expectation is the null
  // hypothesis, and the control is only a second sample of the same null.
  const std::uint64_t ctrl_expected =
      (std::uint64_t)ctrl_pages * 1024ull * window_dwords / 4294967296ull;
  Emit("CONTROL expected_ctrl_hits~%llu measured=%u  ratio_gap_over_control=%.2f\n",
       (unsigned long long)ctrl_expected, ctrl_hits,
       ctrl_hits ? (double)gap_hits / (double)ctrl_hits : 0.0);

  const std::uint64_t kMinHits = 20ull;      // absolute floor, see (1)
  const std::uint64_t kMinVsControl = 3ull;  // see (2)
  const std::uint64_t kMinVsChance = 5ull;   // see (3)

  if (ctrl_hits == 0) {
    Emit("SELFCHECK INCONCLUSIVE: the control window produced 0 hits, so the comparison has no\n"
         "  baseline.  Do NOT read the %u gap hits as pointers.  Widen the scan or pick a\n"
         "  control that is not empty, then re-read this line.\n",
         gap_hits);
  } else if (gap_hits < kMinHits) {
    Emit("SELFCHECK INCONCLUSIVE: gap_hits=%u is below the absolute floor of %llu, and the\n"
         "  expected-by-chance count is already ~%llu.  A ratio of %u/%u at this sample size\n"
         "  is sampling noise, not a signal -- do NOT read these as pointers.  The page-table\n"
         "  result (GAP-PAGETABLE TOTALS) stands on its own regardless.\n",
         gap_hits, (unsigned long long)kMinHits, (unsigned long long)expected, gap_hits,
         ctrl_hits);
  } else if ((std::uint64_t)gap_hits < (std::uint64_t)ctrl_hits * kMinVsControl) {
    Emit("SELFCHECK NULL: gap_hits=%u is within %llux the control's %u, so the gap window is\n"
         "  indistinguishable from coincidence.  There is NO evidence here of a stored\n"
         "  pointer into the gap.  The page-table result (GAP-PAGETABLE TOTALS) is the\n"
         "  real finding and stands on its own.\n",
         gap_hits, (unsigned long long)kMinVsControl, ctrl_hits);
  } else if ((std::uint64_t)gap_hits < expected * kMinVsChance) {
    Emit("SELFCHECK INCONCLUSIVE: gap_hits=%u beats the control by enough (>=%llux) but is only\n"
         "  %.1fx the expected-by-chance count of ~%llu, below the %llux required to claim a\n"
         "  signal.  Treat the printed addresses as candidates, NOT as pointers.\n",
         gap_hits, (unsigned long long)kMinVsControl,
         expected ? (double)gap_hits / (double)expected : 0.0, (unsigned long long)expected,
         (unsigned long long)kMinVsChance);
  } else {
    Emit("SELFCHECK POSITIVE: gap_hits=%u vs control %u (%.1fx) and %.1fx the expected-by-chance\n"
         "  ~%llu.  All three thresholds met (floor=%llu, >=%llux control, >=%llux chance).\n"
         "  Printed lines=%u suppressed=%u -- verify the printed addresses really are\n"
         "  pointers before relying on this.\n",
         gap_hits, ctrl_hits, (double)gap_hits / (double)ctrl_hits,
         expected ? (double)gap_hits / (double)expected : 0.0, (unsigned long long)expected,
         (unsigned long long)kMinHits, (unsigned long long)kMinVsControl,
         (unsigned long long)kMinVsChance, SumLines(g_gap), SumTrunc(g_gap));
  }
}

}  // namespace fh1_guest_gap

#endif  // FH1_GUEST_GAP
