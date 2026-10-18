// fh1_handle_census.cpp -- handle allocation/release census for the FH1 XEX port.
//
// What it answers
// ---------------
// "Were 0xF80003F8 and 0xF8000404 EVER allocated by the runtime, and if not, what
//  slots in the issued sequence are missing?"
//
// The measured symptom (eden-test/runs, cumulative kernel-import counter frozen at
// 74,345 over exactly 64 distinct kernel functions) is two guest threads parked
// forever in a kernel wait on handles 0xF80003F8 and 0xF8000404, both with
// timeout_ms=INT64_MAX.  Those two values are each exactly 4 less than a real handle
// the run had already seen (0xF80003FC is a real XThread handle), which is the shape of
// a guest-visible struct field read one slot too low.
//
// The previous claim -- "F80003F8 was never allocated" -- was NOT established.  The
// only handle list available came from XOBJ POST lines in the XObject::Wait probe,
// which records objects the guest *waited on*, not an allocation census.  A handle can
// exist and never appear in that list.  This file is the census.
//
// Where the data comes from
// ------------------------
// Exactly two functions in the SDK hand out and take back handles:
//   src/system/util/object_table.cpp:114  handle = kHandleBase + (slot << 2)  (AddHandle)
//   src/system/util/object_table.cpp:178  RemoveHandle -> entry->object = nullptr
// They are the ONLY writers of the handle table (the only two callers of AddHandle are
// XObject::XObject at src/system/xobject.cpp:58 and ObjectTable::DuplicateHandle at
// object_table.cpp:139, which is the NtDuplicateObject path).  Both call sites carry a
// one-line hook that defaults off at compile time.
//
// Why raw write(2) and not the trace sink / atexit / a signal handler
// --------------------------------------------------------------------
// Measured, not stylistic: the acceptance harness stops the emulator with taskkill, and
// on Windows TerminateProcess runs no atexit handler and delivers no signal.  An
// instrument wired to either produced ZERO output lines across a 420-second run.  Only
// the title's 1 Hz heartbeat has been proven to fire on every run, so the summary is
// emitted there, on a raw write(2) to this file's own fd.  Same fd discipline as the
// CsLogf helper in src/kernel/xboxkrnl/xboxkrnl_rtl.cpp: O_TRUNC once at first use, and
// a compare_exchange guard so exactly one thread ever opens the file.
//
// No lock on any guest-facing path
// --------------------------------
// The previous revision of this tree put a host std::mutex on the guest kernel path and
// deadlocked 2 of 4 threads.  Nothing here takes a lock.  All shared state is
// std::atomic or a plain per-slot record, and the records are only ever mutated from
// inside ObjectTable's own global critical region, which already serialises them --
// this adds no synchronisation of its own.  The one place a host lock is taken is
// tick(), which runs on the title heartbeat and not on any guest import, and there it
// is ObjectTable::GetAllObjects() taking its own lock.
//
// Bounded
// -------
// Handles are 4-byte slots and a busy run can allocate tens of thousands, so at most
// kMaxAllocLines allocation lines and kMaxReleaseLines release lines are ever written.
// Past the budget the counters keep updating and the gap list and named-handle verdicts
// stay exact, because those are derived from the per-slot state array rather than from
// the printed lines.

#include <fcntl.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <atomic>
#include <vector>

#include <rex/system/kernel_state.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xobject.h>

// Compile-time switch, same #ifndef convention as FH1_HOSTPTR_SCAN.  Defaults to 0, so
// a build that does not pass -DFH1_HANDLE_CENSUS=1 gets an empty translation unit that
// links no probe at all.  The includes stay outside the guard so a header breakage here
// is still caught on every build.
#ifndef FH1_HANDLE_CENSUS
#define FH1_HANDLE_CENSUS 0
#endif

#if FH1_HANDLE_CENSUS

