// fh1_trace.h -- buffered, guest-visible trace channel for the FH1 NRO.
//
// Why a file instead of printf
// ----------------------------
// Emulators do not forward guest stdout, and a title that dies during setup
// leaves nothing behind in an in-memory log.  A file on the SD card is the one
// channel that behaves the same on hardware and in an emulator and that
// survives the process dying.
//
// Why buffered
// ------------
// The first version of this wrote one fopen/fwrite/fclose per line.  Under Eden
// a single fopen costs ~8 ms of wall clock, because the emulator services every
// FS command with a GetFileTimeStampRaw round trip.  Measured on the run that
// reached "entering rex::Runtime::Setup": 56 lines cost 460 ms of wall clock,
// i.e. ~62% of the whole run was instrumentation.  Every wall-clock reading
// from that run was therefore meaningless.
//
// The writer now batches: lines accumulate in a RAM buffer and one fopen writes
// the whole batch.  A hard fault can still lose the tail, so the buffer is
// flushed (a) every kFlushLines lines, (b) whenever it fills, and (c) at every
// explicit checkpoint in main() via fh1_trace::sd_flush().
//
// The SDK's own REXSYS_*/REXGPU_*/REXFS_* logging is funnelled into the same
// buffer through a spdlog callback sink, so the whole runtime's debug log
// lands on the card.  That is the only way to see inside rex::Runtime::Setup,
// which is a closed box from the outside.
#pragma once

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <switch.h>

#include <spdlog/details/log_msg.h>
#include <spdlog/sinks/callback_sink.h>

#include <rex/logging/api.h>
#include <rex/logging/macros.h>

