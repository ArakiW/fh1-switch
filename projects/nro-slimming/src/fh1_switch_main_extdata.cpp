// fh1_switch_main_extdata.cpp
//
// Switch entry point for the recompiled FH1 XEX, slim build: the PPCFuncMapping[]
// table lives on the SD card, not in the NRO. The on-NRO host_table is built by
// gen_ppc_data.cpp from the codegen-emitted pinyon_shift_init.cpp.
//
// What this file does
// -------------------
//   1. Open sdmc:/switch/fh1/ppc_func_mappings.bin.
//   2. Validate header (magic, version, entry count + 1 = file size).
//   3. Build a heap-allocated PPCFuncMapping[] in which each entry's host
//      pointer is kHostTable[ordinal] (the same object the rest of the
//      runtime already references for indirect calls).
//   4. Construct a fresh rex::PPCImageInfo with .func_mappings pointing at
//      our table, and call rex::Runtime::Setup -- the same code path the
//      old PPCImageConfig took, just with a runtime-built dispatch table.
//
// Why this is safe even if the file is missing or corrupt
// -------------------------------------------------------
//   * The compact file format is fully self-describing (magic, version,
//     entry_count) and bounds-checked against the host_table we just linked.
//   * Failures print to console and stop the applet loop, instead of
//     crashing into an opaque crash screen the user can't read.
//   * No state mutation happens until LoadAndUnpack returns true.
//
// Link-time notes
// ---------------
//   * This TU does NOT reference PPCImageConfig or PPCFuncMappings from
//     pinyon_shift_init.cpp. ld therefore won't pull in
//     obj-aarch64/pinyon_shift_init.o, which is the whole point: that .o
//     contains 6.4 MB of .data plus 10 MB of .rela.dyn.
//   * The recomp.o set is kept alive by kHostTable[] referencing every
//     unique host symbol -- nothing else in the runtime names them.

#include <switch.h>

#include <dirent.h>

#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <typeinfo>
#include <utility>
#include <vector>

#include <rex/runtime.h>
#include <rex/ppc/func.h>
#include <rex/system/gpu_plugin.h>
#include <rex/kernel/init.h>
// LaunchModule() hands back an object_ref<XThread>; object_ref's destructor
// calls Release(), so XThread has to be a complete type here, not just the
// forward declaration kernel_state.h carries.
#include <rex/system/xthread.h>
// IModuleRegistrar, for the per-facade RegisterFn handed to
// FunctionDispatcher::RegisterModule.
#include <rex/system/function_dispatcher.h>
// Full definition, not a forward declaration: EnsureFacadeModuleRanges below calls
// ks->function_dispatcher(), which needs the complete type.  kernel_state.h
// itself includes function_dispatcher.h, so this adds no new include cycle.
#include <rex/system/kernel_state.h>
// Switch has no dlopen, so LoadUserModule resolves a recompiled module out of
// this static table instead of a shared library. See
// include/rex/system/static_module_registry.h and src/core/dynlib_switch.cpp.
#include <rex/system/static_module_registry.h>

// The deko3d backend is linked IN, not loaded from disk.
// src/core/dynlib_switch.cpp:5-9: a Switch homebrew cannot dlopen an
// NSO; the Newbrew model is one NRO statically linked against libnx
// and deko3d.  gpu_plugin.h declares the GpuCreateFn typedef; the
// symbol itself is the backend's export.
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
extern "C" uint32_t rex_gpu_abi_version(void);
extern "C" const char* rex_gpu_backend_name(void);

// Codegen emits this into generated/default/module_registry.cpp for
// multi-binary projects. It fills KernelState's recompiled-module registry
// with the two facades, which is the precondition for LoadUserModule taking
// the recompiled path when the guest asks for one of those XEXs.
extern void RegisterRecompiledModules(rex::system::KernelState* kernel_state);
#include "pinyon_shift_pch.h"
#include "fh1_trace.h"

// Headless console.
//
// The NRO is launched by eden-cli with no framebuffer. libnx's software console
// renderer calls framebufferBegin() on every update; that fails, libnx's
// diagAbortWithResult() runs, and the process leaves through svcBreak -- which
// is why the death looked like a silent external kill: no SIGABRT reaches a
// handler, no atexit handler runs, and the exit code is 0. The emulator's own
// backtrace named the whole chain:
//
//   main -> ConsoleSwRenderer_flushAndSwap -> framebufferBegin
//        -> diagAbortWithResult -> svcBreak -> exit
//
// The guest was healthy; our own console was killing it. All the diagnostics
// this project needs go to the SD card, so the console can simply go away.
#define consoleInit(x) ((void)0)
#define consoleUpdate(x) ((void)0)
#define consoleExit(x) ((void)0)

#ifndef FH1_GAME_ROOT
#define FH1_GAME_ROOT "sdmc:/switch/fh1"
#endif

namespace fh1_extdata {
extern ::PPCFunc* kHostTable[];
extern volatile std::size_t kHostTableSize;
}  // namespace fh1_extdata

// Facade host tables, one namespace per facade. They cannot share a namespace
// with the main table, or with each other, because each generated
// pinyon_shift_pch.h defines its own REX_CODE_BASE / REX_IMAGE_* and two of
// them in one translation unit is a macro redefinition. The generated tables
// therefore live in their own .cpp and are only ever named from here.
namespace fh1_extdata_xmedia {
extern ::PPCFunc* kHostTable[];
extern volatile std::size_t kHostTableSize;
}  // namespace fh1_extdata_xmedia

namespace fh1_extdata_speech {
extern ::PPCFunc* kHostTable[];
extern volatile std::size_t kHostTableSize;
}  // namespace fh1_extdata_speech
// ===========================================================================
// REIMPLEMENTED REGION -- was original source lines 130-224 (95 lines) of 1821
// ===========================================================================
// THIS IS NOT THE ORIGINAL TEXT, AND IT MUST NOT BE READ AS IF IT WERE.
//
// Those 95 lines were never read by any tool and exist nowhere on this
// machine. The file was truncated to 0 bytes by an `edit` that failed with
// ENOSPC on a full volume; part of its 1,821 lines survived as text and the
// rest did not. Everything between the markers below and the next verbatim
// range is NEW code, written to make this translation unit compile and behave
// sanely. It is not a recovery and it is not equivalent to what was there.
//
// WHAT THIS REIMPLEMENTATION IS BASED ON
// --------------------------------------
//  1. The recovered lines, which fix the surrounding context exactly. They
//     place this region after the three host-table externs and immediately
//     before the comment that runs into the FH1_CALL_CENSUS block's definition
//     of fh1_watch::Count.
//  2. out/fh1-trace/main.o -- the COMPILED OBJECT of this very translation
//     unit, still on disk (563,656 B, 2026-10-04 17:02). `nm` on it gives the
//     exact set of symbols the original defined and referenced, and `strings`
//     gives the exact literals. An object cannot give back a comment, an
//     identifier or a line break, so this is an inventory, not the text. It is
//     cited below wherever it decided a signature.
//  3. The real SDK headers under .local/pinyon-shift/.local/rexglue/include,
//     read directly rather than guessed.
//
// Every behaviour that had to be inferred rather than measured carries a
// `// UNVERIFIED:` comment at the site where it is decided.
// ===========================================================================

// errno, for LoadAndUnpack's strerror(errno) on a failed open. The recovered
// include block has <cstring> but not <cerrno>, and devkitA64's <cstring> is
// not guaranteed to drag errno in.
#include <cerrno>

// ---------------------------------------------------------------------------
// Instrument switches.
//
// The checker and the real build pass these on the command line. The defaults
// exist so a bare compile of this file still produces a working NRO instead of
// an #if with an undefined identifier in it.
// ---------------------------------------------------------------------------
#ifndef FH1_HOSTPTR_SCAN
#define FH1_HOSTPTR_SCAN 0
#endif
#ifndef FH1_HANDLE_CENSUS
#define FH1_HANDLE_CENSUS 0
#endif
#ifndef FH1_GUEST_GAP
#define FH1_GUEST_GAP 0
#endif
#ifndef FH1_WAITER_SEARCH
#define FH1_WAITER_SEARCH 0
#endif

// ---------------------------------------------------------------------------
// The instruments that live in sibling translation units.
//
// These are NOT defined here. `nm -u` on out/fh1-trace/main.o lists every one
// of them as an undefined reference with exactly these signatures, and the
// 2026-10-04 17:0x build that produced out/fh1-trace/fh1-switch.elf also left
// their objects on disk next to main.o:
//
//   out/fh1-trace/hostptr_scan.o   <- projects/nro-slimming/src/fh1_hostptr_scan.cpp
//   out/fh1-trace/handle_census.o  <- projects/nro-slimming/src/fh1_handle_census.cpp
//   out/fh1-trace/guest_gap.o      <- projects/nro-slimming/src/fh1_guest_gap_probe.cpp
//   out/fh1-trace/waiter_search.o  <- projects/nro-slimming/src/fh1_waiter_search.cpp
//
// That is measured, not assumed, and it is why this file only DECLARES them:
// defining them here as well would be a duplicate symbol at link time.
// ---------------------------------------------------------------------------
namespace fh1_hostptr_scan {
void init();
void tick(rex::memory::Memory* mem, const char* why);
}  // namespace fh1_hostptr_scan

namespace fh1_handle_census {
void tick(rex::system::KernelState* ks, const char* why);
}  // namespace fh1_handle_census

namespace fh1_guest_gap {
void tick(rex::memory::Memory* mem, const char* why);
}  // namespace fh1_guest_gap

// Free functions, not in a namespace: the mangled names in main.o's undefined
// list are _Z32fh1_waiter_search_job_queue_tickPN3rex6memory6MemoryE and
// friends, with no namespace component.
void fh1_waiter_search_tick(rex::memory::Memory* mem, std::uint32_t handle, std::uint32_t owner);
void fh1_waiter_search_job_queue_tick(rex::memory::Memory* mem);
// One-shot scan for pointers to the static dispatch tables the deadlocking slot
// writer lives in. Self-guarded; see its definition for why once is enough.
void fh1_table_ptr_scan_once(rex::memory::Memory* mem);
void fh1_handle_table_dump(rex::memory::Memory* mem);
void fh1_worker_vtable_dump(rex::memory::Memory* mem, std::uint32_t guest_obj,
                            std::uint32_t owner, const char* name);

// ---------------------------------------------------------------------------
// The three symbols the linker needs when the census is OFF.
//
// The 233 recompiled guest TUs and kHostTable.cpp are compiled with
// -DFH1_CALL_CENSUS=1, so pinyon_shift_pch.h expands FH1_PC_SAMPLE and
// FH1_WALK_PROBE into real calls and REX_CALL_INDIRECT_FUNC into a call to
// fh1_watch::Count. Linking those objects with no definition fails with 83,327
// undefined references -- measured, not assumed.
//
// This file is compiled WITHOUT that flag in the default build, so the PCH
// declares none of the three and the FH1_CALL_CENSUS block further down
// defines none of them. With no other TU providing them, the default build
// would fail to link for exactly the same reason. These are the definitions
// that stop it, and they record nothing: a census-off build has nowhere to
// report to, and one that pretended otherwise would be publishing zeroes as
// if they were measurements.
//
// noinline is kept for the same reason it is on the census definition: staying
// one real symbol in the linked ELF is what lets `nm` prove which build of the
// guest the NRO contains.
//
// UNVERIFIED: none of this is the original text. The original defined these
// three only inside `#if FH1_CALL_CENSUS`, because it was only ever compiled
// with the census on. The signatures below are not guesses -- they are the ones
// pinyon_shift_pch.h:80-82 declares -- but their existence in a census-off
// build is a decision made HERE, to keep the default path linkable.
// ---------------------------------------------------------------------------
#if !FH1_CALL_CENSUS
void fh1_pc_sample(const char* fn, std::uint8_t* base) {
  (void)fn;
  (void)base;
}

void fh1_walk_probe(std::uint32_t count, std::uint32_t begin, std::uint32_t end,
                    std::uint32_t owner_a, std::uint32_t owner_b, std::uint8_t* base) {
  (void)count;
  (void)begin;
  (void)end;
  (void)owner_a;
  (void)owner_b;
  (void)base;
}

namespace fh1_watch {
[[gnu::noinline]] void Count(std::uint32_t target) { (void)target; }
}  // namespace fh1_watch
#endif  // !FH1_CALL_CENSUS

// ---------------------------------------------------------------------------
// The census hook below.
//
// pinyon_shift_pch.h declares Count(std::uint32_t) inside namespace fh1_watch
// and this file supplies the one definition of it, so the definition has to be
// written QUALIFIED -- `void fh1_watch::Count(...)` -- to name that same
// function. Written bare at file scope it would be a completely different
// entity, and the PCH's declaration would then have no definition anywhere. The
// catch, and the reason the qualifier is not optional:
// redeclaring it here is a redefinition error, not a redeclaration.  This file only
// DEFINES the reporting function that the PCH declares.
//
// Heartbeat-driven, like every other instrument: the harness kills the emulator with
// taskkill, and on Windows TerminateProcess runs no atexit handler and delivers no
// signal, so anything wired there produced zero lines across a 420-second run.
#ifndef FH1_CALL_CENSUS
#define FH1_CALL_CENSUS 0
#endif
#if FH1_CALL_CENSUS
#include <fcntl.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

std::atomic<int> g_watch_fd{-1};