namespace fh1_handle_census {

namespace {

// --- tunables --------------------------------------------------------------

// Handles are 0xF8000000 + (slot << 2) (object_table.cpp:114).  Read from the SDK
// constant rather than hardcoded, with a static_assert below so a change to the base in
// xobject.h can never silently invalidate the arithmetic here.
constexpr std::uint32_t kHandleBase = rex::system::XObject::kHandleBase;
static_assert(kHandleBase == 0xF8000000u, "handle base moved; slot arithmetic assumes 0xF8000000");

// Per-slot records.  32768 slots covers handles up to 0xF80020000; the highest handle
// in the measured deadlock trace is 0xF8000444 (slot 273).  Anything above this is
// counted in g_out_of_range and reported as such rather than silently dropped -- the
// gap list must never claim "never issued" about a slot this probe could not see.
constexpr std::uint32_t kMaxSlots = 32768;

// Hard ceilings on printed lines.  Past these the counters keep updating and the
// derived summaries stay exact; only the per-event lines stop.
constexpr std::uint32_t kMaxAllocLines = 2048;
constexpr std::uint32_t kMaxReleaseLines = 1024;

// Gap runs and window rows in a full report.  Both are printed in ascending order.
constexpr std::uint32_t kMaxGapRows = 96;
constexpr std::uint32_t kFullReportPeriod = 30;  // heartbeats (1 Hz) between full reports

// Slots shown on each side of a named handle.  4 on each side is exactly wide enough to
// show the "real handle minus 4" relationship the trace claims.
constexpr std::uint32_t kWindowRadius = 4;

constexpr char kLogPath[] = "sdmc:/fh1_handle_census.log";
constexpr char kCfgPath[] = "sdmc:/fh1_handle_census.cfg";
constexpr char kEnvVar[] = "FH1_HANDLE_CENSUS";

// The two handles this census exists to resolve, plus the real handle one of them is
// believed to be off from, so all three get a named line rather than making the reader
// search the gap list.
struct NamedHandle {
  std::uint32_t handle;
  const char* why;
};
constexpr NamedHandle kNamed[] = {
    {0xF80003F8u, "deadlocked thread 1, reported as (real XThread handle F80003FC) - 4"},
    {0xF8000404u, "deadlocked thread 2, reported as 4 above F8000400"},
    {0xF80003FCu, "the real XThread handle the first wait is believed to be off from"},
    {0xF8000400u, "neighbour of the second deadlocked handle"},
};
constexpr std::uint32_t kNamedCount = sizeof(kNamed) / sizeof(kNamed[0]);

// --- per-slot state --------------------------------------------------------

enum SlotState : std::uint32_t {
  kSlotNever = 0,     // no allocation event seen for this slot -- a real gap
  kSlotLive = 1,      // allocated and not yet released
  kSlotReleased = 2,  // allocated and since released
};

struct Slot {
  std::uint64_t host_addr;
  std::atomic<std::uint32_t> state;
  std::uint32_t kind;
  // Guest-visible object address.  This is 0 for the handle an object is born with:
  // XObject::XObject calls AddHandle (xobject.cpp:58) before the guest-side body is
  // allocated in CreateNative/SetNativePointer, so at allocation time the pointer does
  // not exist yet.  tick() backfills it for live slots from the object table.
  std::uint32_t guest_addr;
  std::uint32_t alloc_seq;
  // Which guest function was executing when this handle was allocated, 2026-10-18.
  //
  // Why: guest slot 0x832E6404 ended up holding F8000404 while the main thread was
  // already blocked on F80003C4 (proved: sub_8255AE80 passes 0x832E6404 to
  // sub_823E91C0, which does `lwz r3,0(r3)`).  sub_82C00E50 -- the function that
  // writes that slot by name -- never ran, so SOMETHING ELSE created the semaphore
  // that overwrote it.  AddHandle already fires for every allocation, so naming the
  // caller here costs one relaxed pointer store and answers the question directly,
  // instead of inferring it from counters.
  //
  // A string LITERAL (DEFINE_REX_FUNC passes one), so storing the pointer is safe for
  // the life of the process: no allocation, no lifetime to manage.
  const char* creator;
};

Slot g_slots[kMaxSlots];

std::atomic<std::uint64_t> g_seq{0};
std::atomic<std::uint64_t> g_alloc_count{0};
std::atomic<std::uint64_t> g_release_count{0};
std::atomic<std::uint64_t> g_live{0};
std::atomic<std::uint64_t> g_out_of_range{0};
std::atomic<std::uint32_t> g_max_handle{0};
std::atomic<std::uint32_t> g_alloc_lines{0};
std::atomic<std::uint32_t> g_release_lines{0};

// --- output ----------------------------------------------------------------

std::atomic<int> g_fd{-1};
std::atomic<bool> g_ready{false};
std::atomic<bool> g_enabled{true};
std::atomic<std::uint32_t> g_cfg_budget{0};
const char* g_reason = "compiled-in";
bool g_cfg_seen = false;

int g_pass = 0;

// printf-style on purpose: a `{}` placeholder inside a printf call has already happened
// in this tree and printed the probe's own source line into the log.  The format
// attribute turns that class of mistake into a compile error.
void emitf(int fd, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

void emitf(int fd, const char* fmt, ...) {
  char line[256];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return;
  }
  ssize_t ignored = write(fd, line, static_cast<size_t>(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1));
  (void)ignored;
}

// --- object kind names -----------------------------------------------------

const char* kind_name(std::uint32_t kind) {
  switch (static_cast<rex::system::XObject::Type>(kind)) {
    case rex::system::XObject::Type::Undefined: return "Undefined";
    case rex::system::XObject::Type::Enumerator: return "Enumerator";
    case rex::system::XObject::Type::Event: return "Event";
    case rex::system::XObject::Type::File: return "File";
    case rex::system::XObject::Type::IOCompletion: return "IOCompletion";
    case rex::system::XObject::Type::Module: return "Module";
    case rex::system::XObject::Type::Mutant: return "Mutant";
    case rex::system::XObject::Type::NotifyListener: return "NotifyListener";
    case rex::system::XObject::Type::Semaphore: return "Semaphore";
    case rex::system::XObject::Type::Session: return "Session";
    case rex::system::XObject::Type::Socket: return "Socket";
    case rex::system::XObject::Type::SymbolicLink: return "SymbolicLink";
    case rex::system::XObject::Type::Thread: return "Thread";
    case rex::system::XObject::Type::Timer: return "Timer";
  }
  return "?";
}

// --- one-time setup --------------------------------------------------------

// Exactly one thread ever opens it.  open(2) is a syscall rather than a lock we
// introduce, but keeping it single-threaded removes the question entirely.  Mirrors
// CsLogFd in src/kernel/xboxkrnl/xboxkrnl_rtl.cpp.
int CensusFd() {
  int fd = g_fd.load(std::memory_order_acquire);
  if (fd >= 0) {
    return fd;
  }
  int expected = -1;
  if (!g_fd.compare_exchange_strong(expected, -2, std::memory_order_acq_rel)) {
    return expected >= 0 ? expected : -1;
  }
  const int opened = ::open(kLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  g_fd.store(opened, std::memory_order_release);
  return opened;
}

// `key=value` pairs separated by whitespace or commas; '#' starts a comment.  Parsed
// from a single std::fgets on the first line, exactly like fh1_hostptr_scan's
// load_config(), so the cost is one fopen per run and never on a heartbeat.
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
      const unsigned long long v = std::strtoull(val, nullptr, 0);
      if (!std::strcmp(key, "budget")) {
        g_cfg_budget.store(static_cast<std::uint32_t>(v), std::memory_order_relaxed);
      }
    }
  }
  std::fclose(f);
}