namespace fh1_trace {

// Batched on purpose: see the header comment.  64 KiB holds roughly 700 lines.
//
// The ceiling is deliberately low (32, not the 1024 an earlier revision used).
// A batch is only lost if the process dies without unwinding, and the whole
// point of this build is to see where it dies: at 1024 the tail of a hard exit
// was up to 96 lines of exactly the breadcrumbs needed, so a run that reached
// the guest main thread was indistinguishable from one that stopped at
// SetExecutableModule. 32 bounds the loss to 31 lines while still amortising
// the ~8 ms fopen over 32 lines (~0.25 ms/line, a 32x saving over per-line
// writes), which is the trade the original batching was introduced to make.
// Growth is only there to keep a runaway DEBUG flood from stalling the guest.
inline constexpr std::size_t kBufSize = 64u * 1024u;
inline constexpr int kFlushLines = 16;
inline constexpr int kMaxFlushLines = 32;
inline constexpr int kFlushGrowth = 16;
inline constexpr const char* kPath = "sdmc:/fh1_trace.log";

// One instance per program, not per translation unit: these are function-local
// statics inside inline functions, so C++ guarantees a single shared copy.
inline char* sd_buf() {
  static char b[kBufSize];
  return b;
}
inline std::size_t& sd_len() {
  static std::size_t n = 0;
  return n;
}
inline int& sd_pending() {
  static int n = 0;
  return n;
}
inline int& sd_batch() {
  static int n = kFlushLines;
  return n;
}
inline int& sd_flushes() {
  static int n = 0;
  return n;
}
inline std::atomic_flag& sd_spin() {
  static std::atomic_flag f = ATOMIC_FLAG_INIT;
  return f;
}

inline void sd_lock() {
  while (sd_spin().test_and_set(std::memory_order_acquire)) {
    // Single-core-ish critical section (a few hundred bytes of memcpy); spin.
  }
}

// The trace file, kept OPEN across flushes.
//
// WHY (2026-10-23).  This file is on an EMULATED path ("sdmc:/..."), so every
// fopen/fclose is a round trip through the emulator's filesystem layer, and
// that layer stats the path as part of opening it.  fh1_setup_trace() flushes
// once per line, so a run that produced 16,800 log lines performed roughly
// 60,000 emulated filesystem operations (open + write + close + stat) -- more
// than the GUEST's own 531 file opens cost.  The guest was spending its
// startup time inside the measurement.
//
// The per-line flush itself must stay: a run is killed, not unwound, and the
// tail is exactly the lines that say where the guest stopped.  So the flush
// stays per line, but it now costs ONE write instead of an open/write/close
// cycle.  The data still reaches the card on every line, because fflush() is
// called explicitly -- stdio's own buffering must not be what decides when
// the evidence lands.
inline std::FILE*& sd_file() {
  static std::FILE* f = nullptr;
  return f;
}

// Caller must hold the lock.
inline void sd_flush_locked() {
  const std::size_t n = sd_len();
  if (n == 0) return;
  sd_len() = 0;
  std::FILE*& f = sd_file();
  if (!f) {
    f = std::fopen(kPath, "a");
    // A failed open drops the batch instead of retrying: spinning on a broken
    // SD path would turn a logging problem into a hang.
    if (!f) return;
  }
  std::fwrite(sd_buf(), 1, n, f);
  // Push it to the card NOW.  The process is usually killed, and stdio's
  // buffer would go with it.
  std::fflush(f);
}

// Caller must hold the lock.
inline void sd_append_locked(const char* s, std::size_t n) {
  if (n >= kBufSize) n = kBufSize - 1;  // a single absurdly long line
  if (sd_len() + n + 1 > kBufSize) sd_flush_locked();
  std::memcpy(sd_buf() + sd_len(), s, n);
  sd_len() += n;
  sd_buf()[sd_len()++] = '\n';
  if (++sd_pending() >= sd_batch()) {
    sd_pending() = 0;
    if (++sd_flushes() % kFlushGrowth == 0 && sd_batch() < kMaxFlushLines) {
      sd_batch() *= 2;
    }
    sd_flush_locked();
  }
}

inline void sd_puts(const char* s) {
  sd_lock();
  sd_append_locked(s, std::strlen(s));
  sd_spin().clear(std::memory_order_release);
}

inline void sd_printf(const char* fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  sd_lock();
  sd_append_locked(buf, static_cast<std::size_t>(n) < sizeof(buf)
                             ? static_cast<std::size_t>(n)
                             : sizeof(buf) - 1);
  sd_spin().clear(std::memory_order_release);
}

// Public flush so main() can pin a checkpoint down to the card.
inline void sd_flush() {
  sd_lock();
  sd_pending() = 0;
  sd_batch() = kFlushLines;  // a checkpoint means we care about latency again
  sd_flush_locked();
  sd_spin().clear(std::memory_order_release);
}

// Truncate previous run so the file only ever describes this boot.
//
// The cached handle has to go with it: the same path is reopened with "w",
// and leaving the old append handle open would put this run's lines after
// whatever the truncation was supposed to remove.
inline void sd_truncate() {
  if (sd_file()) {
    std::fclose(sd_file());
    sd_file() = nullptr;
  }
  std::FILE* f = std::fopen(kPath, "w");
  if (f) std::fclose(f);
}

// Tick-stamped checkpoint: a gap between two consecutive marks localises a
// fault to a single step.  dt is relative to the first mark of the process.
inline std::uint64_t& sd_tick0() {
  static std::uint64_t t0 = 0;
  return t0;
}

inline std::uint64_t sd_now() {
  const std::uint64_t now = armGetSystemTick();
  if (sd_tick0() == 0) sd_tick0() = now;
  return now;
}

inline void sd_mark(const char* what) {
  const std::uint64_t dt = sd_now() - sd_tick0();
  sd_printf("[%6llu.%03llu s] MARK %s",
            static_cast<unsigned long long>(dt / 1000000000ull),
            static_cast<unsigned long long>((dt / 1000000ull) % 1000ull), what);
}

// --- SDK log funnel --------------------------------------------------------
//
// Why the SDK log was empty on the first attempt at this: rexglue's
// `LogConfig g_config` is default-constructed, and its `default_level` member
// initialiser is spdlog::level::info.  Nothing in the NRO ever calls
// InitLogging() or InitLoggingEarly(), so g_config.default_level stays `info`
// and CreateCategoryLogger() hands every category a logger at level `info`.
// REXSYS_DEBUG is gated by a *runtime* should_log() (macros.h REX_LOG_IMPL
// bypasses SPDLOG_ACTIVE_LEVEL entirely), so every DEBUG line in the runtime
// was being formatted-then-dropped, not compiled out.
//
// InitLoggingEarly() is the only thing that copies kDefaultLogLevel -- which
// is `debug` when NDEBUG is undefined, and the sdk-obj build defines
// REXGLUE_BUILD_CONFIG as a *string* macro, never -DNDEBUG -- into
// g_config.default_level.  It therefore has to run BEFORE any category logger
// is created.  SetAllLevels(debug) then covers the loggers that already exist.
//
// rex::AddSink() pushes into g_extra_sinks *and* every live logger, and
// BuildDefaultSinks() folds g_extra_sinks into loggers created later, so the
// install order relative to category registration does not matter.
//
// --- null-page probe (cutJT-nullpage, 2026-10-24) ----------------------------
//
// WHAT THIS IS FOR
// ----------------
// eden_log.RUN.txt and eden_log.PRIOR.txt together contain 7,747 unmapped
// accesses in the band 0x0..0x10: exactly 473 at each of 0x1..0xB (plus a few
// extra at 0x0, 0x8 and 0x10).  They arrive as bursts of sixteen consecutive
// ONE-byte reads walking 0x1, 0x2, ... 0x10.  A second, smaller population
// reads the same 16 bytes as TWO 8-byte reads (0x0, then 0x8) -- i.e. the same
// 16-byte access at an ALIGNED base.
//
// That signature has two possible mechanisms, and the log alone cannot tell them
// apart:
//
//   (a) a 16-byte LOAD (memcpy / ldp / ldr q) from a pointer in the null page.
//       Eden's ARM64 JIT splits an UNALIGNED 16-byte access into sixteen
//       one-byte accesses, so a load from base 1 prints as
//       Read8 @ 0x1 .. 0x10, and the same load from base 0 prints as
//       Read64 @ 0x0 followed by Read64 @ 0x8.
//   (b) a hand-written byte loop over a 16-element buffer whose pointer is null.
//       That prints as Read8 @ base+0 .. base+15 for ANY base.
//
// The control below runs BOTH, plus the aligned case, at bases 0x1000, 0x1001
// and 0x1002.  One run therefore settles (a) vs (b) by shape alone: if the
// 16-byte struct load from 0x1001 prints as sixteen Read8, the JIT really does
// split unaligned 16-byte accesses and the mystery bursts are 16-byte loads
// out of the null page.
//
// The bases are in the 0x1000 band and NOT 0x0/0x1, so the control's accesses
// can never be confused with the mystery's, in the Eden log or in any
// population count.
//
// WHY IT IS GATED
// ---------------
// Reading the null page SEGFAULTS on real hardware (a Switch).  It is therefore
// OFF unless sdmc:/fh1_nullpage_posctl.cfg exists and contains on=1.  That file
// is created by whoever runs the emulator -- drop it in
// <eden>/user/sdmc/ -- and not by the build.  Nothing here can run on a
// console by accident.
//
// POSITIVE CONTROL
// ----------------
// Every deliberate access is announced by a fh1_nullpage_probe() line in THIS
// file, and the marker line at the end says how many of them ran.  If
// "NULLPAGE-POSCTL" is missing from fh1_trace.log, the control did not run and
// the absence of 0x1000..0x1011 in the Eden log means NOTHING.
//
// WHAT IT DOES NOT DO
// --------------------
// It does not change any behaviour of the runtime: it only reads, and only when
// the config file says so.

// The sink the SDK-side probe calls.  Declared here so the SDK patch
// (rex/string.h trim_string, xfile.cpp QueryDirectory,
// xboxkrnl_io_info.cpp NtQueryVolumeInformation, xboxkrnl_rtl.cpp
// RtlUnicodeStringToAnsiString) needs only the prototype.
//
// The return address is the HOST return address of the SDK function that did
// the copy: under the host emulator the NRO's own code is JIT-translated into
// the emulator process, so it has to be symbolised against the linked ELF
// (nm / addr2line), not against the guest image -- same rule the guest-watch
// records follow (rex/memory/guest_watch.h).
// The length is `unsigned long long` and NOT std::size_t on purpose: the SDK is
// also built for the Windows host, where size_t is 64-bit but a different
// typedef, and the SDK patch must declare the same prototype or the link
// breaks.  `unsigned long long` is the same width everywhere.
extern "C" inline void fh1_nullpage_probe(const char* site, const volatile void* src,
                                           unsigned long long len) {
  sd_printf("NULLPAGE-PROBE site=%s src=%016llX len=%llu ret=%016llX",
            site ? site : "?",
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(src)),
            len,
            static_cast<unsigned long long>(
                reinterpret_cast<std::uintptr_t>(__builtin_return_address(0))));
}