// O_TRUNC once, guarded by compare_exchange so exactly one thread opens the file.
int WatchOpenOnce() {
  int expected = -1;
  if (!g_watch_fd.compare_exchange_strong(expected, -2)) {
    return expected == -2 ? -1 : expected;
  }
  int fd = ::open("sdmc:/fh1_call_census.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  g_watch_fd.store(fd);
  return fd;
}

void WatchEmit(const char* fmt, ...) {
  int fd = g_watch_fd.load(std::memory_order_acquire);
  if (fd < 0) {
    fd = WatchOpenOnce();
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

}  // namespace

// The single definition of the PCH-declared census hook.  It lives here and not in
// pinyon_shift_pch.h because that header is on the include path of every recompiled
// guest TU and of kHostTable.cpp; a non-inline definition there produced
// "multiple definition of `fh1_watch::Count(unsigned int)'" at link time, with every
// per-TU .err still 0 B.
//
// noinline is what makes it verifiable: it stays one real symbol in the linked ELF, so
// "nm shows T fh1_watch::Count" proves the recompiled guest is compiled against the
// edited header.  The first version of this probe could not distinguish "the guest
// made no indirect calls" from "the hook never ran" -- both reported all_indirect=0
// with the strings and the counters all present in the binary.
// Out-of-image indirect targets, 2026-10-05.
//
// WHY.  Count() returns immediately for every target whose high 16 bits are not 0x82A7,
// so a run tells us HOW MANY indirect dispatches happen and nothing about WHERE they go.
// The values the guest was writing into the wild-pointer region are 0x872F1200 /
// 0x872E5470 / 0x872382A8 -- guest DATA addresses past the end of the loaded image.
// Calling one of those is an indirect dispatch into nothing, and it is the single most
// informative thing left to know.
//
// The image bounds are the ones the loader printed, not estimates.  fh1_trace.log,
// 2026-10-05, same run:
//   "code=823E0000-831EF59C, image=82000000-83620000"
//   "Registered 419524 recompiled functions (0 duplicates, 0 rejected)"
// 0x872F1200 is outside 0x82000000-0x83620000, so this test catches it.
//
// Budgeted to 32 entries, no I/O on the path: this runs on every indirect dispatch in the
// program, which measured 34,661 in a 100 s run.  Only the out-of-image case reaches the
// ring, so an in-image call pays two compares and nothing else.  No function name is
// recorded because g_cur_guest_fn is declared at line 411, AFTER this function; the
// caller is recoverable from the PC ring that already exists, and reordering a
// thread_local the whole census depends on is not worth a cosmetic column.
static constexpr std::uint32_t kImageLo = 0x82000000u;
static constexpr std::uint32_t kImageHi = 0x83620000u;
static constexpr std::uint32_t kOorRing = 32u;
static std::atomic<std::uint32_t> g_oor_total{0};
static std::atomic<std::uint32_t> g_oor_ring[kOorRing];

// Guest graphics bring-up chain, 2026-10-05.  THE POINT OF THIS BLOCK.
//
// What is already established, each with a passing positive control:
//   * The guest's five Vd* graphics exports are called from ONE 12 KB band of recompiled
//     guest code, 0x829EE7B8..0x829FD3B0, and every hop is a greppable direct call
//     (find-vd-callsites.py / find-graphics-callers.py / walk-graphics-chain.py; the
//     direct-call form matches 265,505 sites tree-wide).
//   * sub_829FD1D8 carries BOTH VdInitializeEngines and VdSetGraphicsInterruptCallback,
//     so it is the guest's own graphics bring-up.
//   * Walking up: sub_829FD808 (1 caller) -> sub_829F0AA0 (8) -> each 1 ->
//     sub_82DCEC28 has ZERO direct callers.  The chain becomes a function-pointer
//     entry there and static analysis stops.
//   * At runtime NONE of the five Vd* exports is called (TOTAL absent for all of them,
//     and for VdSwap / VdGetGraphicsAsicID / VdQueryVideoMode as well).
//     => the run never enters the graphics band at all.
//
// WHY A SECOND LIST AND NOT kTargets[].  Count() below early-returns for every target
// whose high 16 bits are not 0x82A7, so addresses in 0x829E/0x829F/0x82DC could never
// match kTargets[] even if they were listed there.  Worse, kTargets[] lives in the PCH,
// and the PCH is included by all 233 recompiled TUs -- editing it forces a 16-minute full
// rebuild to change a table that only this one function reads.  So the graphics chain is
// watched HERE, in the single host TU, and the PCH is left alone.
//
// g_gfx_inband counts every indirect dispatch whose target lands anywhere in the graphics
// band.  That is the more informative number: "did the guest get NEAR graphics" is
// answerable even when the four exact addresses are never hit, and hits==0 across the
// whole band would put the wall strictly before the band rather than merely inside it.
//
// Cost: one subtract + one compare for the ~99.9% of dispatches outside both bands, and
// the band test only runs for targets in 0x829E0000-0x82A00000.  No atomic on the common
// path -- the counters are only touched on a hit, so there is no cache-line ping-pong
// between guest threads.
static constexpr std::uint32_t kGfxLo = 0x829E0000u;
static constexpr std::uint32_t kGfxHi = 0x82A00000u;   // 0x829E/0x829F are in here
static constexpr std::uint32_t kGfxFnEntry = 0x82DCEC28u;  // the function-pointer hop
struct GfxTarget { std::uint32_t address; const char* name; };
static constexpr GfxTarget kGfxTargets[] = {
    {0x829FD808u, "sub_829FD808 graphics bring-up top (calls 829FD1D8 + 829EE7B8)"},
    {0x829FD1D8u, "sub_829FD1D8 holds VdInitializeEngines + VdSetGraphicsInterruptCallback"},
    {0x829EE7B8u, "sub_829EE7B8 holds VdInitializeRingBuffer"},
    {kGfxFnEntry, "sub_82DCEC28 zero direct callers -- the function-pointer hop"},
};
static constexpr int kGfxTargetCount = int(sizeof(kGfxTargets) / sizeof(kGfxTargets[0]));
static std::atomic<std::uint32_t> g_gfx_inband{0};
static std::atomic<std::uint32_t> g_gfx_hits[kGfxTargetCount];

[[gnu::noinline]] void fh1_watch::Count(std::uint32_t target) {  fh1_watch::g_all_indirect.fetch_add(1u, std::memory_order_relaxed);
  // The guest graphics band, and the one function-pointer hop above it.  Checked BEFORE
  // the 0x82A7 early-out below, because these addresses are outside that block and would
  // otherwise be dropped without ever being counted.
  if ((target - kGfxLo) < (kGfxHi - kGfxLo)) {
    g_gfx_inband.fetch_add(1u, std::memory_order_relaxed);
    for (int i = 0; i < kGfxTargetCount; ++i) {
      if (kGfxTargets[i].address == target) {
        g_gfx_hits[i].fetch_add(1u, std::memory_order_relaxed);
        break;
      }
    }
  } else if (target == kGfxFnEntry) {
    g_gfx_inband.fetch_add(1u, std::memory_order_relaxed);
    g_gfx_hits[3].fetch_add(1u, std::memory_order_relaxed);
  }
  // One compare for the ~99.9% of calls that target something outside this block.
  if ((target >> 16) != 0x82A7u) {
    if (target < kImageLo || target >= kImageHi) {
      const std::uint32_t n = g_oor_total.fetch_add(1u, std::memory_order_relaxed) + 1u;
      if (n <= kOorRing) {
        g_oor_ring[n - 1u].store(target, std::memory_order_relaxed);
      }
    }
    return;
  }
  for (int i = 0; i < fh1_watch::kTargetCount; ++i) {
    if (fh1_watch::kTargets[i].address == target) {
      fh1_watch::g_hits[i].fetch_add(1u, std::memory_order_relaxed);
      return;
    }
  }
}

// ---------------------------------------------------------------------------
// Guest function-entry sampler.
//
// Called from the weak forwarder that DEFINE_REX_FUNC emits for EVERY recompiled
// guest function, so this sees the whole guest, not a selected subset.  It records a
// sample every kPcSampleStride entries into a ring of (function, base) pairs, and the
// heartbeat dumps the ring.  Function addresses are printed raw on purpose: the
// address->name table lives in pinyon_shift_init.cpp, and eden-test/resolve-fn.py
// resolves them offline.  Printing __func__ instead would put a 76k-symbol string
// table in the binary for no benefit.
//
// Sampling rather than counting every entry: an exact per-function count is a
// 76,502-way histogram on the hottest path in the program, and the question being
// asked is "which functions does the guest actually reach", not "how often".
//
// The stride is printed with every report.  A sample count is not a call count and
// must not be quoted as one -- that is the same mistake as reading a dedup counter as
// a call count, or a first-second snapshot as a terminal state.
// ---------------------------------------------------------------------------
namespace {
// STRIDE 1, RING 1024 -- changed 2026-10-04 after the first working measurement.
//
// The first live reading was: entries=818, all_indirect=7, over a 300-second run.
// That is the guest's ENTIRE execution lifetime in recompiled code: 818 function
// entries.  A sampler with stride 512 therefore captured exactly 1 sample, which is
// technically correct and completely useless.  At this scale the right answer is to
// record every entry and let the ring hold the whole run, so the report is the
// complete ordered list of functions the guest ever reached -- which is the whole
// question.  If a future run is much longer, the ring simply keeps the most recent
// 1024 and the header line still prints the true total.
constexpr std::uint32_t kPcSampleStride = 1;
constexpr std::uint32_t kPcRing = 1024;
const char* g_ring_fn[kPcRing] = {};std::uint32_t g_ring_base[kPcRing] = {};
std::atomic<std::uint32_t> g_pc_entries{0};
std::atomic<std::uint32_t> g_pc_samples{0};
std::atomic<std::uint32_t> g_pc_written{0};
}  // namespace

// Innermost guest function currently executing on this host thread.
//
// Set by fh1_pc_sample, which the DEFINE_REX_FUNC forwarder calls on every guest
// function entry with the compile-time function NAME. It is thread-local because
// the guest is multi-threaded and a global would attribute faults to whichever
// thread last entered. Not restored on exit: this only answers "which function
// was executing when this address was touched", and a stale-but-real caller is
// still far better than the address alone.
thread_local const char* g_cur_guest_fn = "(none)";

// Cross-TU accessor, 2026-10-18. The handle census needs to name the guest function
// that was running when a handle was allocated, and this file is the only one that
// sees g_cur_guest_fn. Returns a string literal's address (DEFINE_REX_FUNC passes
// one), so the caller may store the pointer for the life of the process.
extern "C" const char* fh1_cur_guest_fn() { return g_cur_guest_fn; }

// ---------------------------------------------------------------------------
// CUMULATIVE PER-NAME ENTRY COUNTER, 2026-10-07.
//
// WHY THIS EXISTS.  Two existing instruments both answer "did function X run?"
// with a NO that means nothing:
//
//   * The PC ring (g_ring_fn, 1024 entries) is a ROLLING WINDOW. Measured over
//     this run: 86 heartbeats but only 16 DISTINCT snapshots, totalling 14,908
//     entry observations against 1,073,520 guest entries -- 1.39% coverage.
//     A function called a handful of times in 1.07M entries is absent from a
//     1.39% window as a matter of arithmetic, not of fact. It also silently
//     contradicts the thread dump: guest=3006D018 is parked at lr=0x82A74744,
//     an interior entry of sub_82A746F8, yet that name has 0 ring samples.
//     Both are the same cause -- the entry event is simply not in any retained
//     window -- and NEITHER is evidence the function was never entered.
//
//   * fh1_watch::Count() only sees REX_CALL_INDIRECT_FUNC, so a direct call is
//     invisible to it, and fh1_watch::kTargets[] lists only the FIRST registered
//     entry of each function. sub_82A74820 is registered at FIVE addresses
//     (0x82A74820/A0/AC/D4/E4) and sub_82A746F8 at ten; an arrival at any of
//     the others is not counted.
//
// THIS COUNTER IS THE FIX: it is incremented on every entry, never forgets, and
// is keyed by the compile-time function NAME that DEFINE_REX_FUNC's forwarder
// already passes to fh1_pc_sample -- which runs on direct and indirect arrivals
// alike and, because __imp__##name selects its case from ctx.dispatch_address,
// does so for interior entries of a multi-entry function too. So one counter
// covers all the cases the other two instruments miss.
//
// Cost: a strcmp against 14 short literals per guest entry. At 1.07M entries
// that is ~15M byte comparisons, single-digit milliseconds over a 40 s run, and
// the atomic is only touched on a match -- so there is no cache-line ping-pong
// between guest threads on the common path.
// ---------------------------------------------------------------------------
struct FnWatch {
  const char* name;
  const char* note;
};
static constexpr FnWatch kFnWatch[] = {
    {"sub_82A74820", "job-queue producer: enqueue + KeSetEvent 0x833165A0 (5 entries)"},
    {"sub_82A746F8", "drainer thread entry, waits 0x833165A0 Timeout=0 (10 entries)"},
    {"sub_82A73840", "second KeSetEvent 0x833165A0 caller"},
    {"sub_82A75328", "near-busy writer, materialises 0x833165B4"},
    {"sub_82A7A280", "other frozen thread, waits on static 0x83296930"},
    {"sub_82465EC0", "NtWaitForSingleObjectEx retry loop, 4 call sites"},
    {"sub_82A6C940", "wait-helper caller, handle at object+52"},
    {"sub_82AED388", "wait-helper caller, handle from caller stack"},
    {"sub_82C204B8", "wait-helper caller, handle at object+76"},
    {"sub_82A65D38", "wait-helper caller, status shim"},
    {"sub_829FD808", "graphics bring-up top"},
    {"sub_829FD1D8", "VdInitializeEngines + VdSetGraphicsInterruptCallback"},
    {"sub_829EE7B8", "VdInitializeRingBuffer"},
    {"sub_82DCEC28", "function-pointer hop into the graphics chain"},
    // ---- the 13-function lazy-init retry loop, 2026-10-07 ----------------
    // The PC ring is an ORDERED entry sequence and it is exactly periodic with
    // period 13, repeating ~40 times per heartbeat. Every one of these is a
    // one-shot lazy initialiser sharing the guard word at 0x8330F004 (all of them
    // materialise it via `lis rN,-31954` -> 0x83310000, then read -4092(r10)).
    // sub_82CC6478 is the guarded work: the 35-record x 244-byte critical-section
    // init table. sub_82410630 is the one that takes RtlEnter/RtlLeave every pass
    // (blocked=0, so it is not a lock deadlock -- it is a retry loop).
    // ONE row per name, forever. fh1_pc_sample() breaks on the first strcmp match,
    // so a repeated name is not "two measurements" -- it is one live counter plus
    // one row that prints 0 for the whole run and is indistinguishable from a real
    // zero. Three such rows existed here (sub_82C06AD8, sub_82CFCED0, sub_8240AC00)
    // and were found on 2026-10-17 only because the shadowing was checked
    // explicitly; fnwatch-name-check.py now rejects duplicates outright.
    {"sub_8240AC00", "cycle[0] lazy-init wrapper; fnw54: F80003E4 sampled here too"},
    {"sub_8240AA48", "cycle[1] lazy-init wrapper"},
    {"sub_8240A9D8", "cycle[2] lazy-init wrapper"},
    {"sub_8240ACB0", "cycle[3] lazy-init wrapper (calls 8240A7E8 + 82410630)"},
    {"sub_8240A7E8", "cycle[4] the guard: reads/sets 0x8330F004, calls 82CC6478"},
    {"sub_82410630", "cycle[5] RtlEnter/RtlLeave every pass"},
    {"sub_8240A2F0", "cycle[6] TLS accessor: lbz r3,268(r13)"},
    {"sub_82C02CB8", "cycle[7]"},
    {"sub_824CEE68", "cycle[8]"},
    {"sub_824CA238", "cycle[9]"},
    {"sub_824C1608", "cycle[10]"},
    {"sub_82E4DFE0", "cycle[11]"},
    {"sub_82C0F6C0", "cycle[12] tail-trampoline -> 8240AC00"},
    // ---- the bl targets those 13 call, all verified present -------------
    // Each name below was checked against register.cpp's 419,524 SetFunction
    // registrations before being added. Nine candidates were DROPPED because no
    // such symbol exists (they were compiler-generated save/restore stubs whose
    // real names differ). Adding a non-existent name would have produced a row
    // that is permanently zero and reads exactly like a measurement.
    {"sub_82CC6478", "the guarded work: 35x244 critical-section init table"},
    {"sub_82470CB0", "bl target of 8240AA48"},
    {"sub_823E8440", "bl target of 8240AA48"},
    {"sub_8247BDC8", "bl target of 82E4DFE0"},
    {"sub_82C59350", "bl target of 82C02CB8 (doubly-linked list op)"},
    {"sub_82C02AF8", "bl target of 82C02CB8"},
    {"sub_82CF6920", "bl target of 824CEE68 / 824CA238"},
    {"sub_82A7E6B0", "bl target of several cycle members"},
    {"sub_82CBC650", "bl target of 8240AC00"},
    {"sub_82CBE598", "bl target of 8240AC00"},
    {"sub_82CBB0D0", "bl target of 8240A9D8"},
    {"sub_830ECF20", "bl target of 8240AA48"},
    {"sub_82A7FE00", "bl target of 8240AA48"},
    {"sub_823FD208", "bl target of 82C02CB8"},
    {"sub_82A90538", "bl target of 82C02CB8"},
    {"sub_82CBC470", "bl target of 824CEE68"},
    {"sub_82CC5F48", "bl target of 82410630"},
    // ---- the fnw44 spin: a CLAMPED INDEXED TABLE LOOKUP, 2026-10-07 ------
    // These three are the top of the PC ring in run fnw44-20261007-195030
    // (195 / 177 / 177 occurrences). Together they read one entry of a table
    // whose base word comes from guest 0x8331D9B8, and test a flag bit in it:
    //
    //   sub_82A81080 / sub_82A810A0
    //     lis r11,-31966 ; addi r11,r11,-10016 ; lwz r11,200(r11)
    //     lhzx r11,r10,r11        -> table[r3 & ~1]     (REX_LOAD_U16)
    //     andi. r3,r11,259  (81080) |  clrlwi r3,r11,31  (810A0)
    //
    //   sub_82A83318   the clamp
    //     cmpwi cr6,r3,65 ; bltlr cr6   r3 < 65  -> RETURN, r3 unchanged
    //     cmpwi cr6,r3,90 ; bgtlr cr6   r3 > 90  -> RETURN, r3 unchanged
    //     addi r3,r3,32                 only inside [65,90] is the offset fixed
    //
    // An out-of-range index therefore passes straight back to the caller
    // unchanged, so the fetch never becomes valid and the caller can poll
    // forever. INFERRED (strong), not yet proven: the next run tells us whether
    // 82A83318 is called as often as the two readers combined and whether the
    // flag bit ever changes.
    // ---- fnw44 RETRACTED: these are NOT a spin. Three separate corrections, all
    // ---- measured on run spin47-20261007-201948:
    //   (1) Their bodies are 16-19 lines, all straight-line, single `blr`, ZERO
    //       back-edges -- structurally incapable of looping.
    //   (2) Measured entries are 2693 / 2446 / 2446, NOT three equal counts. The
    //       2693-2446 = 247 gap is the fingerprint of the sequential guard in the
    //       caller sub_82CFC648 (loc_82CFC68C): 810A0 is only called when 81080
    //       returns non-zero, 83318 only when 810A0 does. A chained early-exit
    //       guard PRODUCES a rising count; equal counts would have been the anomaly.
    //   (3) Growth is ~41 entries/sec (report block 16->44, 22->1644 over ~39 s),
    //       i.e. a low-rate leaf, not a hot loop.
    // What they actually are: 83318 is an ASCII fold (A-Z 65..90 -> +32). 81080 /
    // 810A0 are character-class lookups into a u16 table whose base comes from one
    // global word. The crash-log thread dumps show r30 carrying ASCII letters while
    // r31 walks 0x820062xx -> 0x82005Fxx: THE GUEST IS PARSING TEXT.
    {"sub_82A81080", "leaf: char-class table entry, tests bits 0/1/8"},
    {"sub_82A810A0", "leaf: char-class table entry, tests bit 0"},
    {"sub_82A83318", "leaf: ASCII fold, [65,90] -> +32; else unchanged"},

    // ---- fnw48 THE DISCRIMINATOR ----
    // One number settles whether the guest loops INSIDE sub_82CFC648 or is being
    // called over and over by something else. Each call to sub_82CFC648 can add
    // MANY entries to sub_82A81080 (its loop can run arbitrarily long), so:
    //   sub_82CFC648 << 2693  => it spins inside; the loop at loc_82CFC68C never
    //                          terminates. It ends only on a NUL at *(r31+1), so
    //                          the suspicion moves to "string not terminated".
    //   sub_82CFC648 ~= 2693  => ~1 map op per call; the loop is fine and the
    //                          problem is upstream in whoever calls it so often.
    //   sub_82CFC648  > 2693  => most calls bail before the map (r26 != 0, or
    //                          r3 == 0, or the first byte is already NUL).
    {"sub_82CFC648", "fnw48 DISCRIMINATOR: loop ends only on NUL at *(r31+1)"},
    // The only OTHER caller of sub_82A81080 (2 call sites, recomp.5.cpp:28338 and
    // :28406). It is a tokenizer that scans for '*' (42) and '=' (61).
    {"sub_82D78578", "fnw48: 2nd caller of 81080, tokenizer for '*' and '='"},
    // Frequent in the thread dumps between the parser and the work it feeds.
    // NOTE: these were first written as sub_82C06CB4 / sub_82C01E0C -- addresses
    // copied out of the crash log's lr column, which are NOT symbol names.
    // fnwatch-name-check.py caught both as dead rows; resolved via the
    // registration table, which owns those addresses:
    {"sub_82C06AD8", "fnw48: owns lr=0x82C06CB4, 3rd most common main-thread lr; fnw54: F80003E4 top frame"},
    {"sub_82C01D80", "fnw48: owns lr=0x82C01E0C; KNOWN CALLER of sub_82CFC648"},
    {"sub_82CFCED0", "fnw48: owns lr=0x82CFCF10/24/D8; fnw54: F80003E4"},
    {"sub_82CFC5E0", "fnw48: owns lr=0x82CFC620"},
    // Helpers of the tokenizer, to tell the two 81080 callers apart by shape.
    {"sub_82A81100", "fnw48: tokenizer skip/escape helper"},
    {"sub_82A83330", "fnw48: tokenizer substitution helper"},

    // ---- fnw48 CALLER SIDE ----
    // sub_82CFC648 has 573 call sites spread over 511 distinct caller functions
    // (505 of them call it exactly once), so it is a widely-used bit reader, not
    // a dispatcher. If its count comes back high, these three say WHERE from:
    // they are the only callers with more than 4 call sites.
    {"sub_829AFAD8", "fnw48: 45 call sites of 82CFC648 -- by far the top consumer"},
    {"sub_8273A798", "fnw48: 8 call sites of 82CFC648"},
    {"sub_829B1370", "fnw48: 5 call sites of 82CFC648"},

    // ---- fnw55: THE DECISIVE ROWS ----
    // The blocking chain is now closed end to end:
    //
    //   sub_8255AE80
    //     |- sub_82C01038(r3=0x832E6450, r4=0x8255AE10, r5=0)
    //     |     r5 is a FUNCTION POINTER, handed to sub_82A72890 (thread create)
    //     +- NtWaitForSingleObjectEx(*(u32*)0x832E6404, INFINITE)
    //
    //   thread entry sub_8255AE10:
    //     sub_82C00E50(0x832E6404, 1)   -> loads *(slot) as the handle
    //       sub_82474F98 -> __imp__NtReleaseSemaphore(handle, 1, &prev)
    //
    // NtReleaseSemaphore measured 0 times all run, so either the thread never
    // ran, or it ran and the release never reached XSemaphore::ReleaseSemaphore.
    // These three rows separate the two, in one run:
    //   sub_82A72890   >0 and sub_8255AE10 == 0  -> the thread was never started
    //   sub_8255AE10   >0 and sub_82474F98 == 0  -> NtReleaseSemaphore not routed
    //   sub_82474F98   >0                          -> the release DID happen; look again
    {"sub_82A72890", "fnw55 thread create: spawns sub_8255AE10"},
    {"sub_8255AE10", "fnw55 thread entry: its ONLY job is to release the semaphore"},
    {"sub_82C00E50", "fnw55: loads *(slot) as the handle"},
    {"sub_82474F98", "fnw55: calls __imp__NtReleaseSemaphore"},
    {"sub_82A72E80", "fnw55: the release-failure path"},

    // ---- fnw56: sub_8255AE10 entered twice and never reached sub_82C00E50 ----
    // Its body is:
    //     r3 = 712;
    //     sub_8240AC00(r3);              // lazy-init wrapper, 11507 entries, guarded
    //     if (r3) sub_824839E8();
    //     *(u32*)0x832E0F04 = r3;
    //     sub_824843E8();                 // <-- between here and sub_82C00E50
    //     r3 = *(u32*)0x832E0F04;
    //     sub_823ED888(r3);               // <-- and here
    //     ... sub_82C00E50(0x832E6404, 1) // NEVER REACHED (entries = 0)
    // The two rows below separate which one it stops on.
    {"sub_824843E8", "fnw56 candidate stall #1, between the lazy init and the release"},
    {"sub_823ED888", "fnw56 candidate stall #2, last call before the release"},
    {"sub_824839E8", "fnw56: the allocate-failure cleanup path"},
    // sub_824866F0 was MISSING from this chain until 2026-10-17: the fnw56 note
    // listed five calls from sub_8255AE10 and this is the fifth one. It sits
    // between sub_823ED888 and sub_82C00E50, so "everything after the thread
    // entry is 0" was leaving a whole call site unwatched. Read and cleared:
    // 427 lines, 40 direct callees, ZERO back-edges, no kernel imports -- it
    // cannot spin. Kept as a row anyway, because a cleared candidate that later
    // starts firing is a finding, and an unwatched call site is how this chain
    // went wrong once already.
    {"sub_824866F0", "fnw57: the call fnw56 forgot; 0 back-edges, cleared 2026-10-17"},

    // ---- fnw57: the BE4 flag poll inside sub_824843E8 ----------------------
    // loc_824865B8 polls guest byte 0x8321F804 with no counter and no backoff.
    // These four rows say WHICH PART of that neighbourhood is live, so a run that
    // reaches the loop and a run that stops short of it cannot look the same:
    //   sub_824843E8  == 0  -> the thread never got to the poll at all
    //   sub_824843E8  > 0 and sub_82A6D810 == 0  -> parked in the poll on the
    //                      FIRST iteration, before the loop body's own call
    //   sub_82A6D810  > 0 and sub_824A2D88 == 0  -> the loop body ran but the only
    //                      clearer of the flag was NEVER dispatched to
    //   sub_824A2D88  > 0                          -> the flag was cleared; look again
    {"sub_82A6D810", "fnw57: the one call inside the BE4 poll body (li r3,1)"},
    {"sub_824A2D88", "fnw57: SOLE writer of 0x8321F804; zero bl sites, indirect only"},
    {"sub_82E65808", "fnw57: RtlEnter/Leave pair in the BE2 loop, 2x per iteration"},
    {"sub_82E439F0", "fnw57: called at the end of each BE2 pass"},

    // ---- fnw59: WHICH CALLER OF sub_823E91C0 ADMITTED THE WORKER'S WAIT ----
    // Both parked threads report caller_r12 = 0x823E91D4, i.e. both entered the wait
    // wrapper from sub_823E91C0.  The main thread's route is direct and known
    // (recomp.186.cpp:4066, inside sub_8255AE80).  The worker's route is unknown.
    //
    // sub_823E91C0 has 24 distinct direct callers tree-wide.  Two are already
    // excluded by measurement:
    //   sub_8255AE80  the main thread's own route
    //   sub_825A6328  the obj+0x8E0 pair, zero samples in every run
    // The remaining 22 are listed here so one run names the layer directly, which is
    // narrower than working through sub_824843E8's 54 indirect dispatch sites.
    //
    // GATE FIRST: this table is scanned with first-match-wins, so a duplicated name
    // is a row that prints 0 forever. sub_8255AE80 and sub_825A6328 are deliberately
    // NOT added even though they appear above; fnwatch-name-check.py catches that.
    {"sub_82BAC498", "fnw59: caller of sub_823E91C0"},
    {"sub_82D4DE30", "fnw59: caller of sub_823E91C0"},
    {"sub_82DCCDF0", "fnw59: caller of sub_823E91C0 (2 sites)"},
    {"sub_82C0C8C8", "fnw59: caller of sub_823E91C0"},
    {"sub_82DD7418", "fnw59: caller of sub_823E91C0"},
    {"sub_8259F3E8", "fnw59: caller of sub_823E91C0 (2 sites)"},
    {"sub_82BAF5D0", "fnw59: caller of sub_823E91C0"},
    {"sub_82E4B3A0", "fnw59: caller of sub_823E91C0"},
    {"sub_82471690", "fnw59: caller of sub_823E91C0"},
    {"sub_82C16C18", "fnw59: caller of sub_823E91C0"},
    {"sub_82BAD440", "fnw59: caller of sub_823E91C0"},
    {"sub_82CBE818", "fnw59: caller of sub_823E91C0"},
    {"sub_82472908", "fnw59: caller of sub_823E91C0 (2 sites)"},
    {"sub_82473090", "fnw59: caller of sub_823E91C0 (2 sites)"},
    {"sub_82DB8630", "fnw59: caller of sub_823E91C0"},
    {"sub_82D6AC60", "fnw59: caller of sub_823E91C0 (2 sites)"},
    {"sub_82D65608", "fnw59: caller of sub_823E91C0"},
    {"sub_82CBF4E0", "fnw59: caller of sub_823E91C0"},
    {"sub_82E4B478", "fnw59: caller of sub_823E91C0"},
    {"sub_82DC84E8", "fnw59: caller of sub_823E91C0 (3 sites)"},
    {"sub_8246E8F8", "fnw59: caller of sub_823E91C0"},
    {"sub_82E4B2D0", "fnw59: caller of sub_823E91C0"},

    // ---- fnw58: THE DOUBLE-CREATE.  The root cause in one row ---------------
    // The fence post, read straight out of the recompiled code:
    //
    //   sub_82C00E10(ptr)            recomp.41.cpp:24039..24083
    //       mr r31,r3 ; li r3,0 ; bl sub_82A6DCB8 ; stw r3,0(r31) ; mr r3,r31
    //   => creates a handle and STORES it into *ptr.  Not idempotent: a second
    //      call on the same slot orphans whatever the first one installed.
    //
    //   sub_82C00E48(ptr)            recomp.179.cpp:23269..23276
    //       lwz r3,0(r3) ; b sub_82A6D958        => dereferences, does NOT write
    //
    //   sub_82C00E50(ptr,n)          recomp.187.cpp:23790..23832
    //       -> sub_82474F98 -> __imp__NtReleaseSemaphore  => the release
    //
    // Only sub_8255AE10, sub_8255AE80, sub_8315E8A8 and sub_831DB918 pass the slot
    // 0x832E6404 (four references tree-wide, all pass-arg, none inlines a store).
    // So:
    //   sub_82C00E10 == 2  => sub_82C00E10 ran twice on some slot, and if the two
    //                         calls were the same slot then the main thread's
    //                         handle is provably orphaned. THE DECISIVE COUNT.
    //   sub_82C00E10 == 1  => the second value was installed some other way.
    {"sub_82C00E10", "fnw58 THE DECISIVE COUNT: creates a handle and STORES it into the slot"},
    {"sub_82C00E48", "fnw58: loads the slot and does NOT write"},
    {"sub_8315E8A8", "fnw58: the only caller passing the slot to sub_82C00E10"},
    {"sub_831DB918", "fnw58: passes the slot to sub_82C00E48"},
    {"sub_823E91C0", "fnw58: sub_8255AE80 passes the slot here; derefs then waits"},
    // sub_82C00E50 is deliberately NOT re-listed here: it already has a row at
    // idx 60 from fnw55, and fnwatch-name-check.py caught the duplicate the first
    // time this comment was written. A repeat would have been a row that prints 0
    // forever -- the exact defect class this table keeps producing.

    // ---- fnw54: WIDEN THE WATCHING SURFACE ----
    // Why: two wrong verdicts in a row came from the watched set being too small.
    // "All counters frozen" was read as "the guest stalled"; it was actually one
    // thread (F80003E4) working through code the 58 rows never covered.  Every
    // address below was read OFF THAT THREAD'S OWN STACK in long53 (600 s), where
    // it produced 272 distinct stack signatures and 79 distinct lr values, never
    // once parked at 82465EF8.  If it is the thread that is supposed to release
    // Semaphore F80003C4, these counters say how far it gets.
    {"sub_82CFCE88", "fnw54 F80003E4: was 82CFCC28 in the original chain"},
    {"sub_82CFCC28", "fnw54 F80003E4: the node it kept returning to"},
    {"sub_82CFCCA8", "fnw54 F80003E4"},
    // sub_82C06AD8 / sub_82CFCED0 / sub_8240AC00 used to be repeated here as
    // "fnw54 F80003E4" rows.  DELETED 2026-10-17: fh1_pc_sample() stops at the
    // first matching name, so each repeat was a permanently-zero row that printed
    // exactly like a measurement.  Their notes were merged into the live rows above.
    {"sub_824959D8", "fnw54 F80003E4"},
    {"sub_824966B0", "fnw54 F80003E4"},
    {"sub_82496708", "fnw54 F80003E4"},
    {"sub_824967D8", "fnw54 F80003E4"},
    {"sub_8240A848", "fnw54 F80003E4"},
    {"sub_8240A938", "fnw54 F80003E4"},
    {"sub_82449608", "fnw54 F80003E4"},
    {"sub_824E6E48", "fnw54 F80003E4: 41% of its samples; page-table/heap lookup"},
    // The two parked worker threads' chain -- identical in both of them.
    {"sub_82C07068", "fnw54 parked workers: waiter caller"},
    {"sub_82C010A0", "fnw54 parked workers: has a self-branch AFTER taking a CS"},
    {"sub_82A7C890", "fnw54 parked workers"},
    {"sub_82A7D410", "fnw54 parked workers: outermost frame"},
};
static constexpr int kFnWatchCount = int(sizeof(kFnWatch) / sizeof(kFnWatch[0]));
static std::atomic<std::uint32_t> g_fn_watch_hits[kFnWatchCount];

[[gnu::noinline]] void fh1_pc_sample(const char* fn, std::uint8_t* base) {
  g_cur_guest_fn = fn;
  for (int i = 0; i < kFnWatchCount; ++i) {
    if (std::strcmp(fn, kFnWatch[i].name) == 0) {
      g_fn_watch_hits[i].fetch_add(1u, std::memory_order_relaxed);
      break;
    }
  }
  const std::uint32_t n = g_pc_entries.fetch_add(1u, std::memory_order_relaxed) + 1u;
  if (n % kPcSampleStride != 0) {
    return;
  }
  const std::uint32_t w = g_pc_written.fetch_add(1u, std::memory_order_relaxed);
  g_pc_samples.fetch_add(1u, std::memory_order_relaxed);
  g_ring_fn[w % kPcRing] = fn;
  g_ring_base[w % kPcRing] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(base));
}

namespace {
std::atomic<std::uint32_t> g_sweep_hits{0};
// Per-function tally in 8 rotating slots, keyed by the last character of the name.
// A tally, not an identity: a collision merges two functions' counts. The printed
// name always comes from the hit itself, so a merge cannot misname anything.
std::atomic<std::uint32_t> g_sweep_by_fn[8]{};
std::atomic<std::uint32_t> g_sweep_last_n{0};
// NULL-walk counter, 2026-10-06.  Kept SEPARATE from g_sweep_hits because the two
// windows compete for one ring otherwise, and the heap window always wins: it fires
// on ordinary startup reads long before the walk reaches address 1.
std::atomic<std::uint32_t> g_sweep_low_hits{0};
// Ring, NOT a file write. The first version of this probe called WatchEmit inline
// from REX_LOAD_U32 and it KILLED the run: the walk performs ~230 of these per
// second, so every hit became a synchronous SD-card write plus flush. The guest
// survived to t=32.7 s and died, while the identical build without the probe ran
// the full 120 s. An instrument that writes to disk inside the hot loop changes
// the thing it is measuring. Record here; flush from the heartbeat.
constexpr std::uint32_t kSweepRing = 64;
struct SweepHit { const char* fn; std::uint32_t addr; };
SweepHit g_sweep_ring[kSweepRing]{};

// Low-address budget, 2026-10-06.  The ring above is SHARED, and the first run with
// the low-address arm added spent all 64 entries on ordinary 0x300391xx reads before
// the NULL walk ever started at t=43.5 s, so the ring held 16 scattered heap reads
// and zero NULL hits.  That is exactly the failure the PCH note already records for
// the wide window ("against a 64-entry budget those are spent before the sweep
// begins"), reproduced by the second window.  A separate counter means the NULL walk
// can never be starved by whatever else the guest reads.
constexpr std::uint32_t kLowAddrCeiling = 0x10000u;
constexpr std::uint32_t kSweepLowRing = 64;
SweepHit g_sweep_low_ring[kSweepLowRing]{};
}  // namespace

// Called from REX_LOAD_U32 and from REX_MM_LOAD_U32's non-MMIO branch.
// Records only; the heartbeat does all the I/O.
//
// ARMED OUT, 2026-10-05.  The MM path was added because the guest's sweep turned
// out not to use REX_LOAD_U32 at all: its 32-bit reads are emitted through
// REX_MM_LOAD_U32, whose non-MMIO branch is a byte-for-byte identical raw read
// that had no probe.  That is why this probe saw 0 of 65,615 gap reads while
// still firing on 5 ordinary reads from the aligned fast path.
//
// Once the MM path is instrumented, the sweep alone would feed this ~65,615
// times, and the previous version did an atomic fetch_add on EVERY hit.  So the
// common case is now one relaxed LOAD and one compare -- no atomic write, hence
// no cache-line ping-pong between guest threads.  The budget is spent by the
// first 64 hits, which for a contiguous linear sweep is exactly the beginning of
// the range plus the guest function doing it, and that is the whole question.
void fh1_sweep_probe(std::uint32_t guest_addr) {
  // Low addresses get their own budget AND their own ring, so the NULL walk cannot be
  // starved by the ordinary 0x30024xxx heap reads that filled the shared ring in the
  // first run.  Same shape as the original: one relaxed load + one compare on the hot
  // path, no atomic write, no I/O.
  if (guest_addr < kLowAddrCeiling) {
    static std::atomic<std::uint32_t> low_budget{kSweepLowRing};
    if (low_budget.load(std::memory_order_relaxed) == 0u) {
      return;
    }
    const std::uint32_t m = g_sweep_low_hits.fetch_add(1u, std::memory_order_relaxed) + 1u;
    if (m >= kSweepLowRing) {
      low_budget.store(0u, std::memory_order_relaxed);
    }
    const std::uint32_t k = (m - 1u) % kSweepLowRing;
    g_sweep_low_ring[k].fn = g_cur_guest_fn;
    g_sweep_low_ring[k].addr = guest_addr;
    return;
  }

  static std::atomic<std::uint32_t> budget{kSweepRing};
  if (budget.load(std::memory_order_relaxed) == 0u) {
    return;
  }
  const std::uint32_t n = g_sweep_hits.fetch_add(1u, std::memory_order_relaxed) + 1u;
  if (n >= kSweepRing) {
    budget.store(0u, std::memory_order_relaxed);
  }
  const char* fn = g_cur_guest_fn;
  const std::size_t len = std::strlen(fn);
  const std::uint32_t slot = (len > 0 ? static_cast<std::uint32_t>(fn[len - 1]) : 0u) & 7u;
  g_sweep_by_fn[slot].fetch_add(1u, std::memory_order_relaxed);
  const std::uint32_t k = (n - 1u) % kSweepRing;
  g_sweep_ring[k].addr = guest_addr;
  g_sweep_ring[k].fn = fn;
  g_sweep_last_n.store(n, std::memory_order_relaxed);
}

// Called from the heartbeat: one flush per beat, not one per guest load.
// sub_82CBCC58 register probe, 2026-10-06.
//
// The guest stops deterministically at this function: two independent runs end on
// exactly entries=1073520 / all_indirect=70403, and the thread snapshot shows the main
// thread with lr=82CBCC60 -- the resume label right after `bl 0x82A7DE0C`.  The entry
// ring cannot see past its own last entry, so this is the level the problem needs.
//
// stage 0 = immediately before the call, stage 1 = immediately after it returns.
// r6 is the prime suspect: the first thing the resume path does is
// `lhz r11,4(r6)`, and the function walks 40-byte structs through it.
//
// Recording policy CHANGED 2026-10-06 after the first run of this probe.
//
// The first version kept the FIRST 32 calls (a "dense window" then every 4096th),
// on the theory that a stuck loop would show up early.  Wrong: the guest calls
// sub_82CBCC58 normally in a tight loop over a 40-byte-stride array, so the first 32
// records are all mid-run healthy calls -- r6 = 0x834879A8/0x8348799C/0x83487990 (all
// inside the XEX image), r8 = 0x30/0x24/0x18 (the `mulli 40` products), and every
// stage=0 is followed by a stage=1 with identical registers except lr.  The call to
// 0x82A7DE0C returns cleanly every single time; it is NOT the stall.
//
// What is wanted is the END of the run, not the beginning.  So: always overwrite the
// ring.  After the run it holds the LAST 32 calls, which is the neighbourhood of
// entry 1073520.  Same cost (one compare, one store), completely different window.
//
// The total counter still answers "is the loop terminating at all": if it is still
// climbing at the end, the loop is infinite.
namespace fh1_cbcc {
constexpr std::uint32_t kRing = 32;
struct Rec {
  std::uint32_t stage, r1, r3, r4, r6, r7, r8, r11, lr;
};
Rec g_ring[kRing]{};
std::atomic<std::uint32_t> g_n{0};
}  // namespace fh1_cbcc

extern "C" void fh1_cbcc58_probe(std::uint32_t stage, std::uint32_t r1, std::uint32_t r3,
                                 std::uint32_t r4, std::uint32_t r6, std::uint32_t r7,
                                 std::uint32_t r8, std::uint32_t r11, std::uint32_t lr) {
  const std::uint32_t n = fh1_cbcc::g_n.fetch_add(1u, std::memory_order_relaxed);
  fh1_cbcc::g_ring[n % fh1_cbcc::kRing] = {stage, r1, r3, r4, r6, r7, r8, r11, lr};
}

static void fh1_cbcc58_report() {
  char line[192];
  const std::uint32_t n = fh1_cbcc::g_n.load(std::memory_order_relaxed);
  int m = std::snprintf(line, sizeof(line),
                        "CBCC58 total=%u ring=%u window=LAST %u calls\n", n, fh1_cbcc::kRing,
                        n < fh1_cbcc::kRing ? n : fh1_cbcc::kRing);
  if (m > 0) { WatchEmit("%s", line); }
  // Oldest-first inside the window, so the tail reads as a sequence.
  const std::uint32_t shown = n < fh1_cbcc::kRing ? n : fh1_cbcc::kRing;
  const std::uint32_t start = n < fh1_cbcc::kRing ? 0u : (n - fh1_cbcc::kRing);
  for (std::uint32_t i = 0; i < shown; ++i) {
    const auto& r = fh1_cbcc::g_ring[(start + i) % fh1_cbcc::kRing];
    m = std::snprintf(line, sizeof(line),
                      "CBCC58 seq=%u stage=%u r1=%08X r3=%08X r4=%08X r6=%08X "
                      "r7=%08X r8=%08X r11=%08X lr=%08X\n",
                      start + i + 1u, r.stage, r.r1, r.r3, r.r4, r.r6, r.r7, r.r8, r.r11, r.lr);
    if (m > 0) { WatchEmit("%s", line); }
  }
}

void fh1_sweep_report() {
  const std::uint32_t n = g_sweep_hits.load(std::memory_order_relaxed);
  char line[192];
  int m = std::snprintf(line, sizeof(line),
                    "SWEEP-TOTAL hits=%u ring=%u last_n=%u\n", n, kSweepRing,
                    g_sweep_last_n.load(std::memory_order_relaxed));
  if (m > 0) { WatchEmit("%s", line); }
  // Oldest-first inside the window so the +4 / +8 lockstep reads in order.
  const std::uint32_t shown = n < kSweepRing ? n : kSweepRing;
  const std::uint32_t start = n < kSweepRing ? 0u : (n - kSweepRing);
  for (std::uint32_t i = 0; i < shown; ++i) {
    const SweepHit& h = g_sweep_ring[(start + i) % kSweepRing];
    m = std::snprintf(line, sizeof(line), "SWEEP seq=%u fn=%s addr=%08X\n",
                  start + i + 1u, h.fn ? h.fn : "(null)", h.addr);
    if (m > 0) { WatchEmit("%s", line); }
  }
  for (std::uint32_t i = 0; i < 8u; ++i) {
    const std::uint32_t v = g_sweep_by_fn[i].load(std::memory_order_relaxed);
    if (v == 0u) continue;
    m = std::snprintf(line, sizeof(line), "SWEEP-SLOT[%u] %u\n", i, v);
    if (m > 0) { WatchEmit("%s", line); }
  }

  // The NULL walk, on its own budget and its own ring.  Printed regardless of what the
  // heap window above did, because "the walk never fired" and "the walk fired and we
  // know which function" are the two answers that matter and they look alike otherwise.
  const std::uint32_t ln = g_sweep_low_hits.load(std::memory_order_relaxed);
  m = std::snprintf(line, sizeof(line), "SWEEP-LOW total=%u ring=%u\n", ln, kSweepLowRing);
  if (m > 0) { WatchEmit("%s", line); }
  const std::uint32_t lshown = ln < kSweepLowRing ? ln : kSweepLowRing;
  const std::uint32_t lstart = ln < kSweepLowRing ? 0u : (ln - kSweepLowRing);
  for (std::uint32_t i = 0; i < lshown; ++i) {
    const SweepHit& h = g_sweep_low_ring[(lstart + i) % kSweepLowRing];
    m = std::snprintf(line, sizeof(line), "SWEEP-LOW seq=%u fn=%s addr=%08X\n",
                  lstart + i + 1u, h.fn ? h.fn : "(null)", h.addr);
    if (m > 0) { WatchEmit("%s", line); }
  }
}

// The 16-byte-element release walk, sampled at its loop head.
//
// Installed into pinyon_shift_recomp.109.cpp at `loc_82F12728` by
// eden-test/_scratch/install-walk-probe.sh, with the original saved as
// recomp.109.cpp.probe-orig.  It is a DIAGNOSTIC, not a fix: remove it before any
// release build, or regeneration will not restore it anyway and the file will differ
// from what the codegen produces.
//
// Why: the walk is bounded only by `cmplw r27,r30` -- r30 is an element COUNT and
// there is no upper sanity bound and no mapped-page test.  A count one above the
// elements actually present reads exactly one element past, which is the shape of the
// measured overrun (host granted guest 0x30000000..0x30025FFF, 38 pages, all rc=0;
// first Eden fault at 0x30026000).
//
// This reports, per call: the count, begin, end, both owners, and -- the decisive
// number -- ELEMENTS=(end-begin)/16 computed by the HOST from the guest's own
// pointers.  If count == ELEMENTS+1 the guest's count is the bug.  If begin lands in
// 0x3002xxxx then the array is in the range the host never backed.
namespace {
std::atomic<std::uint32_t> g_walk_calls{0};
std::atomic<std::uint32_t> g_walk_off_by_one{0};
std::atomic<std::uint32_t> g_walk_in_gap{0};
std::atomic<std::uint32_t> g_walk_last_count{0};
std::atomic<std::uint32_t> g_walk_last_begin{0};
std::atomic<std::uint32_t> g_walk_last_end{0};
std::atomic<std::uint32_t> g_walk_last_elems{0};
}  // namespace

void fh1_walk_probe(std::uint32_t count, std::uint32_t begin, std::uint32_t end,
                    std::uint32_t owner_a, std::uint32_t owner_b, std::uint8_t* base) {
  (void)base;
  const std::uint32_t elems = (end > begin) ? ((end - begin) / 16u) : 0u;
  g_walk_calls.fetch_add(1, std::memory_order_relaxed);
  g_walk_last_count.store(count, std::memory_order_relaxed);
  g_walk_last_begin.store(begin, std::memory_order_relaxed);
  g_walk_last_end.store(end, std::memory_order_relaxed);
  g_walk_last_elems.store(elems, std::memory_order_relaxed);
  if (count == elems + 1u) {
    g_walk_off_by_one.fetch_add(1, std::memory_order_relaxed);
  }
  // The measured unbacked range, guest virtual 0x30026000..0x3006A000.
  if (begin >= 0x30000000u && begin < 0x30070000u) {
    g_walk_in_gap.fetch_add(1, std::memory_order_relaxed);
  }
  (void)owner_a;
  (void)owner_b;
}

void fh1_walk_report() {
  char line[256];
  const std::uint32_t calls = g_walk_calls.load(std::memory_order_relaxed);
  const std::uint32_t c = g_walk_last_count.load(std::memory_order_relaxed);
  const std::uint32_t b = g_walk_last_begin.load(std::memory_order_relaxed);
  const std::uint32_t e = g_walk_last_end.load(std::memory_order_relaxed);
  const std::uint32_t n = g_walk_last_elems.load(std::memory_order_relaxed);
  const std::uint32_t one = g_walk_off_by_one.load(std::memory_order_relaxed);
  const std::uint32_t gap = g_walk_in_gap.load(std::memory_order_relaxed);
  snprintf(line, sizeof(line),
           "WALK calls=%u last_count=%u last_begin=%08X last_end=%08X last_elems=%u "
           "count_minus_elems=%d off_by_one_calls=%u begin_in_gap_calls=%u %s\n",
           calls, c, b, e, n, (int)c - (int)n, one, gap,
           calls == 0 ? "  <== LOOP NEVER ENTERED: probe is not on the path" : "");
  WatchEmit("%s", line);
  if (calls != 0) {
    snprintf(line, sizeof(line),
             "  WALK last read addr = %08X   (begin + 16*count = %08X)\n",
             b + 16u * c, b + 16u * c);
    WatchEmit("%s", line);
  }
}

// sub_8240A848's three exits, read back from the host on the heartbeat.
//
// sub_8240A848 has ZERO direct call sites -- it is reachable only through indirect
// dispatch -- and a whole run measured just 12 indirect calls.  It is straight-line
// code with three exits, and these two values decide which one fired:
//
//   exit 2:  *(0x8330FDA4) >= 512
//            materialised in the guest by  lis r31,-31926 ; lwz r11,-604(r31)
//            (0x83310000 - 0x25C = 0x8330FDA4)
//
//   exit 3:  the 16-bit field at (0x83327978 + 8) is 0 for the index r8 that the
//            CALLER passed in.  r8 is live-in; this function never sets it.
//            Materialised by  lis r11,-31928 ; addi r11,r11,31096 ; addi r9,r11,8
//            then  lhzx r31,r8,r9.  When that value is 0 the whole 35x6
//            initialisation is SKIPPED rather than run.
//
// Both addresses live in the same data page as the job-queue family
// (0x83310000 base; the queue singleton is 0x83316590), which is why they are read
// together with JOB-QUEUE rather than separately.
//
// 0xFFFFFFFF is the "unmapped" sentinel and is used deliberately: exit 3 tests for 0,
// so a 0 that actually means "not mapped" would fake a positive.
void fh1_boot_gate_report(rex::memory::Memory* mem) {
  static const std::uint32_t kCounterAddr = 0x8330FDA4u;
  static const std::uint32_t kTableAddr = 0x83327978u;  // 16-bit fields start at +8
  static const std::uint32_t kSlots = 32u;
  if (!mem) {
    return;
  }
  char line[256];

  // --- exit 2's operand, read as the full 32-bit word the guest compares ---
  const std::uint8_t* cp = mem->TranslateVirtual(kCounterAddr);
  if (!cp) {
    WatchEmit("BOOTGATE counter@%08X = UNMAPPED  -> exit2 UNKNOWN (not 'no')\n", kCounterAddr);
  } else {
    const std::uint32_t v = rex::memory::load_and_swap<std::uint32_t>(cp);
    char l[192];
    snprintf(l, sizeof(l),
             "BOOTGATE counter@%08X = %08X  exit2_fires=%s  (exit 2 is: counter >= 512)\n",
             kCounterAddr, v, (v >= 512) ? "YES" : "no");
    WatchEmit("%s", l);
  }

  // --- exit 3's operand: the 16-bit table field, slot by slot ---
  std::uint32_t zeros = 0, unmapped = 0;
  for (std::uint32_t i = 0; i < kSlots; ++i) {
    const std::uint32_t addr = kTableAddr + 8u + i * 2u;
    const std::uint8_t* p = mem->TranslateVirtual(addr);
    std::uint32_t v = 0xFFFFFFFFu;  // unmapped sentinel, deliberately not 0
    if (p) {
      v = (static_cast<std::uint32_t>(p[0]) << 8) | p[1];
    } else {
      ++unmapped;
    }
    if (v == 0) {
      ++zeros;
    }
    if (i < 16) {
      char l[224];
      snprintf(l, sizeof(l), "  slot[%2u] @%08X = %08X%s\n", i, addr, v,
               v == 0 ? "   <== ZERO: exit 3 fires for this index"
                      : (v == 0xFFFFFFFFu ? "  <UNMAPPED>" : ""));
      WatchEmit("%s", l);
    }
  }
  char sum[224];
  snprintf(sum, sizeof(sum),
           "  BOOTGATE table slots=%u zero=%u unmapped=%u %s\n", kSlots, zeros, unmapped,
           (zeros == 0 && unmapped == 0) ? "no zero, all readable: exit 3 did NOT fire"
                                          : "see above");
  WatchEmit("%s", sum);
}

// The pointer the two hottest functions in the whole run dereference.
//
// Measured over the union of all 89 PC rings (not the last ring -- the ring is a
// rolling window of 1024 out of 574,275 entries, so "absent from the last ring"
// proves nothing about something that ran early):
//
//   sub_82A81080   16,252 entries   recomp.84.cpp:19399
//   sub_82A810A0   14,770 entries   recomp.76.cpp:20232
//
// Both are complete leaf functions sharing one prefix:
//
//   lis    r11,-31966              ; r11 = 0x83220000
//   addi   r11,r11,-10016          ; r11 = 0x8321D8E0
//   lwz    r11,200(r11)            ; r11 = *(u32*)0x8321D9A8   <-- this global
//   rlwinm r10,r3,1,0,30           ; r10 = r3 << 1
//   lhzx   r11,r10,r11             ; r11 = *(u16*)(table + r3*2)
//   andi.  r3,r11,259              ; test bit 0, 1 and 8
//
// So 0x8321D9A8 is not a table -- it is a global holding a POINTER to a table of
// 16-bit flag words.  Roughly 31,000 calls dereference it every run.  If the word
// there is 0 then every one of those calls is doing lhzx against guest address
// r3*2, i.e. the bottom of the virtual address space, and the three-bit test that
// decides the guest's branch returns whatever an unmapped read yields.
//
// This is exactly the shape already seen elsewhere tonight -- a dispatch index that
// never advances -- so the number is worth one build.  It is NOT assumed either way:
// an unmapped page prints UNMAPPED, which is a third state, and only a mapped page
// that reads 0 is reported as a real 0.
// A ring of guest strings handed over by the recompiled guest code.
//
// WHAT THIS IS FOR.  The single hottest thing the guest does is a case-insensitive
// hash-map lookup: over the union of all 89 PC rings, sub_82CFC530 (the string hash)
// is entered 883 times per 1024-entry window, and its per-byte helpers --
// sub_82A81080 (isalpha-class), sub_82A810A0 (isupper), sub_82A83318 (tolower) -- are
// entered 16,690 / 14,770 / 13,054 times.  The guest is looking something up and,
// by the shape of it, not finding it.
//
// The only way to learn WHAT it is looking up is to read the string, and the string
// is a guest address that only guest code holds.  So the recompiled function
// sub_82CFC530 in pinyon_shift_recomp.15.cpp -- the single TU that defines it -- calls
// this at entry with its first argument, which is exactly the pointer to the string
// being hashed.
//
// WHY A RING, NOT A PRINT.  The first version of the sweep probe called WatchEmit
// inline from the memory-access hook and it KILLED the run: ~230 synchronous SD-card
// writes per second, the guest died at t=32.7 s where the walk starts, while the
// identical build without the write ran the full 120 s.  An instrument that writes to
// disk inside the hot loop changes the measurement.  So: copy into memory here, flush
// from the heartbeat.  Worst case per call is a bounded 48-byte scan, and the scan
// stops at the first NUL, which is where a real string ends anyway.
//
// The ring keeps the LAST kRing entries, so what gets printed is the most recent
// window of lookups -- which is the one that shows whether the guest keeps asking for
// the same name, or walks a list.
static constexpr std::uint32_t kStrRing = 256;
static constexpr std::uint32_t kStrMax = 48;  // bytes captured per string
struct StrSlot {
  std::uint32_t addr;       // the POINTER the guest passed in r3 -- a real guest VA.
                            // Every page-state query below is about THIS value.
  std::uint32_t head_dword; // the first 4 bytes OF THE STRING at that pointer.  This is
                            // string CONTENT, not an address, and must never be fed to
                            // LookupHeap/QueryRegionInfo.  Kept as its own field because an
                            // earlier revision stored `*p` into `addr`, which made every
                            // "uncommitted address" reading a measurement of string bytes.
  std::uint32_t site;     // ctx.lr: the caller's return address == the call site
  std::uint32_t len;      // bytes actually copied (NUL-terminated within kStrMax)
  std::uint32_t writes;   // how many times this slot has been overwritten
  // Page state AT CALL TIME, not at flush time.  This distinction is the whole
  // measurement: `len` is scanned when the guest calls, and it is non-zero for many
  // slots, so the bytes EXISTED then; the flush-time probe then reports
  // state=0 / all-zero for the same addresses.  A guest that allocates, fills,
  // parses and frees would look exactly like that.  So "the guest is reading
  // uncommitted memory" and "the guest allocated it, used it, and released it
  // before the heartbeat" are indistinguishable unless the page is queried at the
  // moment of the call.  0xEE/0xDD here mean "could not be determined in the hook".
  std::uint8_t at_call_mapped;    // 0 = no pointer, 1 = mapped, 0xEE = mem unavailable
  std::uint8_t at_call_committed;
  std::uint8_t at_call_readable;
  std::uint8_t at_call_in_heap;
  // First bytes of the object AS THEY WERE WHEN THE GUEST CALLED, not at flush time.
  //
  // This is the measurement that ends the question, and it replaces walking another
  // level of the call chain.  Two readings are possible and they need opposite fixes:
  //   non-zero bytes  -> it is a real object and the page backing is wrong
  //                      (the memory manager is implicated);
  //   all zero        -> the POINTER is garbage, so whatever computed it is
  //                      implicated, and no amount of extra backing helps.
  // The flush-time dump already showed zeros, but flush time is after the guest may
  // have released or cleared the block, so it could not tell the two apart.  The
  // capture path can: these bytes are read inside the hook, at the call.
  std::uint8_t at_call_head[16];
  char text[kStrMax];
};
static StrSlot g_str_ring[kStrRing];
static std::atomic<std::uint32_t> g_str_written{0};
static std::atomic<std::uint32_t> g_str_calls{0};
static std::atomic<std::uint32_t> g_str_unmapped{0};

// Whole-run per-call-site tallies, kept SEPARATE from the ring on purpose.
//
// The ring is 256 slots and the live call site writes its address three times in a
// row, so the window fills with repeats of one site and says nothing about the
// other 63 call sites -- which is exactly the question.  These counters are not
// windowed, so they describe the whole run.
//
// Not atomic on purpose: a contended counter here would be its own measurement
// artefact, and the guest is single-writer on this path in practice.  A torn
// uint32 increment cannot produce a plausible site count, and the flush prints the
// array so a duplicate entry would be visible.
static constexpr std::uint32_t kSiteCap = 32;
static std::uint32_t g_site_addr[kSiteCap];
static std::uint32_t g_site_calls[kSiteCap];
static std::uint32_t g_site_n = 0;
static std::uint32_t g_site_overflow = 0;

static void tally_site(std::uint32_t site) {
  for (std::uint32_t i = 0; i < g_site_n; ++i) {
    if (g_site_addr[i] == site) {
      ++g_site_calls[i];
      return;
    }
  }
  if (g_site_n < kSiteCap) {
    g_site_addr[g_site_n] = site;
    g_site_calls[g_site_n] = 1;
    ++g_site_n;
  } else {
    ++g_site_overflow;
  }
}

// Second and third level of the same chain, tallied separately.
//
// Why a level counter and not more static search: the chain so far is
//   sub_82CFC530 <- (site 0x82C06AF8, inside sub_82C06AD8)
// and sub_82C06AD8 is reached from sub_824E2E48, which has 209 static call sites.
// Two groups were eliminated by the SHAPE of the addresses they would produce
// (one group passes XEX literals, the other returns table+nibble*28+256, which must
// cluster), and neither matches the scattered addresses the probe actually sees.
// So the live path is not among the direct `bl` sites a static search can enumerate.
// Counting the caller's return address at each level is the only way up.
//
// One table per level, so one flush prints all of them.  Level N names the caller of
// hop N.  tag 0 = sub_82C06AD8, tag 1 = sub_824E2E48, tag 2 = sub_82CFC5E0.
//
// Three things are tracked per level, and the third exists because of a mistake this
// same file used to make:
//   calls[lv][i]  -- calls through site i
//   n[lv]         -- distinct sites recorded (may be < the real number)
//   total[lv]     -- EVERY call, including the ones whose site did not fit
// A run printed "32 distinct call sites" with every visible site at 2 calls while 344
// calls sat in sites the cap had hidden, and the missing volume was invisible.  total
// makes that arithmetic impossible to miss: compare it against the sum of the printed
// counts and the gap IS the overflow.
static constexpr std::uint32_t kLevels = 3;
static constexpr std::uint32_t kLevelCap = 256;
static std::uint32_t g_lvl_addr[kLevels][kLevelCap];
static std::uint32_t g_lvl_calls[kLevels][kLevelCap];
static std::uint32_t g_lvl_n[kLevels] = {0, 0, 0};
static std::uint32_t g_lvl_total[kLevels] = {0, 0, 0};
static std::uint32_t g_lvl_overflow[kLevels] = {0, 0, 0};

void fh1_call_probe(std::uint32_t level, std::uint32_t site) {
  if (level >= kLevels) {
    return;
  }
  ++g_lvl_total[level];
  for (std::uint32_t i = 0; i < g_lvl_n[level]; ++i) {
    if (g_lvl_addr[level][i] == site) {
      ++g_lvl_calls[level][i];
      return;
    }
  }
  if (g_lvl_n[level] < kLevelCap) {
    g_lvl_addr[level][g_lvl_n[level]] = site;
    g_lvl_calls[level][g_lvl_n[level]] = 1;
    ++g_lvl_n[level];
  } else {
    ++g_lvl_overflow[level];
  }
}

// Defined in this TU; called from the recompiled guest function in
// pinyon_shift_recomp.15.cpp.  Deliberately NOT declared in pinyon_shift_pch.h: the
// stale check compares only .o against .cpp, so a header edit would not rebuild the
// other 232 TUs -- which is harmless here (none of them call it) but makes the
// change look like it did more than it did.  One file touched, one TU rebuilt.
// Set once by the heartbeat, which is where the codebase already reaches the
// Memory object (runtime.kernel_state()->memory()).  The recompiled guest has no
// Memory* and carrying one down the call chain would touch the hot path for no
// benefit, so the hook reads this instead.
//
// It can be null for the handful of calls that happen before the first heartbeat.
// That is reported as 0xEE ("could not be determined") rather than folded into either
// bucket, so an early call cannot be counted as "not committed".
// NOT static: pinyon_shift_recomp.15.cpp reads this from the guest side.  A
// wrapper function was tried first and the link failed on it -- a single-TU syntax
// check cannot see that class of mistake, only the link can.
rex::memory::Memory* g_str_mem = nullptr;

void fh1_str_probe(const std::uint32_t* p, std::uint32_t max_len, std::uint32_t site,
                   rex::memory::Memory* mem) {
  g_str_calls.fetch_add(1u, std::memory_order_relaxed);
  tally_site(site);
  if (!p) {
    g_str_unmapped.fetch_add(1u, std::memory_order_relaxed);
    return;
  }
  const auto* sp = reinterpret_cast<const std::uint8_t*>(p);
  const std::uint32_t w = g_str_written.fetch_add(1u, std::memory_order_relaxed);
  StrSlot& s = g_str_ring[w % kStrRing];
  std::uint32_t n = 0;
  const std::uint32_t cap = max_len < kStrMax ? max_len : kStrMax;
  while (n < cap && sp[n] != 0) {
    ++n;
  }
  // The pointer, not its pointee.  p is ctx.r3 from the guest (a real guest VA pointing
  // at a NUL-terminated string); `*p` is the first four bytes OF that string.  Storing
  // `*p` here made every downstream LookupHeap/QueryRegionInfo call ask about a number
  // that was never an address, and the whole "the guest hands the parser an uncommitted
  // address" finding was that mistake read back as data.
  // p arrives as `reinterpret_cast<const std::uint32_t*>(ctx.r3.u32)`, so its numeric
  // value IS the guest VA -- but on aarch64 a pointer is 64-bit, and casting one straight
  // to uint32_t is a precision error, not a truncation.  Go through uintptr_t.
  s.addr = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p));
  s.head_dword = *p;
  s.site = site;
  s.len = n;
  // Read the head of the object HERE, at the call.  The guest has just dereferenced
  // this address, so a read cannot fault in a way the guest itself would not have
  // taken; and this is the only moment at which the question "real object or garbage
  // pointer" has an answer that a later dump cannot.
  for (std::uint32_t i = 0; i < 16; ++i) {
    s.at_call_head[i] = sp[i];
  }

  // Page state AT CALL TIME.  This is the distinction the whole measurement turns
  // on.  `len` above is scanned when the guest calls, and it is non-zero for many
  // slots -- so the bytes EXISTED at that moment.  A flush-time probe then reports
  // state=0 and all-zero for the same addresses, which is exactly what a guest that
  // allocates, fills, parses and frees before the next heartbeat would look like.
  // "Reading uncommitted memory" and "allocated, used, released" are therefore
  // indistinguishable unless the page is queried at the moment of the call.
  // Two page-table lookups per call, ~7/second over a 120 s run.
  // All four of these ask about the POINTER.  They previously asked about `*p`, i.e. the
  // string's own first four bytes, so "mapped / in-heap / committed / readable" in this
  // whole block described a number that was never an address.  A string whose first dword
  // happened to look like a VA is exactly the kind of value that is neither mapped nor
  // committed, which is how a field error came out as a memory-manager finding.
  if (mem) {
    s.at_call_in_heap = 0;
    s.at_call_committed = 0;
    s.at_call_readable = 0;
    s.at_call_mapped = mem->TranslateVirtual(s.addr) ? 1u : 0u;
    if (auto* heap = mem->LookupHeap(s.addr)) {
      s.at_call_in_heap =
          (s.addr >= heap->heap_base() && (s.addr - heap->heap_base()) < heap->heap_size()) ? 1u : 0u;
      if (s.at_call_in_heap) {
        rex::memory::HeapAllocationInfo info = {};
        if (heap->QueryRegionInfo(s.addr, &info)) {
          s.at_call_committed =
              (info.state & rex::memory::kMemoryAllocationCommit) != 0 ? 1u : 0u;
          s.at_call_readable = (info.protect & rex::memory::kMemoryProtectRead) != 0 ? 1u : 0u;
        }
      }
    }
  } else {
    s.at_call_mapped = 0xEEu;
    s.at_call_in_heap = 0xEEu;
    s.at_call_committed = 0xEEu;
    s.at_call_readable = 0xEEu;
  }
  s.writes += 1u;
  for (std::uint32_t i = 0; i < n; ++i) {
    s.text[i] = (sp[i] >= 0x20 && sp[i] < 0x7F) ? static_cast<char>(sp[i]) : '.';
  }
  for (std::uint32_t i = n; i < kStrMax; ++i) {
    s.text[i] = 0;
  }
}

