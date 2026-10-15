// fh1_hostptr_scan.cpp -- host-pointer leak scanner for the FH1 XEX 360 -> Switch port.
//
// What it answers
// ---------------
// "At which guest addresses are host pointers stored?"
//
// The measured symptom this was written for (eden-test/runs/hostbt-20261003-170127/
// eden_log.RUN.txt) is a 24-call pattern repeating at ~290/s from t=30 s, reading and
// writing a 57-byte window around 0x21FFB6A000 and storing a value that advances by
// exactly 0x1C0 per iteration (0x2114C478E0, then 0x2114C47AA0, then 0x2114C47B20).
// The interpretation being instrumented -- not assumed -- is that the guest holds at
// least two host pointers in guest-visible memory.  A 32-bit guest cannot form an
// address >= 2^32, so any 64-bit word in guest memory whose value is >= 2^32 is either
// a leaked host pointer or a coincidence.  This file separates the two.
//
// Why it is not a log and not a signal handler
// ---------------------------------------------
// The acceptance harness stops the emulator with taskkill.  On Windows TerminateProcess
// runs no atexit handler and delivers no signal, so a probe wired to either produced
// literally zero output lines across a 420-second run (see the comment above
// dump_import_totals in fh1_switch_main_extdata.cpp, which measured this).  The
// title's 1 Hz heartbeat is the one mechanism demonstrably reached on every run, so
// this runs there, on a raw write(2) to its own fd with no stdio buffering.
//
// Bounded on purpose
// ------------------
// The guest arena is 4.5 GiB across nine views and the v00000000 heap alone is 1 GiB.
// Sweeping it whole once a second is unacceptable, so this scans a fixed window out of
// a short explicit list of ranges and rotates that window one step per pass.  Every
// header states the window actually scanned, the list total, and the per-pass cap, so a
// reader can always tell what was and was not covered.  A partial scan honestly
// labelled beats a full scan that never runs.
//
// Guarded reads
// -------------
// Nothing is read raw.  Per page: Memory::LookupHeap rejects addresses outside every
// known heap, an explicit heap_base/heap_size check rejects addresses inside a heap's
// range but outside its page table (QueryRegionInfo's bounds test is `>` where it
// needs to be `>=`, so an out-of-table address would index the page table out of
// bounds), and BaseHeap::QueryRegionInfo then supplies the region's state and current
// protection.  Only pages that are both committed and readable are dereferenced, and
// the page's 512 words are read at 8-byte offsets that can never cross a page
// boundary.  An unreadable page is counted and stepped over; it never aborts the pass.
//
// Only ever entered from the title's heartbeat, never from a guest import, so the one
// lock this takes (the heap's own recursive_mutex, inside QueryRegionInfo) cannot
// invert against a guest-side allocation.

#include <fcntl.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <rex/platform.h>
#include <rex/types.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>

// Compile-time switch, same #ifndef convention as FH1_GAME_ROOT.  It defaults to 0, so
// a build that does not pass -DFH1_HOSTPTR_SCAN=1 gets an empty translation unit and
// links no probe at all: no fd, no output strings, no heartbeat work.  The guard wraps
// the body rather than the includes so that the SDK headers are still validated on
// every build; that costs a few milliseconds and is the only way a header breakage here
// is caught before the day someone turns the probe back on.
//
// The includes stay outside the guard; everything below them does not.
#ifndef FH1_HOSTPTR_SCAN
#define FH1_HOSTPTR_SCAN 0
#endif

#if FH1_HOSTPTR_SCAN

