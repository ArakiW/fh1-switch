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

// Caller must hold the lock.
inline void sd_flush_locked() {
  const std::size_t n = sd_len();
  if (n == 0) return;
  sd_len() = 0;
  // A failed open drops the batch instead of retrying: spinning on a broken SD
  // path would turn a logging problem into a hang.
  std::FILE* f = std::fopen(kPath, "a");
  if (!f) return;
  std::fwrite(sd_buf(), 1, n, f);
  std::fclose(f);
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
inline void sd_truncate() {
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
}

}  // namespace fh1_trace