// Flushed from the heartbeat, so this is where the page-state question gets asked.
// The capture path above deliberately does NOT: LookupHeap + QueryRegionInfo per
// call would be real work in a function entered 883 times per window, and this
// target does not fault on an unmapped read -- exception_handler_switch.cpp has an
// empty implementation, so a bad read is DROPPED and the guest is handed whatever the
// heap holds. That is the whole reason "is this address mapped" is the question and
// not a detail: an unmapped physical read cannot announce itself, it just poisons
// the value.
static void fh1_str_report(rex::memory::Memory* mem) {
  const std::uint32_t calls = g_str_calls.load(std::memory_order_relaxed);
  const std::uint32_t unmapped = g_str_unmapped.load(std::memory_order_relaxed);
  const std::uint32_t w = g_str_written.load(std::memory_order_relaxed);
  char line[256];
  if (calls == 0) {
    WatchEmit("STRPROBE calls=0  <== HOOK NEVER CALLED: the guest-side edit did not ship\n");
    return;
  }
  WatchEmit("STRPROBE calls=%u null=%u ring_writes=%u  (showing the last %u of %u)\n", calls,
            unmapped, w, (w < kStrRing ? w : kStrRing), w);
  const std::uint32_t n = w < kStrRing ? w : kStrRing;
  const std::uint32_t base = w - n;
  std::uint32_t unmapped_pages = 0;
  std::uint32_t uncommitted = 0;
  for (std::uint32_t i = 0; i < n; ++i) {
    const StrSlot& s = g_str_ring[(base + i) % kStrRing];
    const auto* p = mem ? mem->TranslateVirtual(s.addr) : nullptr;

    // Commit/protect are the difference between "reads 0" and "no information".
    // Without them a zero from an uncommitted page would fake a result, which is
    // the same trap the job-queue dump documents.
    bool in_heap = false, committed = false, readable = false;
    std::uint32_t state = 0, protect = 0, region = 0, region_size = 0;
    if (mem) {
      if (auto* heap = mem->LookupHeap(s.addr)) {
        in_heap = s.addr >= heap->heap_base() &&
                  (s.addr - heap->heap_base()) < heap->heap_size();
        if (in_heap) {
          rex::memory::HeapAllocationInfo info = {};
          if (heap->QueryRegionInfo(s.addr, &info)) {
            state = info.state;
            protect = info.protect;
            region = info.base_address;
            region_size = info.region_size;
            committed = (info.state & rex::memory::kMemoryAllocationCommit) != 0;
            readable = (info.protect & rex::memory::kMemoryProtectRead) != 0;
          }
        }
      }
    }
    if (!p) {
      ++unmapped_pages;
    } else if (!committed || !readable) {
      ++uncommitted;
    }

      // First 8 bytes in hex, read AT CALL TIME inside the hook.  The previous
      // version re-read them at flush time, which cannot answer the question that
      // matters: a guest that allocates, fills, uses and releases looks identical
      // to one that dereferenced garbage.  at_call_head is captured while the guest
      // is using the object, so those two cases separate.
      bool all_zero = true;
      for (std::uint32_t j = 0; j < 16; ++j) {
        if (s.at_call_head[j] != 0) { all_zero = false; break; }
      }
      // "ptr=" is the guest VA and is the value every page query below is about.
      // "d0=" is just the first four bytes of the string at that pointer.  They are
      // labelled separately so the two can never be read as one field again.
      char head[64];
      int k = snprintf(head, sizeof(head), "ptr=%08X d0=%08X", s.addr, s.head_dword);
      if (k < 0) k = 0;
      for (std::uint32_t j = 0; j < 8; ++j) {
        if (k > 0 && k < (int)sizeof(head) - 4) {
          k += snprintf(head + k, sizeof(head) - k, " %02X", s.at_call_head[j]);
        }
      }
      int m = snprintf(line, sizeof(line),
                       "  STR[%u] %s len=%u x%u site=%08X  %s%s%s%s state=%08X protect=%08X "
                       "region=%08X+%08X%s\n",
                       i, head, s.len, s.writes, s.site,
                       in_heap ? "IN-HEAP" : "NOT-IN-HEAP",
                       committed ? " committed" : " UNCOMMITTED",
                       readable ? " readable" : " NOT-READABLE",
                       (p ? "" : "  <== TranslateVirtual returned null"), state, protect,
                       region, region_size,
                       all_zero ? "  <== ALL ZERO AT CALL TIME: the pointer is garbage,"
                                     " not the backing" : "");
    if (m > 0) WatchEmit("%s", line);
  }

  // Group by call site.  This is the part that matters: until now the 30 distinct
  // addresses were a list of mysteries, because recovering which of the 64 call
  // sites produced each one needed a register walk that failed its own control
  // twice.  ctx.lr is the caller's own return address, so this grouping needs no
  // inference at all -- and a site with a compile-time constant should show ONE
  // address every time, which is the check that separates "a constant" from
  // "something the guest computed".
  {
    struct SiteAgg {
      std::uint32_t site;
      std::uint32_t rows;
      std::uint32_t addrs[8];
      std::uint32_t naddrs;
      bool overflow;
    };
    static SiteAgg agg[16];
    std::uint32_t nsite = 0;
    for (std::uint32_t i = 0; i < n; ++i) {
      const StrSlot& s = g_str_ring[(base + i) % kStrRing];
      std::uint32_t k = 0;
      for (; k < nsite; ++k) {
        if (agg[k].site == s.site) break;
      }
      if (k == nsite) {
        if (nsite >= 16) continue;  // more than 16 sites in one window; say so below
        agg[k].site = s.site;
        agg[k].rows = 0;
        agg[k].naddrs = 0;
        agg[k].overflow = false;
        ++nsite;
      }
      agg[k].rows += 1;
      std::uint32_t a = 0;
      for (; a < agg[k].naddrs; ++a) {
        if (agg[k].addrs[a] == s.addr) break;
      }
      if (a == agg[k].naddrs) {
        if (agg[k].naddrs < 8) {
          agg[k].addrs[agg[k].naddrs++] = s.addr;
        } else {
          agg[k].overflow = true;
        }
      }
    }
    WatchEmit("STRPROBE call sites: %u distinct in this window (cap 16)\n", nsite);
    char line2[256];
    for (std::uint32_t k = 0; k < nsite; ++k) {
      int m = snprintf(line2, sizeof(line2),
                       "  SITE %08X rows=%-4u distinct-addr=%u%s:", agg[k].site,
                       agg[k].rows, agg[k].naddrs, agg[k].overflow ? " (truncated)" : "");
      for (std::uint32_t a = 0; a < agg[k].naddrs && m > 0 && m < 220; ++a) {
        m += snprintf(line2 + m, sizeof(line2) - m, " %08X", agg[k].addrs[a]);
      }
      WatchEmit("%s\n", line2);
    }
    if (nsite == 0) {
      WatchEmit("  <== no rows in the window; the ring wrapped past this report\n");
    }
  }
  WatchEmit("STRPROBE page state: %u of %u addresses UNMAPPED, %u mapped but "
            "uncommitted/unreadable\n",
            unmapped_pages, n, uncommitted);
  if (unmapped_pages) {
    WatchEmit("  <== those reads were silently dropped by the host: an unmapped\n"
              "      access on this target does not fault, it returns heap bytes.\n");
  }
  // Backed vs not, split on the page state AT CALL TIME -- captured in the hook, not
  // re-queried here.  The previous revision split on the flush-time state and printed
  // "committed+readable=0", which reads as "the guest is reading uncommitted memory".
  // But `len` is scanned at call time and is non-zero for many slots, so the bytes
  // existed then; a guest that allocates, fills, parses and frees before the next
  // heartbeat looks identical.  The two splits are both printed so they can be
  // compared rather than one being taken on faith.
  {
    std::uint32_t call_committed = 0, call_uncommitted = 0, call_unknown = 0;
    std::uint32_t flush_committed = 0, flush_uncommitted = 0;
    for (std::uint32_t i = 0; i < n; ++i) {
      const StrSlot& s = g_str_ring[(base + i) % kStrRing];
      if (s.at_call_committed == 0xEEu) {
        ++call_unknown;
      } else if (s.at_call_committed && s.at_call_readable) {
        ++call_committed;
      } else {
        ++call_uncommitted;
      }
      // flush-time, recomputed for comparison
      bool ok = false;
      const std::uint32_t a = s.addr;
      if (mem) {
        if (auto* heap = mem->LookupHeap(a)) {
          if (a >= heap->heap_base() && (a - heap->heap_base()) < heap->heap_size()) {
            rex::memory::HeapAllocationInfo info = {};
            if (heap->QueryRegionInfo(a, &info)) {
              ok = (info.state & rex::memory::kMemoryAllocationCommit) != 0 &&
                   (info.protect & rex::memory::kMemoryProtectRead) != 0;
            }
          }
        }
      }
      if (ok) {
        ++flush_committed;
      } else {
        ++flush_uncommitted;
      }
    }
    WatchEmit("STRPROBE AT-CALL split : committed+readable=%u  not-committed=%u  "
              "unknown=%u   (of %u rows)\n",
              call_committed, call_uncommitted, call_unknown, n);
    WatchEmit("STRPROBE FLUSH-TIME   : committed+readable=%u  not-committed=%u   "
              "(of %u rows)\n",
              flush_committed, flush_uncommitted, n);
    if (call_committed > 0 && flush_committed == 0) {
      WatchEmit("  <== the blocks WERE committed when the guest used them and are NOT\n"
              "      committed by the time the heartbeat runs: the guest allocates,\n"
              "      fills, parses and releases.  Reading these as 'uncommitted memory'\n"
              "      was wrong, and 'back more of it' would be the wrong fix.\n");
    }
  }

  // Whole-run per-site tallies, not windowed.
  WatchEmit("STRPROBE call sites, whole run: %u distinct%s (cap %u)\n", g_site_n,
            g_site_overflow ? " (list may be truncated)" : "", kSiteCap);
  for (std::uint32_t k = 0; k < g_site_n; ++k) {
    WatchEmit("  SITE %08X calls=%u\n", g_site_addr[k], g_site_calls[k]);
  }

  // Levels 2 and 3 of the chain.  These name the CALLER of each hop, so a single
  // flush walks the whole path and the next hop's address is a guest code address
  // that can be read directly out of the recomp tree.
  static const char* kLevelName[kLevels] = {
      "sub_82C06AD8  (hop 2: caller of sub_82CFC530)",
      "sub_824E2E48  (hop 3: caller of sub_82C06AD8)",
      "sub_82CFC5E0  (hop 4: caller of sub_82C06AD8 via the live site 0x82CFC614)",
  };
  for (std::uint32_t lv = 0; lv < kLevels; ++lv) {
    std::uint32_t shown = 0;
    for (std::uint32_t k = 0; k < g_lvl_n[lv]; ++k) {
      shown += g_lvl_calls[lv][k];
    }
    WatchEmit("CHAIN %s: total_calls=%u  distinct_sites_shown=%u%s  shown_calls=%u%s\n",
              kLevelName[lv], g_lvl_total[lv], g_lvl_n[lv],
              g_lvl_overflow[lv] ? " (CAPPED, more sites exist)" : "", shown,
              (g_lvl_total[lv] > shown) ? "  <<< GAP = calls at sites not shown"
                                         : "");
    for (std::uint32_t k = 0; k < g_lvl_n[lv]; ++k) {
      WatchEmit("  SITE %08X calls=%u\n", g_lvl_addr[lv][k], g_lvl_calls[lv][k]);
    }
    if (g_lvl_total[lv] == 0) {
      WatchEmit("  <== this hook was NEVER REACHED. That is a statement about the hook,\n"
                "      not about the guest: check that the guest-side edit for this\n"
                "      level is in the binary before drawing any conclusion from the\n"
                "      absence.  The build's content gate checks for a STRING, not for\n"
                "      this specific hook being present.\n");
    }
  }
}