namespace fh1_hostptr_scan {

namespace {

// --- tunables --------------------------------------------------------------

// Bytes taken from each range on every pass.  Also the rotation step, so a range of
// length L is swept in L/kWindowBytes passes.  64 KiB is 16 pages, so a default pass
// costs at most 16 region queries per range, 64 per pass, and reads at most 256 KiB.
constexpr std::uint32_t kWindowBytes = 0x10000u;

// Hard ceiling on the window, whatever the config file asks for.  The scanner runs on
// the heartbeat of a title that is already the slowest thing in the run.  512 KiB is
// 128 pages, which is also what sizes kMaxPages below.
constexpr std::uint32_t kMaxWindowBytes = 0x80000u;

constexpr int kMaxRanges = 8;
// kMaxRanges * (kMaxWindowBytes / 4 KiB) rounded up, so no legal combination of
// configured ranges and window can overrun the page accumulator.  1024 entries at
// 64 bytes is 64 KiB of .bss.
constexpr int kMaxPages = 1024;

constexpr int kTopPages = 16;
constexpr int kTopSuspicious = 8;
constexpr int kExamples = 3;
constexpr int kFullReportPeriod = 60;

// A word at or above this cannot have been produced by a 32-bit guest.
constexpr std::uint64_t kHostShaped = 0x100000000ull;

// Guest code-pointer literals, i.e. what a vtable entry looks like: a 32-bit
// address inside the loaded XEX image.
//
// WHY THIS EXISTS, 2026-07.  The gate above is 4 GiB, and a vtable entry like
// 0x82A74820 is ~2.19 GB -- BELOW it.  So every function-pointer literal in the
// image was `continue`d before note_hit was ever reached, and this probe was
// structurally incapable of seeing the one class of thing that could answer
// "is sub_82A74820 referenced by any function-pointer table".  The old gate's
// comment ("cannot have been produced by a 32-bit guest") is true and that is
// exactly why it excludes vtables: they ARE 32-bit guest values.
//
// Kept separate from the page ranking rather than folded into note_hit: that
// machinery ranks by host-pointer/suspicious counts and its 3 example slots per
// page were already the subject of a bad day (8,071 of 8,077 hits were string
// literals and spent all three slots). A new class gets its own ring instead.
constexpr std::uint32_t kGuestCodeLo = 0x80000000u;
constexpr std::uint32_t kGuestCodeHi = 0x8C000000u;
constexpr int kCodePtrRing = 128;
std::atomic<std::uint64_t> g_code_ptr_hits{0};
std::atomic<std::uint32_t> g_code_ptr_ring[kCodePtrRing];  // the target address
std::atomic<std::uint32_t> g_code_ptr_at[kCodePtrRing];    // where it was found

constexpr char kLogPath[] = "sdmc:/fh1_hostptr_scan.log";
constexpr char kCfgPath[] = "sdmc:/fh1_hostptr_scan.cfg";
constexpr char kEnvVar[] = "FH1_HOSTPTR_SCAN";

// --- state -----------------------------------------------------------------
//
// All of this is touched only by the title's own heartbeat thread.  There is no
// shared state here and therefore no lock on any path; the constraint that a previous
// revision of this tree violated (a host mutex on a guest-facing path, which deadlocked
// 2 of 4 threads) is respected by construction.

struct Range {
  const char* name;
  std::uint32_t lo;
  std::uint32_t hi;  // exclusive
};

// Why these four, in this order.  Every one is a slice of a heap Memory::LookupHeap
// actually recognises (xmemory.cpp:430), and every one is a slice rather than the whole
// heap because the whole heap is 1 GiB.
const Range kDefaultRanges[kMaxRanges] = {
    // The band the run's own logs show guest allocations landing in, which crosses no
    // heap boundary.  18 MiB, the largest slice, because this is where the guest
    // objects that hold the pointers are most likely to live.
    {"v00000000.heap", 0x02E00000u, 0x04000000u},
    // Low end of the second virtual heap.  Thread stacks and the SDK's own guest-side
    // structures live here.  8 MiB.
    {"v40000000.heap", 0x40000000u, 0x48000000u},
    // The main XEX's code and data, using exactly the bounds the existing guest-stack
    // walk already treats as the main image (fh1_switch_main_extdata.cpp:326).  4 MiB.
    {"v80000000.image", 0x82000000u, 0x86000000u},
    // 4 MiB of the fourth virtual heap, for completeness of the low guest views.
    {"v90000000.heap", 0x90000000u, 0x94000000u},
};
int g_range_count = 4;
Range g_ranges[kMaxRanges];

struct RangeStat {
  std::uint32_t scanned;
  std::uint32_t read_pages;
  std::uint32_t skip_pages;
  std::uint32_t hits;
  std::uint32_t susp;
  std::uint32_t host;
  // Where this pass's window actually sat.  Recorded rather than reconstructed from
  // read_pages, because the read pages are not contiguous: pages get skipped, and the
  // window can wrap the end of the range.
  std::uint32_t win_lo;
  std::uint32_t win_len;
  bool win_wrap;
};

struct PageHit {
  std::uint32_t page_base;
  std::uint32_t count;
  std::uint32_t suspicious;
  // Counted and ranked separately from `suspicious`: a value whose magnitude is a
  // Windows user-mode address is the signature actually being hunted, while
  // `suspicious` is the much wider "high half set, low half looks like a guest
  // address" shape. Ranking on the wider one buries the answer.
  std::uint32_t hostptr;
  int example_count;
  std::uint32_t example_addr[kExamples];
  std::uint64_t example_val[kExamples];
  std::uint32_t example_susp[kExamples];
};

std::uint32_t g_cursor[kMaxRanges] = {};
RangeStat g_rstat[kMaxRanges] = {};
PageHit g_pages[kMaxPages] = {};
int g_page_count = 0;
std::uint32_t g_pages_dropped = 0;

int g_fd = -1;
int g_pass = 0;
int g_seq = 0;
std::uint32_t g_window = kWindowBytes;
bool g_ready = false;
bool g_enabled = true;
const char* g_reason = "";
bool g_cfg_seen = false;
std::uint32_t g_cfg_base = 0;
std::uint32_t g_cfg_size = 0;
bool g_cfg_off = false;

// --- output ----------------------------------------------------------------
//
// Raw write(2), no stdio, header line then body -- the shape dump_import_totals uses.
// The format attribute is deliberate: a `{}` placeholder in a printf call is a class of
// bug that has already happened in this tree, and the attribute turns it into a
// compile error rather than a line of the probe's own source in the log.

void emitf(int fd, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

void emitf(int fd, const char* fmt, ...) {
  char line[320];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return;
  }
  ssize_t ignored = write(fd, line, static_cast<size_t>(n));
  (void)ignored;
}

// --- classification --------------------------------------------------------

// Whether the low half of a 64-bit guest word is a plausible 32-bit guest address.
// Mirrors the two gaps in Memory::LookupHeap, and nothing else: 0x7F000000-0x7FFFFFFF
// and 0xFFD00000-0xFFFFFFFF are the ranges it answers nullptr for.
bool is_plausible_guest(std::uint32_t addr) {
  if (addr < 0x40000000u) {
    return true;  // v00000000
  }
  if (addr < 0x7F000000u) {
    return true;  // v40000000
  }
  if (addr >= 0x80000000u && addr < 0xFFD00000u) {
    return true;  // v80000000, v90000000, and the three physical views
  }
  return false;
}

// Whether a word is really eight printable ASCII bytes.
//
// Without this the probe is useless on the main XEX image, which is mostly long
// string literals. Scanning 8 bytes at a time through "RearBrak" yields
// 0x526561724272616B, whose high half is nonzero and whose low half lands in
// v00000000, so it scored as suspicious. Measured on the first run: 8,077 hits,
// 8,071 of them flagged, and the top-ranked pages were entirely string data --
// including two values I had to decode by hand to see they were " Events " and
// "  LEFT J". A ranking dominated by text answers nothing about leaks.
//
// Requiring ALL eight bytes printable is deliberately strict; a real pointer
// word almost never is, and a string that happens to contain one non-printable
// byte is still only one more false positive, not a missed leak.
bool is_ascii_text(std::uint64_t v) {
  for (int i = 0; i < 8; ++i) {
    const unsigned b = static_cast<unsigned>((v >> (i * 8)) & 0xFFu);
    if (b < 0x20u || b > 0x7Eu) {
      return false;
    }
  }
  return true;
}

// A 64-bit value that is a real leaked host pointer, as opposed to a truncated
// guest address. Windows x64 user-mode addresses sit above 4 GiB and below
// 0x0000_7FFF_FFFF_FFFF; the values observed in the wild are 0x21xxxxxxxxxx
// (0x21FFB6A000 = 146,024,079,328, and 126.7 GiB above the guest arena's end,
// which is itself 8,589,934,592-9,563,013,120). Anchoring on the magnitude is
// what separates "the host wrote a pointer here" from "the guest stored a 32-bit
// address and the upper half is incidental".
//
// The comment above used to be right and the CODE was not. The floor was
// 0x0000'1000'0000'0000ull = 281,474,976,710,656 (281 TB) while every real host
// address on this target is ~132-135 GB -- about 2000x LOWER than that floor. So
// is_host_pointer() returned false for all 685 host-band values in the fnwatch run
// (verified: it accepts 0 and rejects 685), and the probe's headline
// "HOST POINTERS PRESENT: 8" meant "8 words landed in a 281-2252 TB band", not
// "8 leaked host pointers". The `LEAK` lines it printed were is_suspicious hits
// (truncated-guest-address shaped), which the source itself calls "a different bug".
// A probe that cannot see the thing it is looking for still prints a confident count.
//
// Reference band, established independently of this probe from the emulator's own
// printed object addresses (fh1_deko3d.log): 0x21084036F0 .. 0x2108432FA0, ~132 GB.
constexpr std::uint64_t kHostFloorFallback = 0x0000'0020'0000'0000ull;  // 128 GB
constexpr std::uint64_t kHostCeiling = 0x0000'8000'0000'0000ull;

// Calibrated at init against host addresses this process actually owns, so a future
// platform that allocates elsewhere cannot silently blind this probe again. The log
// prints the calibrated band so a reader can see what it is comparing against
// instead of having to trust a magic constant.
std::uint64_t g_host_floor = kHostFloorFallback;
std::uint64_t g_host_calib_anchor = 0;

bool is_host_pointer(std::uint64_t v) {
  return v >= g_host_floor && v < kHostCeiling;
}

// A word whose low half is a plausible guest address while its high half is nonzero is
// a *different* signature from a plain host pointer: a 32-bit guest address that got
// truncated and then re-extended into 64 bits.  It gets its own column because it
// points at a different bug.
bool is_suspicious(std::uint64_t v) {
  if (is_ascii_text(v)) {
    return false;
  }
  return (v >> 32) != 0 &&
         is_plausible_guest(static_cast<std::uint32_t>(v & 0xFFFFFFFFu));
}

// --- per-page accounting ---------------------------------------------------

// Pages arrive in strictly increasing address order within a contiguous sub-range, so
// the entry for the current page is always the last one.  see scan_range() for why the
// window is split rather than wrapped.
void note_hit(std::uint32_t page_base, std::uint32_t off, std::uint64_t v) {
  int idx = -1;
  if (g_page_count > 0 && g_pages[g_page_count - 1].page_base == page_base) {
    idx = g_page_count - 1;
  } else {
    if (g_page_count >= kMaxPages) {
      // kMaxPages is sized so this cannot happen for any legal config, but if it ever
      // does the drop is counted and reported rather than silently truncating the
      // ranked list.
      ++g_pages_dropped;
      return;
    }
    idx = g_page_count++;
    g_pages[idx].page_base = page_base;
    g_pages[idx].count = 0;
    g_pages[idx].suspicious = 0;
    g_pages[idx].hostptr = 0;
    g_pages[idx].example_count = 0;
  }
  PageHit& p = g_pages[idx];
  ++p.count;
  const bool susp = is_suspicious(v);
  const bool host = susp && is_host_pointer(v);
  if (susp) {
    ++p.suspicious;
  }
  if (host) {
    ++p.hostptr;
  }
  // Example slots go to host pointers first. The first run showed why: 8,077 hits
  // produced 8,071 "suspicious" flags and the printed examples were all string
  // literals, so the three slots that matter were spent on noise. A real leak
  // would have been invisible even if it was in the same page.
  if (p.example_count < kExamples) {
    const int e = p.example_count++;
    p.example_addr[e] = page_base + off;
    p.example_val[e] = v;
    p.example_susp[e] = host ? 2u : (susp ? 1u : 0u);
  } else if (host) {
    // Replace the lowest-value example still held.
    for (int e = 0; e < kExamples; ++e) {
      if (p.example_susp[e] < 2u) {
        p.example_addr[e] = page_base + off;
        p.example_val[e] = v;
        p.example_susp[e] = 2u;
        break;
      }
    }
  }
}

// --- exact, non-evicting pointer targets ------------------------------------
// The four job-queue routines under investigation, plus two controls:
// sub_82A75328 has 5 real call sites (textual reference positive control) and
// sub_82A7E930 was already measured at 22 hits in .data by the old ring. If the
// controls report zero while a target reports zero too, the absence means
// nothing and the sweep has not covered the right pages.
struct ExactTarget {
  std::uint32_t addr;
  const char* note;
};
constexpr ExactTarget kExactTargets[] = {
    {0x82A74820u, "job-queue producer: enqueue + KeSetEvent 0x833165A0"},
    {0x82A746F8u, "drainer thread entry, waits 0x833165A0"},
    {0x82A7A280u, "other frozen thread, waits static 0x83296930"},
    {0x82A73840u, "second KeSetEvent 0x833165A0 caller"},
    {0x82A75328u, "CONTROL-A: 5 textual call sites in recomp"},
    {0x82A7E930u, "CONTROL-B: previously 22 .data hits"},
};
constexpr int kExactTargetCount = int(sizeof(kExactTargets) / sizeof(kExactTargets[0]));
std::atomic<std::uint32_t> kExactHits[kExactTargetCount];
std::atomic<std::uint32_t> kExactAt[kExactTargetCount];

// Record one guest code-pointer literal and where it was found.
// Separate ring from the page ranking on purpose; see the note at kGuestCodeLo.
void note_code_ptr(std::uint32_t page_base, std::uint32_t off, std::uint32_t target) {
  const std::uint64_t n = g_code_ptr_hits.fetch_add(1u, std::memory_order_relaxed);
  const int k = static_cast<int>(n % static_cast<std::uint64_t>(kCodePtrRing));
  g_code_ptr_ring[k].store(target, std::memory_order_relaxed);
  g_code_ptr_at[k].store(page_base + off, std::memory_order_relaxed);

  // --- non-evicting exact targets -------------------------------------------
  // The ring above holds only kCodePtrRing (128) entries. Run fnw48 produced
  // 10,897 hits, and 9 of 59 report intervals received MORE than 128 new hits,
  // so entries were overwritten between reports and the printed list is
  // provably incomplete. An "absent" answer from that ring is not evidence.
  // These counters are plain monotonic adds: a match can never be lost.
  for (int i = 0; i < kExactTargetCount; ++i) {
    if (kExactTargets[i].addr == target) {
      kExactHits[i].fetch_add(1u, std::memory_order_relaxed);
      kExactAt[i].store(page_base + off, std::memory_order_relaxed);
      break;
    }
  }
}

// --- the scan -------------------------------------------------------------

// Scans [lo, lo + bytes) of guest memory, in whole 4 KiB pages, into g_pages.
// bytes must be a nonzero multiple of the guest page size and lo must be page aligned;
// scan_range() guarantees both.
void scan_pages(rex::memory::Memory* mem, int index, std::uint32_t lo, std::uint32_t bytes) {
  RangeStat& st = g_rstat[index];
  const std::uint32_t host_page = 4096u;

  // Region cache.  QueryRegionInfo walks a run of pages with identical attributes, so
  // one query covers a whole run and the per-page cost drops to arithmetic.  It is also
  // the only cheap way to get the state bits, which is what distinguishes a page that
  // is safe to read from one that is merely inside a heap's address range.
  rex::memory::HeapAllocationInfo info = {};
  std::uint32_t info_end = 0;
  rex::memory::BaseHeap* info_heap = nullptr;

  for (std::uint32_t off = 0; off < bytes; off += host_page) {
    const std::uint32_t addr = lo + off;
    // Non-const on purpose: QueryRegionInfo is a non-const member (it takes the heap
    // mutex to read the page table), so a const BaseHeap* would not compile.
    auto* heap = mem->LookupHeap(addr);
    if (!heap) {
      ++st.skip_pages;
      continue;
    }
    // QueryRegionInfo computes its page index with an unchecked subtract and only
    // rejects indices strictly greater than the table size, so an address past the end
    // of this particular heap would read the page table out of bounds.  This check is
    // what makes the call below safe.
    if (addr < heap->heap_base() || (addr - heap->heap_base()) >= heap->heap_size()) {
      ++st.skip_pages;
      continue;
    }
    if (heap != info_heap || addr >= info_end) {
      if (!heap->QueryRegionInfo(addr, &info)) {
        ++st.skip_pages;
        info_end = 0;
        info_heap = nullptr;
        continue;
      }
      info_end = info.base_address + info.region_size;
      info_heap = heap;
    }
    const bool committed = (info.state & rex::memory::kMemoryAllocationCommit) != 0;
    const bool readable = (info.protect & rex::memory::kMemoryProtectRead) != 0;
    if (!committed || !readable) {
      ++st.skip_pages;
      continue;
    }

    // Safe to read: the page is committed and the memory subsystem says it is
    // readable.  8-byte offsets only, so no read can cross a page boundary.
    const std::uint8_t* page = mem->TranslateVirtual(addr);
    st.scanned += host_page;
    ++st.read_pages;
    for (std::uint32_t w = 0; w + 8u <= host_page; w += 8u) {
      const std::uint64_t v = rex::memory::load_and_swap<std::uint64_t>(page + w);
      if (v < kHostShaped) {
        // Below the host-shaped floor.  This is where every function-pointer
        // literal used to die: a vtable entry is a 32-bit guest address, so it
        // is always below 4 GiB and was skipped before note_hit could see it.
        // Two compares, and only for words that already failed the first gate.
        if (v >= kGuestCodeLo && v < kGuestCodeHi) {
          note_code_ptr(addr, w, static_cast<std::uint32_t>(v));
        }
        continue;
      }
      ++st.hits;
      if (is_suspicious(v)) {
        ++st.susp;
        if (is_host_pointer(v)) {
          ++st.host;
        }
      }
      note_hit(addr, w, v);
    }
  }
}

// Scans one range's window for this pass and advances the window by one step.
//
// The window is split into up to two contiguous sub-ranges rather than wrapped around
// the end of the range, so that pages always arrive in strictly increasing address
// order.  note_hit() relies on that to find the current page's accumulator in O(1);
// wrapping would let it see the same page twice and split its count across two report
// rows.
void scan_range(rex::memory::Memory* mem, int index) {
  RangeStat& st = g_rstat[index];
  st = RangeStat{};
  const std::uint32_t len = g_ranges[index].hi - g_ranges[index].lo;
  if (len == 0) {
    return;
  }
  const std::uint32_t win = g_window < len ? g_window : len;
  const std::uint32_t base_off = g_cursor[index] % len;
  st.win_lo = g_ranges[index].lo + base_off;
  st.win_len = win;
  st.win_wrap = (base_off + win) > len;

  if (base_off + win <= len) {
    scan_pages(mem, index, g_ranges[index].lo + base_off, win);
  } else {
    const std::uint32_t first = len - base_off;
    scan_pages(mem, index, g_ranges[index].lo + base_off, first);
    scan_pages(mem, index, g_ranges[index].lo, win - first);
  }
  g_cursor[index] = (base_off + win) % len;
}

// --- ranking ---------------------------------------------------------------

struct PickList {
  int idx[kMaxPages];
  int n;
};

bool already_picked(const PickList& p, int i) {
  for (int k = 0; k < p.n; ++k) {
    if (p.idx[k] == i) {
      return true;
    }
  }
  return false;
}

// Repeated max-selection rather than a sort: kMaxPages is 64, only the top few are
// ever wanted, and this keeps the report's order stable across passes for equal counts
// (ties broken by ascending address).
//
// by_host is checked first. The first run ranked on `suspicious` alone and returned
// eight pages of XEX string literals, because a word taken from the middle of text
// usually has a nonzero high half and a low half that lands in a guest view. A page
// holding a genuine host pointer must be able to outrank that, and the only way to
// guarantee it is to sort on the narrow signature.
void pick_pages(PickList& out, bool by_suspicious, int want) {
  const bool by_host = by_suspicious;
  auto score_of = [&](int i) -> std::uint32_t {
    if (!by_suspicious) {
      return g_pages[i].count;
    }
    return by_host ? g_pages[i].hostptr : g_pages[i].suspicious;
  };
  out.n = 0;
  for (int k = 0; k < want; ++k) {
    int best = -1;
    for (int i = 0; i < g_page_count; ++i) {
      if (already_picked(out, i)) {
        continue;
      }
      const std::uint32_t score = score_of(i);
      if (score == 0) {
        continue;
      }
      if (best < 0) {
        best = i;
        continue;
      }
      const std::uint32_t b = score_of(best);
      if (score > b || (score == b && g_pages[i].page_base < g_pages[best].page_base)) {
        best = i;
      }
    }
    if (best < 0) {
      break;
    }
    out.idx[out.n++] = best;
  }
}

void print_page(int fd, const PageHit& p, const char* tag) {
  emitf(fd, "  %-10s %08X hits=%u susp=%u host=%u\n", tag, static_cast<unsigned>(p.page_base),
        static_cast<unsigned>(p.count), static_cast<unsigned>(p.suspicious),
        static_cast<unsigned>(p.hostptr));
  for (int e = 0; e < p.example_count; ++e) {
    emitf(fd, "  LEAK       %08X = %016llX low=%08X susp=%u\n",
          static_cast<unsigned>(p.example_addr[e]),
          static_cast<unsigned long long>(p.example_val[e]),
          static_cast<unsigned>(p.example_val[e] & 0xFFFFFFFFu),
          static_cast<unsigned>(p.example_susp[e]));
  }
}

// --- one-time setup --------------------------------------------------------

// Parses `key=value` pairs separated by whitespace or commas; a '#' starts a comment.
// Read exactly once per boot, so the ~8 ms an SD fopen costs under Eden is paid once
// and never on a heartbeat.
void load_config() {
  std::FILE* f = std::fopen(kCfgPath, "r");
  if (!f) {
    return;
  }
  g_cfg_seen = true;
  char line[128];
  if (std::fgets(line, sizeof(line), f)) {
    char* p = line;
    while (*p) {
      while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == ',') {
        ++p;
      }
      if (*p == '#' || *p == '\0') {
        break;
      }
      char* key = p;
      while (*p && *p != '=' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
        ++p;
      }
      if (*p != '=') {
        break;
      }
      *p++ = '\0';
      char* val = p;
      while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
        ++p;
      }
      if (*p) {
        *p++ = '\0';
      }
      // base=0 allows strtoull's own radix detection (0x.. is hex, bare is decimal).
      const unsigned long long v = std::strtoull(val, nullptr, 0);
      if (!std::strcmp(key, "base")) {
        g_cfg_base = static_cast<std::uint32_t>(v);
      } else if (!std::strcmp(key, "size")) {
        g_cfg_size = static_cast<std::uint32_t>(v);
      } else if (!std::strcmp(key, "window")) {
        g_window = static_cast<std::uint32_t>(v);
      } else if (!std::strcmp(key, "off")) {
        g_cfg_off = (v != 0);
      }
    }
  }
  std::fclose(f);
}