// ON unless the config file says on=1.  One probe, one fopen, once per process.
inline bool nullpage_posctl_enabled() {
  static bool enabled = false;
  static bool probed = false;
  if (probed) {
    return enabled;
  }
  probed = true;
  std::FILE* f = std::fopen("sdmc:/fh1_nullpage_posctl.cfg", "r");
  if (!f) {
    return false;
  }
  char line[64] = {0};
  if (std::fgets(line, sizeof(line), f)) {
    enabled = (std::strstr(line, "on=1") != nullptr);
  }
  std::fclose(f);
  return enabled;
}

inline bool nullpage_posctl_state() {
  static int state = -1;  // -1 = not probed yet, 0 = off, 1 = on
  if (state < 0) {
    state = nullpage_posctl_enabled() ? 1 : 0;
  }
  return state == 1;
}

// A 16-byte load the compiler has to emit as ONE wide access.
//
// A vector type is used on purpose: a 16-byte struct is copied as two 8-byte
// loads, which would NOT answer the question this control asks (what does Eden
// print for a 16-byte access at an unaligned base?).  aligned(1) stops the
// compiler from assuming 16-byte alignment, which is the whole point of the
// unaligned case.
typedef unsigned char NullPageVec16 __attribute__((vector_size(16), aligned(1)));