void fh1_hot_global_report(rex::memory::Memory* mem) {
  static const std::uint32_t kGlobalAddr = 0x8321D9A8u;
  static const std::uint32_t kTableWords = 64u;  // how many entries to show
  // A table that is uniformly 0x0020 answers a different question than one that is
  // 0x0020 for its first eight words: the first is a constant fill, the second is
  // a table that happens to start that way.  So the dump is a two-part report --
  // a value histogram over the whole window, then the first few words verbatim.
  static const std::uint32_t kHistScan = 4096u;  // words scanned for the histogram
  if (!mem) {
    return;
  }
  char line[256];

  const std::uint8_t* gp = mem->TranslateVirtual(kGlobalAddr);
  if (!gp) {
    WatchEmit("HOTGLOBAL *(%08X) = UNMAPPED  -> the deref target is UNKNOWN, not '0'\n",
              kGlobalAddr);
    return;
  }
  const std::uint32_t table =
      rex::memory::load_and_swap<std::uint32_t>(gp);
  WatchEmit("HOTGLOBAL *(%08X) = %08X  %s\n", kGlobalAddr, table,
            table == 0 ? "   <== NULL: every lhzx lands on guest address r3*2"
                       : "");

  // A non-null pointer still has to be a readable page before any of its words can
  // be quoted as data.  Three states again: null / unmapped / readable.
  const std::uint8_t* tp = table ? mem->TranslateVirtual(table) : nullptr;
  if (table == 0) {
    WatchEmit("  (no table to read: the global itself is zero)\n");
    return;
  }
  if (!tp) {
    WatchEmit("  table@%08X = UNMAPPED  -> the pointer is set but the page is not readable\n",
              table);
    return;
  }
  // Histogram over a bounded window.  Mappedness is checked once per 64-word block
  // rather than per word: 4096 individual TranslateVirtual calls per heartbeat is
  // needless work on a probe, and the count has to be reported so a truncated scan
  // can never be read as "the table is uniform".
  std::uint16_t distinct[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  std::uint32_t ndistinct = 0;
  std::uint32_t scanned = 0;
  std::uint32_t overflow = 0;  // more than 8 distinct values seen
  for (std::uint32_t base = 0; base < kHistScan; base += 64u) {
    if (!mem->TranslateVirtual(table + base * 2u)) {
      break;  // the window ran off the mapped page; scanned < kHistScan says so
    }
    for (std::uint32_t j = base; j < base + 64u && j < kHistScan; ++j) {
      const std::uint16_t w = rex::memory::load_and_swap<std::uint16_t>(tp + j * 2u);
      ++scanned;
      std::uint32_t k = 0;
      for (; k < ndistinct; ++k) {
        if (distinct[k] == w) break;
      }
      if (k == ndistinct) {
        if (ndistinct < 8u) {
          distinct[ndistinct++] = w;
        } else {
          ++overflow;
        }
      }
    }
  }
  snprintf(line, sizeof(line),
           "  table scan: %u words of %u requested, %u distinct value(s)%s\n",
           scanned, kHistScan, ndistinct, overflow ? " (more than 8, list truncated)" : "");
  WatchEmit("%s", line);
  for (std::uint32_t k = 0; k < ndistinct; ++k) {
    snprintf(line, sizeof(line), "    distinct value: %04X   &0x103 = %04X  &0x1 = %u\n",
             distinct[k], distinct[k] & 0x103u, distinct[k] & 0x1u);
    WatchEmit("%s", line);
  }
  if (scanned == 0) {
    WatchEmit("  NOTHING SCANNED: the table pointer is set but no word of it reads\n");
    return;
  }
  if (ndistinct == 1 && overflow == 0 && scanned == kHistScan) {
    snprintf(line, sizeof(line),
             "  <== UNIFORM: all %u words are %04X -- a constant fill, not a table that\n"
             "      happens to start this way. The bit tests the two hottest functions\n"
             "      perform can therefore never succeed on these words.\n",
             scanned, distinct[0]);
    WatchEmit("%s", line);
  }
  for (std::uint32_t i = 0; i < kTableWords && i < scanned; ++i) {
    const std::uint16_t w = rex::memory::load_and_swap<std::uint16_t>(tp + i * 2u);
    snprintf(line, sizeof(line),
             "  table[%u] @%08X = %04X   &0x103 = %04X  &0x1 = %u\n", i, table + i * 2u, w,
             w & 0x103u, w & 0x1u);
    WatchEmit("%s", line);
  }
}

// ---- fnw57: THE SPIN FLAG, read directly instead of inferred -----------------
// sub_824843E8 loc_824865B8 (pinyon_shift_recomp.72.cpp:7299..7330) is a bare
// flag poll with no counter, no CTR and no backoff:
//
//   loc_824865B8:  lwz r3,608(r27); lwz r11,0(r3); lwz r11,44(r11); mtctr; bctrl
//                  li r3,1 ; bl sub_82A6D810
//   loc_824865DC:  stb r24,-2043(r31)   -> guest 0x8321F805   (r31 = lis -31966)
//                  lbz r11,-2044(r30)   -> guest 0x8321F804   <-- THE SPIN FLAG
//                  cmplwi r11,0 ; beq 0x824865B8
//
// Nothing in that body clears the flag. The only stores to it in the whole
// generated tree are two lines in sub_824A2D88 (recomp.103.cpp:1850/1857), which
// has ZERO `bl` call sites and is therefore reachable only through an indirect
// dispatch. If that dispatch never resolves to it, the flag keeps whatever value
// the XEX image gave it and the thread spins in pure user space with no syscall.
//
// Why read the byte instead of trusting the counter chain: "everything after
// sub_8255AE10 is 0" is consistent with BOTH "never got there" and "parked in the
// spin". Only the flag's value separates them, and only if the read itself
// distinguishes unmapped from zero -- which is why UNMAPPED is a third state here
// and never folded into "0".
void fh1_spinflag_report(rex::memory::Memory* mem) {
  static const std::uint32_t kFlag = 0x8321F804u;
  if (!mem) {
    return;
  }
  const std::uint8_t* p = mem->TranslateVirtual(kFlag);
  if (!p) {
    WatchEmit("SPINFLAG %08X = UNMAPPED  -> unknown, NOT zero: the spin bound is\n"
              "          unreadable, so this says nothing about the loop's state\n",
              kFlag);
    return;
  }
  const unsigned v = *p;
  // Positive control, and the reason this is not a one-liner: the neighbour
  // window is dumped verbatim every beat. A report that can only ever print one
  // number is a report whose single number can be wrong in a way nobody notices.
  // Assembled into ONE buffer and shipped in one emit -- 16 separate emits per
  // beat would be 16 synchronous SD writes a second for a cosmetic extra.
  char win[160];
  int n = snprintf(win, sizeof(win), "SPINFLAG win %08X:", kFlag & ~0xFull);
  for (unsigned i = 0; n > 0 && n < static_cast<int>(sizeof(win)) && i < 16u; ++i) {
    n += snprintf(win + n, sizeof(win) - static_cast<std::size_t>(n), " %02X",
                  (unsigned)p[i]);
  }
  if (n < 0 || n >= static_cast<int>(sizeof(win))) {
    WatchEmit("*** SPINFLAG WINDOW TRUNCATED (need %d B, buf %d B) ***\n", n,
              static_cast<int>(sizeof(win)));
  } else {
    n += snprintf(win + n, sizeof(win) - static_cast<std::size_t>(n), "\n");
    if (n < 0 || n >= static_cast<int>(sizeof(win))) {
      WatchEmit("*** SPINFLAG WINDOW TRUNCATED ON NEWLINE ***\n");
    } else {
      WatchEmit("%s", win);
    }
  }
  WatchEmit("SPINFLAG %08X = %u (%s)\n", kFlag, v,
            v == 0 ? "ZERO -> loc_824865B8 does NOT return: its test is "
                     "`beq 0x824865B8`, i.e. it branches BACK while the byte is 0. "
                     "An unterminated poll here spins forever in user space."
                   : "NON-ZERO -> the same `beq` is not taken, so the poll exits and "
                     "falls through to loc_824865F4");
  WatchEmit("SPINFLAG %08X = %u (adjacent byte, written by the same block)\n",
            kFlag + 1u, (unsigned)p[1]);

  // ---- the deadlocked handle slot, every beat, with the change flagged --------
  //
  // The whole root cause is ONE WORD changing value while the main thread is
  // already blocked on the old one. So the report has to show WHEN it changed, not
  // just what it is now: kLastSlot is a per-process running comparison, and the
  // report prints a marker only on a transition, which makes the overwrite
  // visible in the log at the beat it happened instead of requiring two runs
  // compared by hand.
  //
  // 0x832E6404 is the slot sub_8255AE80 passes to sub_823E91C0 (the wait) and
  // sub_8255AE10 passes to sub_82C00E50 (the release). 0x30024024 is the only
  // other place the orphaned handle F80003C4 was ever found, so both are printed:
  // "the slot says X" alone cannot distinguish "the slot holds the right handle"
  // from "the right handle still exists somewhere".
  static const std::uint32_t kSlot = 0x832E6404u;
  static const std::uint32_t kOrphan = 0x30024024u;
  static std::uint32_t last_slot = 0xFFFFFFFFu;  // 0 is a legal value, so init to an
  static bool last_seen = false;                  // impossible one and use a flag
  if (const auto* sp = mem->TranslateVirtual(kSlot)) {
    const std::uint32_t cur = rex::memory::load_and_swap<std::uint32_t>(sp);
    const bool changed = last_seen && cur != last_slot;
    std::uint32_t orphan = 0xFFFFFFFFu;
    const bool orphan_ok = [&] {
      if (const auto* op = mem->TranslateVirtual(kOrphan)) {
        orphan = rex::memory::load_and_swap<std::uint32_t>(op);
        return true;
      }
      return false;
    }();
    WatchEmit("SLOT %08X = %08X%s%s   orphan-copy %08X = %s%08X\n", kSlot, cur,
              changed ? "   <== CHANGED THIS BEAT" : "", changed ? "" : "        ",
              kOrphan, orphan_ok ? "" : "UNMAPPED ", orphan_ok ? orphan : 0u);
    last_slot = cur;
    last_seen = true;
  }
}

// beat / elapsed_ms are the parameters of fh1_watch_report(), NOT of this function:
// the FN-WATCH block lives in fh1_watch_report, and an earlier version of this edit
// put the parameters here, which compiled into "beat was not declared in this scope"
// inside the wrong function. Measured from sd_tick0() (armGetSystemTick, ns), NOT
// from frames/30: the frame count is a nominal 30 Hz estimate and drifts, so using it
// as the clock would put a fabricated axis on the one report meant to carry the real
// one.
void fh1_pc_report() {
  const std::uint32_t e = g_pc_entries.load(std::memory_order_relaxed);
  const std::uint32_t s = g_pc_samples.load(std::memory_order_relaxed);
  const std::uint32_t w = g_pc_written.load(std::memory_order_relaxed);
  // e == 0 means the hook never ran.  That is a different statement from "the guest
  // entered no functions", and it must be distinguishable at a glance.
  char line[256];
  int n = snprintf(line, sizeof(line),
                   "PC-SAMPLE entries=%u samples=%u stride=%u ring=%u %s\n", e, s,
                   kPcSampleStride, kPcRing,
                   e == 0 ? "  <== HOOK NEVER RAN: this is a probe fault, not a guest result"
                          : "");
  WatchEmit("%s", line);
  const std::uint32_t lo = w > kPcRing ? w - kPcRing : 0;
  for (std::uint32_t i = lo; i < w; ++i) {
    const std::uint32_t k = i % kPcRing;
    if (!g_ring_fn[k]) {
      continue;
    }
    n = snprintf(line, sizeof(line), "  i=%-4u fn=%s base=%08X\n", i - lo,
                 g_ring_fn[k] ? g_ring_fn[k] : "(null)", g_ring_base[k]);
    WatchEmit("%s", line);
  }
}

// Every field is printed on EVERY pass, and the counts are cumulative, so the last
// block in the log is the terminal state even if the run is killed mid-write.  A zero
// for a watched target is a real answer here -- unlike a memory read of an uncommitted
// page, this counter can only be zero if the increment never executed.
// The FN-WATCH header used to carry NO time axis at all, which is why 2026-10-17 had
// to compare two runs (fnw55 and fnw56, identical code, identical ~44 s lifetime)
// purely on counter magnitude, and could not tell "the guest stalled" from "the guest
// never got that far this time".  A count without a beat number is not a measurement
// of progress; it is a tally of one attempt.  The heartbeat owns both values.
void fh1_watch_report(std::uint32_t beat, std::uint64_t elapsed_ms) {
  const int n = fh1_watch::kTargetCount;
  const std::uint32_t all = fh1_watch::g_all_indirect.load(std::memory_order_relaxed);
  std::uint32_t watched = 0;
  // One emit per row, same reason as FN-WATCH below: accumulating into a single
  // 1 KB buffer truncated this block once already. `off` tracking is not the
  // problem -- snprintf RETURNING the would-be length is; that makes `off` run
  // past the end and the `if (off < sizeof(line))` guard then SKIPS the total
  // line while the rows above it are already silently cut.
  {
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "CALL-CENSUS all_indirect=%u  targets=%d\n", all, n);
    WatchEmit("%s", hdr);
  }
  for (int i = 0; i < n; ++i) {
    const std::uint32_t h = fh1_watch::g_hits[i].load(std::memory_order_relaxed);
    watched += h;
    char row[512];
    const int rn = snprintf(row, sizeof(row), "  %08X  hits=%-8u  %s\n",
                            fh1_watch::kTargets[i].address, h, fh1_watch::kTargets[i].name);
    if (rn < 0 || rn >= static_cast<int>(sizeof(row))) {
      char bad[128];
      snprintf(bad, sizeof(bad), "  *** CALL-CENSUS ROW %d NEEDS %d B, BUF IS %d B ***\n",
               i, rn, static_cast<int>(sizeof(row)));
      WatchEmit("%s", bad);
      continue;
    }
    WatchEmit("%s", row);
  }
  {
    char tot[96];
    snprintf(tot, sizeof(tot), "  watched_total=%u  rows=%d\n", watched, n);
    WatchEmit("%s", tot);
  }

  // Cumulative per-name entry counts. This is the block that can actually answer
  // "did function X run", because it counts every entry and never forgets --
  // unlike the rolling PC ring above (1.39% measured coverage on this run) and
  // unlike fh1_watch::Count(), which only sees indirect dispatches and only the
  // first registered entry of each function.
  //
  // A zero here is a REAL zero: the increment sits on the path DEFINE_REX_FUNC's
  // forwarder takes for direct calls, indirect calls and interior entries alike,
  // and it is unconditional. Contrast every hits=0 quoted before 2026-10-07,
  // all of which came from a windowed or entry-0-only instrument.
  //
  // ONE EMIT PER LINE. The first version accumulated 14 rows into one char fw[1024]
  // and shipped it in a single emit; the rows run to ~1.6 KB, so it was cut off
  // mid-row at "sub_82465EC0 entri" and the next block started -- which looks
  // exactly like a complete report. That is the same "the report looks complete
  // but is not" failure the OOR block below is written to avoid, committed one
  // section after it was documented. Each row is now its own emit, so no row can
  // truncate any other, and a row is only printed if snprintf says it fit.
  {
    // Same discipline as the rows below: a silently truncated header would eat the
    // time axis this was added to carry, which is worse than no header at all.
    char hdr[192];
    const int hn = snprintf(hdr, sizeof(hdr),
                            "FN-WATCH cumulative entries beat=%u t=%llu.%03llu s (never "
                            "forgets, all entry paths):\n",
                            beat, static_cast<unsigned long long>(elapsed_ms / 1000ull),
                            static_cast<unsigned long long>(elapsed_ms % 1000ull));
    if (hn < 0 || hn >= static_cast<int>(sizeof(hdr))) {
      WatchEmit("*** FN-WATCH HEADER TRUNCATED (need %d B, buf %d B) -- TIME AXIS LOST ***\n",
                hn, static_cast<int>(sizeof(hdr)));
    } else {
      WatchEmit("%s", hdr);
    }
  }
  {
    std::uint32_t any = 0;
    for (int i = 0; i < kFnWatchCount; ++i) {
      const std::uint32_t h = g_fn_watch_hits[i].load(std::memory_order_relaxed);
      any += h;
      char row[320];
      const int rn = snprintf(row, sizeof(row), "  %-14s entries=%-9u %s\n",
                              kFnWatch[i].name, h, kFnWatch[i].note);
      if (rn < 0 || rn >= static_cast<int>(sizeof(row))) {
        // A row that cannot fit is a bug in the table, not a reason to print a
        // fragment of it. Say so loudly instead of shipping a half-row.
        char bad[160];
        snprintf(bad, sizeof(bad), "  *** FN-WATCH ROW %d (%s) NEEDS %d B, BUF IS %d B ***\n",
                 i, kFnWatch[i].name, rn, static_cast<int>(sizeof(row)));
        WatchEmit("%s", bad);
        continue;
      }
      WatchEmit("%s", row);
    }
    char tot[64];
    snprintf(tot, sizeof(tot), "  fn_watch_total=%u  rows=%d\n", any, kFnWatchCount);
    WatchEmit("%s", tot);
  }
  // Out-of-image indirect targets, in their own buffer.  32 ring entries at ~40 bytes
  // each is ~1.3 KB and `line` is 1 KB, so appending to the block above would silently
  // truncate the ring -- exactly the "the report looks complete but is not" failure the
  // comment above this function is warning about.  Two buffers, two emits.
  {
    const std::uint32_t oor = g_oor_total.load(std::memory_order_relaxed);
    char oor_line[1024];
    int oor_off = snprintf(oor_line, sizeof(oor_line),
                           "OOR-IMAGE indirect targets: total=%u  image=%08X-%08X\n",
                           oor, kImageLo, kImageHi);
    const std::uint32_t show = oor < kOorRing ? oor : kOorRing;
    for (std::uint32_t i = 0; i < show && oor_off < static_cast<int>(sizeof(oor_line)); ++i) {
      oor_off += snprintf(oor_line + oor_off, sizeof(oor_line) - oor_off,
                          "  OOR #%-3u %08X\n", i + 1u,
                          g_oor_ring[i].load(std::memory_order_relaxed));
    }
    if (oor > kOorRing && oor_off < static_cast<int>(sizeof(oor_line))) {
      snprintf(oor_line + oor_off, sizeof(oor_line) - oor_off,
               "  ... %u more, ring capped at %u\n", oor - kOorRing, kOorRing);
    }
    WatchEmit("%s", oor_line);
  }
  // Guest graphics bring-up chain.  g_gfx_inband is the question that matters: not "were
  // these four addresses hit" but "did ANY indirect dispatch land in the graphics band".
  // inband == 0 puts the wall strictly before the band; inband > 0 with all four hits
  // zero means the guest got near graphics but never entered the bring-up functions.
  {
    char g[1024];
    int go = snprintf(g, sizeof(g),
                      "GFX-BAND inband=%u  band=%08X-%08X  fnptr=%08X\n",
                      g_gfx_inband.load(std::memory_order_relaxed), kGfxLo, kGfxHi,
                      kGfxFnEntry);
    for (int i = 0; i < kGfxTargetCount && go < static_cast<int>(sizeof(g)); ++i) {
      go += snprintf(g + go, sizeof(g) - go, "  GFX %08X  hits=%-8u %s\n",
                     kGfxTargets[i].address,
                     g_gfx_hits[i].load(std::memory_order_relaxed), kGfxTargets[i].name);
    }
    WatchEmit("%s", g);
  }
}
#endif  // FH1_CALL_CENSUS