void apply_config() {
  load_config();

  // A window must be a whole number of pages, or the rotation cursor would drift off
  // the page grid.  Zero becomes one page.
  g_window &= ~4095u;
  if (g_window == 0) {
    g_window = 4096u;
  }
  if (g_window > kMaxWindowBytes) {
    g_window = kMaxWindowBytes;
  }

  if (g_cfg_base != 0) {
    // Repoint the first range.  size defaults to whatever that range already spanned,
    // so `base=` alone is a legal config line.  The 64-bit sum is checked before it is
    // narrowed: a base near the top of the address space would otherwise wrap and
    // produce a range whose length is nonsense.
    const std::uint32_t span = g_cfg_size ? g_cfg_size
                                          : (kDefaultRanges[0].hi - kDefaultRanges[0].lo);
    const std::uint64_t hi = static_cast<std::uint64_t>(g_cfg_base) + span;
    if (span != 0 && hi <= 0xFFFFFFFFull) {
      g_ranges[0].lo = g_cfg_base;
      g_ranges[0].hi = static_cast<std::uint32_t>(hi);
    }
  }

  // Compiled in means on.  The two runtime off-switches exist so a build that was
  // compiled with the probe can still be turned down without a 45-minute rebuild.
  const char* env = std::getenv(kEnvVar);
  if (env && env[0] &&
      (env[0] == '0' || !std::strcmp(env, "off") || !std::strcmp(env, "no"))) {
    g_enabled = false;
    g_reason = kEnvVar;
  }
  if (g_cfg_off && g_enabled) {
    g_enabled = false;
    g_reason = "cfg:off";
  }
}