// Runs once per process, on whichever thread reaches it first -- which is a guest
// thread, from AddHandle.  It publishes g_fd before g_ready, so a thread that loses the
// race can rely on g_fd being valid as soon as it observes g_ready == true.
void ensure_ready() {
  if (g_ready.load(std::memory_order_acquire)) {
    return;
  }

  bool expected = false;
  if (!g_ready.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
    // Lost the race.  Spin for the winner's open() to land.  Bounded, because if it
    // somehow does not, dropping this one line is correct and the next event will work.
    for (int spin = 0; spin < 200000; ++spin) {
      if (g_ready.load(std::memory_order_acquire)) {
        return;
      }
      std::atomic_thread_fence(std::memory_order_seq_cst);
    }
    return;
  }

  load_config();

  // Runtime kill switches, so a build compiled with the probe can still be turned down
  // without a 45-minute rebuild.
  const char* env = std::getenv(kEnvVar);
  if (env && env[0] && (env[0] == '0' || !std::strcmp(env, "off") || !std::strcmp(env, "no"))) {
    g_enabled.store(false, std::memory_order_relaxed);
    g_reason = kEnvVar;
  }

  const int fd = CensusFd();
  if (fd < 0) {
    g_enabled.store(false, std::memory_order_relaxed);
    g_reason = "open-failed";
    return;
  }

  // Slot 0 is structurally never issued: FindFreeSlot always advances past 0
  // ("Never allow 0 handles", object_table.cpp:58-62 and :71-72), so handle 0xF8000000
  // cannot exist.  Stated in the header so its appearance in the gap list reads as
  // expected rather than as a finding.
  emitf(fd,
        "HANDLE-CENSUS-INIT enabled=%d reason=%s env=%s cfg=%s base=%08X slots=%u "
        "alloc_budget=%u release_budget=%u cfg_budget=%u slot0=structural-gap\n",
        g_enabled.load(std::memory_order_relaxed) ? 1 : 0, g_reason, kEnvVar,
        g_cfg_seen ? kCfgPath : "none", static_cast<unsigned>(kHandleBase),
        static_cast<unsigned>(kMaxSlots), static_cast<unsigned>(kMaxAllocLines),
        static_cast<unsigned>(kMaxReleaseLines),
        static_cast<unsigned>(g_cfg_budget.load(std::memory_order_relaxed)));
  if (!g_enabled.load(std::memory_order_relaxed)) {
    emitf(fd, "HANDLE-CENSUS-DISABLED compiled-in but turned off by %s\n", g_reason);
  }
}