namespace {

// Defined here rather than beside the crash-capture helpers further down: the
// dispatch-table builder below installs a trap for entries with no host
// implementation, and that trap needs the fd. Both blocks below are the same
// anonymous namespace, so a definition further down would not be visible here.
int g_crash_fd = -1;

// --- guest -> host import ring ---------------------------------------------
//
// Every kernel/xam import the recompiled guest calls funnels through
// REX_TRACE_IMPORT_REACH, which lands here. The ring is what answers "what did
// ===========================================================================
  // unreachable in practice: the acceptance harness stops the emulator with
// REIMPLEMENTED REGION -- was original source lines 560-619 (60 lines) of 1821
// ===========================================================================
// NOT THE ORIGINAL TEXT. The 60 original lines here were never read by any
// tool and are unrecoverable; everything below is new code.
//
// Based on: the recovered lines on both sides of this region, which leave the
// ring's comment cut mid-sentence on the way in ("...The ring is what answers
// 'what did") and resume it on the way out ("// unreachable in practice: ...");
// include/rex/hook.h:117, where REX_TRACE_IMPORT_REACH(subroutine) expands to
// `fh1_import_note(#subroutine)`; and `nm -S` on out/fh1-trace/main.o, which
// reports fh1_import_note as a GLOBAL 'T' symbol -- so it must have file scope,
// not internal linkage -- and pins the two table sizes exactly: g_import_ring
// is 0x800 bytes of .bss and g_import_names / g_import_counts are 0x1000 /
// 0x800, i.e. 256 ring slots, 512 distinct names, 512 uint32 counters.
//
// The one structural decision here that is mine rather than the original's:
// the anonymous namespace is closed, fh1_import_note is defined at file scope,
// and the anonymous namespace is reopened. It has to be, because the SDK's
// kernel TUs call fh1_import_note by name and those TUs live in an archive --
// an internal-linkage symbol in this file would be unreachable from them.
//
// The first line of the recovered range that follows, "// unreachable in
// practice: ...", is original text. The fragment's own range header declares
// 225-559, and the line after it is source 560, which its manifest lists as
// MISSING. The recovery tool emitted it anyway; it is carried here rather than
// retyped, and the splicer records the discrepancy instead of hiding it.
// ===========================================================================
  // the guest was doing before it died, and the only record of that survives.
//
//  Two tables, deliberately not one. The ring answers "what is it doing right
//  now" and is bounded, so keeping it whole costs 2 KB. The per-name table
//  answers "what does this build call at all" and is capped, because a name
//  table that grows without bound on a 76k-symbol guest is a leak, not a
//  diagnostic. The cap is visible in the report rather than silent: the
//  IMPORT-TOTALS header line carries a (CAPPED) marker when it bites.
//
// Both sizes are measured, not chosen. nm -S on out/fh1-trace/main.o reports
// g_import_ring as 0x800 bytes of .bss and g_import_names / g_import_counts as
// 0x1000 / 0x800, which is 256 ring slots, 512 name slots and 512 uint32
// counters -- and kImportRing / kImportMaxNames have to be exactly those
// numbers for the recovered dump_import_totals() arithmetic to come out right.
constexpr int kImportRing = 256;
constexpr int kImportMaxNames = 512;

int g_import_fd = -1;
int g_import_total = 0;
int g_import_head = 0;
const char* g_import_ring[kImportRing] = {};
int g_import_name_count = 0;
const char* g_import_names[kImportMaxNames] = {};
std::uint32_t g_import_counts[kImportMaxNames] = {};
int g_import_totals_seq = 0;

}  // namespace

// The single landing point for every guest->host import.
//
// include/rex/hook.h:117 expands REX_TRACE_IMPORT_REACH(subroutine) to
// `fh1_import_note(#subroutine)`, so the argument is a stringified __imp__XxxYyy
// token: a compile-time constant with static storage duration, which outlives
// every use of the pointer stored below. And `nm` on the original object
// reports fh1_import_note as a GLOBAL 'T' symbol, so it has file scope -- which
// is why the anonymous namespace is closed above and reopened below. The kernel
// TUs that call it live in an archive and cannot see an internal-linkage symbol
// from this file.
//
// This runs on the dispatch path, on threads that may be anywhere, so it does
// no allocation and takes no lock. Plain non-atomic updates are the deliberate
// trade: a torn head counter costs one ring slot, and a mutex here would be a
// contention point on the hottest path in the emulator.
//
// UNVERIFIED: the original's exact bookkeeping order. The two tables and their
// sizes are measured; whether a call updates the ring before the totals is not,
// and nothing observable downstream depends on it.
void fh1_import_note(const char* name) {
  if (name == nullptr) {
    return;
  }
  g_import_ring[g_import_head % kImportRing] = name;
  g_import_head = (g_import_head + 1) % kImportRing;
  ++g_import_total;

  for (int i = 0; i < g_import_name_count; ++i) {
    if (g_import_names[i] == name) {
      ++g_import_counts[i];
      return;
    }
  }
  if (g_import_name_count < kImportMaxNames) {
    g_import_names[g_import_name_count] = name;
    g_import_counts[g_import_name_count] = 1;
    ++g_import_name_count;
  }
  // Past the cap the name stays in the ring and is dropped from the totals
  // table. Dropping is the point: the alternative is unbounded growth.
}

namespace {

// ---------------------------------------------------------------------------
// Whole-run import totals.
//
// Dumping this from a signal handler is
// unreachable in practice: the acceptance harness stops the emulator with
// taskkill, and on Windows TerminateProcess delivers no POSIX signal and runs no
// atexit handler, so a dump wired to fh1_crash_handler and fh1_atexit_marker
// produced exactly zero IMPORT-TOTALS lines across a 420-second run. The
// heartbeat is the one mechanism in this file that is demonstrably reached on
// every run (it is what produced all 364 IMPORTS total= headers).
//
// Each dump is a full, self-describing snapshot rather than a delta, because a
// process can die between two of them. The header carries the running import
// total and a sequence number, so a reader can order the snapshots and tell a
// truncated tail from a complete table.
void dump_import_totals(int fd) {
  char line[160];
  int n = std::snprintf(line, sizeof(line),
                        "IMPORT-TOTALS seq=%d total=%d names=%d%s\n",
                        ++g_import_totals_seq, g_import_total,
                        g_import_name_count,
                        g_import_name_count >= kImportMaxNames ? " (CAPPED)" : "");
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<size_t>(n));
  }
  for (int i = 0; i < g_import_name_count; ++i) {
    n = std::snprintf(line, sizeof(line), "  TOTAL %8u  %s\n", g_import_counts[i],
                      g_import_names[i]);
    if (n > 0) {
      ssize_t ignored = write(fd, line, static_cast<size_t>(n));
    }
  }
}

