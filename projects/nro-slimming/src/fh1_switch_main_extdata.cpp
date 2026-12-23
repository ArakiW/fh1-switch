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

#include <pthread.h>

#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <chrono>
#include <exception>
#include <typeinfo>
#include <utility>
#include <vector>

#include <rex/memory/guest_watch.h>
// cutJV (2026-10-24): the address-kind diagnostic's compile-time switch.
// Included explicitly so the heartbeat's `#if FH1_ADDR_KIND` cannot silently
// evaluate to 0 in a unit that never saw the definition.
#include <rex/memory/addr_kind.h>
#include <rex/runtime.h>
#include <rex/thread/mutex.h>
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
// cutJX (2026-10-24): the dedicated context-leak scan has its OWN switch.
// It defaults to FH1_HOSTPTR_SCAN so that a build which already ships the
// host-pointer probe also ships this one without any build-system edit, and
// the two TUs that need the macro (this file and fh1_hostptr_scan.cpp) then
// always agree.  At RUN time it is off unless sdmc:/fh1_ctxleak.cfg says
// on=1, so the A/B artefact carries the code but never runs it.
#ifndef FH1_CTXLEAK_SCAN
#define FH1_CTXLEAK_SCAN FH1_HOSTPTR_SCAN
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

// cutJX (2026-10-24): the dedicated context-leak scan.  Its own compile-time
// switch (FH1_CTXLEAK_SCAN, in fh1_hostptr_scan.cpp) and its own runtime
// switch (sdmc:/fh1_ctxleak.cfg with on=1), so the A/B artefact carries the
// code but never runs it.
namespace fh1_ctxleak_scan {
void init();
void tick(rex::memory::Memory* mem, rex::system::KernelState* ks, const char* why);
}  // namespace fh1_ctxleak_scan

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
// The RtlLeaveCriticalSection step probe, which lives in the SDK.
//
// rexglue's src/kernel/xboxkrnl/xboxkrnl_rtl.cpp records a step marker in
// RtlLeaveCriticalSection_entry and keeps the last 32 of them in a lock-free
// ring.  The guest's worker thread is parked inside that call, and the ring
// says which of the two mutexes on that path it is waiting for.  This side
// only reads the ring out of a process that is about to be killed.
//
// WEAK on purpose.  Some builds link the PREBUILT SDK archive, whose
// xboxkrnl_rtl.o predates the probe, and a strong undefined reference there
// is a link error with no diagnostic value.  A weak reference resolves to the
// null address instead, and the call site checks for it.
extern "C" void fh1_cs_leave_probe_dump() __attribute__((weak));

// The wait / event observation dump (SDK: src/system/xobject.cpp).  Same weak
// trick and the same reason: it reads the SDK's table of waits that entered
// and never returned, plus the guest-visible dispatch header of every object
// that was set or waited on.  The harness ends a run with taskkill, and
// Windows TerminateProcess runs neither atexit handlers nor signal handlers,
// so a dump wired to those produces nothing.
//
// WEAK: the prebuilt SDK archive predates the probe, and a strong undefined
// reference there is a link error with no diagnostic value.  A weak reference
// resolves to the null address instead, and the call site checks for it.
extern "C" void fh1_wait_probe_dump() __attribute__((weak));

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

void fh1_tblwalk_enter(std::uint8_t* base, std::uint32_t start, std::uint32_t r20) {
  (void)base;
  (void)start;
  (void)r20;
}