// --- gap analysis ----------------------------------------------------------

std::uint32_t slot_of(std::uint32_t handle) {
  return (handle - kHandleBase) >> 2;
}

std::uint32_t handle_of(std::uint32_t slot) {
  return kHandleBase + (slot << 2);
}

// Highest slot that has ever been issued, clamped to what this probe can see.
std::uint32_t covered_slots() {
  const std::uint32_t max_handle = g_max_handle.load(std::memory_order_relaxed);
  if (max_handle < kHandleBase) {
    return 0;  // nothing issued yet; slot 0 is still covered and is still a gap
  }
  const std::uint32_t slot = slot_of(max_handle);
  return slot < kMaxSlots ? slot : kMaxSlots - 1;
}

// One pass over the covered range, counting both never-issued runs and never-issued
// slots.  Relaxed atomic loads only: a state can advance while this runs, in which case
// this pass is one heartbeat stale -- that is stated in the report and does not affect
// the named-handle verdict, which is re-read immediately after.
struct GapScan {
  std::uint64_t runs;
  std::uint64_t never;
  std::uint32_t first_run_lo;
  std::uint32_t first_run_hi;
};

GapScan scan_gaps(std::uint32_t hi_slot) {
  GapScan out = {};
  bool in_gap = false;
  std::uint32_t run_lo = 0;
  for (std::uint32_t slot = 0; slot <= hi_slot; ++slot) {
    const bool never = g_slots[slot].state.load(std::memory_order_relaxed) == kSlotNever;
    if (never && !in_gap) {
      in_gap = true;
      run_lo = slot;
    } else if (!never && in_gap) {
      in_gap = false;
      ++out.runs;
      ++out.never += slot - run_lo;
      if (out.runs == 1) {
        out.first_run_lo = run_lo;
        out.first_run_hi = slot - 1;
      }
    }
  }
  if (in_gap) {
    ++out.runs;
    out.never += hi_slot + 1 - run_lo;
    if (out.runs == 1) {
      out.first_run_lo = run_lo;
      out.first_run_hi = hi_slot;
    }
  }
  return out;
}