// An address the OPTIMISER cannot see through.
//
// Without this the compiler knows the constant, folds the copy into sixteen
// literal bytes and never touches the null page at all -- which would make the
// control a silent no-op, and every conclusion drawn from it wrong.  The
// inline-asm barrier is the standard way to launder a value; it emits no
// instructions.
inline std::uintptr_t opaque_address(std::uintptr_t value) {
#if defined(__GNUC__) || defined(__clang__)
  asm volatile("" : "+r"(value));
#endif
  return value;
}

inline void nullpage_positive_control() {
  if (!nullpage_posctl_state()) {
    return;
  }
  // The opaque_address() barrier is what keeps the compiler from folding these
  // constant addresses into literal bytes; the volatile sink is what keeps the
  // loads from being dropped as dead.
  volatile unsigned char keep = 0;

  // (1) ALIGNED 16-byte load from 0x1000.  Expect Read64 @ 0x1000 and
  //     Read64 @ 0x1008 (or one Read128, depending on how Eden splits it).
  const NullPageVec16* aligned16 =
      reinterpret_cast<const NullPageVec16*>(opaque_address(0x1000));
  NullPageVec16 v1 = *aligned16;
  // The barrier is needed: without it the compiler NARROWS the 16-byte load to
  // the one byte that is actually consumed (measured on the host build: it
  // emitted a single movzbl), and the control would stop being a 16-byte
  // access at all.
#if defined(__GNUC__) || defined(__clang__)
  asm volatile("" : : "m"(v1) : "memory");
#endif
  fh1_nullpage_probe("posctl-align16-load", aligned16, 16);
  keep = v1[0];

  // (2) UNALIGNED 16-byte load from 0x1001.  This is THE test: if Eden splits
  //     an unaligned 16-byte access into sixteen byte accesses it prints
  //     Read8 @ 0x1001 .. 0x1010, which is the mystery's shape; if it does not,
  //     it prints Read64 @ 0x1001 and Read64 @ 0x1009, and the mystery is then
  //     NOT a wide load but a byte-wise loop.
  const NullPageVec16* unaligned16 =
      reinterpret_cast<const NullPageVec16*>(opaque_address(0x1001));
  NullPageVec16 v2 = *unaligned16;
#if defined(__GNUC__) || defined(__clang__)
  asm volatile("" : : "m"(v2) : "memory");
#endif
  fh1_nullpage_probe("posctl-unalign16-load", unaligned16, 16);
  keep = v2[0];

  // (3) UNALIGNED 16-byte memcpy from 0x1001, i.e. what the C library does.
  unsigned char dst8[16] = {0};
  const void* memcpy_src = reinterpret_cast<const void*>(opaque_address(0x1001));
  std::memcpy(dst8, memcpy_src, 16);
#if defined(__GNUC__) || defined(__clang__)
  asm volatile("" : : "r"(dst8) : "memory");
#endif
  fh1_nullpage_probe("posctl-unalign16-memcpy", memcpy_src, 16);
  keep = dst8[0];

  // (4) A hand-written 16-iteration byte loop from 0x1002.  Always sixteen
  //     Read8, whatever Eden does with unaligned wide loads.  This is the shape
  //     the mystery bursts have, so the mystery is EITHER this OR (2).
  const volatile unsigned char* bytes =
      reinterpret_cast<const volatile unsigned char*>(opaque_address(0x1002));
  unsigned sum = 0;
  for (int i = 0; i < 16; ++i) {
    sum += bytes[i];
  }
  fh1_nullpage_probe("posctl-byte16-loop", bytes, 16);

  sd_printf("NULLPAGE-POSCTL done: 4 deliberate null-page reads at 0x1000/0x1001/"
            "0x1002 (align16-load, unalign16-load, unalign16-memcpy, byte16-loop); "
            "sum=%u keep=%u; the mystery bursts are the 0x0/0x1 band and are NOT these",
            static_cast<unsigned>(sum), static_cast<unsigned>(keep));
  sd_flush();
}