// Dumped on a timer rather than on demand: the process may be gone before
// anything gets a chance to ask.
void dump_import_ring(const char* why) {
  const int fd = g_import_fd >= 0 ? g_import_fd : g_crash_fd;
  if (fd < 0) {
    return;
  }
  char line[96];
  int n = std::snprintf(line, sizeof(line), "IMPORTS total=%d tail (%s):\n", g_import_total, why);
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<size_t>(n));
  }
  const int count = g_import_total < kImportRing ? g_import_total : kImportRing;
  const int start = (g_import_head - count + kImportRing) % kImportRing;
  for (int i = 0; i < count; ++i) {
    const char* nm = g_import_ring[(start + i) % kImportRing];
    if (!nm) {
      continue;
    }
    n = std::snprintf(line, sizeof(line), "  IMP %s\n", nm);
    if (n > 0) {
      ssize_t ignored = write(fd, line, static_cast<size_t>(n));
    }
  }
}

// Where every guest thread is sitting right now.
//
// Why this exists: a guest that has stopped making progress and one that is
// busy produce nearly identical logs. The import ring shows that calls are
// still happening but not WHICH thread is making them or what it is doing, and
// after 23 minutes the ring's composition was byte-for-byte stable at 68
// distinct names -- which cannot distinguish "legitimately writing a cache in
// a loop" from "retrying because the render path is missing". The per-thread
// program counters are what tells those apart.
//
// LR / r30 / r31 are printed because the recompiled PPC code keeps the return
// address in LR and its own frame pointers in r30/r31; the lowest of the three
// is normally the innermost guest function. dispatch_address and
// last_indirect_target are the dispatcher's own view and are 0 for a thread
// that is not currently inside a dispatch.
// Dumped on the heartbeat, once per distinct value. See the comment on the
// definition below.
void dump_stuck_struct(rex::system::KernelState* kernel_state, int fd);

// The global-constructor-table entry the main thread is parked inside, and the
// handle that entry waits on forever. Dumped once. See the definition below for
// how the chain and the table index were recovered.
void dump_ctor_hang(rex::system::KernelState* kernel_state, int fd);

// Guest call-chain walk.
//
// LR / r30 / r31 say where a blocked thread IS, but not who sent it there, and
// the four callers of the lock wrapper are all function-pointer dispatched, so
// grep finds none of them. Walking the guest stack answers "who called this" for
// every blocked thread at once, which is the question the deadlock is actually
// asking: four threads are stuck acquiring locks and nobody releases them.
//
// The word filter is the whole trick. A guest stack frame is a mix of saved
// registers, locals and pointers; a return address into recompiled code is
// always in the main image's code range, so anything outside it is skipped.
// Printing every stack word would bury the answer in a hundred lines per thread.
void dump_guest_stack(rex::system::KernelState* kernel_state, const char* tag,
                      std::uint32_t sp, int depth) {
  if (!kernel_state || sp == 0) {
    return;
  }
  auto* mem = kernel_state->memory();
  if (!mem) {
    return;
  }
  const int fd = g_crash_fd;
  if (fd < 0) {
    return;
  }
  char line[128];
  int n = std::snprintf(line, sizeof(line), "  STACK %s sp=%08X:", tag, sp);
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<std::size_t>(n));
  }
  int printed = 0;
  for (int i = 0; i < depth * 16 && printed < depth; ++i) {
    const std::uint32_t addr = sp + static_cast<std::uint32_t>(i) * 4;
    // TranslateVirtual never fails -- it just adds the base -- so reading past
    // the end of a stack would dereference whatever the host has there.
    // LookupHeap is the only cheap "is this mapped" question available.
    if (!mem->LookupHeap(addr)) {
      break;
    }
    const std::uint32_t v =
// ===========================================================================
// REIMPLEMENTED REGION -- was original source lines 740-754 (15 lines) of 1821
// ===========================================================================
// NOT THE ORIGINAL TEXT. These 15 lines were never read by any tool and are
// unrecoverable; the code below is new.
//
// Based on: the two recovered halves of dump_guest_stack() (its loop head
// above, its closing brace below), the comment immediately above that loop --
// "a return address into recompiled code is always in the main image's code
// range, so anything outside it is skipped" -- REX_CODE_BASE / REX_CODE_SIZE
// from pinyon_shift_pch.h, and the exact literal "[%08X]=%08X" recovered from
// out/fh1-trace/main.o. The recovered call site passes depth=10, which is what
// fixes the scan width.
// ===========================================================================
        rex::memory::load_and_swap<std::uint32_t>(mem->TranslateVirtual(addr));
    // A return address into recompiled guest code is inside the main image's
    // code range. Everything else in the frame -- a saved CR, the TOC pointer,
    // the caller's own data -- is outside it and is skipped silently.
    //
    // The range is the main title's, not the caller's module's: a facade thread
    // has its return addresses at 0x88xxxxxx / 0x89xxxxxx and this filter drops
    // them. That is a known limitation of the filter, not a bug found in it.
    //
    // UNVERIFIED: whether the original stopped at the first hit or kept
    // scanning until it had `depth` of them. The recovered loop guard is
    // `printed < depth`, which only means something if it kept going, so it
    // keeps going.
    if (v < REX_CODE_BASE || v >= REX_CODE_BASE + REX_CODE_SIZE) {
      continue;
    }
    n = std::snprintf(line, sizeof(line), "  [%08X]=%08X\n", addr, v);
    if (n > 0) {
      ssize_t ignored = write(fd, line, static_cast<std::size_t>(n));
    }
    ++printed;
  }
  n = std::snprintf(line, sizeof(line), "\n");
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<std::size_t>(n));
  }
}

void dump_thread_states(rex::system::KernelState* kernel_state, const char* why) {
  const int fd = g_crash_fd;
  if (fd < 0 || !kernel_state) {
    return;
  }
  char line[256];
  int n = std::snprintf(line, sizeof(line), "THREADS (%s):\n", why);
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<size_t>(n));
  }

  // SnapshotThreads() IS available again. The skip below was a consequence of
  // using the wrong build script; generated/ladder/link-trace.sh recompiles
  // system_kernel_state.o from source (along with 83 other SDK TUs), so the symbol
  // the prebuilt sdk-obj lacked is now linked. The note is kept because the reason
  // it was ever missing is worth not rediscovering: sdk-obj/ is 2026-09-28 while the
  // SDK source is 2026-10-02, and the prebuilt system_xthread.o additionally asks
  // AllocRange for a 3 GiB stack at 1 GiB alignment that cannot fit the 240 MiB
  // v40000000 heap. link-trace.sh's own header calls that "a regression against the
  // source".
  const char* kWhy = why ? why : "?";
  {
    char note[192];
    int k = std::snprintf(note, sizeof(note),
                          "  (thread enumeration active: KernelState::SnapshotThreads is "
                          "linked from the source-rebuilt sdk object)\n");
    if (k > 0) {
      ssize_t ignored = write(fd, note, static_cast<size_t>(k));
    }
  }
  auto threads = kernel_state->SnapshotThreads();
  for (auto& t : threads) {
    if (!t) {
      continue;
    }
    std::uint32_t lr = 0, r30 = 0, r31 = 0, disp = 0, indirect = 0;
    std::uint32_t sp = 0;
    // Hoisted so r12 stays reachable after the block that populated it.
    const auto* ctx =
        (t->thread_state() != nullptr) ? t->thread_state()->context() : nullptr;
    if (ctx) {
      lr = static_cast<std::uint32_t>(ctx->lr);
      r30 = ctx->r30.u32;
      r31 = ctx->r31.u32;
      disp = ctx->dispatch_address;
      indirect = ctx->last_indirect_target;
      sp = ctx->r1.u32;
    }
    // The thread's OWN identity, read out of its guest XThread struct.
    //
    // Why this column exists (2026-10-18): t->name() comes back EMPTY for every
    // thread on this build, so there was no way to tell which thread runs which
    // entry function, and lr cannot answer it either -- lr is the return address of
    // the LAST bl, so four threads sitting in the same wait wrapper reported the
    // identical value. start_address is the only field that identifies a thread by
    // what it was told to run.
    //
    // Offsets are the guest XThread layout's own annotations (xthread.h:284/283):
    // 0x14C thread_id, 0x150 start_address. guest_object() already hands back the
    // guest pointer, so no SDK change is needed.
    //
    // THREE states, never folded together: null guest object, mapped-but-unreadable,
    // and a real value. An unreadable start_address prints UNMAPPED and must never
    // be reported as 0 -- 0 would read as "started at address 0".
    static const std::uint32_t kGuestTidOff = 0x14Cu;
    static const std::uint32_t kGuestStartOff = 0x150u;
    static const std::uint32_t kWorkerStart = 0x8255AE10u;  // sub_8255AE10
    static const std::uint32_t kGuestLo = 0x82000000u;      // image base .. image end
    static const std::uint32_t kGuestHi = 0x84000000u;
    std::uint32_t tid = 0, start = 0;
    bool start_readable = false;
    const std::uint32_t gobj0 = t->guest_object();
    if (gobj0 != 0) {
      if (const auto* p = kernel_state->memory()->TranslateVirtual(gobj0 + kGuestTidOff)) {
        tid = rex::memory::load_and_swap<std::uint32_t>(p);
      }
      if (const auto* p = kernel_state->memory()->TranslateVirtual(gobj0 + kGuestStartOff)) {
        start = rex::memory::load_and_swap<std::uint32_t>(p);
        start_readable = true;
      }
    }
    // The CALLER of the wait wrapper, taken from r12 -- and this one is derived from
    // the helper's actual shape rather than guessed.
    //
    // sub_82465EC0 begins  mflr r12 ; bl __savegprlr_28 ; stwu r1,-128(r1), and
    // __savegprlr_N is not a host function at all: phase_register.cpp:523-526
    // registers those helpers as guest PPC stubs out of the binary's own sections,
    // and sig_scanner.cpp:112-116 describes the shape as a run of `stw rN, off(r12)`
    // followed by `stw r0, 8(r12)` and `blr`.  r0 at that instant is the return
    // address of whoever called the wrapper, and mflr r12 just put it in r12, so
    // **r12 IS the caller's return address**, and the helper also spilled it to guest
    // address r12+8.
    //
    // The previous column read *(sp-8) and got BEBEBEBE / FFFFFFFF / 00000000: that
    // offset was invented.  r12 may since have been clobbered by the intervening
    // `bl sub_82A7C200` (r12 is volatile in the PPC ABI), and this column is
    // self-checking about that: r12 either prints as a plausible guest code address,
    // in which case it IS the caller, or as obvious garbage, which is itself the
    // answer and saves guessing at a second offset.
    // r12 comes from the ctx captured above; ctx is null-safe here because a thread
    // with no live context also has no meaningful caller.
    const std::uint32_t r12 = ctx ? ctx->r12.u32 : 0u;
    const bool r12_plausible = (r12 >= kGuestLo && r12 <= kGuestHi);
    char caller_buf[16];
    std::snprintf(caller_buf, sizeof(caller_buf), "%s%08X", r12_plausible ? "" : "?", r12);

    // ONE snprintf for the whole row.  The previous version built the row, then
    // appended start= and caller_lr= with two `snprintf(line + n - 1, ...)` calls and
    // a `line[n - 1] = '\n'` after each.  That drifts by one byte per append and turns
    // the final digit of the previous field into a newline, so the second build
    // printed `start= caller_lr=<0x7f 0xDA>82C07068BEBEBEBE` -- the values were IN the
    // line, just displaced into garbage.  It looked like "the probe read nothing"
    // rather than "the probe's formatter is wrong", which is the worst kind of
    // failure: a correct measurement rendered unreadable.
    char start_buf[16];
    if (start_readable) {
      std::snprintf(start_buf, sizeof(start_buf), "%08X", start);
    } else {
      std::snprintf(start_buf, sizeof(start_buf), "UNMAPPED");
    }
    const char* worker_mark =
        (start_readable && start == kWorkerStart) ? "   <== THIS IS THE sub_8255AE10 WORKER" : "";

    n = std::snprintf(line, sizeof(line),
                      "  '%s' F-handle=%08X guest=%08X %s lr=%08X r30=%08X r31=%08X "
                      "disp=%08X indir=%08X tid=%08X start=%s caller_r12=%s%s\n",
                      t->name().c_str(), t->handle(), gobj0,
                      t->is_running() ? "run" : "---", lr, r30, r31, disp, indirect, tid,
                      start_buf, caller_buf, worker_mark);
    if (n < 0 || n >= static_cast<int>(sizeof(line))) {
      char bad[128];
      const int bn = std::snprintf(bad, sizeof(bad),
                                   "  *** THREAD ROW TOO WIDE: needs >%d B, buffer %d B ***\n",
                                   static_cast<int>(sizeof(line)), static_cast<int>(sizeof(line)));
      if (bn > 0 && bn < static_cast<int>(sizeof(bad))) {
        ssize_t ignored = write(fd, bad, static_cast<size_t>(bn));
      }
      continue;
    }
    if (n > 0) {
      ssize_t ignored = write(fd, line, static_cast<size_t>(n));
    }
    // The call chain that lr/r30/r31 cannot give. Only for a
    // thread that is actually blocked (state run but not moving), because this
    // is a per-heartbeat walk of a foreign stack.
    if (t->is_running() && sp != 0) {
      char tag[32];
      int tn = std::snprintf(tag, sizeof(tag), "%08X", t->handle());
      if (tn > 0) {
        dump_guest_stack(kernel_state, tag, sp, 10);
      }
#if FH1_WAITER_SEARCH
      // A thread frozen inside the wait wrapper has the handle it is waiting on
      // in r31 (the wrapper's first statement is `ctx.r31 = ctx.r3`). That value
      // comes from the live context, so handing it to the search avoids every
      // hand-transcribed address: it looks the handle up in guest memory and
      // dumps what surrounds each hit. Only blocked threads -- a live r31 that is
      // not a handle is not a wait, and searching on it would be meaningless.
      if (r31 >= 0xF8000000u && r31 <= 0xF8FFFFFFu) {
        fh1_waiter_search_tick(kernel_state->memory(), r31, t->handle());
      }
      // The worker classes (sub_82A746F8, sub_82A7A280, sub_82A74820) are all
      // vtable-dispatched and have zero direct call sites, so their relationships
      // cannot be found statically -- their vtables live in the XEX's compressed
      // data segment. They can be read at run time: the vtable pointer is at
      // offset 0 of the object, and guest_object() is right here. Dumped on every
      // heartbeat because it is two loads and it is the only way to see the class
      // layout at all.
      {
        const std::uint32_t gobj = t->guest_object();
        if (gobj != 0) {
          fh1_worker_vtable_dump(kernel_state->memory(), gobj, t->handle(), t->name().c_str());
        }
      }
#endif
    }
  }
  dump_stuck_struct(kernel_state, fd);
  dump_ctor_hang(kernel_state, fd);
}

// ---------------------------------------------------------------------------
// The constructor the main thread is parked inside.
//
// exact49, 150 s. All 107 parked heartbeats of thread F8000014 shared ONE stack
// signature, so this is not a race, it is a fixed chain:
//
//   xstart -> sub_8255EB08 -> sub_82A7C738 -> sub_8255AE80 -> sub_823E91C0
//          -> sub_82465EB8 -> sub_82465EC0 (NtWaitForSingleObjectEx)
//
// sub_82A7C738 is a global-constructor-table runner (recomp.159.cpp:18708). It
// walks two tables of u32 function pointers, 4 entries in table 1
// (0x820CD7B4) and 46568 in table 2 (0x831F0010..0x8321D7B0), calling each
// through REX_CALL_INDIRECT_FUNC and bailing out early if r3 comes back
// non-zero. The main thread's saved return address 0x82A7C7F0 is the
// instruction after one of those indirect calls, so the chain is sitting on
// ONE entry of table 2.
//
// sub_8255AE80 (recomp.186.cpp:3992) makes four init calls and then:
//     r3 = 0x832E6404;   // a global, 76 bytes below the object at 0x832E6450
//     r4 = -1;           // infinite
//     sub_823E91C0(r3, -1);
// and sub_823E91C0 is `r3 = *(u32*)r3; wait(r3); return r3 != 0;`.
//
// The handle census cannot answer what that word holds: its `guest=` column
// records the HOST shadow address (F8000404 -> 0x30049018), not the XEX address
// 0x832E6404. So read the word itself, and also locate which table entry we are
// stuck on by searching table 2 for this function's own address.
void dump_ctor_hang(rex::system::KernelState* kernel_state, int fd) {
  if (fd < 0 || !kernel_state) {
    return;
  }
  auto* mem = kernel_state->memory();
  if (!mem) {
    return;
  }
  // NOT one-shot.  The first heartbeat fires long before the guest reaches the
  // constructor table, and both facts we want are populated by EARLIER
  // constructors: handle50 dumped once and got handle=00000000 with the target
  // ctor absent from a table that was only 10075/46568 populated.  A one-shot
  // dump therefore reports "null handle / not found" for a guest that is
  // neither.  Follow the handle word instead, exactly like dump_stuck_struct.
  static std::uint32_t last_handle = 0xFFFFFFFFu;
  static bool table_scanned = false;

  constexpr std::uint32_t kHandleField = 0x832E6404u;  // *(u32*) waited on
  constexpr std::uint32_t kObject = 0x832E6450u;       // the object it initialised
  constexpr std::uint32_t kStep1Arg = 0x8201D564u;     // arg to sub_82C01E88
  constexpr std::uint32_t kStep4Arg = 0x8255AE10u;     // arg to sub_82C01038
  constexpr std::uint32_t kCtorSelf = 0x8255AE80u;      // sub_8255AE80's own address
  constexpr std::uint32_t kTable2Lo = 0x831F0010u;
  constexpr std::uint32_t kTable2Hi = 0x8321D7B0u;

  const std::uint32_t handle = rex::memory::load_and_swap<std::uint32_t>(
      mem->TranslateVirtual(kHandleField));
  const bool handle_changed = (handle != last_handle);
  last_handle = handle;
  if (!handle_changed && table_scanned) {
    return;
  }

  char line[160];
  auto put = [&](const char* s, int n) {
    if (n > 0) {
      ssize_t ignored = write(fd, s, static_cast<size_t>(n));
      (void)ignored;
    }
  };

  int n = std::snprintf(line, sizeof(line),
                        "CTOR-HANG handle_field=%08X -> handle=%08X  object=%08X  "
                        "step1arg=%08X step4arg=%08X ctor=%08X\n",
                        kHandleField, handle, kObject, kStep1Arg, kStep4Arg, kCtorSelf);
  put(line, n);
  if (handle == 0) {
    n = std::snprintf(line, sizeof(line),
                      "CTOR-HANG handle still NULL -- the guest would be waiting on a null object;"
                      " table scan deferred until it is set\n");
    put(line, n);
    return;
  }

  // The word itself, plus enough context to see the object's fields.
  // NOTE: name51 widened this probe to also read a string at kStep1Arg and to
  // walk all 46568 words of the constructor table.  Eden then logged
  // "Unmapped Read64/Write64" at t=3.2 s, immediately after opening
  // fh1_crash.log, and dump_thread_states never produced a single heartbeat
  // again -- the wider probe killed the very path that reports it.  Both
  // addresses are only committed later in startup, so a read taken on an early
  // heartbeat walks off mapped memory.  Keep this probe to the single word
  // hang50 already proved readable; do NOT widen it without proof the page is
  // mapped at that point in startup.
  for (int i = -8; i < 24; ++i) {
    const std::uint32_t a = kHandleField + static_cast<std::uint32_t>(i * 4);
    const std::uint32_t v = rex::memory::load_and_swap<std::uint32_t>(mem->TranslateVirtual(a));
    n = std::snprintf(line, sizeof(line), "  %c0x%04X  %08X = %08X%s\n", (i < 0 ? '-' : '+'),
                      (i < 0 ? -i * 4 : i * 4), a, v,
                      (a == kHandleField) ? "   <-- the waited-on handle" :
                      (a == kObject)      ? "   <-- the initialised object" : "");
    put(line, n);
  }
  // Stop after the first settled reading: this probe must not become the thing
  // that floods the log it lives in.  last_handle still tracks the word, so a
  // LATER change (the guest setting it, or clearing it) wakes it up again.
  table_scanned = true;
}

// The structure the guest is deadlocked on.
//
// sub_82A746F8 does `if (r3->field_32 == 0) KeWaitForSingleObject(r3+16, infinite)`
// and thread F8000098's r30 is 0x83316594, so r3 == 0x83316594 and the sync object
// it waits on is 0x833165A0 == r3+0xC. That address is a static global in the
// title image's data section, but r3 is a runtime parameter, so the compiled
// code contains NO constant reference to it and static search cannot find the
// initialiser -- `lis ...,0x8331` is just the common data base and thousands of
// functions use it.
//
// Dumping the words turns "which subsystem's job is this?" from a reverse-
// engineering question into a readable one. Printed only when something
// changes, so a frozen struct costs one record instead of 273.
void dump_stuck_struct(rex::system::KernelState* kernel_state, int fd) {
  if (fd < 0 || !kernel_state) {
    return;
  }
  auto* mem = kernel_state->memory();
  if (!mem) {
    return;
  }
  constexpr std::uint32_t kStruct = 0x83316594u;
  // field_32 is the flag sub_82A746F8 tests; 0 == still waiting.
  const std::uint32_t field32 =
      rex::memory::load_and_swap<std::uint32_t>(mem->TranslateVirtual(kStruct + 0x20));
  static std::uint32_t last_field32 = 0xFFFFFFFFu;
  static bool dumped = false;
  if (dumped && field32 == last_field32) {
    return;
  }
  last_field32 = field32;
  dumped = true;

  char line[128];
  int n = std::snprintf(line, sizeof(line), "STUCK-STRUCT %08X field_32=%08X (%s)\n", kStruct, field32,
                        field32 ? "DONE - wait skipped" : "STILL WAITING");
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<size_t>(n));
  }
  for (int i = -4; i < 12; ++i) {
    const std::uint32_t a = kStruct + static_cast<std::uint32_t>(i * 4);
    const std::uint32_t v = rex::memory::load_and_swap<std::uint32_t>(mem->TranslateVirtual(a));
    n = std::snprintf(line, sizeof(line), "  +0x%03X  %08X = %08X%s\n", i * 4, a, v,
                      (a == 0x833165A0) ? "   <-- the object the guest waits on" : "");
    if (n > 0) {
      ssize_t ignored = write(fd, line, static_cast<size_t>(n));
    }
  }
}

// Stands in for a dispatch-table entry whose ordinal is in range but has no
// host implementation behind it. Returning is the safe shape: the guest sees a
// function that does nothing and usually reports a null deref it can name,
// instead of jumping straight to address 0, which the emulator turns into a
// host backtrace ending in `unknown 0000000000000000` and no line of ours.
//
// Defined ahead of LoadAndUnpack() because that is where it is installed, and
// this file's includes are ordered such that PPCContext is not necessarily
// complete at every point above it. The guest address is not available inside
// the callee, so this counts calls and leaves a line in the crash log.
// write(2) only, same reason as the signal handlers.
void fh1_null_host_trap(::PPCContext& ctx, uint8_t* /*base*/) {
  (void)ctx;
  static volatile int calls = 0;
  if (++calls <= 16) {
    if (g_crash_fd >= 0) {
      char buf[64];
      const int n = std::snprintf(buf, sizeof(buf), "NULL HOST TRAP call %d\n", calls);
      if (n > 0) {
        ssize_t ignored = write(g_crash_fd, buf, static_cast<size_t>(n));
      }
    }
  }
}

constexpr std::uint32_t kMagic   = 0x31314846u;  // 'FH11' little-endian
constexpr std::uint32_t kVersion = 1u;

struct BlobHeader {
  std::uint32_t magic;
  std::uint32_t version;
  std::uint32_t entry_count;
  std::uint32_t reserved;
};

struct CompactEntry {
  std::uint32_t guest;
  std::uint32_t ordinal;
};

// ---------------------------------------------------------------------------
// Host-visible trace.
//
// The implementation now lives in fh1_trace.h: it is batched (one fopen per
// ~24 lines, not per line) and it carries a spdlog sink so the SDK's own
// REXSYS_*/REXGPU_*/REXFS_* debug output lands on the card next to our marks.
// Emulators do not forward guest printf, and rex::Runtime::Setup() is opaque
// from the outside, so without this the file would be all we have -- and the
// file is the only channel that survives the process dying.
// ---------------------------------------------------------------------------