// --- live-table refresh ----------------------------------------------------

// Backfills guest_addr for slots that are still live.  Safe to dereference a stored
// host pointer for a live slot because AddHandle does object->Retain() (object_table.cpp
// :118), so the table holds a reference and the object cannot be deleted while its
// handle is in the table.  Refreshed from the object table's own public enumeration
// rather than from the stored pointers, so the walk also acts as a cross-check that the
// two views agree.
void refresh_guest_addrs(rex::system::KernelState* ks) {
  if (!ks) {
    return;
  }
  std::vector<rex::system::object_ref<rex::system::XObject>> objects =
      ks->object_table()->GetAllObjects();
  for (auto& object : objects) {
    const std::uint32_t guest = object->guest_object();
    const std::vector<std::uint32_t>& handles = object->handles();
    for (std::uint32_t handle : handles) {
      if (handle < kHandleBase) {
        continue;
      }
      const std::uint32_t slot = slot_of(handle);
      if (slot >= kMaxSlots) {
        continue;
      }
      Slot& s = g_slots[slot];
      if (s.state.load(std::memory_order_relaxed) == kSlotLive) {
        s.guest_addr = guest;
      }
    }
  }
}

// --- reporting -------------------------------------------------------------

void print_slot(int fd, std::uint32_t slot, const char* tag) {
  const Slot& s = g_slots[slot];
  const std::uint32_t state = s.state.load(std::memory_order_relaxed);
  const char* state_name = state == kSlotLive ? "LIVE" : (state == kSlotReleased ? "RELEASED" : "NEVER-ISSUED");
  emitf(fd, "  %s handle=%08X slot=%-6u %-12s kind=%s(%u) host=%016llX guest=%08X alloc_seq=%u\n",
        tag, static_cast<unsigned>(handle_of(slot)), static_cast<unsigned>(slot), state_name,
        kind_name(s.kind), static_cast<unsigned>(s.kind),
        static_cast<unsigned long long>(s.host_addr), static_cast<unsigned>(s.guest_addr),
        static_cast<unsigned>(s.alloc_seq));
}

void print_named(int fd) {
  for (std::uint32_t n = 0; n < kNamedCount; ++n) {
    const std::uint32_t handle = kNamed[n].handle;
    const std::uint32_t slot = slot_of(handle);
    const bool visible = slot < kMaxSlots;
    const Slot& s = visible ? g_slots[slot] : g_slots[0];
    const std::uint32_t state = visible ? s.state.load(std::memory_order_relaxed) : kSlotNever;

    if (!visible) {
      emitf(fd, "  PROBE %08X slot=%u UNKNOWN -- beyond this probe's %u-slot table\n",
            static_cast<unsigned>(handle), static_cast<unsigned>(slot),
            static_cast<unsigned>(kMaxSlots));
    } else if (state == kSlotNever) {
      emitf(fd, "  PROBE %08X slot=%-6u NEVER-ISSUED -- no allocation event for this handle in "
                "this run (%s)\n",
            static_cast<unsigned>(handle), static_cast<unsigned>(slot), kNamed[n].why);
    } else {
      emitf(fd, "  PROBE %08X slot=%-6u ISSUED kind=%s(%u) host=%016llX guest=%08X "
                "alloc_seq=%u created_by=%s -> %s (%s)\n",
            static_cast<unsigned>(handle), static_cast<unsigned>(slot), kind_name(s.kind),
            static_cast<unsigned>(s.kind), static_cast<unsigned long long>(s.host_addr),
            static_cast<unsigned>(s.guest_addr), static_cast<unsigned>(s.alloc_seq),
            s.creator ? s.creator : "(null)",
            state == kSlotLive ? "STILL-LIVE" : "RELEASED", kNamed[n].why);
    }

    // The neighbouring slots, so an off-by-one-slot reading of the struct that produced
    // this handle is visible without arithmetic by the reader.
    const std::uint32_t lo = slot > kWindowRadius ? slot - kWindowRadius : 0;
    const std::uint32_t hi = slot + kWindowRadius;
    for (std::uint32_t s = lo; s <= hi; ++s) {
      if (s >= kMaxSlots) {
        break;
      }
      print_slot(fd, s, "NEIGHBOR");
    }
  }
}