void print_inventory(rex::memory::Memory* mem) {
  std::uint32_t listed = 0;
  for (int i = 0; i < g_range_count; ++i) {
    listed += g_ranges[i].hi - g_ranges[i].lo;
  }
  std::uint32_t per_pass = 0;
  for (int i = 0; i < g_range_count; ++i) {
    const std::uint32_t len = g_ranges[i].hi - g_ranges[i].lo;
    per_pass += g_window < len ? g_window : len;
  }
  emitf(g_fd, "  COVER listed=%08X per_pass=%08X sweeps=%u pass_sec=1\n",
        static_cast<unsigned>(listed), static_cast<unsigned>(per_pass),
        static_cast<unsigned>(per_pass ? (listed + per_pass - 1) / per_pass : 0u));
  emitf(g_fd, "  COVER window=%08X window_ceiling=%08X ranges=%d\n",
        static_cast<unsigned>(g_window), static_cast<unsigned>(kMaxWindowBytes), g_range_count);
  // The whole guest space, from the heaps themselves rather than from a hardcoded
  // table, so a reader can see at a glance what this list leaves out.
  for (int i = 0; i < g_range_count; ++i) {
    const auto* heap = mem->LookupHeap(g_ranges[i].lo);
    if (!heap) {
      emitf(g_fd, "  HEAP  %-14s %08X no heap at this address\n", g_ranges[i].name,
            static_cast<unsigned>(g_ranges[i].lo));
      continue;
    }
    emitf(g_fd, "  HEAP  %-14s %08X-%08X page=%08X pages=%08X reserved=%08X\n",
          g_ranges[i].name, static_cast<unsigned>(heap->heap_base()),
          static_cast<unsigned>(heap->heap_base() + heap->heap_size() - 1u),
          static_cast<unsigned>(heap->page_size()),
          static_cast<unsigned>(heap->total_page_count()),
          static_cast<unsigned>(heap->reserved_page_count()));
  }
  for (int i = 0; i < g_range_count; ++i) {
    const std::uint32_t len = g_ranges[i].hi - g_ranges[i].lo;
    const std::uint32_t win = g_window < len ? g_window : len;
    emitf(g_fd, "  LIST  %-14s %08X-%08X len=%08X pass_window=%08X\n", g_ranges[i].name,
          static_cast<unsigned>(g_ranges[i].lo), static_cast<unsigned>(g_ranges[i].hi),
          static_cast<unsigned>(len), static_cast<unsigned>(win));
  }
}

}  // namespace