void trace(const char* text) {
  fh1_trace::sd_puts(text);
}

void tracef(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) fh1_trace::sd_puts(buf);
}

// say() pushes one line to stdout, the on-screen console, and the trace file.
// Without that a title that hangs early looks like it printed nothing.
//
// printf-style, mirroring tracef() below. It was NOT, and one call site already
// assumed it was: say("ERR %s bad magic 0x%08X (want 0x%08X)") passed three
// conversions and no arguments, so that error path printed the raw format text
// with the %s and %08X still in it. Every other call site passes one plain
// string, which stays valid -- the format attribute is what stops this
// recurring.
void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

void say(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    buf[0] = '\0';
  }
  std::fputs(buf, stdout);
  std::fputc('\n', stdout);
  consoleUpdate(nullptr);
  trace(buf);
}

std::uint64_t g_tick0 = 0;
void mark(const char* what) {
  fh1_trace::sd_mark(what);
  // Flush every mark. There are ~20 of them for the whole boot, so the ~8 ms
  // per flush is free, and each one is a statement boundary this build exists to
  // pin down. Without it the last batch (up to 96 lines once the adaptive
  // threshold has grown) is lost whenever the process does not exit cleanly,
  // which is exactly the case that matters: a run that died after
  // SetExecutableModule looked identical to one that died there.
  fh1_trace::sd_flush();
}

// Hook called from the SDK's Runtime::Setup when that TU is compiled with
// -DFH1_SETUP_MARKS (see .local/.../rexglue/src/system/runtime.cpp).  It lives
// in this TU so the SDK needs no knowledge of the host title's include path.
// It flushes on every call on purpose: there are ~25 call sites and this build
// exists to find the exact statement execution stops at, so losing the tail to
// a batching threshold would defeat the point.  The ~8 ms per flush is
// acceptable for a diagnostic build.
extern "C" void fh1_setup_trace(const char* what) {
  fh1_trace::sd_puts(what);
  fh1_trace::sd_flush();
}

// Read and unpack the externalized dispatch table. On any failure prints a
// single self-explaining line and returns false; on success returns true and
// ===========================================================================
// REIMPLEMENTED REGION -- was original source lines 990-1435 (446 lines) of 1821
// ===========================================================================
// NOT THE ORIGINAL TEXT, AND NOT A RECOVERY. Those 446 lines were never read
// by any tool and exist nowhere; everything below is new code.
//
// This is the largest gap and it carries the file's real work: the blob reader,
// the crash handlers and the facade loader. It is based on:
//
//  1. The recovered lines, which pin the entry condition exactly. The last
//     recovered line before this region reads "Read and unpack the
//     externalized dispatch table. On any failure prints a single
//     self-explaining line and returns false; on success returns true and",
//     and the recovered call site in main() is
//     `LoadAndUnpack(blob_path, fh1_extdata::kHostTable,
//                     fh1_extdata::kHostTableSize, tbl)`.
//  2. out/fh1-trace/main.o. It is the strongest single input here, and it is
//     worth being exact about what it did and did not give:
//       - the MANGLED NAME of the reader, which is its signature:
//         _ZN12_GLOBAL__N_1L13LoadAndUnpackEPKcPKPFvR10PPCContextPhEm
//           RSt6vectorI14PPCFuncMappingSaISA_EE
//         i.e. bool LoadAndUnpack(const char*, PPCFunc* const*, unsigned long,
//                                 std::vector<PPCFuncMapping>&) at internal
//         linkage.
//       - the EXACT text of all 691 bytes of its error strings
//         (.rodata...LoadAndUnpack...str1.8), reproduced below.
//       - the same for LoadFacade (136 B), RegisterTable (122 B),
//         fh1_crash_note (7 B), fh1_crash_note2 (14 B), fh1_crash_handler
//         (11 B) and fh1_terminate_handler (118 B).
//       - the symbol set: fh1_crash_note, fh1_crash_note2, fh1_crash_handler,
//         fh1_terminate_handler and fh1_atexit_marker are all GLOBAL 'T', so
//         all five sit at file scope and not in the anonymous namespace the
//         recovered lines open above. The namespace is therefore closed and
//         reopened around them, further down.
//       - the facade layout. The strings "xmedia",
//         "ppc_func_mappings_xmedia.bin", "xmediafacade_default.xex" and the
//         speech equivalents are all in the object, and the four image numbers
//         come from each facade's own pinyon_shift_pch.h:
//         0x88000000/0x2B0000/0x88050000/0x1F873C and
//         0x89000000/0x240000/0x890A0000/0x166C40.
//  3. The blob's real layout: BlobHeader and CompactEntry above, plus
//     projects/nro-slimming/tools/gen_ppc_data.cpp, which is what writes it.
//
// UNVERIFIED items are marked at their sites. The ORDER of the checks is
// solid even though the statements are not the original's: GCC emits a
// function's literals in the order it compiles its statements, so the order of
// those 691 bytes in the object is the order of the checks.
// ===========================================================================
// A formatted say(). say() itself is single-argument by design -- it is the one
// call that puts a line on stdout, on the (disabled) console and in the trace
// file at the same time -- so a line with values in it is assembled first and
// handed over whole.
//
// UNVERIFIED: the original's spelling. `nm -S` puts say(char const*) at 0x40 = 64
// bytes of code, which is a puts-and-newline and leaves no room for a printf
// wrapper, and tracef() already covers the trace-file half. So the original
// either formatted inline at each call site or had a helper this small that the
// symbol filter dropped. Either way the observable behaviour -- one formatted
// line on all three sinks -- is the same.
void sayf(char* buf, std::size_t cap, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));
void sayf(char* buf, std::size_t cap, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, cap, fmt, ap);
  va_end(ap);
  say(buf);
}

  // fills `out`. `out` is left empty on every failure path, so a caller that
  // ignores the return value gets an empty table rather than a half-built one.
bool LoadAndUnpack(const char* path, ::PPCFunc* const* host_table,
                   std::size_t host_table_size, std::vector<PPCFuncMapping>& out) {
  out.clear();

  char errbuf[256];
  std::FILE* f = std::fopen(path, "rb");
  if (f == nullptr) {
    // Two lines, not one. The second goes to stdout as well, because a missing
    // blob on the SD card is the commonest way this NRO fails and the person
    // reading the log should not have to guess which file was meant.
    tracef("fh1-extdata: open(%s) failed: %s", path, std::strerror(errno));
    sayf(errbuf, sizeof(errbuf), "ERR open(%s) failed: %s", path, std::strerror(errno));
    return false;
  }

  std::fseek(f, 0, SEEK_END);
  const long file_size = std::ftell(f);
  std::rewind(f);

  const long header_bytes = static_cast<long>(sizeof(BlobHeader));
  const long entry_bytes = static_cast<long>(sizeof(CompactEntry));

  // "entry count + 1 = file size" in the file's own header comment means one
  // record per entry and a whole number of records, so the smallest legal file
  // is a bare header. Anything shorter is truncated, not merely empty.
  if (file_size < header_bytes) {
    std::fclose(f);
    tracef("fh1-extdata: %s is too small (%ld B)", path, file_size);
    return false;
  }

  BlobHeader hdr{};
  if (std::fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
    std::fclose(f);
    tracef("fh1-extdata: %s header read failed", path);
    return false;
  }
  if (hdr.magic != kMagic) {
    std::fclose(f);
    tracef("fh1-extdata: %s bad magic 0x%08X (want 0x%08X)", path, hdr.magic, kMagic);
    say("ERR %s bad magic 0x%08X (want 0x%08X)", path, hdr.magic, kMagic);
    return false;
  }
  if (hdr.version != kVersion) {
    std::fclose(f);
    tracef("fh1-extdata: %s unsupported version %u (want %u)", path, hdr.version, kVersion);
    return false;
  }
  if (hdr.reserved != 0u) {
    // Not fatal, and deliberately so. A future writer may use the field, and
    // refusing to boot over a value we do not understand would make this
    // reader the thing that breaks.
    tracef("fh1-extdata: %s reserved field is %u (must be 0)", path, hdr.reserved);
  }

  const long expected = header_bytes + static_cast<long>(hdr.entry_count) * entry_bytes;
  if (file_size != expected) {
    std::fclose(f);
    tracef("fh1-extdata: %s size mismatch: file=%ld B, header+payload=%ld B", path, file_size,
           expected);
    return false;
  }

  out.resize(hdr.entry_count);

  std::size_t rejected = 0;
  std::size_t nulls = 0;
  std::size_t first_null_guest = 0;
  std::size_t outside_range = 0;

  for (std::uint32_t i = 0; i < hdr.entry_count; ++i) {
    CompactEntry e{};
    if (std::fread(&e, 1, sizeof(e), f) != sizeof(e)) {
      std::fclose(f);
      out.clear();
      trace("fh1-extdata: payload short read");
      return false;
    }
    if (static_cast<std::size_t>(e.ordinal) >= host_table_size) {
      // The only genuinely unrecoverable case: the blob names a host slot this
      // build does not have. Failing here would take the emulator down with
      // it, so the entry is dropped, counted, and the count is reported.
      tracef("fh1-extdata: entry[%u] ordinal=%u out of range (max=%zu)", i, e.ordinal,
             host_table_size == 0 ? std::size_t{0} : host_table_size - 1);
      ++rejected;
      out[i].guest = 0;
      out[i].host = nullptr;
      continue;
    }
    ::PPCFunc* h = host_table[e.ordinal];
    if (h == nullptr) {
      // In range but unimplemented. A trap that returns beats a call through a
      // null pointer, which the emulator turns into a host backtrace with none
      // of our lines in it.
      if (nulls == 0) {
        first_null_guest = e.guest;
      }
      ++nulls;
      h = &fh1_null_host_trap;
    }
    out[i].guest = e.guest;
    out[i].host = h;
    if (e.guest < REX_CODE_BASE || e.guest >= REX_CODE_BASE + REX_CODE_SIZE) {
      ++outside_range;
    }
  }
  std::fclose(f);

  if (nulls != 0) {
    tracef("fh1-extdata: %zu of %u entries had a null host pointer (first guest addr %zu)"
           " -- substituted a trap",
           nulls, hdr.entry_count, first_null_guest);
  }
  if (rejected != 0) {
    // A rejected entry and an unimplemented one are indistinguishable at
    // dispatch time -- both are a null host pointer -- so the summary has to be
    // its own line or a reader cannot tell the two failures apart.
    tracef("dispatch table: %zu/%u null host pointers, first guest %zu", nulls + rejected,
           hdr.entry_count, first_null_guest);
  }
  // Advisory only, never fatal. UNVERIFIED: this test uses the MAIN title's
  // REX_CODE_BASE / REX_CODE_SIZE, because LoadAndUnpack's measured signature
  // carries no code-range parameter. For the two facades -- whose code lives at
  // 0x88xxxxxx and 0x89xxxxxx -- it therefore counts every entry, and this line
  // is expected to over-report when a facade is loaded through it. The real
  // per-facade range check is RegisterTable's, which rejects through SetFunction
  // and says so in a line of its own.
  if (outside_range != 0) {
    tracef("fh1-extdata: %s has %zu entries outside its own code range", path, outside_range);
  }
  return true;
}

// ---------------------------------------------------------------------------
// Facades.
//
// The title links three XEXs: the main one plus xmediafacade_default.xex and
// speechfacade_default.xex. Each facade has its own PPCFuncMapping[] on the SD
// card and its own generated kHostTable in its own namespace, because two
// generated pinyon_shift_pch.h files cannot coexist in one translation unit.
//
// Publishing a facade is two steps and they are separate on purpose.
//   LoadFacade() reads the facade's compact blob into a table that
//     SetExecutableModule can be handed;
//   RegisterXMedia / RegisterSpeech hand FunctionDispatcher a RegisterFn, which
//     is where the guest's own LoadUserModule call lands.
// Doing only the first builds a table nothing can reach; doing only the second
// registers a module with no functions in it.
//
// UNVERIFIED: the field layout of FacadeModule. `nm -S` reports both g_xmedia
// and g_speech as 0x70 = 112 bytes in the original object, and the layout below
// is inferred from the three string literals it holds for each facade plus the
// fact that PPCImageInfo has to be embedded by address for
// StaticModuleRegistry. Nothing outside this file can see FacadeModule, so the
// size is not a contract and a different layout would be harmless.
// ---------------------------------------------------------------------------
struct FacadeModule {
  const char* name;       // "xmedia"
  const char* blob_name;  // "ppc_func_mappings_xmedia.bin"
  const char* xex_name;   // "xmediafacade_default.xex"
  // The four layout numbers, taken from that facade's OWN pinyon_shift_pch.h.
  // They cannot be macros here: this TU includes generated/default's PCH, and each
  // generated PCH defines its own REX_IMAGE_BASE / REX_CODE_BASE, so including a
  // second one in the same translation unit is a macro redefinition. That is exactly
  // why the facade tables live in separate namespaces. Hence passed, not inherited.
  std::uint32_t image_base;
  std::uint32_t image_size;
  std::uint32_t code_base;
  std::uint32_t code_size;
  std::vector<PPCFuncMapping> mappings;
  rex::PPCImageInfo image;
};

// xmedia: generated/xmedia/pinyon_shift_pch.h:12-15
//   image 0x88000000-0x882B0000, code 0x88050000-0x8824873C
// speech: generated/speech/pinyon_shift_pch.h:12-15
//   image 0x89000000-0x89240000, code 0x890A0000-0x89206C40
// Both pairs are confirmed against a control run of the intact 2026-10-04 NRO,
// which printed exactly those ranges. Before this fix the reimplementation left
// them at 0x00000000 and its own validator said so out loud:
//   "ppc_func_mappings_xmedia.bin has 19186 entries outside its own code range"
// So this is a measured repair, not a guess.
FacadeModule g_xmedia{"xmedia", "ppc_func_mappings_xmedia.bin",
                      "xmediafacade_default.xex",
                      0x88000000u, 0x002B0000u, 0x88050000u, 0x001F873Cu,
                      {}, {}};
FacadeModule g_speech{"speech", "ppc_func_mappings_speech.bin",
                      "speechfacade_default.xex",
                      0x89000000u, 0x00240000u, 0x890A0000u, 0x00166C40u,
                      {}, {}};

// One blob, one path, one line of report. The original is 0x130 = 304 bytes of
// code, which is about what a path build plus a call plus a tracef costs -- so
// it almost certainly delegated the read to LoadAndUnpack rather than
// duplicating the validation.
//
// UNVERIFIED: that delegation, and that a failed facade load returns without
// setting any status the caller can read. main() re-derives the status from
// whether the mapping vector came back empty, which is why a facade whose blob
// is present but holds zero entries reports FAILED rather than ok.
void LoadFacade(FacadeModule& m, const char* root, ::PPCFunc* const* host_table,
                std::size_t host_table_size) {
  char blob[256];
  char errbuf[256];
  std::snprintf(blob, sizeof(blob), "%s/%s", root, m.blob_name);
  m.mappings.clear();
  if (!LoadAndUnpack(blob, host_table, host_table_size, m.mappings)) {
    sayf(errbuf, sizeof(errbuf), "ERR open(%s) failed", blob);
    return;
  }
  m.image.image_base = m.image_base;
  m.image.image_size = m.image_size;
  m.image.code_base = m.code_base;
  m.image.code_size = m.code_size;
  m.image.func_mappings = m.mappings.data();
  tracef("facade %s: %zu mappings loaded, image %08X-%08X, code %08X-%08X", m.name,
         m.mappings.size(), m.image.image_base,
         m.image.image_base + m.image.image_size, m.image.code_base,
         m.image.code_base + m.image.code_size);
}

// Shared body of the two per-facade RegisterFns. It is a separate function only
// because both facades need the same dozen lines; the two thunks below exist to
// give StaticModuleRegistry a distinct function pointer per module, which it
// requires -- one shared pointer would register both facades under whichever id
// was published last.
void RegisterTable(const FacadeModule& m, rex::runtime::IModuleRegistrar* registrar) {
  if (registrar == nullptr) {
    return;
  }
  std::size_t registered = 0;
  std::size_t rejected = 0;
  for (const PPCFuncMapping& e : m.mappings) {
    if (e.host == nullptr || e.guest == 0) {
      continue;
    }
    // SetFunction returns false for an address outside every registered
    // function-table range, so the dispatcher is doing the range check for us.
    // Counting the refusals is the point: a facade whose table loaded but whose
    // range is wrong is otherwise indistinguishable from one that loaded.
    if (registrar->SetFunction(static_cast<std::uint32_t>(e.guest), e.host)) {
      ++registered;
    } else {
      ++rejected;
    }
  }
  tracef("facade %s: %zu functions registered, %zu rejected", m.name, registered, rejected);
  if (rejected != 0) {
    tracef("ERR facade %s rejected %zu -- guest range vs table range mismatch", m.name,
           rejected);
  }
}

void RegisterXMedia(rex::runtime::IModuleRegistrar* r) { RegisterTable(g_xmedia, r); }
void RegisterSpeech(rex::runtime::IModuleRegistrar* r) { RegisterTable(g_speech, r); }