void fh1_tblwalk_probe(std::uint8_t* base, std::uint32_t cur, std::uint32_t end) {
  (void)base;
  (void)cur;
  (void)end;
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
  // cutFO: 512 bytes was not enough.  A longer report was truncated mid-word and
  // the newline was cut with it, so the next report was glued onto the truncated
  // one after a NUL byte -- which is exactly how a live census looks like a
  // census that died half way through a run.
  char buf[8192];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) {
    if (n > static_cast<int>(sizeof(buf))) {
      // Say so instead of shipping a report that looks complete but is not.
      n = static_cast<int>(sizeof(buf));
      (void)!write(fd, "*** REPORT TRUNCATED AT 8191 B -- THE REST IS MISSING ***\n",
                   54);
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

// M2_PROBE xstart.entry -- sink for the guest-side entry probe.
//
// The guest's xstart is entered twice but the host's own entry sites only
// account for one of them, so the probe has to live in the guest.  It is
// declared with a local extern "C" in recomp.167.cpp so the shared PCH
// (and therefore the other 233 recomp TUs) stay untouched.
//
// Record here, print from the heartbeat: the probe must never write to the
// SD card from the guest's execution path.
static constexpr std::uint32_t kXstartProbeMax = 16u;
static std::atomic<std::uint32_t> g_xstart_probe_n{0};
static std::atomic<std::uint32_t> g_xstart_probe_lr[kXstartProbeMax];
static std::atomic<std::uint32_t> g_xstart_probe_disp[kXstartProbeMax];

// M2_PROBE ctorwalk.entry -- sink for the walker probe.
//
// Same discipline as the xstart probe: record in the guest, print from
// the heartbeat, never write to the SD card from the guest's path.
static constexpr std::uint32_t kCtorWalkProbeMax = 16u;
static std::atomic<std::uint32_t> g_ctorwalk_probe_n{0};
static std::atomic<std::uint32_t> g_ctorwalk_probe_lr[kCtorWalkProbeMax];
static std::atomic<std::uint32_t> g_ctorwalk_probe_disp[kCtorWalkProbeMax];

extern "C" void fh1_ctorwalk_entry_probe(std::uint32_t lr, std::uint32_t disp) {
  const std::uint32_t n = g_ctorwalk_probe_n.fetch_add(1u, std::memory_order_relaxed);
  if (n < kCtorWalkProbeMax) {
    g_ctorwalk_probe_lr[n].store(lr, std::memory_order_relaxed);
    g_ctorwalk_probe_disp[n].store(disp, std::memory_order_relaxed);
  }
}

extern "C" void fh1_xstart_entry_probe(std::uint32_t lr, std::uint32_t disp) {
  const std::uint32_t n = g_xstart_probe_n.fetch_add(1u, std::memory_order_relaxed);
  if (n < kXstartProbeMax) {
    g_xstart_probe_lr[n].store(lr, std::memory_order_relaxed);
    g_xstart_probe_disp[n].store(disp, std::memory_order_relaxed);
  }
}

// EVERY indirect dispatch target, 2026-10-20.
//
// WHY.  g_all_indirect counts the dispatches but not their destinations, so a
// run could say "7 indirect calls" without saying where they went.  There
// are only SEVEN of them in a whole run, which makes them the cheapest
// possible discriminator between the two remaining hypotheses for the
// guest's second entry into its own entry point:
//
//   (a) the guest branches to 0x82A6FBC0 (or one of its 12 interior
//       re-entry labels) through an indirect dispatch -- then one of the
//       recorded targets IS an xstart address;
//   (b) the guest calls it directly -- then no recorded target is an
//       xstart address, and the "zero direct call sites" claim has to be
//       re-checked.
//
// The xstart window has its own counter, so the answer does not depend on
// reading the ring at all.  Cost on the dispatch path: one compare and,
// for the first 64 dispatches of the run, one store.  No I/O here; the
// heartbeat prints it.
static constexpr std::uint32_t kAllRing = 64u;
static std::atomic<std::uint32_t> g_all_ring[kAllRing];
static std::atomic<std::uint32_t> g_xstart_alias_hits{0};
static constexpr std::uint32_t kXstartLo = 0x82A6FBC0u;
static constexpr std::uint32_t kXstartHi = 0x82A6FD68u;

[[gnu::noinline]] void fh1_watch::Count(std::uint32_t target) {
  const std::uint32_t seq = fh1_watch::g_all_indirect.fetch_add(1u, std::memory_order_relaxed);
  const std::uint32_t seq_n = seq + 1u;
  if (seq_n <= kAllRing) {
    g_all_ring[seq_n - 1u].store(target, std::memory_order_relaxed);
  }
  if (target >= kXstartLo && target <= kXstartHi) {
    g_xstart_alias_hits.fetch_add(1u, std::memory_order_relaxed);
  }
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
// cutEL: the HOST THREAD that produced each sample.  The ring is global, so
// without this the samples of every guest thread are interleaved and a
// merely HOT function looks like the place a thread is stuck.
std::uint32_t g_ring_tid[kPcRing] = {};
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

    // ---- fnw77: WHO WALKS THE CONSTRUCTOR TABLE, AND HOW OFTEN ----------
    //
    // THE QUESTION.  sub_8315E8A8 (the ctor that creates the semaphore into slot
    // 0x832E6404) is measured at entries=2, so the semaphore is created twice and
    // the slot is overwritten between the two creations.  The main thread then
    // waits on the FIRST handle while the worker releases the SECOND.  The whole
    // bug reduces to one question: WHO calls sub_8315E8A8 twice?
    //
    // WHAT IS ALREADY PROVEN STATICALLY (2026-10-19, all big-endian, all with a
    // positive control):
    //
    //  * The walker is sub_82A7C738 (recomp.159.cpp:18708).  It walks TWO tables:
    //      Table1  [0x8321D7B4, 0x8321D7CC)  =  6 entries  (loop @0x82A7C788,
    //             indirect call's return address is 0x82A7C7A4) -- walked FIRST,
    //             and its loop checks r3 != 0 and aborts the whole walk;
    //      Table2  [0x831F0010, 0x8321D7B0)  =  46568 entries (loop @0x82A7C7D4,
    //             indirect call's return address is 0x82A7C7F0) -- walked SECOND,
    //             and its loop does NOT check r3.
    //  * Table2 has 10075 non-zero entries and NOT ONE repeated value, so the
    //    table cannot call the same ctor twice by itself.
    //  * sub_8315E8A8 IS a Table2 entry: index 7679 (16.49% through the table).
    //  * The walker has exactly ONE static call site in the whole recomp tree:
    //    xstart at recomp.167.cpp:18074.  xstart itself has ZERO static call
    //    sites, so xstart is the guest module entry point and the HOST calls it.
    //  * sub_8255AE80 -- the function that starts the worker and then waits on
    //    the slot -- is NOT in either table.  It has exactly one static call
    //    site: sub_8255EB08 at recomp.201.cpp:3653.
    //
    // THE CONTRADICTION THAT NEEDS A RUNTIME COUNT.  xstart calls sub_82A6F9D8
    // at line 18049 and only reaches the table walk at line 18074.  If the main
    // thread is parked inside sub_82A6F9D8's chain, xstart never reaches the
    // walk, yet sub_8315E8A8 demonstrably ran.  So the table must be walked
    // from somewhere else, or more than once.  The ONLY measurement that
    // settles it is the walker's own entry count.
    //
    // ROW SEMANTICS.  FH1_CALL_CENSUS=1 puts FH1_PC_SAMPLE(#name, base) inside
    // the DEFINE_REX_FUNC forwarder, so entries= is the TRUE number of entries
    // into that guest function -- including entries made through the ctor
    // table's indirect call, which is a plain call of the registered forwarder.
    // Every name below was verified to exist as a real DEFINE_REX_FUNC in the
    // recomp tree BEFORE being added, because a name that does not exist prints
    // a permanently-zero row that reads exactly like a measurement.
    {"sub_82A7C738", "fnw77 THE KEY: the ctor-table walker -- entries = times the table was walked"},
    {"xstart", "fnw77: the guest module entry point -- entries = times the host entered it"},
    {"sub_8255EB08", "fnw77: calls sub_8255AE80 directly (recomp.201.cpp:3653)"},
    {"sub_8255AE80", "fnw77: starts worker sub_8255AE10, then waits on slot 0x832E6404"},
    {"sub_82A6F9D8", "fnw77: xstart's call at line 18049, BEFORE the table walk at 18074"},
    {"sub_82A7CA40", "fnw77: xstart's call at line 18039"},
    {"sub_82A838A0", "fnw77: xstart's call at line 18064"},
    {"sub_82A7C818", "fnw77: xstart's call at line 18068"},
    // fnw81: the four guest functions whose TAIL BRANCH lands inside the
    // xstart body (0x82A6FBC0-0x82A6FD68).  Found by decoding every bl/b
    // in the decrypted image: 387599 bl + 243477 b, of which exactly seven
    // branch into that window.  0x828EDBC4 -> 0x82A6FBC8 is the only one
    // that re-runs all four xstart callees AND the global-constructor
    // table walk, so it is the candidate for the second init pass.
    {"sub_828EDB28", "fnw81: holds b 0x82A6FBC8 (tail branch INTO xstart)"},
    {"sub_828EDC98", "fnw81: holds b 0x82A6FD2C/0x82A6FCC8/0x82A6FD44"},
    {"sub_829D5BD0", "fnw81: holds b 0x82A6FC6C"},
    {"sub_829D6C90", "fnw81: holds b 0x82A6FD50"},
    // fnw89: the 12-byte pool at 0x83487978 (4096 entries, 6 u16 each) and the
    // 4-entry table at 0x83487954.  These are the functions the static
    // enumeration (eden-test/_scratch/cutR-writers3.py) found to touch the
    // pool, plus the spinner's caller chain.  The entry counts are the
    // discriminator the parent asked for: a function that runs ONCE is a
    // startup initialiser, a function that runs thousands of times is in the
    // per-attempt path.
    {"sub_82CBCC58", "fnw89: THE SPINNER -- pool[page].f6 = f6+1 (recomp.64)"},
    {"sub_82449608", "fnw89: the spinner's only caller (recomp.82)"},
    {"sub_8255AE10", "fnw89: the worker thread body"},
    {"sub_82CC5E58", "fnw89: ONE-TIME pool+table initialiser (recomp.0)"},
    {"sub_824090B0", "fnw89: the GUARDED caller of sub_82CC5E58 (recomp.75)"},
    {"sub_82CBC8B8", "fnw89: 4-entry TABLE initialiser (recomp.52)"},
    {"sub_82CC5F48", "fnw89: FULL 12-byte entry re-init, writes f6 (recomp.74)"},
    {"sub_82410630", "fnw89: single entry, f6 = f6-1 (recomp.137)"},
    {"sub_8240ACB0", "fnw89: the caller of sub_82410630 (recomp.216)"},
    {"sub_8240AC00", "fnw89: the localisation singleton (recomp.227)"},
    {"sub_82CBC9F8", "fnw89: pool f10 + table (recomp.50)"},
    {"sub_82CBC940", "fnw89: pool f10/f0 (recomp.170)"},
    {"sub_82CBCB40", "fnw89: 4-entry table (recomp.119)"},
    {"sub_82CBCDC8", "fnw89: pool f2 (recomp.198)"},

    // ---- fnw90: THE WORKER'S CYCLE, measured at runtime (2026-10-22) ----
    //
    // The heartbeat thread snapshot puts the worker thread (guest object
    // 30033018, entry sub_8255AE10) at guest PC 0x824713FC, which resolves to
    // sub_82470CB0 + 0x74C == `bl __imp__RtlLeaveCriticalSection`
    // (pinyon_shift_recomp.134.cpp:1896).  The PC ROTATES across heartbeats
    // (0x824713FC x7, 0x8240AD08 x2, 0x82410698 x2 ...), and the SDK's own
    // critical-section step probe completes full 0->7 cycles, so the worker is
    // LOOPING, not blocked on a mutex.
    //
    // Static trace (recomp.133.cpp): sub_8255AE10's tail after loc_8255AE3C is
    // straight-line, so the release (__imp__NtReleaseSemaphore via
    // sub_82474F98) is DEAD CODE unless sub_824843E8 returns -- and it does not
    // (census: sub_824843E8 = 1, sub_823ED888 = 0).
    //
    // These rows exist to answer the next question: is the loop the worker is
    // inside bounded, and is the guard that was supposed to bound it one-shot?
    // sub_82CC3458 > 1 refutes the "one-shot" reading.
    {"sub_82CC3458", "fnw90: the 128-iteration loop the worker is inside (back edge recomp.93.cpp:26749)"},
    {"sub_82479E28", "fnw90: the ONE-SHOT guarded initialiser for sub_82CC3458 (recomp.205.cpp:1072)"},
    {"sub_82470CB0", "fnw90: holds the worker's PC (CS leave at +0x74C)"},
    {"sub_82471558", "fnw90: member of the worker's 10-function cycle"},
    {"sub_823E8428", "fnw90: member of the worker's 10-function cycle"},
    {"sub_82CC1A00", "fnw90: member of the worker's 10-function cycle"},
    {"sub_82CC1210", "fnw90: member of the worker's 10-function cycle"},
    {"sub_82A6D870", "fnw90: member of the worker's 10-function cycle"},

    // ---- fnw91: THE CALLS AFTER THE 128-ITERATION LOOP (2026-10-22) ----
    //
    // Measured (fnwH1, 8 rounds, new instrument): sub_82CC1A00 -- the per-node
    // work inside sub_82CC3458's bounded 128-iteration walk -- reads 128 in the
    // rounds that get furthest (fnwH1-03/-04/-06) and 26 in one that does not
    // (fnwH1-05).  So there are TWO distinct stall shapes:
    //   A) the loop COMPLETES (128) and the block is after it
    //   B) the loop does NOT complete (26) and the block is inside one iteration
    // and both shapes occur, which is why some rounds never even reach the
    // launcher.
    //
    // These rows cover every CALL site from the loop's fall-through
    // (recomp.93.cpp:26751) to the end of the function, so one relink pins
    // shape A to a single callee.  A row reading 0 means the block is BEFORE
    // that call; the first row that reads non-zero is where execution got to.
    {"sub_824683B0", "fnw91: first call AFTER the 128-loop (x3, recomp.93.cpp:26769/77/85)"},
    {"sub_82411478", "fnw91: body of the 8-iteration loop that follows (recomp.93.cpp:26832)"},
    {"sub_82CD6FD8", "fnw91: after the 8-loop (recomp.93.cpp:26946)"},
    {"sub_82CD79B0", "fnw91: after the 8-loop (recomp.93.cpp:26958)"},
    {"sub_823FD208", "fnw91: (recomp.93.cpp:27014)"},
    {"sub_82CFCA38", "fnw91: (recomp.93.cpp:27095)"},
    {"sub_82CE5160", "fnw91: (recomp.93.cpp:27168)"},
    {"sub_826E1B10", "fnw91: (recomp.93.cpp:27190)"},
    {"sub_82D7BE30", "fnw91: (recomp.93.cpp:27198/27214/27271)"},
    {"sub_82D82238", "fnw91: (recomp.93.cpp:27206)"},
    {"sub_823E9AF8", "fnw91: (recomp.93.cpp:27231)"},
    {"sub_82D842F8", "fnw91: (recomp.93.cpp:27257)"},
    {"sub_82DE7330", "fnw91: (recomp.93.cpp:27263)"},
    {"sub_823E4818", "fnw91: (recomp.93.cpp:27316/27353)"},
    {"sub_82CE20B0", "fnw91: (recomp.93.cpp:27365)"},
};
static constexpr int kFnWatchCount = int(sizeof(kFnWatch) / sizeof(kFnWatch[0]));
static std::atomic<std::uint32_t> g_fn_watch_hits[kFnWatchCount];

// ---------------------------------------------------------------------------
// cutAI (2026-10-22): THREAD ATTRIBUTION for the push/pop pair.
//
// WHY.  The census says how many times each guest function ran, but not on
// WHICH thread.  The question Hunt B has to answer is exactly that: the pool's
// PUSH side (sub_8240A848) and its POP side (sub_8240ACB0) both end up in the
// same Y object, and the design only works if they run on different threads.
// Counting them per thread answers it at runtime, with no extra guest call.
//
// HOW.  The thread identity is the host pthread id, taken with pthread_self()
// inside the census hook.  Each watched function gets a small table of
// (thread id, count) buckets; the table is printed on the heartbeat next to
// the cumulative counts, so the two can be read side by side.
//
// COST.  Eight extra strcmp calls per guest function entry, on top of the
// kFnWatchCount strcmps the hook already does.  No I/O, no lock, no change to
// any guest register, address or branch.
// ---------------------------------------------------------------------------
namespace {
constexpr int kThreadWatchCount = 10;
constexpr int kThreadBuckets = 8;
const char* const kThreadWatchNames[kThreadWatchCount] = {
    "sub_8240A848",  // PUSH   -- the Y object's vtable+0x0C
    "sub_8240ACB0",  // POP    -- the Y object's vtable+0x08
    "sub_82CBCC58",  // THE SPINNER -- pool[page].f6 = f6+1
    "sub_8240A938",  // the X object's vtable+0x0C (the producer method)
    "sub_8255AE10",  // the worker thread body
    "sub_824843E8",  // the worker thread's work function
    "sub_8240AC00",  // the singleton wrapper (X vtable+0x08)
    "sub_82C0F6C0",  // the trampoline that tail-calls the singleton
    // cutAI (2026-10-22): THE PRODUCER AND THE CONSUMER ENTRY POINTS.
    // sub_823F3430 is the ONLY caller of sub_82CBE6A8 (which dispatches the Y
    // object's vtable+0x0C, the PUSH), and sub_823F2FE8 is the ONLY caller of
    // sub_82CBE610 (which dispatches the Y object's vtable+0x08, the POP).
    // BOTH have ZERO static callers, so both are reached only through an
    // indirect call -- i.e. the game registers them as callbacks.  Which
    // thread runs each of them is the question the deadlock turns on.
    "sub_823F3430",  // THE PRODUCER ENTRY (push side)
    "sub_823F2FE8",  // THE CONSUMER ENTRY (pop side)
};
std::atomic<std::uint32_t> g_thread_watch_tid[kThreadWatchCount][kThreadBuckets];
std::atomic<std::uint32_t> g_thread_watch_count[kThreadWatchCount][kThreadBuckets];
}  // namespace

// ---------------------------------------------------------------------------
// cutBR: the stalling linked-list walk in sub_82470CB0 (recomp.134.cpp:1797).
//
// WHY.  The worker's guest PC is 0x824713FC, which is inside sub_82470CB0's
// list walk, and that walk only ends on `r10 == r11` (tail sentinel) or
// `r9 <= r8` (size limit).  Neither fires, and the CHAINPROBE rows show the
// chain is a CYCLE (640 rows, 33 distinct nodes, a tight 5-6 node loop).
// The pool is built by the guest AT RUNTIME, so the original XEX image cannot
// tell us what those four registers hold -- only a runtime probe can.
//
// WHAT.  fh1_loop_tick records (r11, r10, r8, r9) at the loop head in a
// lock-free ring; fh1_loop_done counts walks that actually TERMINATED.
//   ticks huge, done == 0  =>  the walk never terminates.  That is the deadlock.
//   done > 0                =>  walks do finish and the stall is elsewhere.
//
// COST.  One relaxed atomic increment plus four atomic stores per iteration.
// No lock, no I/O, and no guest register, address or branch is touched.
//
// The ring is a seqlock: the writer bumps the slot's sequence to odd, writes,
// bumps it to even; the reader takes the sequence before and after and drops
// the slot if it changed.  A plain struct array would tear, and a torn read
// here would look exactly like a plausible answer.
// ---------------------------------------------------------------------------
namespace {
struct LoopSlot {
  std::atomic<std::uint32_t> seq{0};
  std::atomic<std::uint64_t> a{0};  // r11 | r10 << 32
  std::atomic<std::uint64_t> b{0};  // r8  | r9  << 32
};
constexpr int kLoopRing = 32;
LoopSlot g_loop_ring[kLoopRing];
std::atomic<std::uint32_t> g_loop_pos{0};
std::atomic<std::uint32_t> g_loop_ticks{0};
std::atomic<std::uint32_t> g_loop_dones{0};
}  // namespace

void fh1_loop_tick(std::uint8_t* base, std::uint32_t r11, std::uint32_t r10,
                   std::uint32_t r8, std::uint32_t r9) {
  (void)base;
  const std::uint32_t pos = g_loop_pos.fetch_add(1u, std::memory_order_relaxed) % kLoopRing;
  LoopSlot& s = g_loop_ring[pos];
  s.seq.fetch_add(1u, std::memory_order_acq_rel);
  s.a.store((static_cast<std::uint64_t>(r11) | (static_cast<std::uint64_t>(r10) << 32)),
            std::memory_order_relaxed);
  s.b.store((static_cast<std::uint64_t>(r8) | (static_cast<std::uint64_t>(r9) << 32)),
            std::memory_order_relaxed);
  s.seq.fetch_add(1u, std::memory_order_release);
  g_loop_ticks.fetch_add(1u, std::memory_order_relaxed);
}

void fh1_loop_done(std::uint8_t* base) {
  (void)base;
  g_loop_dones.fetch_add(1u, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// cutBX: the memcpys in sub_82CC1210 (recomp.109.cpp:27089-27120).
//
// THIS is where the worker actually spins.  Loop A is an 8-byte-granular
// copy:
//
//     r11 = *(u32*)r31          source cursor
//     r9  = *(u32*)(r31+4)      END pointer
//     r10 = r30                 destination cursor
//   loc_82CC12A0:  cmplw r11,r9 ; bne loc_82CC1280     <-- the ONLY exit
//   loc_82CC1280:  *(r10) = *(r11) ; *(r10+4) = *(r11+4)
//   loc_82CC1298:  r11 += 8 ; r10 += 8
//
// The copy ends only when the source cursor lands EXACTLY on the end
// pointer.  The cursor advances by 8, so an end pointer that is not 8-aligned
// relative to the start can never be hit: the copy runs off the end, writes
// past its destination, and reads back its own output -- which is exactly
// what the CHAINPROBE data shows (33 distinct nodes, a tight repeating
// cycle).  The "cyclic chain" is a SYMPTOM of an over-long copy.
//
// The probe prints (src cursor, end pointer, dst cursor) so we can see
// whether the cursor ever reaches the end.
// ---------------------------------------------------------------------------
namespace {
struct CopySlot {
  std::atomic<std::uint32_t> seq{0};
  std::atomic<std::uint64_t> a{0};  // src | end << 32
  std::atomic<std::uint64_t> b{0};  // dst | iter << 32
};
constexpr int kCopyRing = 32;
CopySlot g_copy_ring[kCopyRing];
std::atomic<std::uint32_t> g_copy_pos{0};
std::atomic<std::uint32_t> g_copy_ticks{0};
std::atomic<std::uint32_t> g_copy_dones{0};
}  // namespace

void fh1_copy_tick(std::uint8_t* base, std::uint32_t src, std::uint32_t end,
                   std::uint32_t dst) {
  (void)base;
  const std::uint32_t pos = g_copy_pos.fetch_add(1u, std::memory_order_relaxed) % kCopyRing;
  CopySlot& s = g_copy_ring[pos];
  s.seq.fetch_add(1u, std::memory_order_acq_rel);
  s.a.store((static_cast<std::uint64_t>(src) | (static_cast<std::uint64_t>(end) << 32)),
            std::memory_order_relaxed);
  s.b.store(static_cast<std::uint64_t>(dst), std::memory_order_relaxed);
  s.seq.fetch_add(1u, std::memory_order_release);
  g_copy_ticks.fetch_add(1u, std::memory_order_relaxed);
}

void fh1_copy_done(std::uint8_t* base) {
  (void)base;
  g_copy_dones.fetch_add(1u, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// cutCD: entry/exit pairing.
//
// WHY.  The census counts function ENTRIES.  A count of 128 for a function says
// nothing about whether the 128th call returned, and §104 showed exactly that
// trap: the copy counter said 128 copies completed while the census said 128
// entries, which looked like "the last one is stuck" and was wrong.
//
// So: probe the entry and the exit of the three functions in the worker's
// cycle and print BOTH numbers side by side.  A function whose entry count
// exceeds its exit count by one is the call that never returns -- that is the
// whole question, and it cannot be answered from the census alone.
//
// TAGS: 1 = sub_82470CB0, 2 = sub_82CC1A00, 3 = sub_823E8428.
// ---------------------------------------------------------------------------
namespace {
constexpr int kEntExtTags = 21;
std::atomic<std::uint32_t> g_ent_count[kEntExtTags];
std::atomic<std::uint32_t> g_ext_count[kEntExtTags];
// cutEM: WHICH THREAD is inside each watched function.  The counters above are
// process-wide, so "ent > ext" cannot say whether it is the main thread (the
// one parked on the semaphore) or the worker.  A bucket per (tag, thread)
// carries the in-flight depth, so a non-zero depth IS a live "stuck here".
constexpr int kStuckBuckets = 8;
std::atomic<std::uint32_t> g_stuck_tid[kEntExtTags][kStuckBuckets];
std::atomic<std::uint32_t> g_stuck_depth[kEntExtTags][kStuckBuckets];
const char* const kEntExtName[kEntExtTags] = {
    "-",
    "sub_82470CB0",  // 1
    "sub_82CC1A00",  // 2
    "sub_823E8428",  // 3
    "sub_824843E8",  // 4
    "sub_82CC1210",  // 5
    "sub_82411478",  // 6
    "sub_823FD208",  // 7
    "sub_82A7D730",  // 8
    "sub_8240D528",  // 9  candidate: the window 1789..1860
    "sub_82481228",  // 10
    "sub_82510928",  // 11
    "sub_82518390",  // 12
    "sub_82482E70",  // 13
    "sub_825109E8",  // 14
    "sub_82482928",  // 15 control: known to have completed (mark t1 fired after it)
    "sub_82CC3458",  // 16 spin-loop head (only back-edge around sub_82CC1A00)
    "sub_82A6D870",  // 17 allocator front-end
    "sub_82479E28",  // 18 calls sub_82CC3458
    "sub_8257C220",  // 19 the mark-14 callee
    "sub_82CBEDE0",  // 20 alternate route into sub_82A6D870
};
}  // namespace

void fh1_ent(std::uint8_t* base, std::uint32_t tag) {
  (void)base;
  if (tag >= static_cast<std::uint32_t>(kEntExtTags)) {
    return;
  }
  g_ent_count[tag].fetch_add(1u, std::memory_order_relaxed);
  // cutEM: remember that THIS thread is now inside this function.
  const std::uint32_t tid =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
  for (int b = 0; b < kStuckBuckets; ++b) {
    std::uint32_t expected = 0u;
    if (g_stuck_tid[tag][b].compare_exchange_strong(expected, tid)) {
      g_stuck_depth[tag][b].fetch_add(1u, std::memory_order_relaxed);
      return;
    }
    if (expected == tid) {
      g_stuck_depth[tag][b].fetch_add(1u, std::memory_order_relaxed);
      return;
    }
  }
}

void fh1_ext(std::uint8_t* base, std::uint32_t tag) {
  (void)base;
  if (tag >= static_cast<std::uint32_t>(kEntExtTags)) {
    return;
  }
  g_ext_count[tag].fetch_add(1u, std::memory_order_relaxed);
  // cutEM: and that this thread is no longer inside it.
  const std::uint32_t tid =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
  for (int b = 0; b < kStuckBuckets; ++b) {
    if (g_stuck_tid[tag][b].load(std::memory_order_relaxed) == tid) {
      g_stuck_depth[tag][b].fetch_sub(1u, std::memory_order_relaxed);
      return;
    }
  }
}

// ---------------------------------------------------------------------------
// cutCK: a plain "I got here" marker, for bisecting a function body that
// stalls in STRAIGHT-LINE code (no calls at all).
//
// sub_824843E8 is 6358 lines with ~400 call sites, and every one of its
// callees returns (measured, §106).  So the stall is either straight-line code
// or an indirect call.  A marker placed at a handful of labels inside the
// function tells us which labels were reached: the last one that fires is
// before the stall.
//
// COST: one relaxed atomic increment.  No register, address, branch or I/O is
// touched, and it is not a function call boundary in the guest's terms.
// ---------------------------------------------------------------------------
namespace {
// cutEN: 64 marks -- tags 10..47 bisect sub_82482E70's 38 call sites.
// cutFH: a mark used to be a bare process-wide counter, so "the highest tag that
// fired" could not be attributed to a thread.  g_mark_tid records the thread that
// fired it LAST, which is the thread that is still inside the marked region.
constexpr int kMarkTags = 64;
std::atomic<std::uint32_t> g_mark_count[kMarkTags];
std::atomic<std::uint32_t> g_mark_tid[kMarkTags];
}  // namespace

void fh1_mark(std::uint8_t* base, std::uint32_t tag) {
  (void)base;
  if (tag < static_cast<std::uint32_t>(kMarkTags)) {
    g_mark_count[tag].fetch_add(1u, std::memory_order_relaxed);
    const std::uint32_t tid =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
    g_mark_tid[tag].store(tid, std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------------------
// cutCU: the byte-by-byte comparison loop inside sub_824E8968
// (recomp.94.cpp, label loc_824E89DC).
//
// WHY.  sub_825109E8's 427-iteration loop only ends when the search helper
// sub_824E8968 returns -1 ("not found").  That helper is a binary search over
// a sorted array of STRINGS, and its inner loop compares the candidate's
// bytes one at a time:
//
//     loc_824E89DC:
//       lbz   r11,0(r31)     ; next byte of the candidate
//       extsb r11,r11
//       cmpw  r6,r11,r29     ; compare with the byte we are looking for
//       bne   → done
//
// If the two strings are byte-identical for ever, this loop never ends, the
// helper never returns, and the outer loop never sees -1.  That is the most
// likely shape of the stall, and it is ONE counter away from being proven.
//
// The probe records (string pointer, wanted byte, byte actually read) for the
// last few iterations, plus two counters that separate the hypotheses:
//   same     -- the byte matched the wanted one (the loop is comparing equal
//               bytes: the strings may be identical)
//   sameptr  -- the string pointer did not advance (the loop is stuck on the
//               same character, not walking the string)
//
// COST: one relaxed atomic increment plus one 16-byte ring store.  No guest
// register, address or branch is touched.
// ---------------------------------------------------------------------------
namespace {
constexpr int kCutCuRing = 8;
constexpr int kCutCuMax = 48;
struct CutCuSlot {
  std::uint32_t ptr;
  std::uint32_t want;
  std::uint32_t got;
  std::uint32_t txtlen;
  std::uint8_t txt[kCutCuMax];
};
CutCuSlot g_cutcu_ring[kCutCuRing];
std::atomic<std::uint32_t> g_cutcu_pos{0};
std::atomic<std::uint32_t> g_cutcu_calls{0};
std::atomic<std::uint32_t> g_cutcu_same{0};
std::atomic<std::uint32_t> g_cutcu_sameptr{0};
std::atomic<std::uint32_t> g_cutcu_lastptr{0};
}  // namespace

void fh1_cutcu_byte_probe(std::uint8_t* base, std::uint32_t ptr, std::uint32_t want,
                          std::uint32_t got, const std::uint8_t* text) {  (void)base;
  const std::uint32_t n = g_cutcu_calls.fetch_add(1u, std::memory_order_relaxed);
  const std::uint32_t pos = g_cutcu_pos.fetch_add(1u, std::memory_order_relaxed) % kCutCuRing;
  CutCuSlot& s = g_cutcu_ring[pos];
  s.ptr = ptr;
  s.want = want;
  s.got = got;
  s.txtlen = 0;
  // Copy the candidate's bytes, but only every 16th comparison: the loop runs
  // thousands of times per beat and a 48-byte copy each time would be a
  // measurement of the probe, not of the guest.
  //
  // `text` MUST be the TRANSLATED host pointer (base + guest_va +
  // REX_PHYS_HOST_OFFSET).  Reading the guest VA directly would read whatever
  // happens to live at that host address -- which is how the older probe ended
  // up reporting "all zero" for every single string.
  if (text && (n & 0xFu) == 0) {
    std::uint32_t len = 0;
    for (; len < kCutCuMax; ++len) {
      const std::uint8_t b = text[len];
      s.txt[len] = b;
      if (b == 0) {
        break;
      }
    }
    s.txtlen = len;
  }
  if (got == want) {
    g_cutcu_same.fetch_add(1u, std::memory_order_relaxed);
  }
  const std::uint32_t last = g_cutcu_lastptr.exchange(ptr, std::memory_order_relaxed);
  if (last == ptr) {
    g_cutcu_sameptr.fetch_add(1u, std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------------------
// cutDD: what does the 427-iteration loop's search RETURN, iteration after
// iteration?
//
// The loop in sub_825109E8 ends only when the search helper returns -1
// ("no more").  The helper is a binary search over the XEX resource-name table
// and it keeps finding a match.  The one question left is whether it keeps
// finding the SAME entry (the table is not being consumed / not advancing) or
// different ones (the loop is enumerating and the stall is elsewhere).
//
// The probe records the returned pointer and the key, and counts how often the
// returned pointer is the SAME as the previous one.
// ---------------------------------------------------------------------------
namespace {
constexpr int kMatchRing = 8;
std::uint32_t g_match_ring[kMatchRing];
std::uint32_t g_match_key[kMatchRing];
std::atomic<std::uint32_t> g_match_pos{0};
std::atomic<std::uint32_t> g_match_calls{0};
std::atomic<std::uint32_t> g_match_same{0};
std::atomic<std::uint32_t> g_match_last{0};
}  // namespace

void fh1_match_probe(std::uint8_t* base, std::uint32_t match, std::uint32_t key) {
  (void)base;
  const std::uint32_t pos = g_match_pos.fetch_add(1u, std::memory_order_relaxed) % kMatchRing;
  g_match_ring[pos] = match;
  g_match_key[pos] = key;
  g_match_calls.fetch_add(1u, std::memory_order_relaxed);
  const std::uint32_t last = g_match_last.exchange(match, std::memory_order_relaxed);
  if (last == match) {
    g_match_same.fetch_add(1u, std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------------------
// cutDE: the 40-byte-stride table walk in sub_825109E8.
//
// The loop's ONLY exit is `r31 == *(u32*)(r20+36)` (the table's end pointer),
// with r31 advancing by 40 each iteration.  Two ways it can never terminate:
//   A) the end pointer holds a value the walk can never land on
//   B) the end pointer is not a multiple of 40 away from the start, so the
//      +40 steps jump over it
//
// So record (current offset, end pointer) and classify:
//   (end - cur) % 40 == 0  but  end != cur   -> A
//   (end - cur) % 40 != 0                     -> B
// ---------------------------------------------------------------------------
namespace {
constexpr int kTblWalkRing = 8;
std::uint32_t g_tblwalk_cur[kTblWalkRing];
std::uint32_t g_tblwalk_end[kTblWalkRing];
std::atomic<std::uint32_t> g_tblwalk_pos{0};
std::atomic<std::uint32_t> g_tblwalk_calls{0};
std::atomic<std::uint32_t> g_tblwalk_never{0};
std::atomic<std::uint32_t> g_tblwalk_unaligned{0};
// cutDG: the walk's START offset and the struct it lives in.
std::atomic<std::uint32_t> g_tblwalk_enters{0};
std::atomic<std::uint32_t> g_tblwalk_start{0};
std::atomic<std::uint32_t> g_tblwalk_r20{0};
// cutDG: (end - start) % 40 == 0  -> the end pointer is ON the lattice => A
std::atomic<std::uint32_t> g_tblwalk_delta_aligned{0};
// cutDG: consecutive probes must be exactly 40 apart.
std::atomic<std::uint32_t> g_tblwalk_prev{0};
std::atomic<std::uint32_t> g_tblwalk_stride_ok{0};
std::atomic<std::uint32_t> g_tblwalk_stride_bad{0};
}  // namespace

// ---------------------------------------------------------------------------
// cutDQ: the global-critical-region / CAS-retry probe.
//
// sub_825109E8 (recomp.175) is entered once and never returns, and it never
// reaches +0xE0 (the table-walk test point).  Its head has exactly two
// blocking candidates: the process-wide `global_critical_region` mutex, and
// the lwarx/stwcx. CAS retry loop.  These two stages tell them apart.
//
// The counters live here, in the title module, so the heartbeat can print
// them; the guest-side call sites live in the recomp TU.
// ---------------------------------------------------------------------------
namespace {
std::atomic<std::uint32_t> g_lockp_s1{0};
std::atomic<std::uint32_t> g_lockp_s2{0};
std::atomic<std::uint32_t> g_lockp_casok{0};
std::atomic<std::uint32_t> g_lockp_casfail{0};
std::atomic<std::uint32_t> g_lockp_word{0};
std::atomic<std::uint32_t> g_lockp_r11{0};
// How often the heartbeat could take the global critical region.
// free_n == 0 across every beat => somebody holds it forever.
std::atomic<std::uint32_t> g_lockp_region_free{0};
std::atomic<std::uint32_t> g_lockp_region_held{0};
}  // namespace

void fh1_lockprobe(std::uint8_t* base, std::uint32_t stage, std::uint32_t r11,
                   std::uint32_t word, std::uint32_t cas_ok) {
  (void)base;
  g_lockp_r11.store(r11, std::memory_order_relaxed);
  if (stage == 1u) {
    g_lockp_s1.fetch_add(1u, std::memory_order_relaxed);
    return;
  }
  g_lockp_s2.fetch_add(1u, std::memory_order_relaxed);
  g_lockp_word.store(word, std::memory_order_relaxed);
  if (cas_ok == 1u) {
    g_lockp_casok.fetch_add(1u, std::memory_order_relaxed);
  } else {
    g_lockp_casfail.fetch_add(1u, std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------------------
// cutDV: the job-queue producer (sub_82A74820) branch probe.
//
// MEASURED: in a whole run the guest called the KeSetEvent import exactly
// THREE times, all from sub_82A7A280.  The producer's own KeSetEvent (whose
// guest LR would be 0x82A748E4) NEVER appeared, so the producer either gave
// up with STATUS_BUSY or took the branch that does not signal.
//
//   stage 1  entry                    a = [r31+32] (busy flag)  b = r31
//   stage 2  busy != 0 -> STATUS_BUSY a = busy flag             b = r31
//   stage 3  r10 vs [r31+0]           a = r10                  b = [r31+0]
//   stage 4  about to KeSetEvent      a = event guest pointer  b = r31
//
// stage 4's `a` is the guest pointer the guest wanted to signal; the host's
// handle table maps guest addresses to handles, so the two can be compared.
// ---------------------------------------------------------------------------
namespace {
std::atomic<std::uint32_t> g_jobq_s1{0};
std::atomic<std::uint32_t> g_jobq_s2{0};
std::atomic<std::uint32_t> g_jobq_s3{0};
std::atomic<std::uint32_t> g_jobq_s4{0};
std::atomic<std::uint32_t> g_jobq_a1{0};
std::atomic<std::uint32_t> g_jobq_a2{0};
std::atomic<std::uint32_t> g_jobq_a3{0};
std::atomic<std::uint32_t> g_jobq_b3{0};
std::atomic<std::uint32_t> g_jobq_evptr{0};
}  // namespace

void fh1_jobq_probe(std::uint8_t* base, std::uint32_t stage, std::uint32_t a,
                    std::uint32_t b) {
  (void)base;
  switch (stage) {
    case 1u:
      g_jobq_s1.fetch_add(1u, std::memory_order_relaxed);
      g_jobq_a1.store(a, std::memory_order_relaxed);
      break;
    case 2u:
      g_jobq_s2.fetch_add(1u, std::memory_order_relaxed);
      g_jobq_a2.store(a, std::memory_order_relaxed);
      break;
    case 3u:
      g_jobq_s3.fetch_add(1u, std::memory_order_relaxed);
      g_jobq_a3.store(a, std::memory_order_relaxed);
      g_jobq_b3.store(b, std::memory_order_relaxed);
      break;
    case 4u:
      g_jobq_s4.fetch_add(1u, std::memory_order_relaxed);
      g_jobq_evptr.store(a, std::memory_order_relaxed);
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// cutEI: the worker's blocking point, and the HOST THREAD of every stage.
//
// The creation chain (cutEG) runs to completion, and the thread census shows
// the worker thread (tid=2A039D00) enters sub_8240AC00 TWICE while the main
// thread (tid=2488CFC0) enters it 6102 times.  The worker reaches it through
//   sub_8255AE10 -> sub_824843E8 -> sub_825109E8 -> sub_824EB7A8 ->
//   sub_82C0F6C0 -> sub_8240AC00
// and that entry takes the "already initialised" branch of sub_8240AC00
// (recomp.227:249-310), which makes an indirect call, maybe calls
// sub_82CBE598, and makes a second indirect call.
//
// Stages 6..10 mark those statements.  The tid is recorded with every stage,
// because the counts alone cannot tell the worker's frames from the main
// thread's.
// ---------------------------------------------------------------------------
namespace {
std::atomic<std::uint32_t> g_chainp[16];
std::atomic<std::uint32_t> g_chainp_a[16];
std::atomic<std::uint32_t> g_chainp_b[16];
std::atomic<std::uint32_t> g_chainp_tid[16];
}  // namespace

void fh1_chain_probe(std::uint8_t* base, std::uint32_t stage, std::uint32_t a,
                     std::uint32_t b) {
  (void)base;
  if (stage == 0u || stage > 15u) {
    return;
  }
  g_chainp[stage].fetch_add(1u, std::memory_order_relaxed);
  g_chainp_a[stage].store(a, std::memory_order_relaxed);
  g_chainp_b[stage].store(b, std::memory_order_relaxed);
  const std::uint32_t tid =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
  g_chainp_tid[stage].store(tid, std::memory_order_relaxed);
}


// ---------------------------------------------------------------------------
// cutEJ: the atomic fetch-and-add retry loop in sub_82510880.
//
// The PC-sample ring caught the worker inside that function six times out of
// eight samples.  It is a lwarx/addi/stwcx. loop that retries on CAS failure,
// and it takes the process-wide global critical region on EVERY retry.  If
// another thread keeps changing the word at object+24, the CAS never
// succeeds and the worker spins forever.
//
//   stage 1  entry           a = the object,  b = the word's guest address
//   stage 2  CAS failed      a = the word's address, b = the value read
//   stage 3  CAS succeeded   a = the word's address, b = the value stored
//
// A huge stage-2 count with a constant address means the word is contended;
// the recorded values show whether it actually changes.
// ---------------------------------------------------------------------------
namespace {
std::atomic<std::uint32_t> g_spinp_calls{0};
std::atomic<std::uint32_t> g_spinp_retry{0};
std::atomic<std::uint32_t> g_spinp_ok{0};
std::atomic<std::uint32_t> g_spinp_addr{0};
std::atomic<std::uint32_t> g_spinp_val{0};
std::atomic<std::uint32_t> g_spinp_prev{0};
std::atomic<std::uint32_t> g_spinp_obj{0};
}  // namespace

// cutEK: the guest's `mfmsr` result and the global lock count behind it.
namespace {
std::atomic<std::uint32_t> g_spinp_msr[4];
std::atomic<std::uint32_t> g_spinp_gcount[4];
std::atomic<std::uint32_t> g_spinp_slot{0};
std::atomic<std::uint32_t> g_spinp_n{0};
}  // namespace

void fh1_spin_probe(std::uint8_t* base, std::uint32_t stage, std::uint32_t a,
                    std::uint32_t b) {
  (void)base;
  switch (stage) {
    case 1u:
      g_spinp_calls.fetch_add(1u, std::memory_order_relaxed);
      g_spinp_obj.store(a, std::memory_order_relaxed);
      g_spinp_addr.store(b, std::memory_order_relaxed);
      break;
    case 2u:
      g_spinp_retry.fetch_add(1u, std::memory_order_relaxed);
      g_spinp_prev.exchange(g_spinp_val.load(std::memory_order_relaxed), std::memory_order_relaxed);
      g_spinp_val.store(b, std::memory_order_relaxed);
      g_spinp_addr.store(a, std::memory_order_relaxed);
      break;
    case 3u:
      g_spinp_ok.fetch_add(1u, std::memory_order_relaxed);
      g_spinp_addr.store(a, std::memory_order_relaxed);
      g_spinp_val.store(b, std::memory_order_relaxed);
      break;
    case 4u: {
      // The guest's `mfmsr` result and the global lock count behind it.
      // cutEL: the slot comes from its OWN counter and the (msr, gcount) pair
      // stays together -- cutEK derived the slot from the sample count, so
      // the reported msr and the reported gcount came from different slots.
      const std::uint32_t slot = g_spinp_slot.fetch_add(1u, std::memory_order_relaxed) & 3u;
      g_spinp_msr[slot] = a;
      g_spinp_gcount[slot] = b;
      g_spinp_n.fetch_add(1u, std::memory_order_relaxed);
      break;
    }
    default:
      break;
  }
}

void fh1_tblwalk_enter(std::uint8_t* base, std::uint32_t start, std::uint32_t r20) {
  (void)base;
  g_tblwalk_enters.fetch_add(1u, std::memory_order_relaxed);
  g_tblwalk_start.store(start, std::memory_order_relaxed);
  g_tblwalk_r20.store(r20, std::memory_order_relaxed);
}

void fh1_tblwalk_probe(std::uint8_t* base, std::uint32_t cur, std::uint32_t end) {
  (void)base;
  const std::uint32_t pos = g_tblwalk_pos.fetch_add(1u, std::memory_order_relaxed) % kTblWalkRing;
  g_tblwalk_cur[pos] = cur;
  g_tblwalk_end[pos] = end;
  g_tblwalk_calls.fetch_add(1u, std::memory_order_relaxed);
  if (cur != end) {
    g_tblwalk_never.fetch_add(1u, std::memory_order_relaxed);
  }
  // mod 40, NOT mod 32: the walk's stride is `addi r31,r31,40`.
  if (((end - cur) % 40u) != 0u) {
    g_tblwalk_unaligned.fetch_add(1u, std::memory_order_relaxed);
  }
  // The decisive number: is the END POINTER on the stride lattice at all?
  // (end - start) % 40 is invariant across the walk, so one sample decides it.
  const std::uint32_t start = g_tblwalk_start.load(std::memory_order_relaxed);
  if (((end - start) % 40u) == 0u) {
    g_tblwalk_delta_aligned.fetch_add(1u, std::memory_order_relaxed);
  }
  // Stride check: consecutive probes should be exactly 40 apart.
  const std::uint32_t prev = g_tblwalk_prev.exchange(cur, std::memory_order_relaxed);
  if (prev != 0u) {
    if ((cur - prev) == 40u) {
      g_tblwalk_stride_ok.fetch_add(1u, std::memory_order_relaxed);
    } else {
      g_tblwalk_stride_bad.fetch_add(1u, std::memory_order_relaxed);
    }
  }
}

// CUTDH-REPAIR APPLIED: cutDG's edit landed on the census-off stub and
// used the first column-0 '}' as the function end; both fixed here.

[[gnu::noinline]] void fh1_pc_sample(const char* fn, std::uint8_t* base) {
  g_cur_guest_fn = fn;
  int hit = -1;
  for (int i = 0; i < kFnWatchCount; ++i) {
    if (std::strcmp(fn, kFnWatch[i].name) == 0) {
      g_fn_watch_hits[i].fetch_add(1u, std::memory_order_relaxed);
      hit = i;
      // NO BREAK -- and this is a fix, not a style change.
      //
      // The hook receives the FUNCTION NAME, not the instruction site, so two
      // rows carrying the same name measure exactly the same thing.  The old
      // first-match-wins left the second row at a PERMANENT ZERO, and a
      // permanent zero prints identically to a measurement that found nothing.
      // Six names were in that state (sub_8255AE10, sub_82449608, sub_82410630,
      // sub_8240AC00, sub_8240ACB0, sub_82CC5F48) and every "that function
      // never ran" conclusion drawn from those rows was FALSE -- e.g.
      // sub_82CBCC58 was reported as "the spinner never ran" when the live row
      // says 4067.  Counting every match makes each row state exactly what the
      // instrument is able to see.
    }
  }
  // cutAI: the thread attribution must run for EVERY name in kThreadWatchNames,
  // not only for the ones that also happen to be in kFnWatch.  The first version
  // nested this loop inside `if (hit >= 0)`, where `hit` is the kFnWatch index --
  // so a name that is NOT in kFnWatch (sub_823F3430, sub_823F2FE8) was silently
  // never measured, and its absence read as "it never ran".
  {
    for (int w = 0; w < kThreadWatchCount; ++w) {
      if (std::strcmp(fn, kThreadWatchNames[w]) != 0) {
        continue;
      }
      const std::uint32_t tid = static_cast<std::uint32_t>(
          reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
      for (int b = 0; b < kThreadBuckets; ++b) {
        const std::uint32_t cur = g_thread_watch_tid[w][b].load(std::memory_order_relaxed);
        if (cur == tid) {
          g_thread_watch_count[w][b].fetch_add(1u, std::memory_order_relaxed);
          break;
        }
        if (cur == 0u) {
          std::uint32_t expected = 0u;
          if (g_thread_watch_tid[w][b].compare_exchange_strong(
                  expected, tid, std::memory_order_relaxed, std::memory_order_relaxed)) {
            g_thread_watch_count[w][b].fetch_add(1u, std::memory_order_relaxed);
            break;
          }
        }
      }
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
  g_ring_tid[w % kPcRing] =
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pthread_self()) & 0xFFFFFFFFu);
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
// cutW: the ring was 32 records and the window was 3 probe points per guest
// call, i.e. about ten calls.  The store watch adds two more probe points per
// call (10 and 11), so the same 32 records now hold about SIX calls, and the
// worker thread -- which calls far less often than the main thread -- is
// evicted from the window before it can be read.  64 records restores a
// twelve-call window.  The ring is 64 * 105 * 4 bytes = 27 KB of .bss.
constexpr std::uint32_t kRing = 64;
// NEW 2026-10-21: the guest now also dumps the memory the scan walks.  The word
// count is fixed on both sides; the guest fills the buffer and hands the pointer
// to fh1_cbcc58_probe, which copies it into the ring.
constexpr std::uint32_t kScratch = 104;
struct Rec {
  std::uint32_t stage, r1, r3, r4, r6, r7, r8, r11, lr;
  std::uint32_t x[kScratch];
};
Rec g_ring[kRing]{};
std::atomic<std::uint32_t> g_n{0};
// The probe fires TWICE per guest call (stage 0 and stage 1), so g_n counts
// PROBE calls.  g_calls counts guest CALLS, which is the number the parent
// question asks for.
std::atomic<std::uint32_t> g_calls{0};

// THE STORE WATCH (cutW, 2026-10-21).  Two extra probe points bracket the one
// store in sub_82CBCC58 whose address comes from the caller: stage 10 is
// immediately BEFORE `sth r11,0(r4)`, stage 11 immediately AFTER it with the
// halfword read back.
//
// These four counters CANNOT be lost the way a ring record can: the ring holds
// only the last 32 records, and a late heartbeat overwrites them.  The
// difference g_store_pre - g_store_post is the number of calls whose AFTER
// marker never appeared, i.e. the number of stores that did not complete.
std::atomic<std::uint32_t> g_store_pre{0};
std::atomic<std::uint32_t> g_store_post{0};
std::atomic<std::uint32_t> g_store_ok{0};    // readback == the value stored
std::atomic<std::uint32_t> g_store_miss{0};  // readback != the value stored
}  // namespace fh1_cbcc

// The Memory object, so the store watch can ask the host's own page tables
// about the address the store targets.  Set once per heartbeat; the report
// runs on the same beat, one line later.
rex::memory::Memory* g_cbcc_mem = nullptr;

// ---------------------------------------------------------------------------
// cutEE: JOBSNAP -- the three structures the job-queue deadlock turns on.
//
//   0x832968B0  the vtable the drainer indexes with a per-job type byte.
//               In the ORIGINAL IMAGE ten slots there all point at the
//               producer 0x82A74820, so the runtime value is the question:
//               still-the-producer means the guest never installed the real
//               per-type handlers (its registration is by name, e.g.
//               "ReplayXVelBuffer"); real handlers mean the registration
//               worked and the fault is elsewhere.
//   0x83316590  the job-queue struct: +4 spinlock, +8 list head, +12 tail,
//               +16 the event 0x833165A0, +32 the busy flag 0x833165B0.
//   0x8239D940  the guest's thread-entry table (entry, flags) pairs.
//               Entry [5] = the DRAINER 0x82A746F8, entry [6] = the PRODUCER
//               0x82A74820.
//
// WHY THE HOST SIDE.  The guest's own reads of these are invisible to the
// census (they are plain loads, not calls), and the census's entry counters
// cannot see them at all.  The host can read them directly.
// ---------------------------------------------------------------------------
namespace {
constexpr std::uint32_t kJobVtableGva = 0x832968B0u;
constexpr std::uint32_t kJobQueueGva = 0x83316590u;
constexpr std::uint32_t kJobThreadTblGva = 0x8239D940u;
std::atomic<std::uint32_t> g_jobsnap_beats{0};
}  // namespace

static bool fh1_jobsnap_word(std::uint32_t gva, std::uint32_t* out) {
  if (g_cbcc_mem == nullptr) {
    return false;
  }
  const std::uint8_t* p = g_cbcc_mem->TranslateVirtual<std::uint8_t*>(gva);
  if (p == nullptr) {
    return false;
  }
  *out = rex::memory::load_and_swap<std::uint32_t>(p);
  return true;
}

// The size of the guest arena the host reserves (xmemory.cpp:
// round_up(0x120000000 + system_allocation_granularity, granularity)), so the
// report can say whether the store's host address falls inside that mapping
// instead of leaving the reader to assume it.
constexpr std::uint64_t kCbccArenaSize = 0x120000000ull;

// The buffer the guest fills.  thread_local: two guest threads on two host
// threads must not tear each other's dump.
extern "C" std::uint32_t* fh1_cbcc58_scratch() {
  static thread_local std::uint32_t buf[fh1_cbcc::kScratch] = {};
  return buf;
}

// ---------------------------------------------------------------------------
// cutAH (2026-10-21): THE DECISIVE PAIR -- THE GUEST VIEW vs THE HOST VIEW.
//
// THE QUESTION.  The chain walk in sub_82CBCC58 (recomp.64) reads the next
// link with `lhz r11,2(r10)`, i.e. pool[cur].f2.  REX_LOAD_U16 is
// bswap16(*(volatile u16*)(base + addr)), so the value the guest sees IS the
// host's memory at base+addr: there is no translation step that could
// disagree about the bytes.  What has to be MEASURED rather than assumed is
//
//   (a) do the guest and the host agree about those bytes AT THE INSTANT of
//       the read, and
//   (b) does the HOST's own translation of the guest address
//       (Memory::TranslateVirtual) land on the same host address the recomp
//       used (base + gva)?  (b) is the MEMBASE question.  If the two differ,
//       the guest's view and the host's view are DIFFERENT MEMORY and the
//       corruption is a remap; if they agree, there is one memory and the
//       writer has to be found in it.
//
// THE CHANNEL.  The guest TU reads the bytes itself, in the same instruction
// sequence as the load, and hands the raw halfword plus the host address to
// this function.  The host then reads the SAME address again, in the SAME
// call, and the report (on the heartbeat, where g_cbcc_mem is set) does the
// TranslateVirtual comparison.  Reading it twice in the same call is what
// turns "the guest and the host disagree" into a measurement.
//
// NO BEHAVIOUR CHANGE: the probe reads registers and guest memory and writes
// one ring slot.  No lock, no control-flow change, no return-value change, no
// guest memory write, no I/O on the guest thread.
// ---------------------------------------------------------------------------
namespace fh1_chain {
constexpr std::uint32_t kRing = 64;
struct Rec {
  std::atomic<std::uint32_t> gval, gva, hraw, cur, page, lr;
  std::atomic<std::uint32_t> ha_lo, ha_hi;
  std::atomic<std::uint32_t> ge0, ge1, ge2;  // the entry, GUEST view
  std::atomic<std::uint32_t> raw0, raw1, raw2;  // the entry's 12 RAW host bytes
  std::atomic<std::uint32_t> same;           // TranslateVirtual == base+gva
  std::atomic<std::uint32_t> sdkval;         // the HOST's view of the value
};
Rec g_ring[kRing]{};
std::atomic<std::uint32_t> g_n{0};
std::atomic<std::uint32_t> g_zero{0};      // a read that returned 0
std::atomic<std::uint32_t> g_mismatch{0};  // guest value != host bytes
std::atomic<std::uint32_t> g_notsame{0};   // TranslateVirtual != base+gva
std::atomic<std::uint32_t> g_ffff{0};      // a read that returned the tail sentinel
std::atomic<std::uint32_t> g_nomem{0};      // the Memory object was not up yet
}  // namespace fh1_chain

// cutAH: THE SIDE-BY-SIDE MEASUREMENT, TAKEN HOST-SIDE.
//
// WHY HOST-SIDE.  The first version put a call in the recompiled function, at
// the `lhz r11,2(r6)` that reads the chain head.  That works, but it adds
// ~4,000 host calls to the hot path and it changed the compiled layout of the
// function, and MEASURED over 12 rounds (fnwC1, fnwC2) the corruption stopped
// appearing at all -- the probe changes the race it is measuring.  The same
// measurement can be taken with NO new guest instruction at all:
//
//   * the recompiled dump already read the pool entry through the guest's own
//     REX_LOAD path and handed it over in the scratch (sc[7..9] = the entry,
//     sc[91] = pool[page].f2 -- the chain head);
//   * the recomp's `base` IS the host's virtual_membase() -- MEASURED, not
//     assumed: the existing CBCC58-S rows print `same_as_recomp=1` for every
//     record, which is exactly `base + guest_VA == TranslateVirtual(guest_VA)`.
//
// So the host can read the SAME address, in the SAME call, and compare:
//
//   gval   the value the guest read (sc[91])
//   hraw   the host's raw halfword at virtual_membase() + guest_VA
//   sdkval the host's own view of that address through TranslateVirtual
//   same   (TranslateVirtual(gva) == virtual_membase() + gva) -- THE MEMBASE
//          CHECK, per record
//
// and the 12-byte entry from both views side by side.
//
// The call happens in the probe that ALREADY runs at the spinner's entry, so
// it adds one 2-byte read and a handful of arithmetic ops per spinner call
// and no new call, no new control flow, no guest write.
static void fh1_chain_measure(const std::uint32_t* sc, std::uint32_t lr) {
  using namespace fh1_chain;
  if (sc == nullptr || g_cbcc_mem == nullptr) {
    g_nomem.fetch_add(1u, std::memory_order_relaxed);
    return;
  }
  // sc[4] = r6 = &pool[page];  the chain head is the u16 at +2.
  const std::uint32_t cur = sc[4];
  const std::uint32_t gva = cur + 2u;
  // sc[96..97] = the recomp's OWN base: the host pointer the guest's
  // `base + guest_address` resolves to.  The host's own view of the same
  // guest address is TranslateVirtual(guest_address).  Comparing the two
  // ADDRESSES is the MEMBASE check, and comparing the bytes at them is the
  // guest-view / host-view check.
  const std::uint64_t gbase =
      static_cast<std::uint64_t>(sc[96]) | (static_cast<std::uint64_t>(sc[97]) << 32);
  const std::uint8_t* const gaddr =
      reinterpret_cast<const std::uint8_t*>(reinterpret_cast<std::uintptr_t>(gbase + gva));
  const std::uint8_t* const tptr = g_cbcc_mem->TranslateVirtual<std::uint8_t*>(gva);
  // THE BYTE ORDER.  REX_LOAD_U16 is bswap16 of the raw halfword, so the host
  // has to byte-swap its raw read the same way.  0xFFFF is symmetric, which
  // is why comparing the raw read against the guest's value agreed on every
  // healthy record and hid the error -- the value was 0xFFFF every time.
  const std::uint32_t hraw = __builtin_bswap16(*reinterpret_cast<const volatile std::uint16_t*>(gaddr));
  const std::uint32_t sdkval =
      rex::memory::load_and_swap<std::uint16_t>(tptr);
  const std::uint32_t gval = sc[91] & 0xFFFFu;
  const std::uint32_t n = g_n.fetch_add(1u, std::memory_order_relaxed);
  auto& r = g_ring[n % kRing];
  r.gval.store(gval, std::memory_order_relaxed);
  r.gva.store(gva, std::memory_order_relaxed);
  r.hraw.store(hraw, std::memory_order_relaxed);
  r.ha_lo.store(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(gaddr) & 0xFFFFFFFFu),
                std::memory_order_relaxed);
  r.ha_hi.store(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(gaddr) >> 32),
                std::memory_order_relaxed);
  r.cur.store(cur, std::memory_order_relaxed);
  r.page.store(sc[1], std::memory_order_relaxed);
  r.lr.store(lr, std::memory_order_relaxed);
  r.ge0.store(sc[7], std::memory_order_relaxed);
  r.ge1.store(sc[8], std::memory_order_relaxed);
  r.ge2.store(sc[9], std::memory_order_relaxed);
  // sc[98..100] = the 12 raw bytes of the entry, as the HOST sees them at the
  // guest's own address.  These are the bytes the guest's six u16 fields
  // have to be consistent with.
  r.ge2.store(sc[9], std::memory_order_relaxed);
  r.raw0.store(sc[98], std::memory_order_relaxed);
  r.raw1.store(sc[99], std::memory_order_relaxed);
  r.raw2.store(sc[100], std::memory_order_relaxed);
  r.same.store((tptr == gaddr) ? 1u : 0u, std::memory_order_relaxed);
  r.sdkval.store(sdkval, std::memory_order_relaxed);
  if (gval == 0u) {
    g_zero.fetch_add(1u, std::memory_order_relaxed);
  } else if (gval == 0xFFFFu) {
    g_ffff.fetch_add(1u, std::memory_order_relaxed);
  }
  if (hraw != gval) {
    g_mismatch.fetch_add(1u, std::memory_order_relaxed);
  }
  if (tptr != gaddr) {
    g_notsame.fetch_add(1u, std::memory_order_relaxed);
  }
}

// The "who wrote it" scan.  It lives after the fh1_pw namespace (the guest
// store ring is in there) and is declared here so the report can call it.
struct ChainStoreHit {
  std::uint32_t count, value, width, lr;
  const char* fn;
};
static void fh1_chain_store_scan(std::uint32_t cur, ChainStoreHit* out);

// The report.  It runs on the heartbeat, where g_cbcc_mem is set, so the
// TranslateVirtual comparison -- the MEMBASE check -- is done here rather than
// in the probe.
static void fh1_chain_report() {
  char line[512];
  using namespace fh1_chain;
  const std::uint32_t n = g_n.load(std::memory_order_relaxed);
  int m = std::snprintf(line, sizeof(line),
                        "CHAINPROBE-SUM probes=%u zero=%u ffff=%u mismatch=%u notsame=%u "
                        "nomem=%u\n",
                        n, g_zero.load(std::memory_order_relaxed),
                        g_ffff.load(std::memory_order_relaxed),
                        g_mismatch.load(std::memory_order_relaxed),
                        g_notsame.load(std::memory_order_relaxed),
                        g_nomem.load(std::memory_order_relaxed));
  if (m > 0) { WatchEmit("%s", line); }
  const std::uint32_t shown = n < kRing ? n : kRing;
  const std::uint32_t start = n < kRing ? 0u : (n - kRing);
  // THE "WHO WROTE IT" SCAN IS ONE PASS, NOT ONE PER ROW.  The first version
  // scanned the whole 16,384-entry guest store ring for EVERY row, i.e. a
  // million atomic loads on the heartbeat thread, every beat -- and the
  // corruption stopped appearing at all (12 rounds, zero).  A probe that
  // changes the race it measures is worse than no probe, so the scan is now a
  // single pass over the ring, and it answers the question for the LAST
  // record -- the most recent spinner call, which is the one that read the
  // corrupted field.
  ChainStoreHit hit{};
  hit.fn = "(none)";
  if (shown > 0u) {
    const std::uint32_t lastcur =
        g_ring[(start + shown - 1u) % kRing].cur.load(std::memory_order_relaxed);
    fh1_chain_store_scan(lastcur, &hit);
  }
  for (std::uint32_t i = 0; i < shown; ++i) {
    const auto& r = g_ring[(start + i) % kRing];
    const std::uint64_t ha = (static_cast<std::uint64_t>(r.ha_hi.load(std::memory_order_relaxed)) << 32) |
                             static_cast<std::uint64_t>(r.ha_lo.load(std::memory_order_relaxed));
    const std::uint32_t gva = r.gva.load(std::memory_order_relaxed);
    const std::uint32_t cur = r.cur.load(std::memory_order_relaxed);
    // The host's own translation of the guest address -- THE MEMBASE CHECK.
    std::uint64_t tptr = 0;
    std::uint32_t sdkval = r.sdkval.load(std::memory_order_relaxed);
    std::uint32_t state = 0, protect = 0, region = 0, rsize = 0;
    if (g_cbcc_mem) {
      tptr = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(
          g_cbcc_mem->TranslateVirtual<std::uint8_t*>(gva)));
      sdkval = rex::memory::load_and_swap<std::uint16_t>(
          reinterpret_cast<const void*>(tptr));
      if (auto* heap = g_cbcc_mem->LookupHeap(gva)) {
        rex::memory::HeapAllocationInfo info = {};
        if (heap->QueryRegionInfo(gva, &info)) {
          state = info.state;
          protect = info.protect;
          region = info.base_address;
          rsize = info.region_size;
        }
      }
    }
    const std::uint32_t same = r.same.load(std::memory_order_relaxed);
    // The host reads the SAME address again, here, at report time.  It must
    // still equal the halfword the host read at the instant of the guest's
    // read: if it does not, the field changed between the two.
    const std::uint32_t hraw2 =
        __builtin_bswap16(*reinterpret_cast<const volatile std::uint16_t*>(
            reinterpret_cast<std::uintptr_t>(ha)));
    // The 12 raw bytes of the entry at the guest's own address, and the
    // host's own view of the same entry -- side by side.
    const std::uint32_t r0 = r.raw0.load(std::memory_order_relaxed);
    const std::uint32_t r1 = r.raw1.load(std::memory_order_relaxed);
    const std::uint32_t r2 = r.raw2.load(std::memory_order_relaxed);
    const std::uint8_t* const ep = g_cbcc_mem
                                       ? g_cbcc_mem->TranslateVirtual<std::uint8_t*>(cur)
                                       : nullptr;
    std::uint32_t h0 = 0, h1 = 0, h2 = 0;
    if (ep) {
      h0 = rex::memory::load_and_swap<std::uint32_t>(ep + 0);
      h1 = rex::memory::load_and_swap<std::uint32_t>(ep + 4);
      h2 = rex::memory::load_and_swap<std::uint32_t>(ep + 8);
    }
    const bool is_last = (i + 1u == shown);
    m = std::snprintf(line, sizeof(line),
                      "CHAINPROBE seq=%u gval=%04X hraw=%04X hraw2=%04X sdkval=%04X "
                      "gva=%08X host=%016llX translate=%016llX same=%u "
                      "cur=%08X page=%04X lr=%08X "
                      "gentry=%04X/%04X/%04X/%04X/%04X/%04X "
                      "raw=%02X%02X%02X%02X/%02X%02X%02X%02X/%02X%02X%02X%02X "
                      "hentry=%04X/%04X/%04X/%04X/%04X/%04X "
                      "state=%08X prot=%08X region=%08X+%08X "
                      "sthit=%u sfn=%s sval=%u sw=%u slr=%08X\n",
                      start + i + 1u, r.gval.load(std::memory_order_relaxed),
                      r.hraw.load(std::memory_order_relaxed), hraw2, sdkval, gva,
                      static_cast<unsigned long long>(ha), static_cast<unsigned long long>(tptr),
                      same, cur, r.page.load(std::memory_order_relaxed) & 0xFFFFu,
                      r.lr.load(std::memory_order_relaxed),
                      r.ge0.load(std::memory_order_relaxed) & 0xFFFFu,
                      (r.ge0.load(std::memory_order_relaxed) >> 16) & 0xFFFFu,
                      r.ge1.load(std::memory_order_relaxed) & 0xFFFFu,
                      (r.ge1.load(std::memory_order_relaxed) >> 16) & 0xFFFFu,
                      r.ge2.load(std::memory_order_relaxed) & 0xFFFFu,
                      (r.ge2.load(std::memory_order_relaxed) >> 16) & 0xFFFFu,
                      r0 & 0xFFu, (r0 >> 8) & 0xFFu, (r0 >> 16) & 0xFFu, (r0 >> 24) & 0xFFu,
                      r1 & 0xFFu, (r1 >> 8) & 0xFFu, (r1 >> 16) & 0xFFu, (r1 >> 24) & 0xFFu,
                      r2 & 0xFFu, (r2 >> 8) & 0xFFu, (r2 >> 16) & 0xFFu, (r2 >> 24) & 0xFFu,
                      h0 & 0xFFFFu, (h0 >> 16) & 0xFFFFu, h1 & 0xFFFFu, (h1 >> 16) & 0xFFFFu,
                      h2 & 0xFFFFu, (h2 >> 16) & 0xFFFFu, state, protect, region, rsize,
                      is_last ? hit.count : 0u, is_last && hit.fn ? hit.fn : "(n/a)",
                      is_last ? hit.value : 0u, is_last ? hit.width : 0u,
                      is_last ? hit.lr : 0u);
    if (m > 0) { WatchEmit("%s", line); }
  }
}

// Forward declaration for the write watch's in-spin flag.  The spinner's own
// probe calls raise it at the entry (stage 0) and lower it at the exit
// (stage 2), so the flag costs no extra call and changes no control flow.
// The spin window flag.  NOT thread_local: the first version used a
// thread_local bool and the run produced garbage (240/32/160/96 instead of
// 0/1) that was stable per guest thread -- the guest's SDK threads do not
// give this module a sane thread_local slot for a namespace-scope variable.
// A plain global atomic is correct here anyway: there is exactly ONE spinner
// in the process, and the question is "is the worker's spin window open
// right now", which is a property of the spinner, not of the writer.
namespace fh1_pw {
extern std::atomic<std::uint32_t> g_in_spin;
extern std::atomic<std::uint32_t> g_spin_id;
}

extern "C" void fh1_cbcc58_probe(std::uint32_t stage, std::uint32_t r1, std::uint32_t r3,
                                 std::uint32_t r4, std::uint32_t r6, std::uint32_t r7,
                                 std::uint32_t r8, std::uint32_t r11, std::uint32_t lr,
                                 const std::uint32_t* scratch) {
  // WRITE WATCH: "are we inside the spinner's window?"  stage 0 fires at the
  // function entry, stage 2 at its single exit point, so the window is the
  // whole body.
  if (stage == 0u) {
    fh1_pw::g_spin_id.fetch_add(1u, std::memory_order_acq_rel);
    fh1_pw::g_in_spin.store(1u, std::memory_order_release);
  } else if (stage == 2u) {
    fh1_pw::g_in_spin.store(0u, std::memory_order_release);
  }
  // cutAH: THE SIDE-BY-SIDE MEASUREMENT, taken here because this call already
  // happens at the spinner's entry with the guest's own view of the pool
  // entry in the scratch.  Stage 0 only: that is the pre-body state, and it
  // is the state the guest's own `lhz r11,2(r6)` head load saw.  It adds one
  // 2-byte read and a few arithmetic ops -- no new call, no new control flow,
  // no guest write, no lock.
  if (stage == 0u) {
    fh1_chain_measure(scratch, lr);
  }
  const std::uint32_t n = fh1_cbcc::g_n.fetch_add(1u, std::memory_order_relaxed);
  auto& rec = fh1_cbcc::g_ring[n % fh1_cbcc::kRing];
  rec.stage = stage;
  rec.r1 = r1;
  rec.r3 = r3;
  rec.r4 = r4;
  rec.r6 = r6;
  rec.r7 = r7;
  rec.r8 = r8;
  rec.r11 = r11;
  rec.lr = lr;
  if (scratch != nullptr) {
    for (std::uint32_t i = 0; i < fh1_cbcc::kScratch; ++i) {
      rec.x[i] = scratch[i];
    }
  }
  if (stage == 0u) {
    fh1_cbcc::g_calls.fetch_add(1u, std::memory_order_relaxed);
  }
  // THE STORE WATCH (cutW).  Stages 10 and 11 bracket `sth r11,0(r4)`.  The
  // scratch carries the host address of the store (words 1..2), the guest VA
  // (word 3), the stored value (word 4) and the readback (word 5).
  if (stage == 10u) {
    fh1_cbcc::g_store_pre.fetch_add(1u, std::memory_order_relaxed);
  } else if (stage == 11u) {
    fh1_cbcc::g_store_post.fetch_add(1u, std::memory_order_relaxed);
    if (scratch != nullptr && (scratch[5] & 0xFFFFu) == (scratch[4] & 0xFFFFu)) {
      fh1_cbcc::g_store_ok.fetch_add(1u, std::memory_order_relaxed);
    } else {
      fh1_cbcc::g_store_miss.fetch_add(1u, std::memory_order_relaxed);
    }
  }
}

// ---------------------------------------------------------------------------
// WRITE WATCH, fnw89 (2026-10-21).
//
// THE QUESTION.  The guest worker (sub_8255AE10) spins inside sub_82CBCC58.  The
// spinner's success test is an exact equality on pool[page].f6, the u16 at
// entry+6 of the 12-byte pool entry at 0x83487978.  The question this channel
// answers is: WHO writes that field, and WHEN.
//
// WHY IT IS NEEDED.  The static enumeration (eden-test/_scratch/cutR-writers3.py)
// resolves every store whose effective address lands in the pool and finds
// exactly three functions that write entry+6:
//     sub_82CBCC58 (recomp.64)  f6 = f6 + 1      -- the spinner's own increment
//     sub_82410630 (recomp.137) f6 = f6 - 1      -- the free path
//     sub_82CC5F48 (recomp.74)  f6 = 4096 / r27 -- a FULL 12-byte entry re-init
// All three are instrumented at their store sites; each write is reported with
// the enclosing guest function name, the guest address, the page index, the
// byte offset inside the entry, the value written, and the link register (so
// the CALLER is identifiable).
//
// THE "in spin" FLAG.  The interesting window is "while the worker is inside
// the spinner".  The spinner already calls fh1_cbcc58_probe at its entry
// (stage 0) and at its exit (stage 2), so the flag is raised and lowered there
// -- no extra call, no extra lock, no change of control flow.  It is
// thread_local, so a write from the OTHER guest thread correctly reports 0.
//
// NO LOCKS, NO BEHAVIOUR CHANGE.  The ring is written with relaxed atomics and
// read on the heartbeat.  The guest-side call reads registers and writes a ring
// slot; it does not touch guest memory, guest registers, or control flow.
namespace fh1_pw {

// fnw90: the ring was 2048 entries.  The fnw90 probes add ~16000 more records
// to the ~21000 the fnw89 store probes produce, and the guest delivers them
// in BURSTS: measured 25327 / 25477 records between two heartbeats.  A ring
// smaller than the burst loses the records before the heartbeat can flush
// them, and a lost record silently corrupts the per-page ledger.  65536
// entries costs 3.1 MB of .bss (bss is 2.83 MB today); there is no bss
// budget check in link-trace.sh.
constexpr std::uint32_t kRing = 65536;
constexpr std::uint32_t kPoolBase = 0x83487978u;
constexpr std::uint32_t kPoolStride = 12u;
constexpr std::uint32_t kPoolEntries = 4096u;
constexpr std::uint32_t kPoolEnd = kPoolBase + kPoolStride * kPoolEntries;
// cutAF: the window the GUEST-SIDE store probe watches -- the sixteen pool
// entries that hold page 5 and its neighbours.  It must agree with
// FH1_POOL_LO / FH1_POOL_SPAN in pinyon_shift_pch.h.
constexpr std::uint32_t kStoreLo = kPoolBase;
constexpr std::uint32_t kStoreSpan = 0xC0u;

struct Rec {
  std::atomic<std::uint32_t> addr;
  std::atomic<std::uint32_t> value;
  std::atomic<std::uint32_t> width;
  std::atomic<std::uint32_t> lr;
  std::atomic<std::uint32_t> r12;
  std::atomic<std::uint32_t> in_spin;
  std::atomic<std::uint32_t> spin_id;
  std::atomic<std::uint32_t> writer;
  // fnw90: four extra payload words.  The store probes (wid 1..3) do not use
  // them; the new NON-store probes (wid 4..10) carry the measured quantities
  // here -- the value of a field before and after the host's critical
  // section, the branch a function took, an element size, a capacity.  Same
  // publish rule as the rest of the record: the WRITER id is stored LAST with
  // release ordering, so a reader that sees the writer id sees every other
  // field of the record, these included.
  std::atomic<std::uint32_t> x0;
  std::atomic<std::uint32_t> x1;
  std::atomic<std::uint32_t> x2;
  std::atomic<std::uint32_t> x3;
};
Rec g_ring[kRing]{};
std::atomic<std::uint32_t> g_n{0};
std::atomic<std::uint32_t> g_reported{0};

// fnw90: per-writer event counters.  The ring can lose the oldest records
// when a beat is late, but these counters cannot: they are the authoritative
// "how many times did this probe point fire" numbers the report quotes.
constexpr std::uint32_t kWriterCount = 16u;
std::atomic<std::uint32_t> g_wcount[kWriterCount]{};

// fnw90: the EXACT host-side aggregates.  Everything the report counts is
// aggregated HERE, at the moment the event happens, so it cannot be lost by
// a late heartbeat the way a ring record can.
//
//  * the critical-section comparison: the value of the guest's own [r31+32]
//    field before and after the host's RtlEnterCriticalSection;
//  * the per-page f6 ledger: how many times each of the three writers
//    touched the counter of each page;
//  * the per-page spin-test statistics: the f6 the spinner saw, the
//    capacity, and whether the success test could ever fire.
std::atomic<std::uint32_t> g_cs_match{0};
std::atomic<std::uint32_t> g_cs_mismatch{0};
std::atomic<std::uint32_t> g_cs_unpaired{0};

// fnw90: the branch split of the release path, counted here so the report
// does not have to trust the ring:
//   path A = the chain already has a page ([r31+32] != 0xFFFF),
//   path B = the chain is empty and the allocator has to supply a page,
//   and of those path-B calls, how many allocations succeeded (B) and how
//   many failed (C, the branch that never reaches the f6-1 store).
std::atomic<std::uint32_t> g_pathA{0};
std::atomic<std::uint32_t> g_pathB{0};
std::atomic<std::uint32_t> g_allocOK{0};
std::atomic<std::uint32_t> g_allocFail{0};

std::atomic<std::uint32_t> g_dec[kPoolEntries]{};   // f6 = f6 - 1  (wid 3)
std::atomic<std::uint32_t> g_inc[kPoolEntries]{};   // f6 = f6 + 1  (wid 1)
std::atomic<std::uint32_t> g_rst[kPoolEntries]{};   // f6 = capacity (wid 2)

struct SpinStat {
  std::atomic<std::uint32_t> n;       // spin tests on this page
  std::atomic<std::uint32_t> f6min;   // the smallest f6 the spinner saw
  std::atomic<std::uint32_t> f6max;   // the largest f6 the spinner saw
  std::atomic<std::uint32_t> cap;     // 4096 / elem[+40]
  std::atomic<std::uint32_t> maxp1;   // the largest (f6 + 1) tested
  std::atomic<std::uint32_t> hits;    // tests where f6 + 1 == cap
};
SpinStat g_spin[kPoolEntries]{};

inline void pw_atomic_min(std::atomic<std::uint32_t>& a, std::uint32_t v) {
  std::uint32_t cur = a.load(std::memory_order_relaxed);
  while (v < cur &&
         !a.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {}
}
inline void pw_atomic_max(std::atomic<std::uint32_t>& a, std::uint32_t v) {
  std::uint32_t cur = a.load(std::memory_order_relaxed);
  while (v > cur &&
         !a.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {}
}

// 1 while the spinner's window is open.  Global, not thread_local -- see the
// note at the forward declaration.
std::atomic<std::uint32_t> g_in_spin{0};
// The spinner's entry counter: a write that lands inside spin window N is
// recorded with the value N, so two writes can be told apart.
std::atomic<std::uint32_t> g_spin_id{0};

// ---------------------------------------------------------------------------
// THE PER-PAGE LEDGER (cutX, 2026-10-21).
//
// THE QUESTION.  The guest pushes a slot back into a page's free list.  The
// push target page is computed from the SLOT ADDRESS; the allocator that
// created the page computes its page index from a different source.  The
// ledger answers, for EVERY push, "was the 12-byte entry this push landed on
// ever written by the allocator?"
//
// WHY IT IS A LEDGER AND NOT A RING.  A ring can lose its oldest records to
// a late heartbeat (the guest delivers the records in bursts of ~25000).
// The counters below are bumped at the moment the event happens, so
// "was the page initialised WHEN this push happened" is a measurement and not
// a reconstruction.
//
// `alloc_w` is bumped by the allocator's OWN store probes (writer id 2), so
// it answers exactly "has sub_82CC5F48 written this entry".
// `any_w`   is bumped by every instrumented writer, so it also catches the
//           spinner (id 1) and the free path (id 3).
// `zero`    counts the pushes that found an entry whose f0..f6 are all zero.
//           A VALID allocator entry always has f0 == 0xFFFF and f2 == 0xFFFF
//           (loc_82CC6128), so an all-zero entry is one that is not in a
//           state the allocator ever wrote.
struct PageLedger {
  std::atomic<std::uint32_t> pushes;      // sub_82CBCC58 entries on this page
  std::atomic<std::uint32_t> alloc_w;     // allocator (wid 2) writes
  std::atomic<std::uint32_t> any_w;       // writes by any instrumented writer
  std::atomic<std::uint32_t> uninit;      // pushes that found alloc_w == 0
  std::atomic<std::uint32_t> zero;        // pushes that found an all-zero entry
  std::atomic<std::uint32_t> first_slot;  // the first slot address pushed here
  std::atomic<std::uint32_t> last_slot;
  std::atomic<std::uint32_t> last_off;    // (slot - G) & 0xFFF of the last push
  std::atomic<std::uint32_t> first_p0, first_p1, first_p2;
  std::atomic<std::uint32_t> last_p0, last_p1, last_p2;
  std::atomic<std::uint32_t> printed;     // the push count at the last print
};
// The ARENA is 32 MiB (sub_82CC5E58 asks the guest for a 0x02000000-byte
// region), so it holds 8192 four-KiB pages and the page index can reach
// 8191.  The nominal pool is 4096 entries, but the one-time initialiser
// writes 8191 of them, so the ledger has to be as wide as the ARENA, not as
// wide as the nominal pool.
constexpr std::uint32_t kArenaPages = 8192u;
PageLedger g_led[kArenaPages]{};

// THE ALLOCATOR'S PAGE ADDRESSES (cutX).  The allocator creates page N at
// the address G + (N << 12); the push derives the page from the address.
// This table records what the allocator ACTUALLY used, so the two rules can
// be compared against measured data.
std::atomic<std::uint32_t> g_alloc_page_addr[kArenaPages];   // G + (N<<12)
std::atomic<std::uint32_t> g_alloc_page_gbase[kArenaPages];  // G at that moment
std::atomic<std::uint32_t> g_alloc_page_n{0};
std::atomic<std::uint32_t> g_alloc_rule_bad{0};

}  // namespace fh1_pw

// The writer ids.  Keep in step with the guest-side constants.
struct PwName {
  std::uint32_t id;
  const char* name;
};
static constexpr PwName kPwNames[] = {
    {1u, "sub_82CBCC58(recomp.64)"},
    {2u, "sub_82CC5F48(recomp.74)"},
    {3u, "sub_82410630(recomp.137)"},
    // fnw90: the non-store probes.  One id per probe POINT, so the id alone
    // says which measurement the record is, and the four payload words carry
    // the measurement.
    {4u, "sub_82410630-entry(recomp.137)"},
    {5u, "sub_82410630-branch(recomp.137)"},
    {6u, "sub_82410630-allocres(recomp.137)"},
    {7u, "sub_82CC5F48-call(recomp.74)"},
    {8u, "sub_82CC5F48-ownerhit(recomp.74)"},
    {9u, "sub_82CC5F48-freshpage(recomp.74)"},
    {10u, "sub_82CBCC58-test(recomp.64)"},
    {11u, "CS-CLOBBER(recomp.137)"},
    // cutX: the allocator's PAGE ADDRESS -- the page index it chose and
    // the address it put that page at.  This is the measurement the
    // "allocator rule vs push rule" comparison is made against.
    {13u, "sub_82CC5F48-pageaddr(recomp.74)"},
};
static constexpr int kPwNameCount = int(sizeof(kPwNames) / sizeof(kPwNames[0]));

static const char* PwNameOf(std::uint32_t id) {
  for (int i = 0; i < kPwNameCount; ++i) {
    if (kPwNames[i].id == id) return kPwNames[i].name;
  }
  return "(unknown)";
}

namespace fh1_pw {
// fnw90: the critical-section pairing state.
//
// NOT thread_local: the first version of this used thread_local and paired
// 0 of 6114 calls (cs_unpaired=6114) even though the two records carry the
// same r31 -- so the thread-local storage of this module is not shared the
// way the probe assumes.  The slot is now a plain global, indexed by the
// critical-section object, and the pairing is made race-safe with a global
// ticket:
//
//   entry probe : take ticket T, store (value, T) into the slot
//   branch probe: read the slot; if the slot's ticket is not the most
//                 recent ticket, another thread entered a critical section
//                 in between -- that is a RACE, counted separately and NOT
//                 reported as a mismatch.
//
// A mismatch is therefore only reported when the slot provably belongs to
// the call being examined: no false positives.
struct CsSlot {
  std::atomic<std::uint32_t> val;
  std::atomic<std::uint32_t> ticket;
};
constexpr std::uint32_t kCsSlots = 256u;
CsSlot g_cs[kCsSlots]{};
std::atomic<std::uint32_t> g_cs_ticket{0};
std::atomic<std::uint32_t> g_cs_raced{0};

inline CsSlot& pw_cs_slot(std::uint32_t r31) {
  return g_cs[(r31 >> 4) & (kCsSlots - 1u)];
}

// Writes one ring slot.  The WRITER id goes in LAST, with release ordering:
// a reader that sees the writer id sees every other field of the record.
inline void pw_fill(std::uint32_t n, std::uint32_t writer, std::uint32_t addr,
                    std::uint32_t value, std::uint32_t width, std::uint32_t lr,
                    std::uint32_t r12, std::uint32_t x0, std::uint32_t x1,
                    std::uint32_t x2, std::uint32_t x3) {
  auto& r = g_ring[n % kRing];
  r.addr.store(addr, std::memory_order_relaxed);
  r.value.store(value, std::memory_order_relaxed);
  r.width.store(width, std::memory_order_relaxed);
  r.lr.store(lr, std::memory_order_relaxed);
  r.r12.store(r12, std::memory_order_relaxed);
  r.in_spin.store(g_in_spin.load(std::memory_order_acquire) ? 1u : 0u,
                  std::memory_order_relaxed);
  r.spin_id.store(g_spin_id.load(std::memory_order_acquire),
                  std::memory_order_relaxed);
  r.x0.store(x0, std::memory_order_relaxed);
  r.x1.store(x1, std::memory_order_relaxed);
  r.x2.store(x2, std::memory_order_relaxed);
  r.x3.store(x3, std::memory_order_relaxed);
  r.writer.store(writer, std::memory_order_release);
}
}  // namespace fh1_pw

// The guest-side entry point.  Called immediately BEFORE the instrumented
// store, so the address and the value are the ones the store is about to use.
//
// fnw90: this one function serves both the store probes (wid 1..3) and the
// non-store probes (wid 4..10), and it also does the EXACT host-side
// aggregation.  The aggregation is what the report quotes; the ring is only
// the verbatim evidence, and the ring can lose records to a late heartbeat
// while the aggregation cannot.
extern "C" void fh1_pool_watch_x(std::uint32_t writer, std::uint32_t addr,
                                 std::uint32_t value, std::uint32_t width,
                                 std::uint32_t lr, std::uint32_t r12,
                                 std::uint32_t x0, std::uint32_t x1,
                                 std::uint32_t x2, std::uint32_t x3) {
  using namespace fh1_pw;
  const std::uint32_t n = g_n.fetch_add(1u, std::memory_order_relaxed);
  if (writer < kWriterCount) {
    g_wcount[writer].fetch_add(1u, std::memory_order_relaxed);
  }
  pw_fill(n, writer, addr, value, width, lr, r12, x0, x1, x2, x3);

  switch (writer) {
    case 1u:
    case 2u:
    case 3u: {
      // The three writers of the u16 counter at entry+6:
      //   wid 1 = sub_82CBCC58  (f6 = f6 + 1)
      //   wid 2 = sub_82CC5F48  (f6 = capacity)
      //   wid 3 = sub_82410630  (f6 = f6 - 1)
      if (addr >= kPoolBase && addr < kPoolEnd) {
        const std::uint32_t d = addr - kPoolBase;
        const std::uint32_t page = d / kPoolStride;
        // cutX: THE LEDGER.  Every pool write by an instrumented writer
        // bumps `any_w`; the allocator's writes (wid 2) additionally bump
        // `alloc_w`, which is what "this page was initialised" means for
        // the push ledger.
        if (page < kArenaPages) {
          PageLedger& L = g_led[page];
          L.any_w.fetch_add(1u, std::memory_order_relaxed);
          if (writer == 2u) {
            L.alloc_w.fetch_add(1u, std::memory_order_relaxed);
          }
        }
        if ((d % kPoolStride) == 6u) {
          std::atomic<std::uint32_t>* c = (writer == 1u)   ? &g_inc[page]
                                          : (writer == 2u) ? &g_rst[page]
                                                           : &g_dec[page];
          c->fetch_add(1u, std::memory_order_relaxed);
        }
      }
      break;
    }
    case 4u: {
      // The entry probe: the value of the guest's own [r31+32] field BEFORE
      // the host's RtlEnterCriticalSection runs.  Remember it, with a ticket,
      // for the branch probe that follows the call.
      CsSlot& s = pw_cs_slot(x0);
      const std::uint32_t t = g_cs_ticket.fetch_add(1u, std::memory_order_acq_rel) + 1u;
      s.val.store(value, std::memory_order_relaxed);
      s.ticket.store(t, std::memory_order_release);
      break;
    }
    case 5u: {
      // The branch probe: the same field AFTER the host critical section.
      if (x0 == 0u) {
        g_pathA.fetch_add(1u, std::memory_order_relaxed);
      } else {
        g_pathB.fetch_add(1u, std::memory_order_relaxed);
      }
      CsSlot& s = pw_cs_slot(x1);
      const std::uint32_t st = s.ticket.load(std::memory_order_acquire);
      const std::uint32_t cur = g_cs_ticket.load(std::memory_order_acquire);
      if (st == 0u) {
        g_cs_unpaired.fetch_add(1u, std::memory_order_relaxed);
      } else if (st != cur) {
        // Another thread entered a critical section in between: the slot no
        // longer belongs to this call, so it says nothing either way.
        g_cs_raced.fetch_add(1u, std::memory_order_relaxed);
      } else if (s.val.load(std::memory_order_relaxed) != value) {
        // The host's critical section CHANGED the guest's field.  Publish
        // the clobber itself: value = before, x0 = after, x1 = the field
        // address.
        g_cs_mismatch.fetch_add(1u, std::memory_order_relaxed);
        const std::uint32_t n2 = g_n.fetch_add(1u, std::memory_order_relaxed);
        g_wcount[11].fetch_add(1u, std::memory_order_relaxed);
        pw_fill(n2, 11u, 0u, s.val.load(std::memory_order_relaxed), 4u, lr, r12,
                value, x1, 0u, 0u);
      } else {
        g_cs_match.fetch_add(1u, std::memory_order_relaxed);
      }
      break;
    }
    case 6u: {
      // The allocator's answer: x0 = 2 (allocated) or 3 (failed).
      if (x0 == 2u) {
        g_allocOK.fetch_add(1u, std::memory_order_relaxed);
      } else {
        g_allocFail.fetch_add(1u, std::memory_order_relaxed);
      }
      break;
    }
    case 10u: {
      // The spinner's success test: value = f6 BEFORE the +1, x1 = f6 + 1,
      // x2 = capacity = 4096/elem[+40], x0 = the page index.
      if (x0 < kPoolEntries) {
        SpinStat& s = g_spin[x0];
        if (s.n.fetch_add(1u, std::memory_order_relaxed) == 0u) {
          // First sample on this page: the counters start here, not at zero.
          s.f6min.store(value, std::memory_order_relaxed);
          s.f6max.store(value, std::memory_order_relaxed);
          s.maxp1.store(x1, std::memory_order_relaxed);
        } else {
          pw_atomic_min(s.f6min, value);
          pw_atomic_max(s.f6max, value);
          pw_atomic_max(s.maxp1, x1);
        }
        s.cap.store(x2, std::memory_order_relaxed);
        if (x1 == x2) { s.hits.fetch_add(1u, std::memory_order_relaxed); }
      }
      break;
    }
    case 13u: {
      // THE ALLOCATOR'S PAGE ADDRESS (cutX).  value = the page index the
      // allocator chose, x0 = the address it put that page at, x1 = the arena
      // base at that moment.  The allocator's rule is "page N lives at
      // G + (N << 12)"; the push's rule is "page = (slot - G) >> 12".  Those
      // are the same statement read in opposite directions, and this is where
      // that is checked against the MEASURED numbers instead of argued.
      const std::uint32_t pidx = value;
      const std::uint32_t addr = x0;
      const std::uint32_t gb = x1;
      if (pidx < kArenaPages) {
        g_alloc_page_addr[pidx].store(addr, std::memory_order_relaxed);
        g_alloc_page_gbase[pidx].store(gb, std::memory_order_relaxed);
        g_alloc_page_n.fetch_add(1u, std::memory_order_relaxed);
        const std::uint32_t derived = ((addr - gb) >> 12) & 0xFFFFFu;
        if (derived != pidx) {
          g_alloc_rule_bad.fetch_add(1u, std::memory_order_relaxed);
        }
      }
      break;
    }
    default:
      break;
  }
}

extern "C" void fh1_pool_watch(std::uint32_t writer, std::uint32_t addr,
                                std::uint32_t value, std::uint32_t width,
                                std::uint32_t lr, std::uint32_t r12) {
  fh1_pool_watch_x(writer, addr, value, width, lr, r12, 0u, 0u, 0u, 0u);
}

// The write watch also needs to catch writes from TUs that were NOT
// instrumented.  The spinner's stage-0 probe sees the whole 12-byte entry, so
// the host can diff consecutive pre-body samples of the SAME page and report
// any field that moved by more than the spinner's own increment.  That is the
// safety net: it detects an unexplained write even when the writer is not
// instrumented, and the static table says which functions could have done it.
namespace fh1_pw {
constexpr std::uint32_t kShadow = 256;
struct Shadow {
  std::atomic<std::uint32_t> page;
  std::atomic<std::uint32_t> f0;   // packed: f0 | f2<<16
  std::atomic<std::uint32_t> f1;   // packed: f4 | f6<<16
  std::atomic<std::uint32_t> f2;   // packed: f8 | f10<<16
  std::atomic<std::uint32_t> seen;
};
Shadow g_shadow[kShadow]{};
std::atomic<std::uint32_t> g_anom{0};

// The anomalies are RINGED, not written out.  The heartbeat comment above
// this file records why: the first version of the sweep probe wrote to the
// SD card inline from the guest and the guest died at t=32.7 s.  This call
// runs on the guest thread, so it must not touch the card.
constexpr std::uint32_t kAnomRing = 512;
struct Anom {
  std::atomic<std::uint32_t> page;
  std::atomic<std::uint32_t> now[6];
  std::atomic<std::uint32_t> prev[6];
  std::atomic<std::uint32_t> d6;
  std::atomic<std::uint32_t> flags;
  // cutAF (2026-10-21): THE WRITER ATTRIBUTION.  "Who overwrote this entry's
  // f0/f2?" is the question the shadow diff cannot answer on its own: it can
  // say THAT the sentinel moved, not WHO moved it.  These six words are the
  // answer, copied out of the last-writer table at the moment the anomaly is
  // detected -- which is the only moment at which "the last writer" is still
  // the writer.
  //
  //   w_fn   the guest function that executed the store (a compile-time
  //          string literal from the recomp, never null)
  //   w_addr the guest address it stored to
  //   w_val  the value it stored (the RAW guest register value)
  //   w_w    the width of the store in bytes (0 = a raw access: a
  //          compare-and-swap or a SIMD store, whose value is not observable)
  //   w_lr   the guest lr at the store
  //   w_r12  the guest r12 at the store
  std::atomic<const char*> w_fn;
  std::atomic<std::uint32_t> w_addr;
  std::atomic<std::uint32_t> w_val;
  std::atomic<std::uint32_t> w_w;
  std::atomic<std::uint32_t> w_lr;
  std::atomic<std::uint32_t> w_r12;
};
Anom g_anom_ring[kAnomRing]{};
std::atomic<std::uint32_t> g_anom_written{0};
std::atomic<std::uint32_t> g_anom_reported{0};

// ---------------------------------------------------------------------------
// THE POOL STORE RING (cutAF, 2026-10-21).
//
// The guest-side probe (pinyon_shift_pch.h, FH1_PSTORE / FH1_PRAW) fires on
// EVERY guest store that lands inside the pool window, whatever the width and
// whatever the path -- including the compare-and-swap and the 16-byte SIMD
// stores, which go through REX_RAW_ADDR and were invisible to the
// hand-placed probes.
//
// Two things are recorded: a ring of the recent stores (the verbatim
// evidence, flushed by the heartbeat) and a per-entry "last writer" table
// (the answer the anomaly line quotes).
// ---------------------------------------------------------------------------
// The ring has to survive one heartbeat's worth of stores: the instrumented
// writes alone were 37,316 over a 50-beat run, and the guest delivers them in
// bursts, so a small ring would lose the records that matter (the ones just
// before the corruption) before the heartbeat ever flushed them.
constexpr std::uint32_t kStoreRing = 16384;
struct StoreRec {
  std::atomic<std::uint32_t> addr;
  std::atomic<std::uint32_t> value;
  std::atomic<std::uint32_t> width;
  std::atomic<std::uint32_t> lr;
  std::atomic<std::uint32_t> r12;
  std::atomic<const char*> fn;
};
StoreRec g_store[kStoreRing]{};
std::atomic<std::uint32_t> g_store_n{0};
std::atomic<std::uint32_t> g_store_reported{0};

// THE LAST WRITER of each pool entry's f0/f2.  Indexed by the POOL ENTRY
// index (the pool has 4096 entries of 12 bytes).
struct LastW {
  std::atomic<std::uint32_t> addr;
  std::atomic<std::uint32_t> value;
  std::atomic<std::uint32_t> width;
  std::atomic<std::uint32_t> lr;
  std::atomic<std::uint32_t> r12;
  std::atomic<const char*> fn;
};
LastW g_lastw[kPoolEntries]{};

// THE ALLOCATOR'S PAGE ADDRESSES (cutX) and the RULE CHECK live in the
// fh1_pw namespace block above, so that fh1_pool_watch_x can use them.
//
// ---------------------------------------------------------------------------
// THE PUSH RING: the verbatim evidence, one record per push.  Same policy as
// the pool-watch ring (overwrite, flush on the heartbeat, carry over).
constexpr std::uint32_t kPushRing = 8192;
struct PushRec {
  std::atomic<std::uint32_t> page;
  std::atomic<std::uint32_t> slot;
  std::atomic<std::uint32_t> gbase;
  std::atomic<std::uint32_t> p0, p1, p2;
  std::atomic<std::uint32_t> lr;
};
PushRec g_push[kPushRing]{};
std::atomic<std::uint32_t> g_push_n{0};
std::atomic<std::uint32_t> g_push_reported{0};

// THE SENTINEL SELF-TEST (cutX).  The guest writes four known constants into
// a LOCAL array immediately before it calls fh1_pool_shadow, and the host
// reads them back.  If they do not match, THIS CHANNEL IS BROKEN for that
// thread -- the exact failure the old `static thread_local` scratch buffer
// had (fnw93-03: the worker's scratch read back all zeros).  The counter is
// printed on every beat so a broken channel cannot be mistaken for a
// measurement.
std::atomic<std::uint32_t> g_sent_ok{0};
std::atomic<std::uint32_t> g_sent_bad{0};

// THE PAGE-SELECTION RULE CHECK (cutX).  The push's page index is the one
// the CALLER computed (it arrives as r5); the address-derived page index is
// ((slot - G) >> 12) & 0xFFFFF, which is the guest's own `rlwinm r,x,20,12,31`
// on (slot - G).  If the two ever differ, the push is landing on a page the
// address does not name.  Counted, not argued.
std::atomic<std::uint32_t> g_rule_ok{0};
std::atomic<std::uint32_t> g_rule_bad{0};
}  // namespace fh1_pw

// cutAH: THE "WHO WROTE IT" SCAN.
//
// The guest store ring (fh1_pw::g_store) records EVERY guest store whose
// effective address lands inside the pool window, whatever its width and
// whatever path it took (REX_STORE_*, or the raw form used by the
// compare-and-swap and the SIMD stores).  So for one pool entry's f0/f2
// bytes there are only two possibilities:
//
//   * the ring holds a record for them  -> a GUEST store wrote the field and
//     the ring names the function, the lr and the value; or
//   * the ring holds NO record for them -> NO guest store wrote the field,
//     and the writer is a HOST write into guest memory.
//
// This scans the ring for the bytes of ONE entry and reports the count plus
// the most recent matching record.  It is a measurement of the ring, not an
// argument about it.
static void fh1_chain_store_scan(std::uint32_t cur, ChainStoreHit* out) {
  out->count = 0u;
  out->value = 0u;
  out->width = 0u;
  out->lr = 0u;
  out->fn = "(none)";
  using namespace fh1_pw;
  const std::uint32_t sn = g_store_n.load(std::memory_order_relaxed);
  const std::uint32_t shown = sn < kStoreRing ? sn : kStoreRing;
  const std::uint32_t start = sn < kStoreRing ? 0u : (sn - kStoreRing);
  for (std::uint32_t i = 0; i < shown; ++i) {
    const auto& s = g_store[(start + i) % kStoreRing];
    const std::uint32_t a = s.addr.load(std::memory_order_relaxed);
    if (a >= cur && a < cur + 4u) {
      out->count += 1u;
      out->value = s.value.load(std::memory_order_relaxed);
      out->width = s.width.load(std::memory_order_relaxed);
      out->lr = s.lr.load(std::memory_order_relaxed);
      out->fn = s.fn.load(std::memory_order_relaxed);
    }
  }
}

// ---------------------------------------------------------------------------
// THE GUEST-SIDE POOL STORE PROBE (cutAF, 2026-10-21).
//
// Called from pinyon_shift_pch.h by EVERY guest store that lands inside the
// pool window (FH1_PSTORE) and by every raw access to it (FH1_PRAW, which is
// the address form of the compare-and-swap and of the 16-byte SIMD stores).
//
// WHAT IT RECORDS.  The address, the value (the RAW guest register value), the
// width, the guest lr and r12 at the store, and the NAME of the guest
// function that executed it -- g_cur_guest_fn is the compile-time name of the
// innermost guest function on THIS host thread, which is set on every guest
// function entry, so a store made by another thread is attributed to that
// thread's function and not to whichever thread ran last.
//
// It also updates the per-entry LAST WRITER table, because the anomaly line
// has to be able to say who wrote the sentinel that moved -- and the only
// moment at which "the last writer" is still the writer is the moment the
// shadow notices.
//
// NO BEHAVIOUR CHANGE: it reads registers and writes one ring slot.  No lock,
// no control-flow change, no return-value change, no guest memory write, no
// I/O on the guest thread.
// ---------------------------------------------------------------------------
extern "C" void fh1_pool_store_probe(std::uint32_t addr, std::uint32_t value,
                                     std::uint32_t width, std::uint32_t lr,
                                     std::uint32_t r12) {
  using namespace fh1_pw;
  const std::uint32_t n = g_store_n.fetch_add(1u, std::memory_order_relaxed);
  auto& r = g_store[n % kStoreRing];
  r.addr.store(addr, std::memory_order_relaxed);
  r.value.store(value, std::memory_order_relaxed);
  r.width.store(width, std::memory_order_relaxed);
  r.lr.store(lr, std::memory_order_relaxed);
  r.r12.store(r12, std::memory_order_relaxed);
  r.fn.store(g_cur_guest_fn, std::memory_order_relaxed);
  // THE LAST WRITER of this entry's f0/f2.  The attribution is BY THE STORE'S
  // ADDRESS RANGE, not by one field: a store that covers f0 and f2 together
  // (a 12-byte or wider store) is recorded for the entry it lands in, and the
  // width says how much of the entry it covered.
  //
  // A raw access (width 0) is the compare-and-swap / SIMD path, whose width is
  // not observable at the macro; it is treated as a 4-byte access, which is
  // what stwcx. is.
  const std::uint32_t d = addr - kStoreLo;
  const std::uint32_t entry = d / kPoolStride;
  const std::uint32_t off = d % kPoolStride;
  const std::uint32_t w = (width == 0u) ? 4u : width;
  // f0 is bytes [0,2) and f2 is bytes [2,4): the store touches one of them
  // when its byte range [off, off+w) intersects [0,4).
  if (entry < kPoolEntries && off < 4u && (off + w) > 0u) {
    LastW& lw = g_lastw[entry];
    lw.addr.store(addr, std::memory_order_relaxed);
    lw.value.store(value, std::memory_order_relaxed);
    lw.width.store(width, std::memory_order_relaxed);
    lw.lr.store(lr, std::memory_order_relaxed);
    lw.r12.store(r12, std::memory_order_relaxed);
    lw.fn.store(g_cur_guest_fn, std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------------------
// THE FREE PATH (cutAG, 2026-10-21).
//
// WHAT.  One record per pop: the pool entry the cell came from, that entry's
// f4/f6 BEFORE the pop and its f0/f2/f4/f6 AFTER it, the chain head after the
// pop, and the address of the cell that was handed back.
//
// WHY.  The push (sub_82CBCC58) writes pool[page].f4 = the offset of the cell
// it pushed, and the pop (sub_82410630) reads pool[page].f4, hands back the
// cell at that offset, and writes pool[page].f4 = the cell's own "next" field.
// That is a PAIR, and the pair only round-trips if both halves agree on what
// f4 means.  This channel measures the pair directly instead of arguing it.
//
// The head BEFORE the pop is not carried: it is always the entry the pop took
// its cell from (the pop only ever pops the head page), so head_pre == page
// by construction and only head_post has to be measured.
//
// NO BEHAVIOUR CHANGE: the probe reads registers and guest memory and writes
// one ring slot.  No lock, no control-flow change, no return-value change, no
// guest memory write, and no I/O on the guest thread (the heartbeat flushes).
// ---------------------------------------------------------------------------
namespace fh1_fp {
constexpr std::uint32_t kRing = 4096;
struct Rec {
  std::atomic<std::uint32_t> page;
  std::atomic<std::uint32_t> cell;
  std::atomic<std::uint32_t> pre_f4, pre_f6;
  std::atomic<std::uint32_t> post_f0, post_f2, post_f4, post_f6;
  std::atomic<std::uint32_t> head_post;
  std::atomic<std::uint32_t> idx;
  std::atomic<std::uint32_t> lr, r12;
};
Rec g_rec[kRing]{};
std::atomic<std::uint32_t> g_n{0};
std::atomic<std::uint32_t> g_reported{0};
// The counters.
std::atomic<std::uint32_t> g_calls{0};
std::atomic<std::uint32_t> g_head_same{0};   // the head did NOT move: the page still has cells
std::atomic<std::uint32_t> g_head_moved{0};  // the head moved: the page ran out
std::atomic<std::uint32_t> g_f6_one{0};      // f6 was 1 before the pop: the page is now empty
std::atomic<std::uint32_t> g_f4_same{0};     // post f4 == pre f4: the cell list did NOT advance
std::atomic<std::uint32_t> g_f6_nochange{0}; // post f6 == pre f6: the counter did NOT move
// The per-page pop counters: "which page is it looping on".
std::atomic<std::uint32_t> g_page_pop[4096];
}  // namespace fh1_fp

extern "C" void fh1_free_probe(std::uint32_t page, std::uint32_t entry,
                               std::uint32_t pre_f4, std::uint32_t pre_f6,
                               std::uint32_t post_f0, std::uint32_t post_f2,
                               std::uint32_t post_f4, std::uint32_t post_f6,
                               std::uint32_t head_post, std::uint32_t cell,
                               std::uint32_t idx, std::uint32_t lr, std::uint32_t r12) {
  using namespace fh1_fp;
  g_calls.fetch_add(1u, std::memory_order_relaxed);
  if (head_post == page) {
    g_head_same.fetch_add(1u, std::memory_order_relaxed);
  } else {
    g_head_moved.fetch_add(1u, std::memory_order_relaxed);
  }
  if (pre_f6 == 1u) { g_f6_one.fetch_add(1u, std::memory_order_relaxed); }
  if (post_f4 == pre_f4) { g_f4_same.fetch_add(1u, std::memory_order_relaxed); }
  if (post_f6 == pre_f6) { g_f6_nochange.fetch_add(1u, std::memory_order_relaxed); }
  if (page < 4096u) {
    g_page_pop[page].fetch_add(1u, std::memory_order_relaxed);
  }
  const std::uint32_t n = g_n.fetch_add(1u, std::memory_order_relaxed);
  auto& r = g_rec[n % kRing];
  r.page.store(page, std::memory_order_relaxed);
  r.cell.store(cell, std::memory_order_relaxed);
  r.pre_f4.store(pre_f4, std::memory_order_relaxed);
  r.pre_f6.store(pre_f6, std::memory_order_relaxed);
  r.post_f0.store(post_f0, std::memory_order_relaxed);
  r.post_f2.store(post_f2, std::memory_order_relaxed);
  r.post_f4.store(post_f4, std::memory_order_relaxed);
  r.post_f6.store(post_f6, std::memory_order_relaxed);
  r.head_post.store(head_post, std::memory_order_relaxed);
  r.idx.store(idx, std::memory_order_relaxed);
  r.lr.store(lr, std::memory_order_relaxed);
  r.r12.store(r12, std::memory_order_relaxed);
}

// Called from the spinner's stage-0 probe with the pool entry it just read.
//
// cutX: the call now also carries the SLOT ADDRESS (r4), the ARENA BASE
// (the guest's own word at 0x8349FDA4), the CALLER's return address, and a
// SENTINEL array.  The slot address is what the push targets; the arena base
// is what turns that address into a page index.  Both are read-only.
extern "C" void fh1_pool_shadow(std::uint32_t page, std::uint32_t p0,
                                 std::uint32_t p1, std::uint32_t p2,
                                 std::uint32_t slot, std::uint32_t gbase,
                                 std::uint32_t lr, const std::uint32_t* sent) {
  using namespace fh1_pw;
  // THE SENTINEL SELF-TEST comes first: if the channel is broken, nothing
  // else this function reports can be trusted.
  if (sent != nullptr) {
    const bool ok = (sent[0] == 0xC0FFEE01u) && (sent[1] == 0xC0FFEE02u) &&
                    (sent[2] == 0xC0FFEE03u) && (sent[3] == 0xC0FFEE04u);
    if (ok) {
      g_sent_ok.fetch_add(1u, std::memory_order_relaxed);
    } else {
      g_sent_bad.fetch_add(1u, std::memory_order_relaxed);
    }
  }
  // THE LEDGER.
  if (page < kArenaPages) {
    PageLedger& L = g_led[page];
    const std::uint32_t n = L.pushes.fetch_add(1u, std::memory_order_relaxed);
    if (n == 0u) {
      L.first_p0.store(p0, std::memory_order_relaxed);
      L.first_p1.store(p1, std::memory_order_relaxed);
      L.first_p2.store(p2, std::memory_order_relaxed);
      L.first_slot.store(slot, std::memory_order_relaxed);
    }
    L.last_p0.store(p0, std::memory_order_relaxed);
    L.last_p1.store(p1, std::memory_order_relaxed);
    L.last_p2.store(p2, std::memory_order_relaxed);
    L.last_slot.store(slot, std::memory_order_relaxed);
    L.last_off.store((slot - gbase) & 0xFFFu, std::memory_order_relaxed);
    // THE PAGE-SELECTION RULE CHECK: the caller's page index (the `page`
    // argument) against the index the address implies.
    {
      const std::uint32_t derived = ((slot - gbase) >> 12) & 0xFFFFFu;
      if (derived == page) {
        g_rule_ok.fetch_add(1u, std::memory_order_relaxed);
      } else {
        g_rule_bad.fetch_add(1u, std::memory_order_relaxed);
      }
    }
    // Was the entry EVER written by the allocator?  alloc_w is bumped by the
    // allocator's own store probe, so this is the state of the world at
    // this instant, not a reconstruction.
    if (L.alloc_w.load(std::memory_order_relaxed) == 0u) {
      L.uninit.fetch_add(1u, std::memory_order_relaxed);
    }
    // An all-zero f0..f6 is not a state the allocator ever writes.
    if ((p0 & 0xFFFFu) == 0u && ((p0 >> 16) & 0xFFFFu) == 0u &&
        (p1 & 0xFFFFu) == 0u && ((p1 >> 16) & 0xFFFFu) == 0u) {
      L.zero.fetch_add(1u, std::memory_order_relaxed);
    }
  }
  // THE PUSH RING.
  {
    const std::uint32_t pn = g_push_n.fetch_add(1u, std::memory_order_relaxed);
    auto& pr = g_push[pn % kPushRing];
    pr.page.store(page, std::memory_order_relaxed);
    pr.slot.store(slot, std::memory_order_relaxed);
    pr.gbase.store(gbase, std::memory_order_relaxed);
    pr.p0.store(p0, std::memory_order_relaxed);
    pr.p1.store(p1, std::memory_order_relaxed);
    pr.p2.store(p2, std::memory_order_relaxed);
    pr.lr.store(lr, std::memory_order_relaxed);
  }
  auto& s = g_shadow[page % kShadow];
  const std::uint32_t seen = s.seen.load(std::memory_order_relaxed);
  if (seen != 0u && s.page.load(std::memory_order_relaxed) == page) {
    const std::uint32_t o0 = s.f0.load(std::memory_order_relaxed);
    const std::uint32_t o1 = s.f1.load(std::memory_order_relaxed);
    const std::uint32_t o2 = s.f2.load(std::memory_order_relaxed);
    // f6 is the counter: the spinner itself bumps it by +1 per call, so a
    // delta of anything other than +1 (mod 2^16) is an EXTERNAL write.
    const int d6 = static_cast<int>(((p1 >> 16) & 0xFFFFu) - ((o1 >> 16) & 0xFFFFu));
    const bool f6_ok = (d6 == 1);
    const bool f0f2_ok = ((p0 & 0xFFFFu) == (o0 & 0xFFFFu)) &&
                          (((p0 >> 16) & 0xFFFFu) == ((o0 >> 16) & 0xFFFFu));
    const bool f8f10_ok = ((p2 & 0xFFFFu) == (o2 & 0xFFFFu)) &&
                          (((p2 >> 16) & 0xFFFFu) == ((o2 >> 16) & 0xFFFFu));
    if (!f6_ok || !f0f2_ok || !f8f10_ok) {
      const std::uint32_t a = g_anom.fetch_add(1u, std::memory_order_relaxed);
      auto& ar = g_anom_ring[a % kAnomRing];
      ar.page.store(page, std::memory_order_relaxed);
      const std::uint32_t now[6] = {p0 & 0xFFFFu, (p0 >> 16) & 0xFFFFu,
                                    p1 & 0xFFFFu, (p1 >> 16) & 0xFFFFu,
                                    p2 & 0xFFFFu, (p2 >> 16) & 0xFFFFu};
      const std::uint32_t prev[6] = {o0 & 0xFFFFu, (o0 >> 16) & 0xFFFFu,
                                     o1 & 0xFFFFu, (o1 >> 16) & 0xFFFFu,
                                     o2 & 0xFFFFu, (o2 >> 16) & 0xFFFFu};
      for (int i = 0; i < 6; ++i) {
        ar.now[i].store(now[i], std::memory_order_relaxed);
        ar.prev[i].store(prev[i], std::memory_order_relaxed);
      }
      ar.d6.store(static_cast<std::uint32_t>(d6), std::memory_order_relaxed);
      ar.flags.store((f6_ok ? 0u : 1u) | (f0f2_ok ? 0u : 2u) | (f8f10_ok ? 0u : 4u),
                     std::memory_order_relaxed);
      // cutAF: WHO WROTE IT.  Snapshot the last writer of this entry's f0/f2
      // NOW, while it is still the writer -- at report time it would be a
      // later write and would name the wrong function.
      if (page < kPoolEntries) {
        const LastW& lw = g_lastw[page];
        ar.w_fn.store(lw.fn.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ar.w_addr.store(lw.addr.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ar.w_val.store(lw.value.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ar.w_w.store(lw.width.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ar.w_lr.store(lw.lr.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ar.w_r12.store(lw.r12.load(std::memory_order_relaxed), std::memory_order_relaxed);
      } else {
        ar.w_fn.store("(entry out of range)", std::memory_order_relaxed);
      }
      g_anom_written.store(a + 1u, std::memory_order_release);
    }
  }
  s.page.store(page, std::memory_order_relaxed);
  s.f0.store(p0, std::memory_order_relaxed);
  s.f1.store(p1, std::memory_order_relaxed);
  s.f2.store(p2, std::memory_order_relaxed);
  s.seen.store(1u, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// cutZ: the ALIGNMENT / EARLY-RETURN probe at guest 0x8240A8AC.
//
// WHAT IS BEING MEASURED.  The disputed instruction is
//     0x8240A8AC   rlwinm r10,r10,12,0,19     bytes 55 4A 60 26
// inside sub_8240A848.  Two conventions read its mask differently:
//   LSB-numbered  (bits MB..ME, bit0 = LSB): 0x000FFFFF
//   MSB-numbered  (the PowerPC way for rlwinm): 0xFFFFF000
// The recomp emits the MSB value.  This probe records BOTH, side by side,
// together with the value the guest's own page arithmetic implies, so the
// run settles the question instead of the argument.
//
// FIELDS
//   page   the recomp's value after the FIRST rlwinm of this function
//          (0x8240A898).  That instruction is the page index: the guest
//          computes (slot - G) >> 12 with it.
//   lsbpg  what the LSB-numbered reading of the SAME bytes would have
//          produced there.
//   post   the recomp's r10 after the SECOND rlwinm (0x8240A8AC) = the
//          page's byte offset.
//   alt    what the LSB-numbered reading of the same bytes would have
//          produced there.
//   count  r31, the per-page count the guest took as the divisor.
//   flag   r11 at 0x8240A8D0: 1 = the function proceeds to the push,
//          0 = it returns early.
//   lr     the caller's return address.
//
// THE SENTINEL.  Same rule as fh1_pool_shadow: the guest writes four known
// constants into a LOCAL array immediately before the call and the host
// reads them back in the SAME call.  A mismatch means THIS CHANNEL IS
// BROKEN for that thread -- it can never be mistaken for a measurement.
// ---------------------------------------------------------------------------
namespace fh1_al {
constexpr std::uint32_t kRing = 8192u;
constexpr std::uint32_t kPages = 8192u;
struct Rec {
  std::atomic<std::uint32_t> page;
  std::atomic<std::uint32_t> lsbpg;
  std::atomic<std::uint32_t> post;
  std::atomic<std::uint32_t> alt;
  std::atomic<std::uint32_t> count;
  std::atomic<std::uint32_t> flag;
  std::atomic<std::uint32_t> lr;
};
Rec g_ring[kRing]{};
std::atomic<std::uint32_t> g_n{0};
std::atomic<std::uint32_t> g_reported{0};
std::atomic<std::uint32_t> g_dec{0};
std::atomic<std::uint32_t> g_early{0};
std::atomic<std::uint32_t> g_push{0};
std::atomic<std::uint32_t> g_same{0};
std::atomic<std::uint32_t> g_diff{0};
std::atomic<std::uint32_t> g_sent_ok{0};
std::atomic<std::uint32_t> g_sent_bad{0};
std::atomic<std::uint32_t> g_page_dec[kPages]{};
std::atomic<std::uint32_t> g_page_early[kPages]{};
std::atomic<std::uint32_t> g_page_push[kPages]{};
std::atomic<std::uint32_t> g_page_shown[kPages]{};
}  // namespace fh1_al

extern "C" void fh1_align_probe(std::uint32_t page, std::uint32_t lsbpg,
                                 std::uint32_t post, std::uint32_t alt,
                                 std::uint32_t count, std::uint32_t flag,
                                 std::uint32_t lr, const std::uint32_t* sent) {
  using namespace fh1_al;
  // THE SENTINEL SELF-TEST comes first: if the channel is broken, nothing else
  // this function reports can be trusted.
  if (sent != nullptr) {
    const bool ok = (sent[0] == 0xC0FFEE01u) && (sent[1] == 0xC0FFEE02u) &&
                    (sent[2] == 0xC0FFEE03u) && (sent[3] == 0xC0FFEE04u);
    if (ok) {
      g_sent_ok.fetch_add(1u, std::memory_order_relaxed);
    } else {
      g_sent_bad.fetch_add(1u, std::memory_order_relaxed);
    }
  }
  g_dec.fetch_add(1u, std::memory_order_relaxed);
  if (flag == 0u) {
    g_early.fetch_add(1u, std::memory_order_relaxed);
  } else {
    g_push.fetch_add(1u, std::memory_order_relaxed);
  }
  if (post == alt) {
    g_same.fetch_add(1u, std::memory_order_relaxed);
  } else {
    g_diff.fetch_add(1u, std::memory_order_relaxed);
  }
  if (page < kPages) {
    g_page_dec[page].fetch_add(1u, std::memory_order_relaxed);
    if (flag == 0u) {
      g_page_early[page].fetch_add(1u, std::memory_order_relaxed);
    } else {
      g_page_push[page].fetch_add(1u, std::memory_order_relaxed);
    }
  }
  const std::uint32_t n = g_n.fetch_add(1u, std::memory_order_relaxed);
  auto& r = g_ring[n % kRing];
  r.page.store(page, std::memory_order_relaxed);
  r.lsbpg.store(lsbpg, std::memory_order_relaxed);
  r.post.store(post, std::memory_order_relaxed);
  r.alt.store(alt, std::memory_order_relaxed);
  r.count.store(count, std::memory_order_relaxed);
  r.flag.store(flag, std::memory_order_relaxed);
  r.lr.store(lr, std::memory_order_relaxed);
}

// The flush.  Same policy as the pool-watch ring: overwrite, flush on the
// heartbeat, carry the remainder over.  No new file, no new stream.
static void fh1_align_report() {
  using namespace fh1_al;
  char line[320];
  int m;
  const std::uint32_t n = g_n.load(std::memory_order_relaxed);
  const std::uint32_t from = g_reported.load(std::memory_order_relaxed);
  constexpr std::uint32_t kMax = 2048u;
  std::uint32_t shown = 0u;
  for (std::uint32_t i = from; i < n && shown < kMax; ++i, ++shown) {
    const auto& r = g_ring[i % kRing];
    const std::uint32_t post = r.post.load(std::memory_order_relaxed);
    const std::uint32_t alt = r.alt.load(std::memory_order_relaxed);
    m = std::snprintf(line, sizeof(line),
                      "ALIGN n=%u page=%u lsbpg=%u post=%08X alt=%08X same=%u "
                      "count=%u flag=%u lr=%08X\n",
                      i + 1u, r.page.load(std::memory_order_relaxed),
                      r.lsbpg.load(std::memory_order_relaxed), post, alt,
                      (post == alt) ? 1u : 0u,
                      r.count.load(std::memory_order_relaxed),
                      r.flag.load(std::memory_order_relaxed),
                      r.lr.load(std::memory_order_relaxed));
    if (m > 0) { WatchEmit("%s", line); }
  }
  g_reported.store(from + shown, std::memory_order_relaxed);
  // THE PER-PAGE LEDGER: one line per page whose decision count changed.
  for (std::uint32_t pg = 0; pg < kPages; ++pg) {
    const std::uint32_t d = g_page_dec[pg].load(std::memory_order_relaxed);
    if (d == 0u) { continue; }
    if (g_page_shown[pg].load(std::memory_order_relaxed) == d) { continue; }
    g_page_shown[pg].store(d, std::memory_order_relaxed);
    m = std::snprintf(line, sizeof(line), "ALIGNPAGE page=%u dec=%u early=%u push=%u\n",
                      pg, d, g_page_early[pg].load(std::memory_order_relaxed),
                      g_page_push[pg].load(std::memory_order_relaxed));
    if (m > 0) { WatchEmit("%s", line); }
  }
  m = std::snprintf(line, sizeof(line),
                    "ALIGN-SUM dec=%u early=%u push=%u same=%u diff=%u "
                    "sent_ok=%u sent_bad=%u\n",
                    g_dec.load(std::memory_order_relaxed),
                    g_early.load(std::memory_order_relaxed),
                    g_push.load(std::memory_order_relaxed),
                    g_same.load(std::memory_order_relaxed),
                    g_diff.load(std::memory_order_relaxed),
                    g_sent_ok.load(std::memory_order_relaxed),
                    g_sent_bad.load(std::memory_order_relaxed));
  if (m > 0) { WatchEmit("%s", line); }
}

static void fh1_pool_watch_report() {
  char line[512];
  const std::uint32_t n = fh1_pw::g_n.load(std::memory_order_relaxed);
  int m = std::snprintf(line, sizeof(line),
                        "POOLWATCH total=%u ring=%u anomalies=%u\n", n,
                        fh1_pw::kRing,
                        fh1_pw::g_anom.load(std::memory_order_relaxed));
  if (m > 0) { WatchEmit("%s", line); }

  // cutAF (2026-10-21): THE GUEST-SIDE POOL STORE RING.  Every guest store
  // that landed inside the pool window, whatever its width and whatever the
  // path (a normal store, a compare-and-swap, a SIMD store).  This is the
  // verbatim evidence for "who wrote the sentinel"; the POOLWATCH-ANOM line
  // quotes the last writer of the entry at the moment the anomaly was seen.
  {
    using namespace fh1_pw;
    const std::uint32_t sn = g_store_n.load(std::memory_order_relaxed);
    const std::uint32_t sfrom = g_store_reported.load(std::memory_order_relaxed);
    // cutFP: cap the per-beat dump.  This loop was UNBOUNDED -- it printed
    // every store record ever produced, which is thousands per beat.
    const std::uint32_t kMaxStorePerBeat = 512u;
    std::uint32_t sshown = 0u;
    for (std::uint32_t i = sfrom; i < sn && sshown < kMaxStorePerBeat; ++i, ++sshown) {
      const auto& r = g_store[i % kStoreRing];
      const char* fn = r.fn.load(std::memory_order_relaxed);
      m = std::snprintf(line, sizeof(line),
                        "POOLSTORE seq=%u addr=%08X val=%u w=%u lr=%08X r12=%08X "
                        "fn=%s\n",
                        i + 1u, r.addr.load(std::memory_order_relaxed),
                        r.value.load(std::memory_order_relaxed),
                        r.width.load(std::memory_order_relaxed),
                        r.lr.load(std::memory_order_relaxed),
                        r.r12.load(std::memory_order_relaxed),
                        (fn != nullptr) ? fn : "(none)");
      if (m > 0) { WatchEmit("%s", line); }
    }
    g_store_reported.store(sfrom + sshown, std::memory_order_relaxed);
  }

  // cutAG (2026-10-21): THE FREE-PATH RING.  One record per pop of a cell
  // out of a pool page, with the page's fields before and after, and the
  // chain head after.  Same policy as every other ring here: overwrite,
  // flush on the heartbeat, carry the remainder over.
  {
    using namespace fh1_fp;
    const std::uint32_t pn = g_n.load(std::memory_order_relaxed);
    const std::uint32_t pfrom = g_reported.load(std::memory_order_relaxed);
    const std::uint32_t kMaxFree = 256u;
    std::uint32_t pshown = 0u;
    for (std::uint32_t i = pfrom; i < pn && pshown < kMaxFree; ++i, ++pshown) {
      const auto& fr = g_rec[i % kRing];
      m = std::snprintf(line, sizeof(line),
                        "FREEPOP seq=%u page=%u cell=%08X pre_f4=%04X pre_f6=%04X "
                        "post=%04X/%04X/%04X/%04X head_post=%u idx=%u lr=%08X "
                        "r12=%08X\n",
                        i + 1u, fr.page.load(std::memory_order_relaxed),
                        fr.cell.load(std::memory_order_relaxed),
                        fr.pre_f4.load(std::memory_order_relaxed),
                        fr.pre_f6.load(std::memory_order_relaxed),
                        fr.post_f0.load(std::memory_order_relaxed),
                        fr.post_f2.load(std::memory_order_relaxed),
                        fr.post_f4.load(std::memory_order_relaxed),
                        fr.post_f6.load(std::memory_order_relaxed),
                        fr.head_post.load(std::memory_order_relaxed),
                        fr.idx.load(std::memory_order_relaxed),
                        fr.lr.load(std::memory_order_relaxed),
                        fr.r12.load(std::memory_order_relaxed));
      if (m > 0) { WatchEmit("%s", line); }
    }
    g_reported.store(pfrom + pshown, std::memory_order_relaxed);
    if (pn > pfrom + kMaxFree) {
      m = std::snprintf(line, sizeof(line),
                        "FREEPOP ... %u records carried over to the next beat\n",
                        pn - pfrom - kMaxFree);
      if (m > 0) { WatchEmit("%s", line); }
    }
    // The counters, on every beat: they are cumulative and cannot lose a
    // record the way a ring can.
    m = std::snprintf(line, sizeof(line),
                      "FREEPOP-COUNT calls=%u head_same=%u head_moved=%u "
                      "f6one=%u f4same=%u f6nochange=%u\n",
                      g_calls.load(std::memory_order_relaxed),
                      g_head_same.load(std::memory_order_relaxed),
                      g_head_moved.load(std::memory_order_relaxed),
                      g_f6_one.load(std::memory_order_relaxed),
                      g_f4_same.load(std::memory_order_relaxed),
                      g_f6_nochange.load(std::memory_order_relaxed));
    if (m > 0) { WatchEmit("%s", line); }
    // THE PER-PAGE POP COUNTS: the top pages, so "which page is it looping
    // on" is a measurement and not an inference.
    {
      std::uint32_t best_cnt[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
      std::uint32_t best_page[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
      for (std::uint32_t pg = 0; pg < 4096u; ++pg) {
        const std::uint32_t c = g_page_pop[pg].load(std::memory_order_relaxed);
        if (c == 0u) { continue; }
        for (int k = 0; k < 8; ++k) {
          if (c > best_cnt[k]) {
            for (int j = 7; j > k; --j) {
              best_cnt[j] = best_cnt[j - 1];
              best_page[j] = best_page[j - 1];
            }
            best_cnt[k] = c;
            best_page[k] = pg;
            break;
          }
        }
      }
      for (int k = 0; k < 8; ++k) {
        if (best_cnt[k] == 0u) { break; }
        m = std::snprintf(line, sizeof(line), "FREEPOP-PAGE rank=%d page=%u pops=%u\n",
                          k, best_page[k], best_cnt[k]);
        if (m > 0) { WatchEmit("%s", line); }
      }
    }
  }

  // Only the records that are new since the last beat, so the log is a
  // sequence rather than a repeated dump.
  const std::uint32_t from = fh1_pw::g_reported.load(std::memory_order_relaxed);
  const std::uint32_t to = n;
  // fnw90: the guest delivers the records in BURSTS -- measured 25327 and
  // 25477 records between two heartbeats.  The old code DROPPED everything
  // above 4096 per beat (g_reported was set to `to`, not to the last record
  // actually printed), and a 4096-slot ring was overwritten by the burst
  // before the heartbeat ever saw it.  Now the limit is 16384 per beat and
  // the REST CARRIES OVER to the next beat, so no record is lost; the ring
  // is 65536 slots, so the carry-over backlog fits.
  // cutFP: 16384 records per beat is ~2.5 MB of SD writes; the heartbeat
  // could not keep up and the census stopped after 15 beats.
  const std::uint32_t kMaxPerBeat = 512u;
  std::uint32_t shown = 0u;
  for (std::uint32_t i = from; i < to && shown < kMaxPerBeat; ++i, ++shown) {
    const auto& r = fh1_pw::g_ring[i % fh1_pw::kRing];
    // Load the WRITER id FIRST, with acquire: it is published last by the
    // writer, so this is the load that establishes the happens-before edge
    // for every other field of the record.  Reading the others first could
    // pick up a stale value from the previous occupant of the ring slot.
    const std::uint32_t wid = r.writer.load(std::memory_order_acquire);
    const std::uint32_t addr = r.addr.load(std::memory_order_relaxed);
    const std::uint32_t value = r.value.load(std::memory_order_relaxed);
    const std::uint32_t width = r.width.load(std::memory_order_relaxed);
    const std::uint32_t lr = r.lr.load(std::memory_order_relaxed);
    const std::uint32_t r12 = r.r12.load(std::memory_order_relaxed);
    const std::uint32_t spin = r.in_spin.load(std::memory_order_relaxed);
    const std::uint32_t sid = r.spin_id.load(std::memory_order_relaxed);
    if (wid >= 4u) {
      // fnw90: the NON-store probes get their own line shape.  The old
      // POOLWATCH line is left byte-for-byte alone, because the fnw89
      // analysis scripts parse it.
      const std::uint32_t x0 = r.x0.load(std::memory_order_relaxed);
      const std::uint32_t x1 = r.x1.load(std::memory_order_relaxed);
      const std::uint32_t x2 = r.x2.load(std::memory_order_relaxed);
      const std::uint32_t x3 = r.x3.load(std::memory_order_relaxed);
      m = std::snprintf(line, sizeof(line),
                        "POOLWX seq=%u wid=%u fn=%s v=%u x0=%u x1=%u x2=%u x3=%u "
                        "lr=%08X r12=%08X spin=%u spinid=%u\n",
                        i + 1u, wid, PwNameOf(wid), value, x0, x1, x2, x3, lr, r12,
                        spin, sid);
      if (m > 0) { WatchEmit("%s", line); }
      continue;
    }
    std::uint32_t page = 0xFFFFFFFFu;
    int off = -1;
    if (addr >= fh1_pw::kPoolBase && addr < fh1_pw::kPoolEnd) {
      const std::uint32_t d = addr - fh1_pw::kPoolBase;
      page = d / fh1_pw::kPoolStride;
      off = static_cast<int>(d % fh1_pw::kPoolStride);
    }
    m = std::snprintf(line, sizeof(line),
                      "POOLWATCH seq=%u wid=%u fn=%s addr=%08X page=%u off=%d "
                      "val=%u w=%u lr=%08X r12=%08X spin=%u spinid=%u\n",
                      i + 1u, wid, PwNameOf(wid), addr, page, off, value, width,
                      lr, r12, spin, sid);
    if (m > 0) { WatchEmit("%s", line); }
  }
  if (to > from + kMaxPerBeat) {
    m = std::snprintf(line, sizeof(line),
                      "POOLWATCH ... %u records carried over to the next beat\n",
                      to - from - kMaxPerBeat);
    if (m > 0) { WatchEmit("%s", line); }
  }
  // fnw90: CARRY OVER, not drop.  The old code advanced the cursor to `to`,
  // which silently DISCARDED every record above the per-beat limit.
  fh1_pw::g_reported.store(from + shown, std::memory_order_relaxed);

  // The shadow anomalies, same policy: only the new ones, flushed HERE on the
  // heartbeat and never from the guest thread.
  const std::uint32_t aw = fh1_pw::g_anom_written.load(std::memory_order_acquire);
  const std::uint32_t af = fh1_pw::g_anom_reported.load(std::memory_order_relaxed);
  for (std::uint32_t i = af; i < aw && i < af + 512u; ++i) {
    const auto& a = fh1_pw::g_anom_ring[i % fh1_pw::kAnomRing];
    const std::uint32_t now[6] = {a.now[0].load(std::memory_order_relaxed),
                                  a.now[1].load(std::memory_order_relaxed),
                                  a.now[2].load(std::memory_order_relaxed),
                                  a.now[3].load(std::memory_order_relaxed),
                                  a.now[4].load(std::memory_order_relaxed),
                                  a.now[5].load(std::memory_order_relaxed)};
    const std::uint32_t prev[6] = {a.prev[0].load(std::memory_order_relaxed),
                                   a.prev[1].load(std::memory_order_relaxed),
                                   a.prev[2].load(std::memory_order_relaxed),
                                   a.prev[3].load(std::memory_order_relaxed),
                                   a.prev[4].load(std::memory_order_relaxed),
                                   a.prev[5].load(std::memory_order_relaxed)};
    const int d6 = static_cast<int>(a.d6.load(std::memory_order_relaxed));
    const std::uint32_t flags = a.flags.load(std::memory_order_relaxed);
    const char* wfn = a.w_fn.load(std::memory_order_relaxed);
    m = std::snprintf(line, sizeof(line),
                      "POOLWATCH-ANOM n=%u page=%u f0=%04X f2=%04X f4=%04X f6=%04X "
                      "f8=%04X f10=%04X prev_f0=%04X prev_f2=%04X prev_f4=%04X "
                      "prev_f6=%04X prev_f8=%04X prev_f10=%04X d6=%+d "
                      "f6bad=%d f0f2bad=%d f8f10bad=%d "
                      "wfn=%s waddr=%08X wval=%u ww=%u wlr=%08X wr12=%08X\n",
                      i + 1u, a.page.load(std::memory_order_relaxed), now[0], now[1],
                      now[2], now[3], now[4], now[5], prev[0], prev[1], prev[2],
                      prev[3], prev[4], prev[5], d6, (flags & 1u) ? 1 : 0,
                      (flags & 2u) ? 1 : 0, (flags & 4u) ? 1 : 0,
                      (wfn != nullptr) ? wfn : "(none)",
                      a.w_addr.load(std::memory_order_relaxed),
                      a.w_val.load(std::memory_order_relaxed),
                      a.w_w.load(std::memory_order_relaxed),
                      a.w_lr.load(std::memory_order_relaxed),
                      a.w_r12.load(std::memory_order_relaxed));
    if (m > 0) { WatchEmit("%s", line); }
  }
  fh1_pw::g_anom_reported.store(aw, std::memory_order_relaxed);

  // fnw90: the per-probe-point event counters.  CUMULATIVE, and the point of
  // printing them is that they cannot lose records the way the ring can: if
  // a beat arrives late the oldest ring slots are already overwritten, but
  // these numbers are still exact.
  m = std::snprintf(line, sizeof(line),
                    "POOLWX-COUNT entry=%u branch=%u allocres=%u acall=%u "
                    "aowner=%u afresh=%u spintest=%u store_spin=%u store_alloc=%u "
                    "store_free=%u cs_match=%u cs_mismatch=%u cs_unpaired=%u "
                    "cs_raced=%u clobber_recs=%u pathA=%u pathB=%u allocOK=%u "
                    "allocFail=%u\n",
                    fh1_pw::g_wcount[4].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[5].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[6].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[7].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[8].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[9].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[10].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[1].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[2].load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[3].load(std::memory_order_relaxed),
                    fh1_pw::g_cs_match.load(std::memory_order_relaxed),
                    fh1_pw::g_cs_mismatch.load(std::memory_order_relaxed),
                    fh1_pw::g_cs_unpaired.load(std::memory_order_relaxed),
                    fh1_pw::g_cs_raced.load(std::memory_order_relaxed),
                    fh1_pw::g_wcount[11].load(std::memory_order_relaxed),
                    fh1_pw::g_pathA.load(std::memory_order_relaxed),
                    fh1_pw::g_pathB.load(std::memory_order_relaxed),
                    fh1_pw::g_allocOK.load(std::memory_order_relaxed),
                    fh1_pw::g_allocFail.load(std::memory_order_relaxed));
  if (m > 0) { WatchEmit("%s", line); }

  // fnw90: the per-page ledger and the per-page spin-test statistics, from
  // the HOST-SIDE aggregation (exact, not sampled).  One line per page that
  // either took a spin test or was decremented most; the columns are
  //   page  f6-1  f6+1  reset  spinN  cap  f6min  f6max  max(f6+1)  hits
  // f6-1 is the number of `f6 = f6 - 1` stores, f6+1 the number of
  // `f6 = f6 + 1` stores, reset the number of `f6 = capacity` stores.
  {
    std::uint32_t best[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    for (int k = 0; k < 8; ++k) {
      std::uint32_t bv = 0u;
      std::uint32_t bi = 0u;
      for (std::uint32_t pg = 0; pg < fh1_pw::kPoolEntries; ++pg) {
        if (pg == best[0] || pg == best[1] || pg == best[2] || pg == best[3] ||
            pg == best[4] || pg == best[5] || pg == best[6] || pg == best[7]) {
          continue;
        }
        const std::uint32_t v = fh1_pw::g_dec[pg].load(std::memory_order_relaxed);
        if (v > bv) { bv = v; bi = pg; }
      }
      best[k] = bi;
    }
    for (std::uint32_t pg = 0; pg < fh1_pw::kPoolEntries; ++pg) {
      const std::uint32_t dec = fh1_pw::g_dec[pg].load(std::memory_order_relaxed);
      const std::uint32_t inc = fh1_pw::g_inc[pg].load(std::memory_order_relaxed);
      const std::uint32_t rst = fh1_pw::g_rst[pg].load(std::memory_order_relaxed);
      const fh1_pw::SpinStat& s = fh1_pw::g_spin[pg];
      const std::uint32_t sn = s.n.load(std::memory_order_relaxed);
      if (sn == 0u && dec == 0u && inc == 0u && rst == 0u) { continue; }
      const bool top = (pg == best[0] || pg == best[1] || pg == best[2] ||
                        pg == best[3] || pg == best[4] || pg == best[5] ||
                        pg == best[6] || pg == best[7]);
      if (sn == 0u && !top) { continue; }
      m = std::snprintf(line, sizeof(line),
                        "POOLWX-PAGE page=%u f6dec=%u f6inc=%u f6reset=%u spin=%u "
                        "cap=%u f6min=%u f6max=%u maxf6p1=%u hits=%u\n",
                        pg, dec, inc, rst, sn,
                        s.cap.load(std::memory_order_relaxed),
                        s.f6min.load(std::memory_order_relaxed),
                        s.f6max.load(std::memory_order_relaxed),
                        s.maxp1.load(std::memory_order_relaxed),
                        s.hits.load(std::memory_order_relaxed));
      if (m > 0) { WatchEmit("%s", line); }
    }
  }

  // -------------------------------------------------------------------------
  // cutX: THE PUSH RING (the verbatim evidence) and THE PER-PAGE LEDGER.
  //
  // The push ring holds one record per sub_82CBCC58 entry: the page the push
  // landed on, the SLOT ADDRESS the caller supplied, the arena base the guest
  // used to turn that address into a page index, and the 12-byte pool entry
  // as it was BEFORE the body ran.  The ledger is the aggregate: per page,
  // how many pushes, how many allocator writes, and how many pushes found an
  // entry the allocator had never written.
  //
  // Same policy as the pool-watch ring: overwrite, flush on the heartbeat,
  // carry the remainder over.  No new file, no new stream.
  {
    const std::uint32_t pn = fh1_pw::g_push_n.load(std::memory_order_relaxed);
    const std::uint32_t pfrom = fh1_pw::g_push_reported.load(std::memory_order_relaxed);
    const std::uint32_t kMaxPush = 16384u;
    std::uint32_t pshown = 0u;
    for (std::uint32_t i = pfrom; i < pn && pshown < kMaxPush; ++i, ++pshown) {
      const auto& pr = fh1_pw::g_push[i % fh1_pw::kPushRing];
      const std::uint32_t page = pr.page.load(std::memory_order_relaxed);
      const std::uint32_t slot = pr.slot.load(std::memory_order_relaxed);
      const std::uint32_t gb = pr.gbase.load(std::memory_order_relaxed);
      const std::uint32_t p0 = pr.p0.load(std::memory_order_relaxed);
      const std::uint32_t p1 = pr.p1.load(std::memory_order_relaxed);
      const std::uint32_t p2 = pr.p2.load(std::memory_order_relaxed);
      m = std::snprintf(line, sizeof(line),
                        "POOLPUSH n=%u page=%u slot=%08X gbase=%08X off=%03X "
                        "f=%04X/%04X/%04X/%04X/%04X/%04X lr=%08X\n",
                        i + 1u, page, slot, gb, (slot - gb) & 0xFFFu,
                        p0 & 0xFFFFu, (p0 >> 16) & 0xFFFFu, p1 & 0xFFFFu,
                        (p1 >> 16) & 0xFFFFu, p2 & 0xFFFFu, (p2 >> 16) & 0xFFFFu,
                        pr.lr.load(std::memory_order_relaxed));
      if (m > 0) { WatchEmit("%s", line); }
    }
    fh1_pw::g_push_reported.store(pfrom + pshown, std::memory_order_relaxed);
    if (pn > pfrom + kMaxPush) {
      m = std::snprintf(line, sizeof(line),
                        "POOLPUSH ... %u records carried over to the next beat\n",
                        pn - pfrom - kMaxPush);
      if (m > 0) { WatchEmit("%s", line); }
    }

    // THE PER-PAGE LEDGER.  One line per page whose push count changed since
    // that page was last printed, so the log is a sequence and not a dump.
    std::uint32_t tot_push = 0u, tot_uninit = 0u, tot_zero = 0u, tot_pages = 0u;
    for (std::uint32_t pg = 0; pg < fh1_pw::kArenaPages; ++pg) {
      auto& L = fh1_pw::g_led[pg];
      const std::uint32_t pushes = L.pushes.load(std::memory_order_relaxed);
      if (pushes == 0u) { continue; }
      tot_pages += 1u;
      tot_push += pushes;
      tot_uninit += L.uninit.load(std::memory_order_relaxed);
      tot_zero += L.zero.load(std::memory_order_relaxed);
      const std::uint32_t printed = L.printed.load(std::memory_order_relaxed);
      if (printed == pushes) { continue; }
      L.printed.store(pushes, std::memory_order_relaxed);
      const std::uint32_t p0 = L.first_p0.load(std::memory_order_relaxed);
      const std::uint32_t p1 = L.first_p1.load(std::memory_order_relaxed);
      const std::uint32_t p2 = L.first_p2.load(std::memory_order_relaxed);
      const std::uint32_t q0 = L.last_p0.load(std::memory_order_relaxed);
      const std::uint32_t q1 = L.last_p1.load(std::memory_order_relaxed);
      const std::uint32_t q2 = L.last_p2.load(std::memory_order_relaxed);
      m = std::snprintf(line, sizeof(line),
                        "POOLLED page=%u pushes=%u allocw=%u anyw=%u uninit=%u "
                        "zero=%u first=%04X/%04X/%04X/%04X/%04X/%04X "
                        "last=%04X/%04X/%04X/%04X/%04X/%04X first_slot=%08X "
                        "last_slot=%08X last_off=%03X\n",
                        pg, pushes, L.alloc_w.load(std::memory_order_relaxed),
                        L.any_w.load(std::memory_order_relaxed),
                        L.uninit.load(std::memory_order_relaxed),
                        L.zero.load(std::memory_order_relaxed),
                        p0 & 0xFFFFu, (p0 >> 16) & 0xFFFFu, p1 & 0xFFFFu,
                        (p1 >> 16) & 0xFFFFu, p2 & 0xFFFFu, (p2 >> 16) & 0xFFFFu,
                        q0 & 0xFFFFu, (q0 >> 16) & 0xFFFFu, q1 & 0xFFFFu,
                        (q1 >> 16) & 0xFFFFu, q2 & 0xFFFFu, (q2 >> 16) & 0xFFFFu,
                        L.first_slot.load(std::memory_order_relaxed),
                        L.last_slot.load(std::memory_order_relaxed),
                        L.last_off.load(std::memory_order_relaxed));
      if (m > 0) { WatchEmit("%s", line); }
    }
    // THE SUMMARY and THE SENTINEL SELF-TEST, on every beat: if the sentinel
    // ever fails, every number in this channel is void and the log says so.
    m = std::snprintf(line, sizeof(line),
                      "POOLLED-SUM pushes=%u pages=%u uninit=%u zero=%u "
                      "sent_ok=%u sent_bad=%u rule_ok=%u rule_bad=%u "
                      "alloc_pages=%u alloc_rule_bad=%u ring=%u\n",
                      tot_push, tot_pages, tot_uninit, tot_zero,
                      fh1_pw::g_sent_ok.load(std::memory_order_relaxed),
                      fh1_pw::g_sent_bad.load(std::memory_order_relaxed),
                      fh1_pw::g_rule_ok.load(std::memory_order_relaxed),
                      fh1_pw::g_rule_bad.load(std::memory_order_relaxed),
                      fh1_pw::g_alloc_page_n.load(std::memory_order_relaxed),
                      fh1_pw::g_alloc_rule_bad.load(std::memory_order_relaxed),
                      fh1_pw::kPushRing);
    if (m > 0) { WatchEmit("%s", line); }

    // THE ALLOCATOR'S PAGE TABLE: the page index the allocator chose and the
    // address it put that page at.  Printed when it grows, so the reader can
    // compare the allocator's address with the address the PUSH derived the
    // page from.
    {
      const std::uint32_t np = fh1_pw::g_alloc_page_n.load(std::memory_order_relaxed);
      static std::atomic<std::uint32_t> printed{0};
      const std::uint32_t was = printed.load(std::memory_order_relaxed);
      if (np != was) {
        printed.store(np, std::memory_order_relaxed);
        for (std::uint32_t pg = 0; pg < fh1_pw::kArenaPages; ++pg) {
          const std::uint32_t a = fh1_pw::g_alloc_page_addr[pg].load(std::memory_order_relaxed);
          if (a == 0u) { continue; }
          const std::uint32_t gb = fh1_pw::g_alloc_page_gbase[pg].load(std::memory_order_relaxed);
          m = std::snprintf(line, sizeof(line),
                            "POOLALLOC page=%u addr=%08X gbase=%08X derived=%u\n",
                            pg, a, gb, ((a - gb) >> 12) & 0xFFFFFu);
          if (m > 0) { WatchEmit("%s", line); }
        }
      }
    }
  }
}

static void fh1_cbcc58_report() {
  char line[512];
  const std::uint32_t n = fh1_cbcc::g_n.load(std::memory_order_relaxed);
  int m = std::snprintf(line, sizeof(line),
                        "CBCC58 total=%u ring=%u window=LAST %u calls\n", n, fh1_cbcc::kRing,
                        n < fh1_cbcc::kRing ? n : fh1_cbcc::kRing);
  if (m > 0) { WatchEmit("%s", line); }
  m = std::snprintf(line, sizeof(line), "CBCC58-CALLS guest_calls=%u probe_calls=%u\n",
                    fh1_cbcc::g_calls.load(std::memory_order_relaxed), n);
  if (m > 0) { WatchEmit("%s", line); }
  // THE STORE WATCH summary.  These four counters are whole-run and cannot be
  // lost the way a ring record can.  pre - post is the number of calls whose
  // AFTER marker never appeared, i.e. the number of `sth r11,0(r4)` stores that
  // did not complete.  miss is the number of AFTER markers whose readback did
  // NOT equal the value that was stored -- the access was dropped rather than
  // faulting.
  {
    const std::uint32_t gp = fh1_cbcc::g_store_pre.load(std::memory_order_relaxed);
    const std::uint32_t gq = fh1_cbcc::g_store_post.load(std::memory_order_relaxed);
    const std::uint32_t gok = fh1_cbcc::g_store_ok.load(std::memory_order_relaxed);
    const std::uint32_t gmiss = fh1_cbcc::g_store_miss.load(std::memory_order_relaxed);
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-SUMMARY total_pre=%u total_post=%u total_ok=%u total_miss=%u "
                      "not_completed=%u\n",
                      gp, gq, gok, gmiss, gp - gq);
    if (m > 0) { WatchEmit("%s", line); }
  }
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
    // THE STORE WATCH rows.  stage 10 is immediately BEFORE `sth r11,0(r4)`,
    // stage 11 immediately AFTER it, with the halfword read back.
    //
    // The HOST ADDRESS is the thing that decides whether the store faults, and
    // it is computed in the recomp (the only place that knows `base`): it is
    // exactly (base + r4), which is what REX_STORE_U16 dereferences.  The
    // report therefore classifies THAT address -- inside the guest arena
    // mapping or not -- and compares it against the host's own translation of
    // the same guest VA, so the two can never be confused with each other.
    //
    // The guest page-table state (state/protect/region) comes from the host's
    // own QueryRegionInfo, which is the host's truth about whether the page is
    // committed and readable -- a different claim from "the address is inside
    // the arena mapping", and both are printed.
    if (r.stage == 10u || r.stage == 11u) {
      const std::uint64_t host =
          (static_cast<std::uint64_t>(r.x[2]) << 32) | static_cast<std::uint64_t>(r.x[1]);
      const std::uint32_t gva = r.x[3];
      const std::uint32_t val = r.x[4] & 0xFFFFu;
      const std::uint32_t back = r.x[5] & 0xFFFFu;
      std::uint64_t vmbase = 0;
      std::uint64_t translate = 0;
      bool in_arena = false;
      bool same_as_translate = false;
      std::uint32_t state = 0, protect = 0, region = 0, region_size = 0;
      bool in_heap = false, committed = false, readable = false;
      if (g_cbcc_mem) {
        vmbase = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(g_cbcc_mem->virtual_membase()));
        translate = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(g_cbcc_mem->TranslateVirtual<std::uint8_t*>(gva)));
        in_arena = (host >= vmbase) && (host < vmbase + kCbccArenaSize);
        same_as_translate = (translate == host);
        if (auto* heap = g_cbcc_mem->LookupHeap(gva)) {
          in_heap = (gva >= heap->heap_base()) &&
                    ((gva - heap->heap_base()) < heap->heap_size());
          if (in_heap) {
            rex::memory::HeapAllocationInfo info = {};
            if (heap->QueryRegionInfo(gva, &info)) {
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
      m = std::snprintf(
          line, sizeof(line),
          "CBCC58-S seq=%u %s r1=%08X gva=%08X host=%016llX val=%04X back=%04X "
          "arena_base=%08X off_in_page=%03X %s vmbase=%016llX translate=%016llX "
          "same_as_recomp=%d %s state=%08X prot=%08X region=%08X+%08X committed=%d "
          "readable=%d\n",
          start + i + 1u, (r.stage == 10u) ? "PRE-STORE " : "POST-STORE", r.r1, gva,
          static_cast<unsigned long long>(host), val, back, r.x[6], r.x[7] & 0xFFFu,
          in_arena ? "IN-ARENA " : "OUT-OF-ARENA", static_cast<unsigned long long>(vmbase),
          static_cast<unsigned long long>(translate), same_as_translate ? 1 : 0,
          in_heap ? "IN-HEAP" : "NOT-IN-HEAP", state, protect, region, region_size,
          committed ? 1 : 0, readable ? 1 : 0);
      if (m > 0) { WatchEmit("%s", line); }
      continue;
    }
    // NEW 2026-10-21: the pool entry the scan walks, the value it compares
    // against, the chain head and the guest's own verdict on that comparison.
    // verdict: 1 = the head check gives up, 2 = the walk proceeds,
    //          3 = no chain at all, 4 = head out of range.
    // stage 0 = before the call, stage 1 = after the helper returned (both
    // BEFORE the body), stage 2 = at the function's exit, i.e. AFTER the body
    // -- so a stage-2 row shows the POST-state of the pool entry and cur1=0.
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-X seq=%u stage=%u r5=%08X page=%04X/%04X/%04X/%04X/%04X/%04X "
                      "cur1=%u head=%04X verdict=%u\n",
                      start + i + 1u, r.stage, r.x[1], r.x[7] & 0xFFFFu,
                      (r.x[7] >> 16) & 0xFFFFu, r.x[8] & 0xFFFFu, (r.x[8] >> 16) & 0xFFFFu,
                      r.x[9] & 0xFFFFu, (r.x[9] >> 16) & 0xFFFFu, r.x[90], r.x[91], r.x[94]);
    if (m > 0) { WatchEmit("%s", line); }
  }
  // The FULL dump -- the chain, the 4-entry table and the two elements -- for the
  // LAST PRE-BODY record (stage 0 or 1).  The stage-2 record is taken at the
  // function's exit, after the body has rewritten r3/r4/r7/r8, so its element
  // and chain words are meaningless; only its pool entry is.
  std::uint32_t lastpre = shown;
  while (lastpre > 0u &&
         fh1_cbcc::g_ring[(start + lastpre - 1u) % fh1_cbcc::kRing].stage > 1u) {
    --lastpre;
  }
  if (lastpre > 0u) {
    const auto& r = fh1_cbcc::g_ring[(start + lastpre - 1u) % fh1_cbcc::kRing];
    const std::uint32_t seq = start + lastpre;
    for (std::uint32_t k = 0; k < 12u; ++k) {
      const std::uint32_t idx = r.x[18u + k * 4u + 0u];
      if (idx == 0u && r.x[18u + k * 4u + 1u] == 0u && r.x[18u + k * 4u + 2u] == 0u) break;
      m = std::snprintf(line, sizeof(line),
                        "CBCC58-C seq=%u link=%u idx=%04X f0=%04X f2=%04X f4=%04X f6=%04X "
                        "f8=%04X f10=%04X\n",
                        seq, k, idx, r.x[18u + k * 4u + 1u] & 0xFFFFu,
                        (r.x[18u + k * 4u + 1u] >> 16) & 0xFFFFu,
                        r.x[18u + k * 4u + 2u] & 0xFFFFu, (r.x[18u + k * 4u + 2u] >> 16) & 0xFFFFu,
                        r.x[18u + k * 4u + 3u] & 0xFFFFu, (r.x[18u + k * 4u + 3u] >> 16) & 0xFFFFu);
      if (m > 0) { WatchEmit("%s", line); }
    }
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-T seq=%u tbl=%04X/%04X/%08X %04X/%04X/%08X %04X/%04X/%08X "
                      "%04X/%04X/%08X\n",
                      seq, r.x[10] & 0xFFFFu, (r.x[10] >> 16) & 0xFFFFu, r.x[11],
                      r.x[12] & 0xFFFFu, (r.x[12] >> 16) & 0xFFFFu, r.x[13],
                      r.x[14] & 0xFFFFu, (r.x[14] >> 16) & 0xFFFFu, r.x[15],
                      r.x[16] & 0xFFFFu, (r.x[16] >> 16) & 0xFFFFu, r.x[17]);
    if (m > 0) { WatchEmit("%s", line); }
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-E seq=%u ebase=%08X w0..5=%08X,%08X,%08X,%08X,%08X,%08X\n",
                      seq, r.x[95], r.x[66], r.x[67], r.x[68], r.x[69], r.x[70], r.x[71]);
    if (m > 0) { WatchEmit("%s", line); }
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-E seq=%u ebase=%08X w6..11=%08X,%08X,%08X,%08X,%08X,%08X\n",
                      seq, r.x[95], r.x[72], r.x[73], r.x[74], r.x[75], r.x[76], r.x[77]);
    if (m > 0) { WatchEmit("%s", line); }
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-E seq=%u page_base=%08X w0..5=%08X,%08X,%08X,%08X,%08X,%08X\n",
                      seq, r.x[2], r.x[78], r.x[79], r.x[80], r.x[81], r.x[82], r.x[83]);
    if (m > 0) { WatchEmit("%s", line); }
    m = std::snprintf(line, sizeof(line),
                      "CBCC58-E seq=%u page_base=%08X w6..11=%08X,%08X,%08X,%08X,%08X,%08X\n",
                      seq, r.x[2], r.x[84], r.x[85], r.x[86], r.x[87], r.x[88], r.x[89]);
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

// ---------------------------------------------------------------------------
// cutHM (2026-10-23): the guest's name->location hash table, read from the host.
//
// WHY THIS EXISTS.  The deadlock chain is closed now and the last link is NOT
// a handle problem: the gate slot at 0x832E6404 holds exactly F80003C4, the
// very handle the main thread waits on.  What never happens is the worker's
// NtReleaseSemaphore, because sub_824843E8 never returns.  Inside it the guest
// burns 105,080 isalpha + 96,170 islower + 49,408 toupper per minute across
// 4,854 _stricmp calls, and Eden reports the guest reading UNMAPPED bytes at
// 0x1..0x10 -- it is comparing strings whose pointers are not real.
//
// sub_82C06A58 builds the table and sub_82C01D80 queries it.  Both are
// guest-side, but their layout is mechanically decodable, which means the HOST
// can read the table directly:
//   base + 0     : 16 buckets x 16 bytes
//   bucket + 0   : pointer to the FIRST entry of the bucket
//   bucket + 4   : pointer to the LAST entry of the bucket
//   bucket + 8   : (not the chain -- see the correction below)
//   entry stride : 12 bytes
//   entry + 0    : the entry's HASH  (u32)
//   entry + 6    : the key's length  (u16)
//   entry + 8    : the KEY POINTER
//
// CORRECTION (2026-10-23, after the first version of this probe shipped).
// The first version read bucket+8 as the chain head and entry+0 as the key
// pointer.  BOTH are wrong, and the error produced a plausible-looking but
// false reading ("the key pointer is NULL").  The truth is in the inserter
// sub_82C06AD8, mechanically decoded:
//     lwz r9,4(r29)          r9  = bucket->last
//     lwzx r11,r11,r28      r11 = bucket->first
//     subf r9,r11,r9        (last - first)
//     divw r25,r9,r6        r25 = (last - first) / 12   <- the entry count
//     lwzx r8,r6,r11        r8  = entry->hash
//     lhz  r8,6(r9)         r8  = entry->key_length
//     lwz  r9,8(r9)         r9  = entry->key_pointer
// so the bucket is a CONTIGUOUS ARRAY of 12-byte entries delimited by two
// pointers, the hash is at +0, and the key POINTER is at +8.  A probe that
// guesses a layout instead of decoding it will report confident nonsense,
// and worse: a nonsense reading that agrees with the symptom gets believed.
//
// The question this probe answers is unchanged: is the table EMPTY (every
// lookup misses, so the guest retries forever) or is it full of entries whose
// key pointers are GARBAGE (every lookup compares against unmapped memory)?
// Those are different failures with different fixes, which is the only reason
// this probe exists.  Now it also prints the first key STRING, because a
// garbage key is much easier to recognise as text than as an address.
// ---------------------------------------------------------------------------
void fh1_hashtable_report(rex::memory::Memory* mem) {
  static const std::uint32_t kTable = 0x83442B48u;
  static const std::uint32_t kInitFlag = 0x83442E08u;
  if (!mem) {
    return;
  }
  const std::uint8_t* t = mem->TranslateVirtual(kTable);
  if (!t) {
    WatchEmit("HASHTBL %08X = UNMAPPED\n", kTable);
    return;
  }
  char line[1024];
  int n = snprintf(line, sizeof(line), "HASHTBL %08X init=%08X b:", kTable,
                   rex::memory::load_and_swap<std::uint32_t>(
                       mem->TranslateVirtual(kInitFlag)));
  std::uint32_t b0_first = 0;
  std::uint32_t b0_last = 0;
  std::uint32_t b0_cap = 0;
  for (unsigned i = 0; i < 16u && n > 0 && n < static_cast<int>(sizeof(line));
       ++i) {
    const std::uint8_t* b = t + i * 16u;
    const std::uint32_t first = rex::memory::load_and_swap<std::uint32_t>(b);
    const std::uint32_t last = rex::memory::load_and_swap<std::uint32_t>(b + 4);
    // bucket + 8 is the THIRD pointer of the bucket descriptor.  The grow
    // routine (sub_8261E660) compares bucket[+4] against bucket[+8], so +4 is
    // the USED end and +8 is very likely the ALLOCATED end.  Reading only +0
    // and +4 made every bucket look 9..28 entries long, and the resolver
    // (sub_82C01D08) indexes with (hash & 0xFFF) -- 0..4095.  Whether that is
    // out of bounds depends entirely on the capacity, which is what +8 says.
    const std::uint32_t cap = rex::memory::load_and_swap<std::uint32_t>(b + 8);
    const std::uint32_t used = (last - first) / 12u;
    const std::uint32_t capacity = (cap - first) / 12u;
    n += snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n),
                  " %u/%u", static_cast<unsigned>(used),
                  static_cast<unsigned>(capacity));
    if (i == 0) {
      b0_first = first;
      b0_last = last;
      b0_cap = cap;
    }
  }
  if (n <= 0 || n >= static_cast<int>(sizeof(line))) {
    WatchEmit("*** HASHTBL LINE TRUNCATED (need %d B, buf %d B) ***\n", n,
              static_cast<int>(sizeof(line)));
    return;
  }
  const std::uint8_t* e0 = b0_first ? mem->TranslateVirtual(b0_first) : nullptr;
  if (!e0) {
    snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n),
             "  e0=UNMAPPED(first=%08X last=%08X cap=%08X)\n",
             static_cast<unsigned>(b0_first), static_cast<unsigned>(b0_last),
             static_cast<unsigned>(b0_cap));
    WatchEmit("%s", line);
    return;
  }
  const std::uint32_t hash = rex::memory::load_and_swap<std::uint32_t>(e0);
  const std::uint32_t w4w = rex::memory::load_and_swap<std::uint32_t>(e0 + 4);
  const std::uint32_t keyptr = rex::memory::load_and_swap<std::uint32_t>(e0 + 8);
  n += snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n),
                "  e0@%08X hash=%08X len=%u key=%08X used=%u cap=%u",
                static_cast<unsigned>(b0_first), static_cast<unsigned>(hash),
                static_cast<unsigned>((w4w >> 16) & 0xFFFFu),
                static_cast<unsigned>(keyptr),
                static_cast<unsigned>((b0_last - b0_first) / 12u),
                static_cast<unsigned>((b0_cap - b0_first) / 12u));
  // The key pointer is the whole question: if it is unmapped, the guest's
  // next string comparison walks off the end of the address space, which is
  // exactly what Eden reports as Read8 @ 0x1 .. 0x10.
  const std::uint8_t* kp = keyptr ? mem->TranslateVirtual(keyptr) : nullptr;
  if (!kp) {
    n += snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n),
                  " keymapped=0\n");
  } else {
    n += snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n),
                  " keymapped=1 keytext=\"");
    for (unsigned i = 0; i < 48u && n > 0 &&
                        n < static_cast<int>(sizeof(line)) - 4u; ++i) {
      const unsigned char ch = kp[i];
      if (ch == 0) {
        break;
      }
      line[n++] = (ch >= 0x20u && ch < 0x7Fu) ? static_cast<char>(ch) : '.';
    }
    if (n > 0 && n < static_cast<int>(sizeof(line)) - 2u) {
      line[n++] = '"';
      line[n++] = '\n';
    }
  }
  WatchEmit("%s", line);
}

// beat / elapsed_ms are the parameters of fh1_watch_report(), NOT of this function:
// the FN-WATCH block lives in fh1_watch_report, and an earlier version of this edit
// put the parameters here, which compiled into "beat was not declared in this scope"
// inside the wrong function. Measured from sd_tick0() (armGetSystemTick, ns), NOT
// from frames/30: the frame count is a nominal 30 Hz estimate and drifts, so using it
// as the clock would put a fabricated axis on the one report meant to carry the real
// one.
// ---------------------------------------------------------------------------
// cutAI (2026-10-22): the HOST-SIDE POOL WRITE WATCH report.
//
// WHAT IT PRINTS.  Every host-side event the SDK recorded against the armed
// guest range (the pool at guest 0x83480000-0x83488000):
//
//   POOLWATCH kind=bulk addr=83487978 size=12 caller=0x... tid=3
//             raw=3E3F001C003F800000008000 be16=3E3F/001C/003F/8000/0000/8000
//
// BYTE ORDER, STATED EXPLICITLY.  `raw` is the RAW HOST BYTE STRING at the
// destination, in memory order.  `be16` is the same bytes read as the guest
// reads them: the guest loads guest memory big-endian (REX_LOAD_U16 is
// bswap16), so the guest-visible u16 at offset 2k is the byte-swapped pair
// raw[2k],raw[2k+1].  The previous round compared a raw host read against a
// swapped guest value, which is blind for symmetric values such as 0xFFFF.
//
// The caller is a HOST address (the return address of the SDK function that
// performed the write), so it has to be symbolised against the linked ELF, not
// against the guest image.
// ---------------------------------------------------------------------------
void fh1_host_pool_watch_report() {
  rex::memory::GuestWatchHit hits[64];
  const int n = rex::memory::GuestWatchPeek(hits, 64);
  // The counters first: they cannot be lost by a late heartbeat the way a ring
  // record can, and they are what says "the watch is LIVE" independently of
  // whether the ring happened to hold an interesting record.
  const auto st = rex::memory::GuestWatchGetStats();
  std::uint64_t sites[16] = {0};
  rex::memory::GuestWatchGetSiteCounts(sites, 16);
  {
    char line[320];
    const int ln = snprintf(line, sizeof(line),
                            "HOSTPOOL-SUM events=%llu writes=%llu bytes=%llu "
                            "focus=%llu "
                            "site:zero=%llu fill=%llu copy=%llu allocfix=%llu "
                            "allocrng=%llu xfileread=%llu other=%llu\n",
                            static_cast<unsigned long long>(st.events),
                            static_cast<unsigned long long>(st.writes),
                            static_cast<unsigned long long>(st.bytes),
                            static_cast<unsigned long long>(st.focus),
                            static_cast<unsigned long long>(sites[1]),
                            static_cast<unsigned long long>(sites[2]),
                            static_cast<unsigned long long>(sites[3]),
                            static_cast<unsigned long long>(sites[4]),
                            static_cast<unsigned long long>(sites[5]),
                            static_cast<unsigned long long>(sites[6]),
                            static_cast<unsigned long long>(sites[9]));
    if (ln > 0 && ln < static_cast<int>(sizeof(line))) {
      WatchEmit("%s", line);
    }
  }
  {
    // cutAL (2026-10-22): THE FOCUS RING IS DRAINED UNCONDITIONALLY.
    //
    // THE BUG THIS FIXES.  The focus ring was only drained when the GENERAL
    // ring had nothing new (`if (n <= 0)`).  The general ring has new records
    // on essentially every beat, so the focus ring was NEVER drained, and
    // "zero HOSTPOOL-FOCUS rows" was the DEFAULT OUTPUT OF A DRAIN THAT NEVER
    // RAN -- not evidence that nothing wrote into the pool.  Every earlier
    // conclusion of the form "no host write landed in the pool" that was drawn
    // from an empty HOSTPOOL-FOCUS is therefore VOID: the measurement never
    // happened.  (The counter-based evidence in the same logs -- the write
    // counters and the per-site counts -- was never affected, because those
    // are cumulative and cannot be lost.)
    //
    // The focus ring is now drained every beat, unconditionally.  It is a
    // 64-entry ring that nothing else can evict, so it is the authoritative
    // answer to "did anything write into the pool window?".
    rex::memory::GuestWatchHit focus[16];
    const int fn = rex::memory::GuestWatchPeekFocus(focus, 16);
    for (int i = 0; i < fn; ++i) {
      const rex::memory::GuestWatchHit& h = focus[i];
      char raw[64];
      int ro = 0;
      for (int b = 0; b < 16; ++b) {
        ro += snprintf(raw + ro, sizeof(raw) - static_cast<size_t>(ro), "%02X", h.bytes[b]);
      }
      const char* site = "?";
      switch (h.site) {
        case rex::memory::kGWSite_MemoryZero: site = "memzero"; break;
        case rex::memory::kGWSite_MemoryFill: site = "memfill"; break;
        case rex::memory::kGWSite_MemoryCopy: site = "memcopy"; break;
        case rex::memory::kGWSite_AllocFixedScribble: site = "allocfix"; break;
        case rex::memory::kGWSite_AllocRangeScribble: site = "allocrng"; break;
        case rex::memory::kGWSite_XFileRead: site = "xfileread"; break;
        case rex::memory::kGWSite_XFileWrite: site = "xfilewrite"; break;
        default: site = (h.site == 0u) ? "unknown" : "other"; break;
      }
      const bool src_is_image =
          h.src_guest_addr >= 0x82000000u && h.src_guest_addr < 0x83620000u;
      char line[320];
      const int ln = snprintf(line, sizeof(line),
                              "HOSTPOOL-FOCUS site=%s dst=%08X size=%u src=%08X "
                              "srcsize=%u %s caller=%08X tid=%u raw=%s\n",
                              site, h.guest_addr, h.size, h.src_guest_addr, h.src_size,
                              src_is_image ? "SRC=IMAGE" : "", h.caller, h.tid, raw);
      if (ln > 0 && ln < static_cast<int>(sizeof(line))) {
        WatchEmit("%s", line);
      }
    }
    return;
  }
  for (int i = 0; i < n; ++i) {
    const rex::memory::GuestWatchHit& h = hits[i];
    char raw[64];
    char be[64];
    int ro = 0;
    int bo = 0;
    for (int b = 0; b < 16; ++b) {
      ro += snprintf(raw + ro, sizeof(raw) - static_cast<size_t>(ro), "%02X", h.bytes[b]);
    }
    // The guest's view: big-endian u16 at each even offset.
    for (int b = 0; b < 16; b += 2) {
      const std::uint16_t v = static_cast<std::uint16_t>(
          (static_cast<std::uint16_t>(h.bytes[b]) << 8) | h.bytes[b + 1]);
      bo += snprintf(be + bo, sizeof(be) - static_cast<size_t>(bo), "%s%04X",
                     b ? "/" : "", v);
    }
    const char* kind = h.kind == 0 ? "ptr" : (h.kind == 1 ? "store" : "bulk");
    const char* site = "?";
    switch (h.site) {
      case rex::memory::kGWSite_MemoryZero: site = "memzero"; break;
      case rex::memory::kGWSite_MemoryFill: site = "memfill"; break;
      case rex::memory::kGWSite_MemoryCopy: site = "memcopy"; break;
      case rex::memory::kGWSite_AllocFixedScribble: site = "allocfix"; break;
      case rex::memory::kGWSite_AllocRangeScribble: site = "allocrng"; break;
      case rex::memory::kGWSite_XFileRead: site = "xfileread"; break;
      case rex::memory::kGWSite_XFileWrite: site = "xfilewrite"; break;
      case rex::memory::kGWSite_PositiveControl: site = "posctl"; break;
      default: site = (h.site == 0u) ? "unknown" : "other"; break;
    }
    // cutAJ: the SOURCE.  A copy out of the guest IMAGE has a non-zero
    // src_guest_addr inside the image range (0x82000000-0x83620000); a copy
    // from a file or a host buffer has src_guest_addr == 0.
    const bool src_is_image =
        h.src_guest_addr >= 0x82000000u && h.src_guest_addr < 0x83620000u;
    char line[400];
    const int ln = snprintf(line, sizeof(line),
                            "HOSTPOOL kind=%s site=%s dst=%08X size=%u src=%08X "
                            "srcsize=%u %s caller=%08X tid=%u raw=%s be16=%s\n",
                            kind, site, h.guest_addr, h.size, h.src_guest_addr,
                            h.src_size, src_is_image ? "SRC=IMAGE" : "",
                            h.caller, h.tid, raw, be);
    if (ln > 0 && ln < static_cast<int>(sizeof(line))) {
      WatchEmit("%s", line);
    }
  }
}

// ---------------------------------------------------------------------------
// cutAI (2026-10-22): the THREAD ATTRIBUTION report.
//
// One line per (function, thread): the cumulative entry count of that guest
// function, split by the host thread it ran on.  This is what turns "push
// 4058, pop 6137" into "push ran on thread A 4058 times, pop ran on thread A
// 6137 times", which is the question the deadlock turns on.
// ---------------------------------------------------------------------------
void fh1_thread_watch_report() {
  for (int w = 0; w < kThreadWatchCount; ++w) {
    std::uint32_t total = 0;
    for (int b = 0; b < kThreadBuckets; ++b) {
      total += g_thread_watch_count[w][b].load(std::memory_order_relaxed);
    }
    if (total == 0u) {
      continue;
    }
    for (int b = 0; b < kThreadBuckets; ++b) {
      const std::uint32_t c = g_thread_watch_count[w][b].load(std::memory_order_relaxed);
      if (!c) {
        continue;
      }
      const std::uint32_t tid = g_thread_watch_tid[w][b].load(std::memory_order_relaxed);
      char line[192];
      const int ln = snprintf(line, sizeof(line),
                              "THREAD-WATCH %-14s tid=%08X entries=%-9u of %u\n",
                              kThreadWatchNames[w], tid, c, total);
      if (ln > 0 && ln < static_cast<int>(sizeof(line))) {
        WatchEmit("%s", line);
      }
    }
  }
}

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
  // cutFP: only the tail of the ring.  1024 lines per beat is 100 KB of SD
  // writes every beat, and it was a large part of why the census stopped
  // after 15 beats.  The counts above are cumulative and unchanged.
  const std::uint32_t kPcDump = 64u;
  const std::uint32_t lo = w > kPcRing ? w - kPcRing : 0;
  const std::uint32_t start = (w - lo) > kPcDump ? (w - kPcDump) : lo;
  if (start > lo) {
    char note[128];
    const int nn = snprintf(note, sizeof(note),
                            "  ... %u earlier PC samples not shown (ring=%u)\n",
                            start - lo, kPcRing);
    if (nn > 0) { WatchEmit("%s", note); }
  }
  for (std::uint32_t i = start; i < w; ++i) {
    const std::uint32_t k = i % kPcRing;
    if (!g_ring_fn[k]) {
      continue;
    }
    n = snprintf(line, sizeof(line), "  i=%-4u fn=%s base=%08X tid=%08X\n", i - lo,
                 g_ring_fn[k] ? g_ring_fn[k] : "(null)", g_ring_base[k], g_ring_tid[k]);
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

  // The destinations of every indirect dispatch, plus the dedicated
  // xstart-window counter.  See the comment on g_all_ring.
  {
    const std::uint32_t xs = g_xstart_alias_hits.load(std::memory_order_relaxed);
    char h[192];
    snprintf(h, sizeof(h),
             "INDIRECT-TARGETS n=%u  xstart_window_hits=%u%s\n", all, xs,
             xs ? "   <<< AN INDIRECT DISPATCH LANDED ON THE GUEST ENTRY POINT" : "");
    WatchEmit("%s", h);
  }
    // The guest-side xstart entry probe.
    {
      const std::uint32_t n = g_xstart_probe_n.load(std::memory_order_relaxed);
      char h[96];
      snprintf(h, sizeof(h), "XSTART-ENTRY-PROBE n=%u\n", n);
      WatchEmit("%s", h);
    }
    for (std::uint32_t i = 0; i < kXstartProbeMax; ++i) {
      if (i >= g_xstart_probe_n.load(std::memory_order_relaxed)) break;
      const std::uint32_t lr = g_xstart_probe_lr[i].load(std::memory_order_relaxed);
      const std::uint32_t dp = g_xstart_probe_disp[i].load(std::memory_order_relaxed);
      char row[160];
      snprintf(row, sizeof(row),
               "  XSTART-ENTRY[%u] lr=0x%08X dispatch=0x%08X%s%s\n", i, lr, dp,
               lr == 0xBCBCBCBCu ? "   <<< via FunctionDispatcher::Execute" : "",
               (dp != 0 && dp != 0x82A6FBC0u) ? "   <<< resume at a label" : "");
      WatchEmit("%s", row);
    }
  // The guest-side ctor-walker entry probe.
  {
    const std::uint32_t n = g_ctorwalk_probe_n.load(std::memory_order_relaxed);
    char h[96];
    snprintf(h, sizeof(h), "CTORWALK-ENTRY-PROBE n=%u\n", n);
    WatchEmit("%s", h);
  }
  for (std::uint32_t i = 0; i < kCtorWalkProbeMax; ++i) {
    if (i >= g_ctorwalk_probe_n.load(std::memory_order_relaxed)) break;
    const std::uint32_t lr = g_ctorwalk_probe_lr[i].load(std::memory_order_relaxed);
    const std::uint32_t dp = g_ctorwalk_probe_disp[i].load(std::memory_order_relaxed);
    char row[160];
    snprintf(row, sizeof(row),
             "  CTORWALK-ENTRY[%u] lr=0x%08X dispatch=0x%08X\n", i, lr, dp);
    WatchEmit("%s", row);
  }
  for (std::uint32_t i = 0; i < kAllRing && i < all; ++i) {
    const std::uint32_t t = g_all_ring[i].load(std::memory_order_relaxed);
    const bool is_xs = (t >= kXstartLo && t <= kXstartHi);
    char row[128];
    snprintf(row, sizeof(row), "  INDIRECT[%u] 0x%08X%s\n", i, t,
             is_xs ? "   <<< xstart" : "");
    WatchEmit("%s", row);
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
  {
    // cutBR: the stalling list walk.  `done` counts walks that terminated;
    // `ticks` counts iterations.  The last eight samples are
    // r11:r10:r8:r9 = node : tail-sentinel : size-field : size-limit.
    const std::uint32_t ticks = g_loop_ticks.load(std::memory_order_relaxed);
    const std::uint32_t dones = g_loop_dones.load(std::memory_order_relaxed);
    const std::uint32_t pos = g_loop_pos.load(std::memory_order_relaxed);
    char line[1024];
    int n = snprintf(line, sizeof(line),
                     "LOOP-TICK total=%u done=%u last=", ticks, dones);
    for (int i = 0; i < 8 && n > 0 && n < (int)sizeof(line) - 64; ++i) {
      const std::uint32_t slot = (pos + kLoopRing - 1 - i) % kLoopRing;
      const LoopSlot& s = g_loop_ring[slot];
      const std::uint32_t s1 = s.seq.load(std::memory_order_acquire);
      const std::uint64_t a = s.a.load(std::memory_order_relaxed);
      const std::uint64_t b = s.b.load(std::memory_order_relaxed);
      const std::uint32_t s2 = s.seq.load(std::memory_order_acquire);
      if ((s1 & 1u) != 0 || s1 != s2) {
        n += snprintf(line + n, sizeof(line) - n, "?.?.?.? ");
        continue;
      }
      n += snprintf(line + n, sizeof(line) - n, "%08X:%08X:%08X:%08X ",
                    (std::uint32_t)(a & 0xFFFFFFFFu), (std::uint32_t)(a >> 32),
                    (std::uint32_t)(b & 0xFFFFFFFFu), (std::uint32_t)(b >> 32));
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutBX: the memcpys in sub_82CC1210.  v0 = source cursor, v1 = END
    // pointer, v2 = destination cursor.  The copy's only exit is
    // "source cursor == end pointer", and the cursor steps by 8.
    const std::uint32_t ticks = g_copy_ticks.load(std::memory_order_relaxed);
    const std::uint32_t dones = g_copy_dones.load(std::memory_order_relaxed);
    const std::uint32_t pos = g_copy_pos.load(std::memory_order_relaxed);
    char line[1024];
    int n = snprintf(line, sizeof(line), "COPY-TICK total=%u done=%u last=", ticks, dones);
    for (int i = 0; i < 8 && n > 0 && n < (int)sizeof(line) - 64; ++i) {
      const std::uint32_t slot = (pos + kCopyRing - 1 - i) % kCopyRing;
      const CopySlot& s = g_copy_ring[slot];
      const std::uint32_t s1 = s.seq.load(std::memory_order_acquire);
      const std::uint64_t a = s.a.load(std::memory_order_relaxed);
      const std::uint64_t b = s.b.load(std::memory_order_relaxed);
      const std::uint32_t s2 = s.seq.load(std::memory_order_acquire);
      if ((s1 & 1u) != 0 || s1 != s2) {
        n += snprintf(line + n, sizeof(line) - n, "?.?.? ");
        continue;
      }
      const std::uint32_t src = (std::uint32_t)(a & 0xFFFFFFFFu);
      const std::uint32_t end = (std::uint32_t)(a >> 32);
      const std::uint32_t dst = (std::uint32_t)(b & 0xFFFFFFFFu);
      n += snprintf(line + n, sizeof(line) - n, "%08X/%08X/%08X%s ", src, end, dst,
                    (src == end) ? "*" : "");
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutCD: entry vs exit for the three functions in the worker's cycle.
    // A tag whose entry count exceeds its exit count is the call that never
    // returns -- the one thing the census alone cannot tell us.
    char line[4096];
    int n = snprintf(line, sizeof(line), "ENTER-EXIT");
    for (int t = 1; t < kEntExtTags; ++t) {
      const std::uint32_t e = g_ent_count[t].load(std::memory_order_relaxed);
      const std::uint32_t x = g_ext_count[t].load(std::memory_order_relaxed);
      n += snprintf(line + n, sizeof(line) - n, "  %s ent=%u ext=%u%s", kEntExtName[t], e, x,
                    (e > x) ? " <== NOT RETURNED" : "");
      if (e > x) {
        // cutEM: WHICH thread is inside it.  A non-zero depth means that host
        // thread is still in the function -- the frame the thread is stuck on.
        for (int b = 0; b < kStuckBuckets; ++b) {
          const std::uint32_t d = g_stuck_depth[t][b].load(std::memory_order_relaxed);
          if (d) {
            n += snprintf(line + n, sizeof(line) - n, "[tid=%08X depth=%u]",
                          g_stuck_tid[t][b].load(std::memory_order_relaxed), d);
          }
        }
      }
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutCK: straight-line bisection markers.  A tag that never fires is past
    // the stall; the highest-numbered tag that does fire is the last point the
    // guest reached.
    char line[4096];
    int n = snprintf(line, sizeof(line), "MARK");
    for (int t = 0; t < kMarkTags; ++t) {
      const std::uint32_t v = g_mark_count[t].load(std::memory_order_relaxed);
      if (v) {
        const std::uint32_t mt = g_mark_tid[t].load(std::memory_order_relaxed);
        n += snprintf(line + n, sizeof(line) - n, " t%d=%u@%08X", t, v, mt);
      }
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutCU: the byte-comparison loop.  `same` counts iterations where the byte
    // matched; `sameptr` counts iterations where the string pointer did not
    // advance (stuck on one character rather than walking the string).
    const std::uint32_t calls = g_cutcu_calls.load(std::memory_order_relaxed);
    const std::uint32_t same = g_cutcu_same.load(std::memory_order_relaxed);
    const std::uint32_t sameptr = g_cutcu_sameptr.load(std::memory_order_relaxed);
    const std::uint32_t pos = g_cutcu_pos.load(std::memory_order_relaxed);
    char line[768];
    int n = snprintf(line, sizeof(line), "BYTEPROBE calls=%u same=%u sameptr=%u last=",
                     calls, same, sameptr);
    for (int i = 0; i < kCutCuRing && n > 0 && n < (int)sizeof(line) - 64; ++i) {
      const std::uint32_t slot = (pos + kCutCuRing - 1 - i) % kCutCuRing;
      const CutCuSlot& s = g_cutcu_ring[slot];
      n += snprintf(line + n, sizeof(line) - n, "%08X/%02X/%02X[", s.ptr, s.want, s.got);
      for (std::uint32_t k = 0; k < s.txtlen && k < 24; ++k) {
        n += snprintf(line + n, sizeof(line) - n, "%02X", s.txt[k]);
      }
      if (s.txtlen == 0) {
        n += snprintf(line + n, sizeof(line) - n, "..");
      }
      n += snprintf(line + n, sizeof(line) - n, "] ");
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutDD: the search's return value, iteration after iteration.
    const std::uint32_t calls = g_match_calls.load(std::memory_order_relaxed);
    const std::uint32_t same = g_match_same.load(std::memory_order_relaxed);
    const std::uint32_t pos = g_match_pos.load(std::memory_order_relaxed);
    char line[4096];
    int n = snprintf(line, sizeof(line), "MATCHPROBE calls=%u same=%u last=", calls, same);
    for (int i = 0; i < kMatchRing && n > 0 && n < (int)sizeof(line) - 64; ++i) {
      const std::uint32_t slot = (pos + kMatchRing - 1 - i) % kMatchRing;
      n += snprintf(line + n, sizeof(line) - n, "%08X(k=%08X) ", g_match_ring[slot],
                    g_match_key[slot]);
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutDE: the 40-byte-stride table walk's offset vs its end pointer.
    const std::uint32_t calls = g_tblwalk_calls.load(std::memory_order_relaxed);
    const std::uint32_t never = g_tblwalk_never.load(std::memory_order_relaxed);
    const std::uint32_t unaligned = g_tblwalk_unaligned.load(std::memory_order_relaxed);
    const std::uint32_t enters = g_tblwalk_enters.load(std::memory_order_relaxed);
    const std::uint32_t aligned = g_tblwalk_delta_aligned.load(std::memory_order_relaxed);
    const std::uint32_t sok = g_tblwalk_stride_ok.load(std::memory_order_relaxed);
    const std::uint32_t sbad = g_tblwalk_stride_bad.load(std::memory_order_relaxed);
    const std::uint32_t start = g_tblwalk_start.load(std::memory_order_relaxed);
    const std::uint32_t r20 = g_tblwalk_r20.load(std::memory_order_relaxed);
    const std::uint32_t pos = g_tblwalk_pos.load(std::memory_order_relaxed);
    char line[4096];
    int n = snprintf(line, sizeof(line),
                     "TBLWALK enters=%u calls=%u neverEq=%u unaligned=%u deltaAligned=%u "
                     "strideOk=%u strideBad=%u start=%08X r20=%08X last=",
                     enters, calls, never, unaligned, aligned, sok, sbad, start, r20);
    for (int i = 0; i < kTblWalkRing && n > 0 && n < (int)sizeof(line) - 64; ++i) {
      const std::uint32_t slot = (pos + kTblWalkRing - 1 - i) % kTblWalkRing;
      const std::uint32_t cur = g_tblwalk_cur[slot];
      const std::uint32_t end = g_tblwalk_end[slot];
      n += snprintf(line + n, sizeof(line) - n, "%08X->%08X(d=%d,m=%d) ", cur, end,
                    (int)(end - cur), (int)((end - cur) % 40u));
    }
    if (n > 0 && n < (int)sizeof(line) - 2) {
      n += snprintf(line + n, sizeof(line) - n, "\n");
      WatchEmit("%s", line);
    }
  }
  {
    // cutDQ: is the process-wide global critical region permanently held?
    // try_lock on a mutex owned by ANOTHER thread is non-destructive; if it
    // succeeds we own it and must give it straight back.
    bool region_free = false;
    try {
      std::unique_lock<std::recursive_mutex> lk(rex::thread::global_critical_region::mutex(),
                                                std::try_to_lock);
      region_free = lk.owns_lock();
    } catch (...) {
      region_free = false;
    }
    if (region_free) {
      g_lockp_region_free.fetch_add(1u, std::memory_order_relaxed);
    } else {
      g_lockp_region_held.fetch_add(1u, std::memory_order_relaxed);
    }
    const std::uint32_t s1 = g_lockp_s1.load(std::memory_order_relaxed);
    const std::uint32_t s2 = g_lockp_s2.load(std::memory_order_relaxed);
    const std::uint32_t ok = g_lockp_casok.load(std::memory_order_relaxed);
    const std::uint32_t bad = g_lockp_casfail.load(std::memory_order_relaxed);
    const std::uint32_t word = g_lockp_word.load(std::memory_order_relaxed);
    const std::uint32_t r11 = g_lockp_r11.load(std::memory_order_relaxed);
    const std::uint32_t rf = g_lockp_region_free.load(std::memory_order_relaxed);
    const std::uint32_t rh = g_lockp_region_held.load(std::memory_order_relaxed);
    char line[256];
    snprintf(line, sizeof(line),
             "LOCKPROBE s1=%u s2=%u casok=%u casfail=%u word=%08X r11=%08X "
             "region_free=%u region_held=%u\n",
             s1, s2, ok, bad, word, r11, rf, rh);
    WatchEmit("%s", line);
  }
  {
    // cutDV: the job-queue producer's branch histogram.
    const std::uint32_t s1 = g_jobq_s1.load(std::memory_order_relaxed);
    const std::uint32_t s2 = g_jobq_s2.load(std::memory_order_relaxed);
    const std::uint32_t s3 = g_jobq_s3.load(std::memory_order_relaxed);
    const std::uint32_t s4 = g_jobq_s4.load(std::memory_order_relaxed);
    const std::uint32_t a1 = g_jobq_a1.load(std::memory_order_relaxed);
    const std::uint32_t a2 = g_jobq_a2.load(std::memory_order_relaxed);
    const std::uint32_t a3 = g_jobq_a3.load(std::memory_order_relaxed);
    const std::uint32_t b3 = g_jobq_b3.load(std::memory_order_relaxed);
    const std::uint32_t ev = g_jobq_evptr.load(std::memory_order_relaxed);
    char line[256];
    snprintf(line, sizeof(line),
             "JOBQ entry=%u busyGiveUp=%u decide=%u signal=%u busy=%08X busy2=%08X "
             "r10=%08X ringbase=%08X evptr=%08X\n",
             s1, s2, s3, s4, a1, a2, a3, b3, ev);
    WatchEmit("%s", line);
  }
  {
    // cutEE: the job-queue structures, read from the host.
    const std::uint32_t beat = g_jobsnap_beats.fetch_add(1u, std::memory_order_relaxed);
    char line[4096];
    int n = 0;
    n += snprintf(line + n, sizeof(line) - n, "JOBSNAP beat=%u vtable[0x%08X]:", beat, kJobVtableGva);
    for (std::uint32_t i = 0; i < 10u && n < 900; ++i) {
      std::uint32_t v = 0;
      if (!fh1_jobsnap_word(kJobVtableGva + 4u * i, &v)) {
        n += snprintf(line + n, sizeof(line) - n, " ?");
        continue;
      }
      n += snprintf(line + n, sizeof(line) - n, " %08X", v);
    }
    n += snprintf(line + n, sizeof(line) - n, " | queue[0x%08X]:", kJobQueueGva);
    for (std::uint32_t i = 0; i < 10u && n < 990; ++i) {
      std::uint32_t v = 0;
      if (!fh1_jobsnap_word(kJobQueueGva + 4u * i, &v)) {
        n += snprintf(line + n, sizeof(line) - n, " ?");
        continue;
      }
      n += snprintf(line + n, sizeof(line) - n, " %08X", v);
    }
    n += snprintf(line + n, sizeof(line) - n, " | thr[0x%08X]:", kJobThreadTblGva);
    for (std::uint32_t i = 0; i < 8u && n < 1010; ++i) {
      std::uint32_t v = 0;
      if (!fh1_jobsnap_word(kJobThreadTblGva + 8u * i, &v)) {
        n += snprintf(line + n, sizeof(line) - n, " ?");
        continue;
      }
      n += snprintf(line + n, sizeof(line) - n, " %08X", v);
    }
    n += snprintf(line + n, sizeof(line) - n, "\n");
    if (n > 0 && n < (int)sizeof(line) - 2) {
      WatchEmit("%s", line);
    }
  }
  {
    // cutEI: where the worker's chain stopped, and on which host thread.
    char line[4096];
    int n = snprintf(line, sizeof(line), "CHAINPROBE3");
    for (std::uint32_t s = 6u; s <= 10u; ++s) {
      n += snprintf(line + n, sizeof(line) - n,
                    " s%u=%u(tid%08X,a%08X)", s,
                    g_chainp[s].load(std::memory_order_relaxed),
                    g_chainp_tid[s].load(std::memory_order_relaxed),
                    g_chainp_a[s].load(std::memory_order_relaxed));
    }
    n += snprintf(line + n, sizeof(line) - n, "\n");
    if (n > 0 && n < (int)sizeof(line) - 2) {
      WatchEmit("%s", line);
    }
  }
  {
    // cutEJ: the atomic-increment retry loop.
    char line[256];
    snprintf(line, sizeof(line),
             "SPINPROBE calls=%u retries=%u ok=%u obj=%08X addr=%08X val=%08X prev=%08X\n",
             g_spinp_calls.load(std::memory_order_relaxed),
             g_spinp_retry.load(std::memory_order_relaxed),
             g_spinp_ok.load(std::memory_order_relaxed),
             g_spinp_obj.load(std::memory_order_relaxed),
             g_spinp_addr.load(std::memory_order_relaxed),
             g_spinp_val.load(std::memory_order_relaxed),
             g_spinp_prev.load(std::memory_order_relaxed));
    WatchEmit("%s", line);
  }
  {
    // cutEK: what the guest's mfmsr returned, and the global lock count.
    char line[256];
    const std::uint32_t sl = g_spinp_slot.load(std::memory_order_relaxed) & 3u;
    const std::uint32_t pv = (sl + 3u) & 3u;
    snprintf(line, sizeof(line),
             "MSRPROBE n=%u | msr=%08X gcount=%u | msr=%08X gcount=%u",
             g_spinp_n.load(std::memory_order_relaxed),
             g_spinp_msr[sl].load(std::memory_order_relaxed),
             g_spinp_gcount[sl].load(std::memory_order_relaxed),
             g_spinp_msr[pv].load(std::memory_order_relaxed),
             g_spinp_gcount[pv].load(std::memory_order_relaxed));
    WatchEmit("%s", line);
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

// ===========================================================================
// cutJD -- the live guest-thread-state probe.  2026-10-23.
//
// WHY (measured; full write-up in eden-test/_scratch/cutJD-thread-probe.md)
// -------------------------------------------------------------------------
// The call census stops advancing at beat=36 / t=1.819 s while the guest keeps
// running for another 98 s.  The census's beat number is NOT a counter of its
// own: the heartbeat calls
//
//     fh1_watch_report(frames / 30u, ...)
//
// so "the census stopped" and "the applet's frame counter stopped" are the
// SAME statement.  The census is a VIEW of the heartbeat, and the heartbeat is
// what died.  Everything the census says about "where the worker thread is"
// therefore describes t=1.8 s, which is what produced the earlier wrong
// root-cause conclusion.
//
// WHERE IT RUNS
// -------------
// On its OWN host thread, not on the applet thread.  That is the entire point:
// the applet thread is the one that wedges, and a probe that shares its fate
// cannot report the wedge.
//
// WHAT IT COSTS
// -------------
// One sample per second: one SnapshotThreads() (a copy of the thread table
// under the SDK's global critical region) and then, per thread, a dozen field
// reads plus at most 24 guest-stack word reads.  No allocation in the loop
// beyond the snapshot vector itself.  NO WRITES TO GUEST MEMORY: the probe
// only reads.
//
// WHAT IT RECORDS, PER GUEST THREAD
// ---------------------------------
//   host handle, guest X_KTHREAD pointer, guest thread id, start address,
//   the guest thread state byte (X_KTHREAD.thread_state, KTHREAD_STATE_*),
//   the guest wait_result, the context-switch counter, guest LR, guest SP,
//   r12/r30/r31, the dispatch address, the last indirect target, and the
//   guest stack words around SP with the guest-code words filtered out of
//   them as a short backtrace.
//
// ON THE GUEST "PC"
// -----------------
// The SDK keeps NO host-independent guest PC for recompiled code: the guest
// runs as AOT host functions, so the host PC is an address inside the
// recompiled image, not a guest address.  What the SDK does keep is
// PPCContext::dispatch_address -- the GUEST address the thread will resume at
// -- and PPCContext::lr.  This probe records dispatch_address in the "pc="
// column and says so in the header line, so the column cannot be mistaken
// for a host PC.
// ===========================================================================
namespace fh1_thread_state {

// Two clocks, because no single clock works.
//
// ProbeNowMs()  -- std::chrono::steady_clock, i.e. libsysbase's
//   clock_gettime.  On a GUEST thread this does NOT track wall time: Eden's
//   clock_gettime is serviced from the emulated cpu, and the guest's cores
//   advance their timers at roughly 1% of wall speed (MEASURED: the probe's
//   `t=` column advanced 2 seconds over 150 seconds of wall clock).
// AppletNowMs() -- armGetSystemTick() read on the APPLET thread, where it
//   DOES track wall time (the census's own `t=` axis is that clock, and it
//   agrees with the Eden log to the millisecond).
//
// The applet publishes its clock through g_hb_tick, so the probe can gate on
// a real wall clock while the applet is alive, and fall back to its own
// (slow) clock when the applet is stuck -- which is the case this probe
// exists to observe.
inline std::uint64_t ProbeNowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

inline std::uint64_t AppletNowMs() {
  return armGetSystemTick() / 1000000ull;
}

// --- the log file ---------------------------------------------------------
//
// Always open, one flush per line.  The same discipline as fh1_trace.h, and
// for the same reason: the harness ends a run with taskkill, and Windows
// TerminateProcess runs neither atexit handlers nor signal handlers, so a
// line still sitting in stdio's buffer when the process dies is a line that
// never existed.
//
// One writer (the probe thread) plus one bootstrap sample from the applet
// thread, so there is a lock -- a std::atomic_flag spin, because the critical
// section is a few hundred bytes of memcpy and never blocks on I/O.
inline constexpr const char* kPath = "sdmc:/fh1_thread_state.log";

std::FILE* g_log = nullptr;
std::atomic_flag g_log_lock = ATOMIC_FLAG_INIT;

void OpenLog() {
  if (g_log) {
    return;
  }
  g_log = std::fopen(kPath, "w");
}

void Emit(const char* fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return;
  }
  const std::size_t len = static_cast<std::size_t>(n) < sizeof(buf)
                              ? static_cast<std::size_t>(n)
                              : sizeof(buf) - 1;
  while (g_log_lock.test_and_set(std::memory_order_acquire)) {
  }
  if (!g_log) {
    OpenLog();
  }
  if (g_log) {
    std::fwrite(buf, 1, len, g_log);
    std::fputc('\n', g_log);
  }
  g_log_lock.clear(std::memory_order_release);
}

// cutJT (2026-10-24): ONE flush per sample, not one per line.
//
// WHY.  This probe runs on the SDK's log sink, i.e. on whichever GUEST thread
// logged, and "sdmc:/" is an EMULATED path: every flush is a command that
// Eden's filesystem layer has to service (this tree measures ~8 ms for a
// single fopen on that path, because the emulator services every FS command
// with a GetFileTimeStampRaw round trip).  One sample writes 1 + 3*N lines
// (one TS line plus TH/ST/BT per guest thread), so with 14 guest threads a
// single sample cost up to 43 emulated filesystem round trips -- and they were
// paid by a GUEST thread, inside the guest's startup, once per second.
//
// The per-line flush was there so that a run killed without unwinding would
// not lose the tail.  Flushing once per sample keeps that property to within
// one second of probe output while removing up to 43 guest-visible stalls per
// sample.
void FlushLog() {
  while (g_log_lock.test_and_set(std::memory_order_acquire)) {
  }
  if (g_log) {
    std::fflush(g_log);
  }
  g_log_lock.clear(std::memory_order_release);
}

// --- heartbeat liveness ---------------------------------------------------
//
// The applet thread is the one that wedges.  These atomics let the probe
// say WHERE it stopped, which the archived files cannot: the census's last
// line proves the beat FINISHED, not which call after it hung.
//
// The step names the last call that COMPLETED, so a frozen step is the call
// that never returned.
enum : std::uint32_t {
  kHbStepNone = 0,    // the applet loop has not been entered yet
  kHbStepConsole = 1, // past consoleUpdate (a no-op here -- see the #define)
  kHbStepSleep = 2,   // past svcSleepThread
  kHbStepStdout = 3,  // past the stdout fprintf/fflush
  kHbStepAlive = 4,   // "alive N s" written: the beat completed
};
std::atomic<std::uint32_t> g_hb_step{kHbStepNone};
std::atomic<std::uint32_t> g_hb_beat{0};
std::atomic<std::uint64_t> g_hb_tick{0};

void MarkHb(std::uint32_t step, std::uint32_t beat) {
  // The APPLET thread's own clock: armGetSystemTick() on this thread tracks
  // wall time (the census's `t=` axis is this clock), which the probe's own
  // clock does not.
  g_hb_tick.store(AppletNowMs(), std::memory_order_relaxed);
  g_hb_step.store(step, std::memory_order_relaxed);
  if (beat != 0) {
    g_hb_beat.store(beat, std::memory_order_relaxed);
  }
}

// --- the guest-side fields ------------------------------------------------
//
// Offsets into the guest X_KTHREAD struct, which are the SDK's own
// annotations (rex/system/xthread.h, struct X_KTHREAD): thread_state 0x6C,
// stack_base 0x5C, stack_limit 0x60, num_context_switches_to 0x90,
// wait_result 0xA0, thread_id 0x14C, start_address 0x150.  The thread id and
// the start address are the two the existing dump_thread_states() already
// reads, so they are known to land on the right words.
struct GuestThreadFields {
  std::uint32_t tid = 0;
  std::uint32_t start = 0;
  std::uint32_t stack_base = 0;
  std::uint32_t stack_limit = 0;
  std::uint32_t csw = 0;
  std::uint32_t wait_result = 0;
  std::uint8_t state = 0;
  bool has_start = false;
};

GuestThreadFields ReadGuestThread(rex::memory::Memory* mem, std::uint32_t gobj) {
  GuestThreadFields g;
  if (!mem || gobj == 0) {
    return g;
  }
  auto rd = [&](std::uint32_t off) -> std::uint32_t {
    const std::uint8_t* p = mem->TranslateVirtual(gobj + off);
    return p ? rex::memory::load_and_swap<std::uint32_t>(p) : 0u;
  };
  g.tid = rd(0x14Cu);
  const std::uint8_t* sp = mem->TranslateVirtual(gobj + 0x150u);
  if (sp) {
    g.start = rex::memory::load_and_swap<std::uint32_t>(sp);
    g.has_start = true;
  }
  g.stack_base = rd(0x5Cu);
  g.stack_limit = rd(0x60u);
  g.csw = rd(0x90u);
  g.wait_result = rd(0xA0u);
  const std::uint8_t* stp = mem->TranslateVirtual(gobj + 0x6Cu);
  g.state = stp ? *stp : 0u;
  return g;
}

// X_KTHREAD_STATE_FLAGS, rex/system/xthread.h.
const char* StateName(std::uint8_t s) {
  switch (s) {
    case 0: return "INIT";
    case 1: return "READY";
    case 2: return "RUNNING";
    case 3: return "STANDBY";
    case 4: return "TERMINATED";
    case 5: return "WAITING";
    default: return "UNKNOWN";
  }
}

inline constexpr int kMaxThreads = 32;
inline constexpr int kStackWords = 64;
inline constexpr int kMaxRets = 8;
inline constexpr std::uint32_t kPeriodMs = 1000;
inline constexpr std::uint64_t kPeriodNs = 1000000000ull;  // 1 s

// The probe does NOT sleep: it is driven by the SDK log sink (see OnSdkLog).
// The applet's own sleep value is recorded here for reference only: under
// Eden, svcSleepThread(33 ms) on the MAIN thread returns immediately, and
// the same call on a non-main thread blocks forever.
inline constexpr std::uint64_t kAppletSleepNs = 1000000000ull / 30ull;

// A guest return address is a guest CODE address.
//
// The main title's image is 0x82000000-0x83620000 and its CODE segment is
// 0x823E0000-0x831EF59C (fh1_trace.log prints "code=823E0000-831EF59C");
// the two facades have their own code at 0x88050000-0x8824873C and
// 0x890A0000-0x89206C40.  Anything in the image's DATA segment (0x8320xxxx
// and up) is a pointer that happens to be on the stack, not a return
// address, so the filter stops below it -- otherwise the backtrace is full of
// guest DATA pointers (832DF040, 83296E3C, ...) that look like code.
inline constexpr std::uint32_t kGuestCodeLo = 0x823E0000u;
inline constexpr std::uint32_t kGuestCodeHi = 0x83200000u;
inline constexpr std::uint32_t kFacadeCodeLo = 0x88000000u;
inline constexpr std::uint32_t kFacadeCodeHi = 0x89300000u;

inline bool IsGuestCodeAddr(std::uint32_t v) {
  return (v >= kGuestCodeLo && v < kGuestCodeHi) ||
         (v >= kFacadeCodeLo && v < kFacadeCodeHi);
}

std::atomic<rex::system::KernelState*> g_ks{nullptr};

void Sample(rex::system::KernelState* ks, std::uint32_t tick, std::uint64_t rel_ms,
            std::uint64_t dt_ms) {
  const std::uint32_t step = g_hb_step.load(std::memory_order_relaxed);
  const std::uint32_t beat = g_hb_beat.load(std::memory_order_relaxed);
  const std::uint64_t hb_tick = g_hb_tick.load(std::memory_order_relaxed);
  const std::uint64_t now = ProbeNowMs();
  // The applet's own wall clock, published by the applet thread.  It is printed
  // as an ABSOLUTE reading rather than as an "age": an age would have to be
  // computed against a clock the probe shares with the applet, and the two
  // live on different emulated cores whose timers are not comparable.  A
  // reader compares hb_ms across samples: if it stops advancing, the applet
  // thread is stuck.
  const std::uint64_t hb_ms = hb_tick;

  if (!ks) {
    Emit("TS tick=%u t=%llu.%03llu s dt=%llu ms NO-KERNEL-STATE hb_step=%u hb_beat=%u",
         tick, static_cast<unsigned long long>(rel_ms / 1000ull),
         static_cast<unsigned long long>(rel_ms % 1000ull),
         static_cast<unsigned long long>(dt_ms), step, beat);
    return;
  }

  auto threads = ks->SnapshotThreads();
  Emit("TS tick=%u t=%llu.%03llu s dt=%llu ms threads=%u hb_step=%u hb_beat=%u hb_ms=%llu",
       tick, static_cast<unsigned long long>(rel_ms / 1000ull),
       static_cast<unsigned long long>(rel_ms % 1000ull),
       static_cast<unsigned long long>(dt_ms), static_cast<unsigned>(threads.size()), step,
       beat, static_cast<unsigned long long>(hb_ms));

  auto* mem = ks->memory();
  int shown = 0;
  for (auto& t : threads) {
    if (!t) {
      continue;
    }
    if (++shown > kMaxThreads) {
      break;
    }
    const std::uint32_t gobj = t->guest_object();
    const GuestThreadFields g = ReadGuestThread(mem, gobj);
    const auto* ctx =
        (t->thread_state() != nullptr) ? t->thread_state()->context() : nullptr;
    std::uint32_t lr = 0, sp = 0, r12 = 0, r30 = 0, r31 = 0, pc = 0, indir = 0;
    if (ctx) {
      lr = static_cast<std::uint32_t>(ctx->lr);
      sp = ctx->r1.u32;
      r12 = ctx->r12.u32;
      r30 = ctx->r30.u32;
      r31 = ctx->r31.u32;
      pc = ctx->dispatch_address;
      indir = ctx->last_indirect_target;
    }
    // r31 is where the wait wrapper parks the handle it is waiting on
    // (the wrapper's first statement is `ctx.r31 = ctx.r3`), so a handle-shaped
    // r31 names the object this thread is blocked on.
    const bool r31_is_handle = (r31 >= 0xF8000000u && r31 <= 0xF8FFFFFFu);
    Emit("TH h=%08X gobj=%08X tid=%08X start=%08X st=%s wr=%08X csw=%u lr=%08X pc=%08X "
         "sp=%08X r12=%08X r30=%08X r31=%08X%s indir=%08X run=%d sb=%08X sl=%08X name='%s'",
         t->handle(), gobj, g.tid, g.has_start ? g.start : 0u, StateName(g.state),
         g.wait_result, g.csw, lr, pc, sp, r12, r30, r31, r31_is_handle ? "*" : " ", indir,
         t->is_running() ? 1 : 0, g.stack_base, g.stack_limit, t->name().c_str());

    // The guest stack around SP, and the guest-code words inside it.
    std::uint32_t words[kStackWords];
    int nw = 0;
    if (mem && sp != 0) {
      for (int i = 0; i < kStackWords; ++i) {
        const std::uint32_t addr = sp + static_cast<std::uint32_t>(i) * 4u;
        // LookupHeap is the only cheap "is this mapped" question; TranslateVirtual
        // never fails, it just adds the base, so reading past the stack would
        // dereference whatever the host has there.
        if (!mem->LookupHeap(addr)) {
          break;
        }
        const std::uint8_t* p = mem->TranslateVirtual(addr);
        if (!p) {
          break;
        }
        words[nw++] = rex::memory::load_and_swap<std::uint32_t>(p);
      }
    }
    if (nw > 0) {
      char st[512];
      int sn = std::snprintf(st, sizeof(st), "ST h=%08X sp=%08X words=%d:", t->handle(), sp,
                              nw);
      for (int i = 0; i < nw; ++i) {
        if (sn < 0 || sn >= static_cast<int>(sizeof(st)) - 12) {
          break;
        }
        const int w = std::snprintf(st + sn, sizeof(st) - static_cast<std::size_t>(sn),
                                    " %08X", words[i]);
        if (w < 0) {
          break;
        }
        sn += w;
      }
      if (sn > 0) {
        Emit("%s", st);
      }
      char bt[256];
      int bn = std::snprintf(bt, sizeof(bt), "BT h=%08X ret:", t->handle());
      int nr = 0;
      for (int i = 0; i < nw && nr < kMaxRets; ++i) {
        const std::uint32_t v = words[i];
        if (!IsGuestCodeAddr(v)) {
          continue;
        }
        if (bn < 0 || bn >= static_cast<int>(sizeof(bt)) - 12) {
          break;
        }
        const int w = std::snprintf(bt + bn, sizeof(bt) - static_cast<std::size_t>(bn),
                                    " %08X", v);
        if (w < 0) {
          break;
        }
        bn += w;
        ++nr;
      }
      if (bn > 0) {
        Emit("%s", bt);
      }
    }
  }
}

// The probe's trigger.
//
// IT IS NOT A THREAD OF ITS OWN, and that is the whole design.
//
// MEASURED, four ways, all of them fatal to a probe thread:
//   * std::this_thread::sleep_for() -> libsysbase's nanosleep -> ENOSYS under
//     Eden -> std::system_error -> std::terminate: the whole process died
//     (run cutJD1-20261023-101125, crash log "TERMINATE exception: Function
//     not implemented").
//   * svcSleepThread() from a non-main thread BLOCKS.  The first call
//     returned, the second never did, and the process died ~30 s later with
//     "TERMINATE exception: unknown" (run cutJD3-20261023-104851).
//   * a busy-wait on armGetSystemTick() never finishes on that thread,
//     because that clock is the emulated cpu's timer and the emulator does
//     not schedule the thread (run cutJD4-20261023-110222).
//   * a busy-wait on std::chrono::steady_clock (libsysbase's clock_gettime)
//     HANGS on that thread for the same reason.
//
// So the probe rides on the SDK's own log sink instead.  A sink callback runs
// on whichever thread logged, and the SDK logs constantly from the GUEST's
// threads -- which are alive for the whole run, long after the applet thread
// has stopped making progress.  That is exactly the property this probe
// needs: a view of the guest's threads that SURVIVES the applet thread.
//
// The callback is on the guest's hot path, so it does the minimum: one clock
// read, one relaxed atomic compare, and once a second the sample itself.
std::atomic<std::uint64_t> g_last_sample_ms{0};
std::atomic<std::uint64_t> g_last_hb_ms{0};
std::atomic<std::uint32_t> g_sample_busy{0};
std::atomic<std::uint32_t> g_tick{0};
std::uint64_t g_t0_ms = 0;

void OnSdkLog() {
  const std::uint64_t now = ProbeNowMs();
  const std::uint64_t last = g_last_sample_ms.load(std::memory_order_relaxed);
  // EITHER clock may open the gate.  The applet's clock is a real wall clock
  // while the applet is alive (1 sample per second); the probe's own clock is
  // slow, but it keeps the probe sampling after the applet has stopped.
  const std::uint64_t hb = g_hb_tick.load(std::memory_order_relaxed);
  const std::uint64_t hb_last = g_last_hb_ms.load(std::memory_order_relaxed);
  const bool applet_advanced = (hb != 0) && (hb - hb_last >= kPeriodMs);
  if (!applet_advanced && (now - last < kPeriodMs)) {
    return;
  }
  // One sampler at a time: the sink fires on every guest log line, and two
  // of them could be inside Sample() at once.
  if (g_sample_busy.exchange(1u, std::memory_order_acq_rel) != 0u) {
    return;
  }
  g_last_sample_ms.store(now, std::memory_order_relaxed);
  g_last_hb_ms.store(hb, std::memory_order_relaxed);
  const std::uint32_t tick = g_tick.fetch_add(1u, std::memory_order_relaxed) + 1u;
  try {
    Sample(g_ks.load(std::memory_order_acquire), tick, now - g_t0_ms, now - last);
  } catch (const std::exception& e) {
    Emit("PROBE sample failed: %s", e.what());
  } catch (...) {
    Emit("PROBE sample failed: unknown exception");
  }
  // cutJT: ONE flush for the whole sample (see FlushLog).
  FlushLog();
  g_sample_busy.store(0u, std::memory_order_release);
}

void Start(rex::system::KernelState* ks) {
  g_ks.store(ks, std::memory_order_release);
  g_t0_ms = ProbeNowMs();
  // Everything here is wrapped: a probe must NEVER be able to take the
  // process down.  The first version of this probe did exactly that -- see
  // the comment on OnSdkLog() about nanosleep and ENOSYS.
  try {
    OpenLog();
    Emit("fh1 thread-state probe v2: period_ms=%u max_threads=%d stack_words=%d "
         "t0_ms=%llu  NOTE: pc= is PPCContext::dispatch_address, the guest "
         "resume address; the SDK keeps no host-independent guest PC for "
         "recompiled code.  hb_step names the last applet-loop call that "
         "COMPLETED.  The sample is taken from an SDK log sink, so it runs on "
         "the GUEST's threads and survives the applet thread.",
         kPeriodMs, kMaxThreads, kStackWords,
         static_cast<unsigned long long>(g_t0_ms));
    FlushLog();  // cutJT: the header must reach the card before the run starts.
  } catch (const std::exception& e) {
    Emit("PROBE header failed: %s", e.what());
  } catch (...) {
    Emit("PROBE header failed: unknown exception");
  }
  try {
    auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>(
        [](const spdlog::details::log_msg& m) {
          (void)m;
          OnSdkLog();
        });
    sink->set_level(spdlog::level::trace);
    rex::AddSink(sink);
    Emit("PROBE sink installed");
  } catch (const std::exception& e) {
    Emit("PROBE sink installation failed: %s", e.what());
  } catch (...) {
    Emit("PROBE sink installation failed: unknown exception");
  }
}

}  // namespace fh1_thread_state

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

// ===========================================================================
// cutAE (2026-10-21).  READ-ONLY probe: four guest words that the run logs
// cannot answer on their own.
//
// WHY IT EXISTS.  The worker's guest entry point is sub_8255AE10
// (recomp.133.cpp:3593).  Its FIRST statement is `li r3,712 ; bl 0x8240ac00`
// -- sub_8240AC00 is the guest's lazy-init wrapper: it constructs the
// singleton at 0x832DF040, then calls the object's virtual function through
// the vtable the constructor installed, and returns whatever that call
// returns.  The worker then stores that result at 0x832DF01C and, if it is
// zero, skips sub_824839E8.  Whether the wrapper returns NULL decides
// whether the worker ever reaches sub_82C00E50(0x832E6404, 1) -- the
// release the main thread is parked on.
//
// The vtable the constructor installs is written at recomp.41.cpp:26865
// (stw r10,0(r31) with r10 = 0x820015F4), and the wrapper reads the virtual
// function from vtable+8 (recomp.227.cpp:256).  Nothing in the tree names
// what lives at 0x820015F4+8, so the only way to name the function that
// returns NULL is to READ the vtable at run time.
//
// WHAT IT READS (all of it read-only, all of it through the SDK's own
// TranslateVirtual, which the thread dump above already uses):
//   0x832DF040  the singleton: its word[0] is the vtable pointer
//   0x832DF01C  the worker's stored result of sub_8240AC00(712)
//   0x832E9100  the 40-byte pool element the worker was pushing
//               (+36 and +40 are the two words the spin test reads)
//   0x832E6404  the guest slot the main thread waits on
//   0x40100618  the guest-visible dispatch header of the event under
//               investigation, so the +0x04 status word can be compared
//               with the SDK's own signalled flag
//
// NO LOCK, NO CONTROL-FLOW CHANGE, NO GUEST WRITE, NO SD WRITE.  It runs on
// the title heartbeat, never on a guest thread.
// ===========================================================================
void cutae_probe_targets(rex::system::KernelState* kernel_state) {
  const int fd = g_crash_fd;
  if (fd < 0 || !kernel_state) {
    return;
  }
  auto* mem = kernel_state->memory();
  if (!mem) {
    return;
  }
  // A guest word, or "--------" when the address is not backed.
  auto word = [mem](std::uint32_t addr) -> std::uint32_t {
    if (!mem->LookupHeap(addr)) {
      return 0xFFFFFFFFu;
    }
    return rex::memory::load_and_swap<std::uint32_t>(mem->TranslateVirtual(addr));
  };
  const std::uint32_t singleton = 0x832DF040u;
  const std::uint32_t vptr = word(singleton);
  char line[400];
  int n = std::snprintf(line, sizeof(line),
                        "CUTAE vptr=%08X vt0=%08X vt4=%08X vt8=%08X vt12=%08X "
                        "result=%08X elem36=%08X elem40=%08X sem=%08X evh0=%08X evh4=%08X\n",
                        vptr, word(vptr + 0u), word(vptr + 4u), word(vptr + 8u),
                        word(vptr + 12u), word(0x832DF01Cu), word(0x832E9124u),
                        word(0x832E9128u), word(0x832E6404u), word(0x40100618u),
                        word(0x4010061Cu));
  if (n > 0) {
    ssize_t ignored = write(fd, line, static_cast<std::size_t>(n));
  }
  // cutAE 2: the RESULT slot is 0x832DF024, not 0x832DF01C.  sub_8255AE10 does
  // `lis r31,-31954` (= 0x832E0000) and `stw r3,-4060(r31)`, and -4060 is
  // 0xFDC, so the word the worker's result of sub_8240AC00(712) lands in is
  // 0x832E0000 - 0xFDC = 0x832DF024.  The first CUTAE row read 0x832DF01C,
  // four bytes earlier, which is a different global and read 0 for a
  // different reason -- a wrong address reads zero and looks like an answer.
  //
  // The element the spinner is walking: 0x832E9100, 40 bytes, so
  // elem[+24] (the XThread pointer), elem[+28] (the XThread's object) and
  // elem[+40] (THE ELEMENT SIZE -- the divisor of the capacity computation
  // 4096/elem[+40], which is what the spin's success test compares against).
  n = std::snprintf(line, sizeof(line),
                    "CUTAE2 res=%08X initflag=%08X sing_off36=%08X sing_off44=%08X "
                    "elem24=%08X elem28=%08X elem40=%08X pool5=%08X/%08X/%08X\n",
                    word(0x832DF024u), word(0x832DF074u), word(0x832DF064u),
                    word(0x832DF06Cu), word(0x832E9118u), word(0x832E911Cu),
                    word(0x832E9128u), word(0x834879B4u), word(0x834879B6u),
                    word(0x834879BAu));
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

  // cutIB: this was 0x832E6404, which no guest instruction ever touches --
  // it was guessed as "kObject - 0x4C".  The handle word is really at
  // 0x8330E6FC: sub_831A1B18 stores it there (lis r11,-31951 => base
  // 0x83310000, -6404) and sub_8279E9E0 reads it back from there.
  constexpr std::uint32_t kHandleField = 0x8330E6FCu;  // *(u32*) waited on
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
  // cutGW: the title's folder is WRITABLE on a real Xbox 360 -- the game
  // writes memoryStats.csv into it.  The SDK mounts the game data root
  // read-only unless this is set, and the guest's write then fails with
  // STATUS_ACCESS_DENIED (0xC0000022), which is one of the status codes
  // its generic opener does NOT map to a friendly error.
  ::rex::cvar::SetFlagByName("allow_game_relative_writes", "true");

  fh1_install_crash_handler();
#if FH1_HOSTPTR_SCAN
  // Truncates sdmc:/fh1_hostptr_scan.log and writes the coverage inventory, as early
  // as the other probes so a short run still leaves a file behind.
  fh1_hostptr_scan::init();
#endif
#if FH1_CTXLEAK_SCAN
  // cutJX: truncates sdmc:/fh1_ctxleak.log.  It only RUNS when
  // sdmc:/fh1_ctxleak.cfg says on=1, so a run without that file leaves a
  // one-line "disabled" log behind and does no scanning at all.
  fh1_ctxleak_scan::init();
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
  // cutGM: mount a REAL cache volume for the guest.  The guest opens
  // "cache:\" and "\Device\Harddisk0\Cache1"; with no cache device the
  // first one fails with NO_SUCH_FILE and the boot sequence never finishes
  // (the gate semaphore F80003C4 is then never released).  The cache lives
  // OUTSIDE the game root so the guest's own enumeration of game:\ does not
  // see it.
  // cutGW: cache: and update: are the TITLE FOLDER's own subfolders.  The
  // sdmc:/switch/fh1 layout is the Xbox 360 title layout -- default.XEX and
  // media\ from the disc, cache\ and update\ from the HDD -- and both
  // subfolders already exist there.
  const std::string cache_root = std::string(root) + "/cache";
  const std::string update_root = std::string(root) + "/update";
  rex::Runtime runtime{std::string(root), {}, update_root, cache_root};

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

  // cutAI (2026-10-22): ARM THE HOST-SIDE GUEST-MEMORY WRITE WATCH.
  //
  // The range is the guest's free-list pool.  The guest's own stores into it
  // are already covered from the guest side (REX_STORE_* and REX_RAW_ADDR, and
  // that probe recorded ZERO stores touching the corrupted entry), so what is
  // missing is the HOST side: a host path writing twelve bytes of
  // graphics-looking data over a pool entry leaves no trace in the guest's own
  // store stream at all.
  //
  // The watch is armed HERE, right after Setup, because the heartbeat only
  // fires once a second and the corruption is a race that can happen long
  // before that.
  rex::memory::GuestWatchArmGuest(0x83480000u, 0x83488000u);
  // cutAL (2026-10-22): THE FOCUS RANGE NOW COVERS THE WHOLE POOL.
  //
  // The focus range was 0x83480000-0x83488000, which is only the FIRST 0x688
  // bytes of the pool -- and the pool is 4096 entries x 12 bytes = 0xC000
  // bytes, ending at 0x83493978.  So the focus ring covered entries 0..~85 and
  // NOTHING ELSE: a host write into entry 300 was never even eligible for the
  // focus ring.  The pool's own base is 0x83487978, so the narrow range was
  // also mostly the WRITER side of the pool rather than the pool.
  //
  // The focus range is now 0x83487978-0x83493978, which is exactly the pool.
  const std::uint32_t kPoolLo = 0x83487978u;
  const std::uint32_t kPoolHi = 0x83493978u;   // 0x83487978 + 4096*12
  // cutAJ (2026-10-22): THE WIDE WATCH.  The narrow range above is the pool
  // window and it is what the INLINE TranslateVirtual hook checks, so it stays
  // cheap.  The wide range is checked by the explicit write choke points
  // (Memory::Zero/Fill/Copy, the two BaseHeap scribble memsets, and the
  // xfile.cpp guest-buffer read), and it covers the WHOLE guest arena, so a
  // write that lands anywhere in the arena is recorded -- together with the
  // SOURCE it copied from, which is the only thing that separates a "copy"
  // from a "clear".
  //
  // The arena's guest base is read from the image at runtime (the guest keeps
  // it at 0x8349FDA4), but the watch is armed over the whole 4 GiB guest
  // virtual space, which contains every possible arena base and every heap.
  rex::memory::GuestWatchArmWideGuest(0x00000000u, 0x100000000ull);
  // The FOCUS range: the pool window.  Writes that land here also go into a
  // 64-entry ring that nothing else can evict, so the corruption cannot be
  // pushed out of the record by the SDK's ordinary bulk traffic.
  rex::memory::GuestWatchArmFocusGuest(kPoolLo, kPoolHi);
  tracef("POOLWATCH armed guest 83480000-83488000 (narrow) + 00000000-FFFFFFFF (wide)"
         " + FOCUS %08X-%08X (the whole pool)", kPoolLo, kPoolHi);

  // ---------------------------------------------------------------------
  // cutAJ (2026-10-22): THE POSITIVE CONTROL.  MANDATORY.
  //
  // A watch that has never fired is not evidence of absence, so the control
  // writes a KNOWN, HARMLESS amount of data into the arena through a REAL
  // instrumented path and then reads it back, in the SAME call, to prove both
  // that the write happened and that the watch reports it.
  //
  // The control is a COPY whose SOURCE is the guest IMAGE base, so it also
  // proves the source-range recording works: a record with
  // src_guest_addr == 0x82000000 is a copy out of the image, which is the
  // signature of the corruption being chased.
  //
  // The scratch block comes from the SDK's own system heap, so the game never
  // sees it and never writes to it.
  // ---------------------------------------------------------------------
  if (auto* ks = runtime.kernel_state()) {
    auto* mem = ks->memory();
    const std::uint32_t scratch = mem->SystemHeapAlloc(64u);
    if (scratch) {
      // (a) THE SENTINEL.  Fill a known pattern and read it back in the SAME
      // call: a non-zero readback proves the write really landed in guest
      // memory and that the buffer is writable.
      mem->Fill(scratch, 16u, 0xA5u);
      const std::uint8_t* back = mem->TranslateVirtual<std::uint8_t*>(scratch);
      const std::uint32_t b0 = back ? back[0] : 0u;
      // (b) THE COPY WITH A SOURCE.  Copy sixteen bytes OUT OF THE GUEST IMAGE
      // into a second scratch block.  The watch must record this with
      // src_guest_addr == 0x82000000, which is the signature of "the host
      // copied bytes out of the image" -- the shape of the corruption being
      // chased.  A write whose source is a file or a host buffer has
      // src_guest_addr == 0, so the two are told apart.
      mem->Copy(scratch + 32u, 0x82000000u, 16u);
      // Drain the watch and look for the control records.
      rex::memory::GuestWatchHit hits[16];
      int n = rex::memory::GuestWatchPeek(hits, 16);
      bool saw_copy = false;
      bool saw_fill = false;
      bool saw_dest = false;
      for (int i = 0; i < n; ++i) {
        if (hits[i].site == rex::memory::kGWSite_MemoryCopy &&
            hits[i].src_guest_addr == 0x82000000u &&
            hits[i].guest_addr == scratch + 32u) {
          saw_copy = true;
        }
        if (hits[i].site == rex::memory::kGWSite_MemoryFill &&
            hits[i].guest_addr == scratch) {
          saw_fill = true;
        }
        if (hits[i].guest_addr == scratch || hits[i].guest_addr == scratch + 32u) {
          saw_dest = true;
        }
      }
      const auto st = rex::memory::GuestWatchGetStats();
      tracef("POSCTL scratch=%08X fill-readback=%02X copy-from-image=82000000 "
             "events=%llu writes=%llu saw_fill=%d saw_copy=%d saw_dest=%d verdict=%s",
             scratch, b0,
             static_cast<unsigned long long>(st.events),
             static_cast<unsigned long long>(st.writes), saw_fill ? 1 : 0,
             saw_copy ? 1 : 0, saw_dest ? 1 : 0,
             (b0 == 0xA5u && saw_copy && saw_fill && saw_dest) ? "PASS" : "FAIL");
    } else {
      tracef("POSCTL scratch alloc FAILED");
    }
  }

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
        // cutJD: start the live guest-thread-state probe.
        //
        // It runs on its OWN host thread on purpose: the applet thread is the
        // one that stops advancing (the census freezes at beat=36 / t=1.819 s
        // because the census's beat number IS frames/30, i.e. the applet's own
        // counter).  A probe that shared that thread's fate could not report
        // the failure.  The probe only READS guest state.
        fh1_thread_state::Start(runtime.kernel_state());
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
    // cutJD: heartbeat liveness markers for the thread-state probe.  The
    // applet thread is the one that wedges; these name the last call that
    // COMPLETED, so a frozen step is the call that never returned.  Two
    // relaxed atomic stores per loop iteration -- nothing the guest can see.
    fh1_thread_state::MarkHb(fh1_thread_state::kHbStepConsole, 0);
    svcSleepThread(1000000000ull / 30ull);
    fh1_thread_state::MarkHb(fh1_thread_state::kHbStepSleep, 0);
    if (first_tick) {
      // First frame, not first second: the run is too short for the 30-frame
      // period to be reliable.
      dump_import_ring("first-tick");
      first_tick = 0;
    }
    if (++frames % 30 == 0) {
      std::fprintf(stdout, "fh1-switch: alive %u s\n", frames / 30);
      std::fflush(stdout);
      fh1_thread_state::MarkHb(fh1_thread_state::kHbStepStdout, frames / 30);
      consoleUpdate(nullptr);
      tracef("alive %u s", frames / 30);
      fh1_thread_state::MarkHb(fh1_thread_state::kHbStepAlive, frames / 30);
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
      // cutAE: the four guest words that name the function returning NULL and
      // the worker's stored result.  Read-only, on the heartbeat.
      cutae_probe_targets(runtime.kernel_state());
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
#if FH1_CTXLEAK_SCAN
      // cutJX: where is the leaked host pointer stored in guest memory?  The
      // sweep itself is disabled unless sdmc:/fh1_ctxleak.cfg says on=1, so
      // this call is free in a normal run.
      if (auto* ks = runtime.kernel_state()) {
        fh1_ctxleak_scan::tick(ks->memory(), ks, "heartbeat");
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
#if FH1_ADDR_KIND
      // cutJV (2026-10-24): THE ADDRESS-KIND MAP.
      //
      // Which guest addresses have host memory behind them?  The guest's spin
      // address is virtual_membase_ + base + 0x7D0, and the question that
      // decides the case is whether virtual_membase_ + base is backed at all.
      // This prints the host's own answer -- every allocated region of every
      // heap, coalesced -- so the answer does not depend on knowing which host
      // site published `base`.
      //
      // The cadence lives in the SDK helper (first three calls, then every
      // tenth), because enumerating every heap's page table is not free and
      // the heartbeat runs at 1 Hz.
      if (auto* ks = runtime.kernel_state()) {
        ks->memory()->DumpGuestAddressMap();
      }
#endif
#if FH1_CALL_CENSUS
      // Counters are in pinyon_shift_pch.h; this only reports them.  Placed here, on
      // the heartbeat, because the harness kills the emulator with taskkill and
      // TerminateProcess runs neither atexit nor signal handlers.
      fh1_watch_report(frames / 30u,
                       (fh1_trace::sd_now() - fh1_trace::sd_tick0()) / 1000000ull);
      fh1_pc_report();
      // cutAI (2026-10-22): the host-side pool write watch and the per-thread
      // attribution of the push/pop pair.  Both are read-only and both run on
      // the heartbeat thread, so neither can perturb the guest's timing.
      fh1_host_pool_watch_report();
      fh1_thread_watch_report();
      fh1_walk_report();
      // The sweep ring is flushed HERE, once per beat, and never from
      // fh1_sweep_probe. That separation is not a style choice: the first
      // version wrote to the SD card inline from REX_LOAD_U32 and the guest died
      // at t=32.7 s, where the walk starts, while the identical build without
      // that write ran the full 120 s. ~230 records/second, each a synchronous
      // file write plus flush, is enough to change the measurement.
      fh1_sweep_report();
      // The store watch needs the host's own page tables to classify the
      // address `sth r11,0(r4)` writes to (is it inside the guest arena
      // mapping? is the page committed and readable?).  Same Memory object the
      // other probes use; set here, one line above the report that needs it.
      if (auto* ks = runtime.kernel_state()) {
        g_cbcc_mem = ks->memory();
      }
      fh1_cbcc58_report();
      // cutAH: the guest-view / host-view pair for the chain head.  It runs on
      // the same beat, one line after g_cbcc_mem is set, because the
      // TranslateVirtual comparison it prints is the MEMBASE check.
      fh1_chain_report();
      fh1_pool_watch_report();
      // cutZ: the alignment / early-return decision of guest 0x8240A8AC.
      fh1_align_report();
#endif
      // The RtlLeaveCriticalSection step ring, read out on the same beat and
      // for the same reason as everything else here: the harness kills the
      // emulator, and a dump wired to atexit or to a signal handler produces
      // nothing.  The dump runs on THIS host thread and takes no
      // critical-section lock -- the thread being measured is holding one.
      // The weak symbol is null in the builds whose SDK predates the probe.
      if (fh1_cs_leave_probe_dump) {
        fh1_cs_leave_probe_dump();
      }
      // The wait / event observation table, read out on the same beat and for
      // the same reason.  This one answers a question the critical-section
      // ring cannot: which waits are STILL OUTSTANDING, on which object, from
      // which thread.  It runs on this host thread and takes no lock, like the
      // dump above.
      if (fh1_wait_probe_dump) {
        fh1_wait_probe_dump();
      }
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
        // The guest's name->location hash table (16 buckets at 0x83442B48).  The
        // _stricmp storm and Eden's unmapped Read8 @ 0x1..0x10 both point at it:
        // if the table is empty, or its entries carry garbage key pointers, the
        // guest's lookup can never succeed and it retries forever.
        fh1_hashtable_report(ks->memory());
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