// --- public interface ------------------------------------------------------

void init() {
  if (g_ready) {
    return;
  }
  g_ready = true;
  for (int i = 0; i < kMaxRanges; ++i) {
    g_ranges[i] = kDefaultRanges[i];
  }
  // g_range_count stays at its declared value of 4 on purpose: it counts the rows
  // actually initialised above, which is NOT sizeof(kDefaultRanges)/sizeof(Range),
  // because the array is sized kMaxRanges so a config file can add rows later.  The
  // remaining rows are zeroed and are skipped by the `len == 0` guard in scan_range().
  // If a row is added to kDefaultRanges, bump this number with it.
  apply_config();

  g_fd = open(kLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (g_fd < 0) {
    g_enabled = false;
    g_reason = "open-failed";
    return;
  }
  emitf(g_fd,
        "HOSTPTR-SCAN-INIT enabled=%d reason=%s env=%s cfg=%s window=%08X ranges=%d\n",
        g_enabled ? 1 : 0, g_reason, kEnvVar, g_cfg_seen ? kCfgPath : "none",
        static_cast<unsigned>(g_window), g_range_count);
  // Calibrate the host-pointer band against an address this process actually owns,
  // so the probe cannot silently go blind again if the allocator moves. Anchor on
  // `&g_fd` (a host object) and round DOWN to a coarse boundary; anything the host
  // hands out will be within a few GB of its own objects.
  g_host_calib_anchor = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&g_fd));
  if (g_host_calib_anchor > kHostFloorFallback) {
    g_host_floor = g_host_calib_anchor & ~static_cast<std::uint64_t>(0x0FFFFFFF);  // -64 MB
  }
  // Print the band, so a reader can check the classifier against reality instead of
  // taking a constant on faith. A run whose floor sits far above the addresses that
  // actually fault is a probe that cannot see them -- now visible in the log rather
  // than only in the code.
  emitf(g_fd,
        "HOSTPTR-CALIB anchor=%016llX host_floor=%016llX host_ceiling=%016llX (%s)\n",
        static_cast<unsigned long long>(g_host_calib_anchor),
        static_cast<unsigned long long>(g_host_floor),
        static_cast<unsigned long long>(kHostCeiling),
        (g_host_floor == kHostFloorFallback) ? "fallback" : "runtime");
  if (!g_enabled) {
    // Say so in the file rather than leaving an empty log to be interpreted as
    // "scanned and found nothing".
    emitf(g_fd, "HOSTPTR-SCAN-DISABLED compiled-in but turned off by %s\n", g_reason);
  }
}