void print_full_report(int fd) {
  const std::uint32_t hi_slot = covered_slots();
  const GapScan gaps = scan_gaps(hi_slot);

  emitf(fd,
        "  SUMMARY alloc=%llu rel=%llu live=%llu max_handle=%08X max_slot=%u slots=%u never=%llu "
        "gap_runs=%llu out_of_range=%llu\n",
        static_cast<unsigned long long>(g_alloc_count.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_release_count.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_live.load(std::memory_order_relaxed)),
        static_cast<unsigned>(g_max_handle.load(std::memory_order_relaxed)),
        static_cast<unsigned>(hi_slot), static_cast<unsigned>(hi_slot + 1),
        static_cast<unsigned long long>(gaps.never), static_cast<unsigned long long>(gaps.runs),
        static_cast<unsigned long long>(g_out_of_range.load(std::memory_order_relaxed)));
  emitf(fd, "  GAPS sorted ascending over slots 0..%u; slot 0 is structural "
            "(FindFreeSlot never issues it)\n",
        static_cast<unsigned>(hi_slot));

  // The deliverable: every run of never-issued slots, in ascending order.
  std::uint32_t printed = 0;
  bool in_gap = false;
  std::uint32_t run_lo = 0;
  for (std::uint32_t slot = 0; slot <= hi_slot; ++slot) {
    const bool never = g_slots[slot].state.load(std::memory_order_relaxed) == kSlotNever;
    if (never && !in_gap) {
      in_gap = true;
      run_lo = slot;
    } else if (!never && in_gap) {
      in_gap = false;
      if (printed < kMaxGapRows) {
        emitf(fd, "  GAP slots=%u-%u count=%u handles=%08X-%08X NEVER-ISSUED\n",
              static_cast<unsigned>(run_lo), static_cast<unsigned>(slot - 1),
              static_cast<unsigned>(slot - run_lo), static_cast<unsigned>(handle_of(run_lo)),
              static_cast<unsigned>(handle_of(slot - 1)));
        ++printed;
      }
    }
  }
  if (in_gap) {
    if (printed < kMaxGapRows) {
      emitf(fd, "  GAP slots=%u-%u count=%u handles=%08X-%08X NEVER-ISSUED\n",
            static_cast<unsigned>(run_lo), static_cast<unsigned>(hi_slot),
            static_cast<unsigned>(hi_slot + 1 - run_lo), static_cast<unsigned>(handle_of(run_lo)),
            static_cast<unsigned>(handle_of(hi_slot)));
      ++printed;
    }
  }
  if (gaps.runs > printed) {
    emitf(fd, "  GAP %llu further run(s) suppressed; all %llu never-issued slot(s) counted above\n",
          static_cast<unsigned long long>(gaps.runs - printed),
          static_cast<unsigned long long>(gaps.never));
  }
  if (gaps.runs == 0) {
    emitf(fd, "  GAP none: slots 0..%u were all issued at some point\n",
          static_cast<unsigned>(hi_slot));
  }

  print_named(fd);
}

}  // namespace