// Give each facade its own module range in the dispatcher, once, as soon as a
// kernel state exists.
//
// This is the repair for the wall the port was stuck on.  Measured 2026-10-05: a
// run printed exactly ONE
//   "Function table initialized for module: code=823E0000-831EF59C, image=82000000-83620000"
// -- the main title.  FunctionDispatcher::SetFunction (function_dispatcher.cpp:261)
// refuses any address FindModuleByAddress does not cover, and a module only enters
// module_tables_ via InitializeFunctionTable (function_dispatcher.cpp:221).  So all
// 19,186 xmedia mappings were rejected and the guest's first call into the facade
// died on `Execute(88050800): function not in function table`.
// The mapping data was never the problem -- 0x88050800 is present in
// ppc_func_mappings_xmedia.bin.  There was simply nowhere to register it.
//
// Two obvious places for this are both wrong, which is why it is here:
//   * KernelState::LoadUserModule has the equivalent call for recompiled modules
//     (kernel_state.cpp:962), but that block is gated on the facade being present
//     in recompiled_modules_, and "recompiled module" there means the 233
//     recompiled TUs of the MAIN title.  A facade is a UserModule XEX that happens
//     to have been recompiled; it has no entry, the block never runs, and it emits
//     no message at all -- which is exactly what the run logs showed.
//   * LoadFacade cannot do it either.  The trace log's own line order is
//     "opening facade dispatch tables" t=0.003 ... "facade tables ready" t=0.004
//     ... "Function table initialized for module" (main title) ...
//     "GUEST MAIN THREAD LAUNCHED" t=0.319, so Runtime::Setup has not run when the
//     facades are read and there is no kernel state to ask yet.
//
// The heartbeat is the first place runtime.kernel_state() is non-null.  It runs at
// t~1 s; the guest does not reach the facade until t~27 s, so there is ~26 s of
// margin.  The static flag makes it a one-shot even if the heartbeat outlives a
// kernel-state reset.
void EnsureFacadeModuleRanges(rex::system::KernelState* ks) {
  static bool done = false;
  if (done || ks == nullptr) {
    return;
  }
  auto* fd = ks->function_dispatcher();
  if (fd == nullptr) {
    return;  // Setup not far enough yet; try again next beat.
  }
  done = true;
  // The register functions cannot go in the FacadeModule initializers: g_xmedia and
  // g_speech are defined at line ~1439, RegisterXMedia/RegisterSpeech at ~1510, and a
  // function pointer in the aggregate would not compile.  Pair them here instead.
  struct Pair {
    const FacadeModule* m;
    rex::runtime::FunctionDispatcher::RegisterFn fn;
  };
  const Pair pairs[] = {{&g_xmedia, &RegisterXMedia}, {&g_speech, &RegisterSpeech}};

  for (const Pair& p : pairs) {
    const FacadeModule* m = p.m;
    if (m->mappings.empty()) {
      tracef("facade %s: no mappings loaded, module range NOT registered", m->name);
      continue;
    }
    if (!fd->InitializeFunctionTable(m->image.code_base, m->image.code_size,
                                     m->image.image_base, m->image.image_size)) {
      tracef("ERR facade %s: InitializeFunctionTable refused code=%08X+%08X image=%08X+%08X",
             m->name, m->image.code_base, m->image.code_size, m->image.image_base,
             m->image.image_size);
      continue;
    }
    tracef("facade %s: module range registered, code=%08X-%08X image=%08X-%08X",
           m->name, m->image.code_base, m->image.code_base + m->image.code_size,
           m->image.image_base, m->image.image_base + m->image.image_size);
    // The range is only half the job.  InitializeFunctionTable makes SetFunction
    // STOP rejecting these addresses; it does not put anything in function_table_.
    // That is RegisterTable's work, and the only caller of it for a facade is
    // RegisterModule(lib_key, code_base, register_func) inside the block at
    // kernel_state.cpp:962-967 -- which never runs, because recompiled_modules_
    // holds only the main title's 233 recompiled TUs.  So the two were done
    // separately, and without the second half the run still printed
    // "Execute(88050800): function not in function table" with the range present.
    // RegisterModule is idempotent (it unregisters a prior batch under the same id)
    // and records the address list so UnregisterModule can clean up later.
    fd->RegisterModule(m->xex_name, m->image.code_base, p.fn);
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Crash capture.
//
// All three handlers are write(2)-only, and the two note helpers with them.
// stdio would take a lock that a thread holding it at the moment of the fault
// will never release, and malloc would do the same; a signal handler that
// deadlocks turns a useful crash log into silence. That is why the buffers here
// are fixed-size and why what() is called only on the terminate path, which is
// not a signal handler.
//
// The anonymous namespace is closed above and reopened at the very bottom
// because `nm` on the original object reports all five of these as GLOBAL 'T'.
// fh1_crash_handler and fh1_terminate_handler are additionally C-linkage, so
// std::set_terminate and signal() can name them without a cast.
// ---------------------------------------------------------------------------

// A one-word state marker. Deliberately not a format string and deliberately
// tiny: this is the first thing written on a fault, so if the process dies one
// instruction later this line is all that exists.
extern "C" void fh1_crash_note(const char* what) {
  if (g_crash_fd < 0 || what == nullptr) {
    return;
  }
  ssize_t ignored = write(g_crash_fd, what, std::strlen(what));
}

// The second marker, for the case where the first handler recorded that it ran
// but not far enough to record why.
extern "C" void fh1_crash_note2(const char* what) {
  if (g_crash_fd < 0 || what == nullptr) {
    return;
  }
  ssize_t ignored = write(g_crash_fd, what, std::strlen(what));
}

extern "C" void fh1_crash_handler(int sig) {
  char line[64];
  const int n = std::snprintf(line, sizeof(line), "SIGNAL %d\n", sig);
  if (n > 0 && g_crash_fd >= 0) {
    ssize_t ignored = write(g_crash_fd, line, static_cast<std::size_t>(n));
  }
  // Re-raise with the default disposition so the exit status still says what
  // happened. Without this the process leaves through our own return and the
  // emulator reports a clean exit, which is exactly the failure mode that made
  // the console death look like an external kill in the first place.
  signal(sig, SIG_DFL);
  raise(sig);
}

extern "C" void fh1_terminate_handler() {
  // Runs for an uncaught exception, so current_exception() is the only safe
  // source of what went wrong. It is not a signal handler, so the try/catch and
  // the rethrow are legal here even though they would not be in fh1_crash_handler.
  const char* what = "unknown";
  try {
    if (std::current_exception()) {
      std::rethrow_exception(std::current_exception());
    }
  } catch (const std::exception& e) {
    what = e.what();
  } catch (...) {
    what = "non-std exception";
  }
  char line[256];
  const int n = std::snprintf(line, sizeof(line), "TERMINATE exception: %s\n", what);
  if (n > 0 && g_crash_fd >= 0) {
    ssize_t ignored = write(g_crash_fd, line, static_cast<std::size_t>(n));
  }
  std::_Exit(1);
}

// UNVERIFIED: the literal. fh1_atexit_marker owns 24 bytes of .rodata
// (.rodata.fh1_atexit_marker.str1.8 is 0x18) which is 23 characters plus a NUL,
// and "fh1: atexit, clean exit" is 23 characters. The length matches; the text
// is a guess and nothing parses it.
//
// This runs on atexit only, which on Windows under TerminateProcess does not
// run at all -- the acceptance harness kills the emulator with taskkill, so
// across a 420-second run this produced zero lines. It is kept because it costs
// nothing and because the day the harness stops using taskkill it is the
// difference between a clean-exit record and no record at all.
void fh1_atexit_marker() {
  if (g_crash_fd < 0) {
    return;
  }
  ssize_t ignored = write(g_crash_fd, "fh1: atexit, clean exit\n", 23);
}

namespace {

// ===========================================================================
// END REIMPLEMENTED REGION 990-1435. The verbatim range 1436-1495 follows:
// fh1_install_crash_handler(), the close of the anonymous namespace, and the
// head of main() up to the failure branch's heartbeat loop.
// ===========================================================================

void fh1_install_crash_handler() {
  g_crash_fd = open("sdmc:/fh1_crash.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (std::FILE* t = std::fopen("sdmc:/fh1_imports.log", "w")) std::fclose(t);
  g_import_fd = open("sdmc:/fh1_imports.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
  for (int sig : {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTERM, SIGTRAP}) {
    signal(sig, fh1_crash_handler);
  }
  std::set_terminate(fh1_terminate_handler);
  atexit(fh1_atexit_marker);
  const char banner[] = "fh1 crash capture installed\n";
  ssize_t ignored = write(g_crash_fd, banner, sizeof(banner) - 1);
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;

  // DIAGNOSTIC BUILD 2026-10-06: turn the SDK's noisy log macros on.
  //
  // Why: every REXKRNL_IMPORT_TRACE / REXKRNL_IMPORT_RESULT / REXXSYS_NOISY_*
  // goes through REX_LOG_NOISY_IMPL, whose whole body is
  //     if (!REXCVAR_GET(log_noisy)) break;
  // and log_noisy is REXCVAR_DEFINE_BOOL(..., false, ...) (core/logging.cpp:45).
  // It has never been enabled, so NO kernel-import call has ever been recorded:
  // the trace file contains zero `REXKRNL` lines in any run to date.  That makes
  // "which kernel import did the guest call, with what, and what did it return"
  // unanswerable from the logs -- which is how a question like "why does thread
  // F8000378 never get scheduled" ends up answered with a guess.
  //
  // SetFlagByName rather than REXCVAR_SET so this does not depend on
  // REXCVAR_DECLARE(bool, log_noisy) being visible from this TU.
  //
  // Must be before sd_install_sdk_sink()'s consumers run, and it must be before
  // Runtime::Setup, which is where the guest starts calling kernel imports.
  ::rex::cvar::SetFlagByName("log_noisy", "true");

  fh1_install_crash_handler();
#if FH1_HOSTPTR_SCAN
  // Truncates sdmc:/fh1_hostptr_scan.log and writes the coverage inventory, as early
  // as the other probes so a short run still leaves a file behind.
  fh1_hostptr_scan::init();
#endif

  // Truncate any previous run so the files only ever describe this boot.
  fh1_trace::sd_truncate();
  if (std::FILE* t = std::fopen("sdmc:/fh1_deko3d.log", "w")) std::fclose(t);

  // Funnel the SDK's own debug log into the trace file BEFORE anything else
  // runs: Runtime::Setup is where we die, and it is otherwise a black box.
  fh1_trace::sd_install_sdk_sink();
  fh1_trace::sd_flush();

  consoleInit(nullptr);
  mark("main entered");
  say("fh1-switch: boot (extdata slim)");
  say("fh1-switch: image base 0x82000000, code base 0x823E0000");

  const char* root = FH1_GAME_ROOT;
  char blob_path[256];
  std::snprintf(blob_path, sizeof(blob_path), "%s/ppc_func_mappings.bin", root);

  std::fprintf(stdout, "fh1-switch: loading dispatch table from %s\n", blob_path);
  std::fflush(stdout);
  consoleUpdate(nullptr);

  std::vector<PPCFuncMapping> tbl;
  mark("opening dispatch table blob");
  if (!LoadAndUnpack(blob_path, fh1_extdata::kHostTable, fh1_extdata::kHostTableSize, tbl)) {
    mark("dispatch table load FAILED - entering heartbeat");
    say("fh1-switch: dispatch table missing/corrupt -- exiting cleanly");
    say("fh1-switch: check that ppc_func_mappings.bin is on the SD card");
    while (appletMainLoop()) {
      consoleUpdate(nullptr);
      svcSleepThread(1000000000ull / 30ull);  // 30 Hz heartbeat
    }
// ===========================================================================
// REIMPLEMENTED REGION -- was original source lines 1496-1699 (204 lines) of
// 1821. This one is the body of main() before the heartbeat loop.
// ===========================================================================
// NOT THE ORIGINAL TEXT, AND NOT EQUIVALENT TO IT. Those 204 lines were never
// read by any tool and are unrecoverable; everything below is new code.
//
// Based on, in decreasing order of how much each constrains the result:
//
//  1. The file's own recovered header comment, lines 18-31, which states the
//     four steps this file performs. That is the specification, and it is
//     recovered text rather than inference.
//  2. out/fh1-trace/main.o. Its .rodata.main.str1.8 holds 2,749 bytes of string
//     literals belonging to main() alone, and they are recovered verbatim in
//     emission order. GCC emits a function's literals in the order it compiles
//     its statements, so the ORDER of those 2,749 bytes is the boot script's
//     order, statement for statement. Every mark(), say() and tracef() below
//     uses a literal from that list, in that order. That is why this region is
//     much less of a guess than the other four: the script is pinned, and only
//     the C++ wrapped around each step is mine.
//  3. The recovered lines on both sides: the failure branch's while loop above,
//     and the LoadXexImage / LaunchModule / heartbeat block below, which
//     requires `runtime` to be in scope, already Set up, and to have a
//     non-null kernel_state() on the path that reaches it.
//  4. The real SDK signatures, read from include/rex/runtime.h,
//     include/rex/image_info.h, include/rex/system/gpu_plugin.h,
//     include/rex/system/static_module_registry.h and include/rex/kernel/init.h.
//
// main() is 0x1340 = 4,928 bytes of code in the original object: a large
// function, consistent with the step list above.
//
// Every inferred behaviour carries a `// UNVERIFIED:` comment at its site.
// ===========================================================================
    say("applet asked us to exit (failure branch)");
    consoleExit(nullptr);
    return 0;
  }

  // Buffers for the formatted lines below. They are declared here, on the
  // success path, rather than once at the top of main, so the failure branch
  // that returns above cannot reach one and neither path can read a buffer the
  // other filled.
  char msg[256];
  mark("dispatch table loaded");
  {
    const std::size_t host_n = fh1_extdata::kHostTableSize;
    tracef("loaded %zu func mappings (host_table=%zu)", tbl.size(), host_n);
    sayf(msg, sizeof(msg), "fh1-switch: loaded %zu func mappings (host_table=%zu)", tbl.size(), host_n);
  }

  // --- the two facades ---------------------------------------------------
  // Same reader, same code path, different blob and different host table. A
  // facade that fails to load is reported and skipped: the main title is still
  // worth running without it, and if the guest really does ask for a missing
  // one, LoadUserModule produces a named error rather than a silent no-op.
  mark("opening facade dispatch tables");
  // REVERSED 2026-10-05. The removal below was a mistake and is undone here.
  //
  // I deleted these two calls after a link reported 8 undefined references to
  // fh1_extdata_{xmedia,speech}::kHostTable. That was measured, but it was measured
  // against the WRONG BUILD SCRIPT: projects/nro-slimming/scripts/proj_link_extdata.sh,
  // which really does compile neither the facade host tables nor the deko3d backend.
  // The active script is generated/ladder/link-trace.sh, and it builds all of it:
  //     kHostTable_xmedia.o OK (682272 B)
  //     kHostTable_speech.o OK (925944 B)
  //     facade archive xmedia: 31312624 B
  //     facade archive speech: 22551564 B
  // A control run of the intact 2026-10-04 NRO then showed the real numbers the
  // original produced, which my build had been silently dropping:
  //     facade xmedia: 19186 mappings loaded, image 88000000-882B0000
  //     facade speech: 31749 mappings loaded, image 89000000-89240000
  //     facades xmedia=ok speech=ok
  // Lesson: "symbol X does not exist" is a statement about the BUILD PATH you just
  // used, not about the project. Confirm which script is live before concluding a
  // facility was never built.
  LoadFacade(g_xmedia, root, fh1_extdata_xmedia::kHostTable,
             fh1_extdata_xmedia::kHostTableSize);
  LoadFacade(g_speech, root, fh1_extdata_speech::kHostTable,
             fh1_extdata_speech::kHostTableSize);
  {
    // UNVERIFIED: the pass/fail word. The recovered literal is
    // "facades xmedia=%s speech=%s" and the object's .bss holds no per-facade
    // status variable, so the status has to be derived here. "FAILED" is used
    // because it is a literal the object does contain.
    const char* xs = g_xmedia.mappings.empty() ? "FAILED" : "ok";
    const char* ss = g_speech.mappings.empty() ? "FAILED" : "ok";
    tracef("facades xmedia=%s speech=%s", xs, ss);
    sayf(msg, sizeof(msg), "fh1-switch: facades xmedia=%s speech=%s", xs, ss);
  }
  // Published only now, after the tables are loaded, so a guest that asks for a
  // facade during SetExecutableModule cannot find a registry entry whose
  // func_mappings pointer is still null.
  rex::system::StaticModuleRegistry::Register("xmediafacade_default.xex", &RegisterXMedia,
                                              &g_xmedia.image);
  rex::system::StaticModuleRegistry::Register("speechfacade_default.xex", &RegisterSpeech,
                                              &g_speech.image);
  mark("facade tables ready");

  // --- the graphics backend ----------------------------------------------
  // The deko3d backend is linked in, so there is no plugin to find and no path
  // to search. What there IS is an ABI handshake: a backend built against a
  // different GpuCreateInfo or IGraphicsSystem would hand back a pointer we
  // would then call through, and refusing to create turns that into a readable
  // message instead of a fault on the first draw call.
  mark("creating deko3d backend");
  std::unique_ptr<rex::system::IGraphicsSystem> graphics;
  {
    // LINK FIX (2026-10-05, measured): the rex_gpu_backend_name() call was removed.
    // It was the 9th of 10 undefined references, and `nm` finds that symbol nowhere
    // in the SDK objects or the guest objects. The sibling calls in the very same
    // block -- rex_gpu_create and rex_gpu_abi_version -- DO resolve, so the deko3d
    // backend object is linked but predates the backend_name() accessor: the same
    // staleness class as the SnapshotThreads() reference below.
    //
    // The ABI HANDSHAKE is kept in full, because that is the safety-relevant part:
    // a backend built against a different GpuCreateInfo or IGraphicsSystem would hand
    // back a pointer we then call through, and refusing to create turns that into a
    // readable message instead of a fault on the first draw call. Only the backend's
    // NAME in the log is lost, and it is a constant anyway ("deko3d").
    const char* backend_name = "deko3d (name unavailable: backend object predates the accessor)";
    const std::uint32_t have = rex_gpu_abi_version();
    const std::uint32_t want = rex::system::kGpuPluginAbiVersion;
    if (backend_name != nullptr) {
      tracef("gpu backend='%s' abi=%u (SDK wants %u)", backend_name, have, want);
      sayf(msg, sizeof(msg), "fh1-switch: gpu backend='%s' abi=%u (SDK wants %u)", backend_name, have, want);
    }
    if (have != want) {
      say("fh1-switch: gpu ABI mismatch, refusing to create");
      trace("gpu ABI mismatch, refusing to create");
    } else {
      rex::system::GpuCreateInfo gi;
      gi.struct_size = sizeof(gi);
      gi.backend = "deko3d";
      graphics.reset(rex_gpu_create(want, &gi));
      if (graphics) {
        mark("deko3d backend created");
        trace("deko3d backend created");
      } else {
        say("fh1-switch: rex_gpu_create returned null");
        trace("rex_gpu_create returned null");
      }
    }
  }

  // --- the runtime -------------------------------------------------------
  // root is the SD-card directory the VFS mounts as game: and d:. Everything
  // the guest opens after this is resolved through it, which is why the XEX
  // path below is the guest-visible "d:\default.xex" and not the SD path.
  sayf(msg, sizeof(msg), "fh1-switch: opening runtime at %s", root);
  tracef("opening runtime at %s", root);
  rex::Runtime runtime{std::string(root)};

  // A fresh PPCImageInfo rather than the codegen-emitted PPCImageConfig: that
  // symbol lives in pinyon_shift_init.o, the very object this build exists to
  // keep out of the link. Same four layout numbers, same register hook, one
  // field pointing at our heap table instead of the 6.4 MB static one.
  rex::PPCImageInfo image;
  image.code_base = static_cast<std::uint32_t>(REX_CODE_BASE);
  image.code_size = static_cast<std::uint32_t>(REX_CODE_SIZE);
  image.image_base = static_cast<std::uint32_t>(REX_IMAGE_BASE);
  image.image_size = static_cast<std::uint32_t>(REX_IMAGE_SIZE);
  image.rexcrt_heap = REXCRT_HEAP != 0;
  image.func_mappings = tbl.data();
  image.register_modules = &RegisterRecompiledModules;

  // kernel_init is what turns KernelState from a struct into a running kernel,
  // and the recompiled-module registry it fills is the precondition for
  // LoadUserModule taking the recompiled path for a facade.
  rex::RuntimeConfig config;
  config.graphics = std::move(graphics);
  config.kernel_init = &rex::kernel::InitializeKernel;

  mark("entering rex::Runtime::Setup");
  fh1_trace::sd_flush();
  // std::move is required, not stylistic: Setup() takes RuntimeConfig BY VALUE
  // (include/rex/runtime.h:158) and RuntimeConfig owns a unique_ptr, so it has
  // no copy constructor. Passing it as an lvalue is a hard error, not a
  // warning.
  const rex::X_STATUS setup = runtime.Setup(image, std::move(config));
  tracef("Setup -> 0x%08X", static_cast<unsigned>(setup));
  sayf(msg, sizeof(msg), "fh1-switch: Setup -> 0x%08X", static_cast<unsigned>(setup));
  mark("rex::Runtime::Setup returned");
  fh1_trace::sd_flush();

  if (XFAILED(setup)) {
    // Stay on screen rather than exiting. The reason is already in the SDK's own
    // log by this point -- sd_install_sdk_sink put it there before Setup was
    // called -- and taking the failure-branch exit above would replace a
    // readable log with a silent close.
    say("fh1-switch: setup failed; staying on screen with the reason above");
  } else {
    // Can the host's own filesystem see the game directory? This answers a
    // question the guest VFS cannot. If the SD card is not mounted the way we
    // think, every guest open fails with a path error that names a guest path
    // and not the host one that actually went wrong.
    if (DIR* d = opendir(root)) {
      tracef("PROBE opendir(\"%s\") = %p", root, static_cast<void*>(d));
      int entries = 0;
      while (struct dirent* de = readdir(d)) {
        tracef("PROBE entry[%d] = %s", entries, de->d_name);
        ++entries;
      }
      closedir(d);
      tracef("PROBE readdir -> %d entries", entries);
    } else {
      trace("PROBE opendir FAILED (this is why the guest VFS is empty)");
    }
    fh1_trace::sd_flush();

    // And can the host open the XEX under the guest-visible name it is about to
    // be loaded as? One fopen here separates "the file is not there" from
    // "Setup could not mount it", which look identical from LoadXexImage.
    // The extra braces are not decoration. The verbatim lines that follow are
    // indented for a block two levels deeper than the one this sits in, and
    // re-indenting recovered text is exactly the thing this file must not do --
    // so the block is opened here instead.
    {
      char xex_path[256];
      std::snprintf(xex_path, sizeof(xex_path), "%s/default.xex", root);
      if (std::FILE* probe = std::fopen(xex_path, "rb")) {
        long bytes = -1;
        if (std::fseek(probe, 0, SEEK_END) == 0) {
          bytes = std::ftell(probe);
        }
        std::fclose(probe);
        tracef("PROBE fopen(default.xex) OK, %ld bytes", bytes);
      } else {

// ===========================================================================
// END REIMPLEMENTED REGION 1496-1699. The verbatim range 1700-1821 follows:
// it closes the else above, then runs LoadXexImage, LaunchModule and the
// heartbeat loop.
// ===========================================================================

        trace("PROBE fopen(default.xex) FAILED");
      }
      fh1_trace::sd_flush();
    }
    // Setup only prepares the runtime; the guest has not run a single
    // instruction yet. LoadXexImage resolves `path` through the guest VFS
    // (kernel_state_->file_system()->ResolvePath), so it wants a guest-visible
    // name -- the data root is mounted with `game:` and `d:` pointing at it.
    mark("Setup ok -> LoadXexImage");
    fh1_trace::sd_flush();
    const rex::X_STATUS xex_status = runtime.LoadXexImage("d:\\default.xex");
    tracef("LoadXexImage -> 0x%08X", static_cast<unsigned>(xex_status));
    mark("LoadXexImage returned");
    fh1_trace::sd_flush();

    if (!XFAILED(xex_status)) {
      mark("XEX loaded -> LaunchModule");
      fh1_trace::sd_flush();
      // LaunchModule = PrepareModuleLaunch (creates the guest main thread
      // suspended) + Resume(). It is the first point where recompiled guest
      // code actually executes through PPCFunc with virtual_membase() as base.
      auto thread = runtime.LaunchModule();
      fh1_trace::sd_flush();
      if (thread) {
        mark("GUEST MAIN THREAD LAUNCHED");
        say("fh1-switch: guest main thread launched");
      } else {
        mark("LaunchModule returned null");
        say("fh1-switch: LaunchModule failed - see the SDK error above");
      }
    } else {
      mark("LoadXexImage FAILED - guest not started");
      say("fh1-switch: could not load the XEX; guest not started");
    }
  }

  unsigned frames = 0;
  mark("entering heartbeat loop");
  int first_tick = 1;
  while (appletMainLoop()) {
    consoleUpdate(nullptr);
    svcSleepThread(1000000000ull / 30ull);
    if (first_tick) {
      // First frame, not first second: the run is too short for the 30-frame
      // period to be reliable.
      dump_import_ring("first-tick");
      first_tick = 0;
    }
    if (++frames % 30 == 0) {
      std::fprintf(stdout, "fh1-switch: alive %u s\n", frames / 30);
      std::fflush(stdout);
      consoleUpdate(nullptr);
      tracef("alive %u s", frames / 30);
      // The guest may have stopped between two heartbeats, so the ring is the
      // only record of what it was doing. Dumping it to its own file (not the
      // batched trace) means it survives the same way the crash probes do.
      dump_import_ring("heartbeat");
      // The whole-run per-name table, on the same cadence and for the same
      // reason. Neither exit path (signal handler, atexit) can be relied on
      // here: the harness kills the emulator, and that is a hard terminate on
      // Windows, not a signal.
      if (g_import_fd >= 0) {
        dump_import_totals(g_import_fd);
      }
      // Give the two facades their module ranges before anything can dispatch into
      // them.  Runs once, on the first beat where a kernel state exists -- see
      // EnsureFacadeModuleRanges for the two earlier places that were tried and
      // why neither of them can work.
      EnsureFacadeModuleRanges(runtime.kernel_state());
      dump_thread_states(runtime.kernel_state(), "heartbeat");
#if FH1_HOSTPTR_SCAN
      // Where are host pointers stored in guest memory?  The leaked value appears in
      // none of this project's logs, which is the whole reason for an in-tree probe.
      // A full ranked report on pass 1 and every 60th pass, one count-only line
      // otherwise, so a 1 Hz scanner that finds 50,000 leaks does not write 50,000
      // lines per second.
      // The null check is load-bearing: the loop above is reached even when Setup
      // failed, and kernel_state() is not populated on that path.  dump_thread_states
      // checks it internally, which is why the call above needs none.
      if (auto* ks = runtime.kernel_state()) {
        fh1_hostptr_scan::tick(ks->memory(), "heartbeat");
      }
#endif
#if FH1_HANDLE_CENSUS
      // Were F80003F8 / F8000404 ever allocated?  This prints one summary line on
      // every heartbeat unconditionally, plus a full report (sorted gap list and a
      // named verdict per handle) on pass 1 and every 30th pass, so a run that finds
      // nothing still leaves evidence that the census ran.  Same null guard as above:
      // the heartbeat is reached even when Setup failed.
      if (auto* ks = runtime.kernel_state()) {
        fh1_handle_census::tick(ks, "heartbeat");
      }
#endif
#if FH1_GUEST_GAP
      // Who thinks the unbacked guest range 0x30026000-0x3006A000 exists?  This is the
      // one question the fault stream could not answer on its own: Eden reports WHICH
      // addresses faulted but not which guest field holds the pointer, and the MMAN place
      // log only says the host never backed those pages.  Same null guard as above.
      if (auto* ks = runtime.kernel_state()) {
        fh1_guest_gap::tick(ks->memory(), "heartbeat");
      }
#endif
#if FH1_CALL_CENSUS
      // Counters are in pinyon_shift_pch.h; this only reports them.  Placed here, on
      // the heartbeat, because the harness kills the emulator with taskkill and
      // TerminateProcess runs neither atexit nor signal handlers.
      fh1_watch_report(frames / 30u,
                       (fh1_trace::sd_now() - fh1_trace::sd_tick0()) / 1000000ull);
      fh1_pc_report();
      fh1_walk_report();
      // The sweep ring is flushed HERE, once per beat, and never from
      // fh1_sweep_probe. That separation is not a style choice: the first
      // version wrote to the SD card inline from REX_LOAD_U32 and the guest died
      // at t=32.7 s, where the walk starts, while the identical build without
      // that write ran the full 120 s. ~230 records/second, each a synchronous
      // file write plus flush, is enough to change the measurement.
      fh1_sweep_report();
      fh1_cbcc58_report();
#endif
#if FH1_WAITER_SEARCH
      // Same reason as the call census: the stall path only fires when a thread is
      // already frozen, so the queue's terminal state has to come from the heartbeat.
      if (auto* ks = runtime.kernel_state()) {
        // Hand the guest-side hook the Memory object so it can query page
        // state at CALL time rather than at heartbeat time -- the two can
        // differ, and the difference is the whole measurement.  Until this
        // first runs the hook reports 0xEE (undetermined) rather than
        // guessing a commit state.
        g_str_mem = ks->memory();
        fh1_waiter_search_job_queue_tick(ks->memory());
        // Once per process: find whatever holds a pointer to the static dispatch
        // tables the deadlocking slot writer lives in. Self-guarded, so calling it
        // on every beat costs one relaxed atomic load after the first.
        fh1_table_ptr_scan_once(ks->memory());
        fh1_handle_table_dump(ks->memory());
        fh1_boot_gate_report(ks->memory());
        // The global the two hottest functions (31,022 calls) dereference.  Reads
        // one word and, only if that word is a readable pointer, eight table
        // entries -- so the cost is a handful of TranslateVirtual lookups per beat.
        fh1_hot_global_report(ks->memory());
        // One byte at a fixed guest address, the whole bound of the BE4 poll in
        // sub_824843E8. Same reason as the reports above: the harness kills the
        // emulator, so nothing downstream of this beat gets a second chance.
        fh1_spinflag_report(ks->memory());
        // The pointer the guest hands to its string parser (sub_82CFC530). The word
          // 'hashing' in an earlier version of this comment was wrong and is
          // retracted: that function is a parser whose return value selects a
          // record, and whether its argument is text was never established.
        // function.  Flushed HERE and never from the capture path: a synchronous
        // SD write inside that loop is what killed the first version of the sweep
        // probe, and repeating that mistake to answer this question would be the
        // wrong trade.
        fh1_str_report(ks->memory());
      }
#endif
    }
  }
  mark("appletMainLoop returned false -> exiting");

  say("fh1-switch: applet asked us to exit");
  consoleExit(nullptr);
  return 0;
}