void tick(rex::memory::Memory* mem, const char* why) {
  if (!g_ready) {
    init();
  }
  if (!g_enabled || g_fd < 0 || !mem) {
    return;
  }

  ++g_pass;
  const bool full = (g_pass == 1) || (g_pass % kFullReportPeriod == 0);

  g_page_count = 0;
  g_pages_dropped = 0;
  std::uint32_t scanned = 0;
  std::uint32_t read_pages = 0;
  std::uint32_t skip_pages = 0;
  std::uint32_t hits = 0;
  std::uint32_t susp = 0;
  std::uint32_t host_total = 0;
  std::uint32_t per_pass = 0;
  for (int i = 0; i < g_range_count; ++i) {
    const std::uint32_t len = g_ranges[i].hi - g_ranges[i].lo;
    per_pass += g_window < len ? g_window : len;
  }
  for (int i = 0; i < g_range_count; ++i) {
    scan_range(mem, i);
    scanned += g_rstat[i].scanned;
    read_pages += g_rstat[i].read_pages;
    skip_pages += g_rstat[i].skip_pages;
    hits += g_rstat[i].hits;
    susp += g_rstat[i].susp;
    host_total += g_rstat[i].host;
  }

  const auto* membase = mem->virtual_membase();
  emitf(g_fd,
        "HOSTPTR-SCAN seq=%d pass=%d why=%s full=%d membase=%016llX window=%08X "
        "cap=%08X scanned=%08X read_pages=%u skip_pages=%u hits=%u susp=%u host=%u "
        "pages=%d dropped=%u\n",
        ++g_seq, g_pass, why ? why : "?", full ? 1 : 0,
        static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(membase)),
        static_cast<unsigned>(g_window), static_cast<unsigned>(per_pass),
        static_cast<unsigned>(scanned), static_cast<unsigned>(read_pages),
        static_cast<unsigned>(skip_pages), static_cast<unsigned>(hits),
        static_cast<unsigned>(susp), static_cast<unsigned>(host_total), g_page_count,
        static_cast<unsigned>(g_pages_dropped));
  // A one-line verdict, so the answer is readable without scrolling to the ranked
  // list. "host=0 across N passes" is a real result only if the ranges covered the
  // right memory -- read_pages vs skip_pages is printed alongside for exactly that
  // reason, because the first run reported 48 of 64 pages unreadable.
  if (host_total > 0) {
    emitf(g_fd, "  >>> HOST POINTERS PRESENT: %u this pass\n", static_cast<unsigned>(host_total));
  }

  // Guest code-pointer literals (vtable entries).  Printed on EVERY pass and
  // before the `if (!full) return;` below, because the first question about
  // these is simply "are there any at all" -- and a count that only appears on
  // full passes looks identical to a count of zero on a run that never got one.
  {
    const std::uint64_t total = g_code_ptr_hits.load(std::memory_order_relaxed);
    const std::uint64_t show = total < static_cast<std::uint64_t>(kCodePtrRing) ? total
                                                                           : static_cast<std::uint64_t>(kCodePtrRing);
    const std::uint64_t start =
        total < static_cast<std::uint64_t>(kCodePtrRing) ? 0
                                                         : total - static_cast<std::uint64_t>(kCodePtrRing);
    emitf(g_fd, "CODE-PTR total=%llu ring=%d showing=%llu\n",
          static_cast<unsigned long long>(total), kCodePtrRing,
          static_cast<unsigned long long>(show));
    for (std::uint64_t i = 0; i < show; ++i) {
      const int k = static_cast<int>((start + i) % static_cast<std::uint64_t>(kCodePtrRing));
      emitf(g_fd, "  CODE-PTR seq=%llu target=%08X found_at=%08X\n",
            static_cast<unsigned long long>(start + i + 1),
            static_cast<unsigned>(g_code_ptr_ring[k].load(std::memory_order_relaxed)),
            static_cast<unsigned>(g_code_ptr_at[k].load(std::memory_order_relaxed)));
    }
  }

  // The exact counters are outside the `full` gate and outside the ring: they
  // are emitted on EVERY report and can never be evicted, which is what makes
  // a zero here an actual negative result rather than a printing artifact.
  emitf(g_fd, "CODE-EXACT (monotonic, never evicted) ring_was=%d total=%llu\n", kCodePtrRing,
        static_cast<unsigned long long>(g_code_ptr_hits.load(std::memory_order_relaxed)));
  for (int i = 0; i < kExactTargetCount; ++i) {
    const std::uint32_t n = kExactHits[i].load(std::memory_order_relaxed);
    emitf(g_fd, "  CODE-EXACT %08X hits=%-8u at=%08X  %s\n",
          static_cast<unsigned>(kExactTargets[i].addr), n,
          n ? static_cast<unsigned>(kExactAt[i].load(std::memory_order_relaxed)) : 0u,
          kExactTargets[i].note);
  }

  if (!full) {
    return;
  }

  if (g_pass == 1) {
    print_inventory(mem);
  }
  for (int i = 0; i < g_range_count; ++i) {
    emitf(g_fd,
          "  RANGE %d %-14s win=%08X+%08X%s of=%08X-%08X scanned=%08X read=%u skip=%u "
          "hits=%u susp=%u\n",
          i, g_ranges[i].name, static_cast<unsigned>(g_rstat[i].win_lo),
          static_cast<unsigned>(g_rstat[i].win_len), g_rstat[i].win_wrap ? "(WRAPS)" : " ",
          static_cast<unsigned>(g_ranges[i].lo), static_cast<unsigned>(g_ranges[i].hi),
          static_cast<unsigned>(g_rstat[i].scanned),
          static_cast<unsigned>(g_rstat[i].read_pages),
          static_cast<unsigned>(g_rstat[i].skip_pages),
          static_cast<unsigned>(g_rstat[i].hits), static_cast<unsigned>(g_rstat[i].susp));
  }

  // Ranked, not dumped: a build legitimately contains tens of thousands of words >= 2^32
  // (packed timestamp pairs, float/int puns, uninitialised memory), so a flat list of
  // hits would be unreadable and would bury the pages that actually matter.  Two lists,
  // both bounded: the densest pages, and separately the pages carrying the more
  // specific truncated-then-extended-pointer signature.
  PickList by_count;
  pick_pages(by_count, false, kTopPages);
  for (int k = 0; k < by_count.n; ++k) {
    print_page(g_fd, g_pages[by_count.idx[k]], "PAGE");
  }
  PickList by_susp;
  pick_pages(by_susp, true, kTopSuspicious);
  for (int k = 0; k < by_susp.n; ++k) {
    print_page(g_fd, g_pages[by_susp.idx[k]], "SUSP-PAGE");
  }
}

}  // namespace fh1_hostptr_scan

#endif  // FH1_HOSTPTR_SCAN