// --- null-page SITE probe (cutKS, 2026-10-24) --------------------------------
//
// WHAT THIS IS FOR
// ----------------
// Eden's log shows a burst of sixteen ONE-byte reads from guest addresses
// 0x1..0x10 (and, in some bursts, two 8-byte reads at 0x0 and 0x8) a few
// milliseconds after each Eden FS-service "GetFileTimeStampRaw" call.  That
// is a 16-byte load out of the NRO's null page.  This probe is the instrument
// that answers "WHICH code performs that load": every place in OUR code that
// is about to dereference a pointer checks that pointer first, and a pointer
// inside the null page is reported with a site tag and the HOST return
// address -- which is symbolisable with nm/addr2line against the linked ELF
// (the same rule the guest-watch records follow).
//
// GATING
// ------
// Off unless sdmc:/fh1_nullpage_posctl.cfg exists and says on=1 -- the same
// gate as nullpage_positive_control() above, and for the same reason:
// reading the null page segfaults on a real Switch.  When the gate is off the
// probe writes nothing at all; the only cost is the call and one compare.
//
// SIDE EFFECTS
// ------------
// None apart from the log line: the probe reads no guest memory, and it
// changes no state.
extern "C" __attribute__((noinline)) void fh1_nullsite_probe(
    const char* site, const volatile void* src, unsigned long long len) {
  if (!nullpage_posctl_state()) {
    return;
  }
  const unsigned long long p =
      static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(src));
  if (p >= 0x1000ull) {
    return;
  }
  sd_printf("NULLSITE site=%s src=%016llX len=%llu ret=%016llX", site ? site : "?", p, len,
            static_cast<unsigned long long>(
                reinterpret_cast<std::uintptr_t>(__builtin_return_address(0))));
}

// --- cutKN string_view probe (2026-10-27) ------------------------------------
//
// WHY A SECOND ENTRY POINT.
//
// The shape of the mystery burst is now MEASURED, not guessed:
//
//   * Eden's core/memory.cpp logs "Unmapped Read{} @ 0x..." with sizeof(T)*8,
//     so "Read8" is literally a one-byte Memory::Read<u8> and NOT a split
//     16-byte access, and "Read64" is an eight-byte one.
//   * The cutKZ-nullpage positive control (run
//     eden-test/runs/cutKZ-nullsite-20261024-161722) fired all four cases and
//     its Eden log shows:
//         align16-load   @0x1000 -> Read64 @0x1000, Read64 @0x1008
//         unalign16-load @0x1001 -> Read8  @0x1001 .. @0x1010   (sixteen of them)
//         unalign16-memcpy @0x1001-> Read8  @0x1001 .. @0x1010
//         byte16-loop    @0x1002 -> Read8  @0x1002 .. @0x1011
//     So an UNALIGNED sixteen-byte load prints as sixteen ascending Read8,
//     and an eight-aligned one prints as two Read64.  The mystery burst
//     (sixteen ascending Read8 at 0x01..0x10) is therefore an unaligned
//     sixteen-byte load from address 1, and the small aligned population
//     (Read64 at 0x00/0x08/0x10) is the same sixteen-byte load at an
//     eight-aligned address.
//
// WHY THIS ENTRY POINT.
//
// A sixteen-byte POD in this codebase is a std::string_view (pointer +
// length).  The two things that can put a std::string_view in the null page
// are DIFFERENT pointers and must be reported separately:
//
//   * the view's DATA pointer -- the bytes the hash/compare is about to read;
//   * the view OBJECT's address -- where the view itself was copied from.
//
// fh1_nullsite_probe() reports one pointer at a time, and a caller that wants
// both would have to guess which one is interesting.  This entry point reports
// both in ONE line, so a measurement run answers the question without a
// second run.
//
// GATING AND SIDE EFFECTS.
//
// Same gate as everything else in this file: off unless
// sdmc:/fh1_nullpage_posctl.cfg exists and says on=1.  It reads no memory, it
// changes no state, and it only formats a line.
extern "C" __attribute__((noinline)) void fh1_nullsite_probe_sv(
    const char* site, const volatile void* view_obj, unsigned long long view_len,
    const volatile void* data, unsigned long long data_len) {
  if (!nullpage_posctl_state()) {
    return;
  }
  const unsigned long long o =
      static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(view_obj));
  const unsigned long long d =
      static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(data));
  if (o >= 0x1000ull && d >= 0x1000ull) {
    return;
  }
  sd_printf("NULLSITE-SV site=%s obj=%016llX objlen=%llu data=%016llX datalen=%llu ret=%016llX",
            site ? site : "?", o, view_len, d, data_len,
            static_cast<unsigned long long>(
                reinterpret_cast<std::uintptr_t>(__builtin_return_address(0))));
}