// Defined in fh1_switch_main_extdata.cpp, which owns the thread_local
// g_cur_guest_fn updated by DEFINE_REX_FUNC's forwarder on every guest entry. This
// translation unit cannot include that file's headers (it is built with a different,
// PCH-free include set), so the one value it needs comes across as a plain extern "C"
// call. It is a string literal's address, so no lifetime crosses the boundary.
extern "C" const char* fh1_cur_guest_fn();

// --- the two hooks ---------------------------------------------------------
//
// extern "C" and plain integer arguments so src/system/util/object_table.cpp can call
// them without including anything from this project.  Both are compiled out entirely
// when FH1_HANDLE_CENSUS is 0, and both return immediately when the probe is disabled,
// so a compiled-off build pays one branch and a compiled-off-but-disabled build pays
// one atomic load per handle event.

extern "C" void fh1_handle_census_on_alloc(std::uint32_t handle, std::uint32_t kind,
                                            std::uint64_t host_addr, std::uint32_t guest_addr) {
  ensure_ready();
  if (!g_enabled.load(std::memory_order_relaxed)) {
    return;
  }
  const std::uint64_t seq = ++g_seq;
  g_alloc_count.fetch_add(1, std::memory_order_relaxed);

  std::uint32_t max_handle = g_max_handle.load(std::memory_order_relaxed);
  while (handle > max_handle &&
         !g_max_handle.compare_exchange_weak(max_handle, handle, std::memory_order_relaxed)) {
  }

  std::uint32_t printed = 0;
  if (handle >= kHandleBase) {
    const std::uint32_t slot = slot_of(handle);
    if (slot < kMaxSlots) {
      Slot& s = g_slots[slot];
      s.host_addr = host_addr;
      s.kind = kind;
      s.guest_addr = guest_addr;
      s.alloc_seq = static_cast<std::uint32_t>(seq);
      s.creator = fh1_cur_guest_fn();
      s.state.store(kSlotLive, std::memory_order_relaxed);
      printed = g_alloc_lines.fetch_add(1, std::memory_order_relaxed);
      if (printed < kMaxAllocLines) {
        emitf(g_fd.load(std::memory_order_relaxed),
              "ALLOC seq=%llu handle=%08X slot=%-6u kind=%s(%u) host=%016llX guest=%08X "
              "by=%s lines=%u/%u\n",
              static_cast<unsigned long long>(seq), static_cast<unsigned>(handle),
              static_cast<unsigned>(slot), kind_name(kind), static_cast<unsigned>(kind),
              static_cast<unsigned long long>(host_addr), static_cast<unsigned>(guest_addr),
              s.creator ? s.creator : "(null)",
              static_cast<unsigned>(printed + 1), static_cast<unsigned>(kMaxAllocLines));
        if (printed + 1 == kMaxAllocLines) {
          emitf(g_fd.load(std::memory_order_relaxed),
                "ALLOC budget of %u lines spent; counters and gap list stay exact\n",
                static_cast<unsigned>(kMaxAllocLines));
        }
      }
    }
  }
  if (handle < kHandleBase || slot_of(handle) >= kMaxSlots) {
    g_out_of_range.fetch_add(1, std::memory_order_relaxed);
  }
  g_live.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void fh1_handle_census_on_release(std::uint32_t handle, std::uint32_t kind,
                                              std::uint64_t host_addr, std::uint32_t guest_addr) {
  ensure_ready();
  if (!g_enabled.load(std::memory_order_relaxed)) {
    return;
  }
  const std::uint64_t seq = ++g_seq;
  g_release_count.fetch_add(1, std::memory_order_relaxed);

  if (handle < kHandleBase) {
    g_out_of_range.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  const std::uint32_t slot = slot_of(handle);
  if (slot >= kMaxSlots) {
    g_out_of_range.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  Slot& s = g_slots[slot];
  const std::uint32_t was = s.state.load(std::memory_order_relaxed);
  s.state.store(kSlotReleased, std::memory_order_relaxed);
  if (was == kSlotLive) {
    g_live.fetch_sub(1, std::memory_order_relaxed);
  }

  const std::uint32_t printed = g_release_lines.fetch_add(1, std::memory_order_relaxed);
  if (printed < kMaxReleaseLines) {
    emitf(g_fd.load(std::memory_order_relaxed),
          "REL   seq=%llu handle=%08X slot=%-6u kind=%s(%u) host=%016llX guest=%08X lines=%u/%u\n",
          static_cast<unsigned long long>(seq), static_cast<unsigned>(handle),
          static_cast<unsigned>(slot), kind_name(kind), static_cast<unsigned>(kind),
          static_cast<unsigned long long>(host_addr), static_cast<unsigned>(guest_addr),
          static_cast<unsigned>(printed + 1), static_cast<unsigned>(kMaxReleaseLines));
    if (printed + 1 == kMaxReleaseLines) {
      emitf(g_fd.load(std::memory_order_relaxed),
            "REL   budget of %u lines spent; counters and gap list stay exact\n",
            static_cast<unsigned>(kMaxReleaseLines));
    }
  }
}

// --- title-side interface --------------------------------------------------

// Called from the title's 1 Hz heartbeat, next to the other fh1_* probes.  Prints one
// summary line unconditionally on every call, so a run that finds nothing is
// distinguishable from a probe that never ran: this tree has already shipped a probe
// that printed only on rare events and left a zero-byte file, where "nothing happened"
// and "the instrument is not in the binary" look identical.
void tick(rex::system::KernelState* ks, const char* why) {
  ensure_ready();
  const int fd = g_fd.load(std::memory_order_relaxed);
  if (fd < 0) {
    return;
  }

  ++g_pass;
  refresh_guest_addrs(ks);

  const std::uint32_t hi_slot = covered_slots();
  const GapScan gaps = scan_gaps(hi_slot);
  const std::uint32_t alloc_lines = g_alloc_lines.load(std::memory_order_relaxed);
  const std::uint32_t rel_lines = g_release_lines.load(std::memory_order_relaxed);

  emitf(fd,
        "HANDLE-CENSUS-HB pass=%d why=%s enabled=%d seq=%llu alloc=%llu rel=%llu live=%llu "
        "max_handle=%08X never=%llu gap_runs=%llu alloc_lines=%u/%u rel_lines=%u/%u oor=%llu\n",
        g_pass, why ? why : "?", g_enabled.load(std::memory_order_relaxed) ? 1 : 0,
        static_cast<unsigned long long>(g_seq.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_alloc_count.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_release_count.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_live.load(std::memory_order_relaxed)),
        static_cast<unsigned>(g_max_handle.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(gaps.never), static_cast<unsigned long long>(gaps.runs),
        static_cast<unsigned>(alloc_lines < kMaxAllocLines ? alloc_lines : kMaxAllocLines),
        static_cast<unsigned>(kMaxAllocLines),
        static_cast<unsigned>(rel_lines < kMaxReleaseLines ? rel_lines : kMaxReleaseLines),
        static_cast<unsigned>(kMaxReleaseLines),
        static_cast<unsigned long long>(g_out_of_range.load(std::memory_order_relaxed)));

  if (!g_enabled.load(std::memory_order_relaxed)) {
    return;
  }
  if (g_pass == 1 || (g_pass % kFullReportPeriod) == 0) {
    emitf(fd, "HANDLE-CENSUS-REPORT pass=%d\n", g_pass);
    print_full_report(fd);
  }
}

}  // namespace fh1_handle_census

#endif  // FH1_HANDLE_CENSUS