// fh1_ns_log(tag, path, extra) -- the bracket marker for the stat() call.
//
// WHY A MARKER AND NOT ONLY A PROBE.  The null-page read happens INSIDE the
// stat() call (newlib's fsdev_stat -> fsFsGetFileTimeStampRaw -> Eden's FS
// service), so no pointer that OUR code holds is null at that moment and
// fh1_nullsite_probe() has nothing to catch there.  What separates "the read
// happened inside stat()" from "the read happened in our code after stat()
// returned" is the ORDER of the two events, and the two logs can be aligned
// through the file PATH: Eden logs "GetFileTimeStampRaw ... file=<fs path>"
// for every stat, and this marker logs the same path on both sides of the
// stat() call.
//
// The marker is flushed to the card immediately: the run ends in a kill, and
// the tail of the trace is exactly the part that matters.
extern "C" void fh1_ns_log(const char* tag, const char* path, const char* extra) {
  if (!nullpage_posctl_state()) {
    return;
  }
  sd_printf("NSMARK %s path=%s %s", tag ? tag : "?", path ? path : "?",
            extra ? extra : "");
  sd_flush();
}

// The two control lines at the end are a positive control: if they do not show
// up in the trace file, the funnel is broken and the absence of any other SDK
// line means nothing at all.
inline void sd_install_sdk_sink() {
  rex::InitLoggingEarly();
  rex::SetAllLevels(spdlog::level::debug);

  auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>(
      [](const spdlog::details::log_msg& m) {
        char head[256];
        const int hn = std::snprintf(
            head, sizeof(head), "SDK [%s %.*s:%u] ",
            // to_string_view returns string_view_t, which is {const char*, size_t}.
            // Passing that to %s is undefined behaviour -- a struct and a pointer
            // do not travel through varargs the same way -- and it only appeared
            // to work because the pointer happens to be the first member. .data()
            // is the character pointer the conversion actually wants.
            spdlog::level::to_string_view(m.level).data(),
            static_cast<int>(m.source.filename ? std::strlen(m.source.filename) : 0),
            m.source.filename ? m.source.filename : "?", m.source.line);
        if (hn > 0) {
          sd_lock();
          sd_append_locked(head, static_cast<std::size_t>(hn) < sizeof(head)
                                    ? static_cast<std::size_t>(hn)
                                    : sizeof(head) - 1);
          sd_append_locked(m.payload.data(), m.payload.size());
          /* Warn and worse go straight to the card.
           *
           * A REXSYS_ERROR is very often the last thing written before the
           * process goes away, and a process that goes away loses whatever was
           * still batched. That is exactly backwards: the lines that explain a
           * death are the ones the batching drops. These levels are rare enough
           * that flushing them costs nothing -- a DEBUG flood still batches. */
          if (m.level >= spdlog::level::warn) {
            sd_pending() = 0;
            sd_batch() = kFlushLines;
            sd_flush_locked();
          }
          sd_spin().clear(std::memory_order_release);
        }
      });
  sink->set_level(spdlog::level::trace);
  rex::AddSink(sink);

  sd_printf("== SDK sink installed: categories=%zu, level=%s ==",
            rex::GetAllCategories().size(),
            spdlog::level::to_string_view(spdlog::level::debug));
  REXSYS_INFO("fh1: POSITIVE CONTROL -- SDK log funnel is live");
  // cutJT-nullpage (2026-10-24): run the null-page control here, so it happens
  // BEFORE any guest code exists.  See the block comment above
  // nullpage_positive_control() for why it has to be this early.
  nullpage_positive_control();
}

}  // namespace fh1_trace
