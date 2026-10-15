// deko3d_trace.h -- guest-visible trace for the deko3d backend.
//
// Deliberately duplicated from fh1_trace.h in
// projects/nro-slimming/src/ rather than shared: this archive is compiled by
// its own Makefile with its own include set, and the two must stay buildable
// independently.
//
// Why a file instead of printf: emulators do not forward guest stdout, and a
// crash during graphics init leaves no in-memory log.  A file on the SD card
// is the one channel that behaves the same on hardware and in an emulator and
// that survives the process dying.
//
// Why a SEPARATE file from the main trace: both writers append to the SD card
// and deko3d's driver thread can log concurrently with the main thread.  Two
// concurrent fopen("a") + fwrite sequences can interleave mid-chunk and
// corrupt lines.  Separate files remove the race entirely; both stamp a
// relative tick, and armGetSystemTick() is the same counter in both, so the two
// logs can be aligned after the fact.
//
// Why buffered: under Eden one fopen costs ~8 ms (every FS command goes through
// a GetFileTimeStampRaw round trip).  The per-line version of this file cost
// ~320 ms of pure instrumentation across the ~40 lines emitted during
// dkDeviceCreate, which is most of the wall clock of the graphics init it was
// supposed to be measuring.
#pragma once

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <switch.h>

namespace deko3d_trace {

inline constexpr std::size_t kBufSize = 32u * 1024u;
inline constexpr int kFlushLines = 16;
inline constexpr const char* kPath = "sdmc:/fh1_deko3d.log";

inline char* buf() {
  static char b[kBufSize];
  return b;
}
inline std::size_t& len() {
  static std::size_t n = 0;
  return n;
}
inline int& pending() {
  static int n = 0;
  return n;
}
inline std::atomic_flag& spin() {
  static std::atomic_flag f = ATOMIC_FLAG_INIT;
  return f;
}

inline void flush_locked() {
  const std::size_t n = len();
  if (n == 0) return;
  len() = 0;
  // A failed open drops the batch rather than spinning on a broken SD path.
  std::FILE* f = std::fopen(kPath, "a");
  if (!f) return;
  std::fwrite(buf(), 1, n, f);
  std::fclose(f);
}

inline void append_locked(const char* s, std::size_t n) {
  if (n >= kBufSize) n = kBufSize - 1;
  if (len() + n + 1 > kBufSize) flush_locked();
  std::memcpy(buf() + len(), s, n);
  len() += n;
  buf()[len()++] = '\n';
  if (++pending() >= kFlushLines) {
    pending() = 0;
    flush_locked();
  }
}

inline void line(const char* text) {
  while (spin().test_and_set(std::memory_order_acquire)) {
  }
  append_locked(text, std::strlen(text));
  spin().clear(std::memory_order_release);
}

inline void linef(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  while (spin().test_and_set(std::memory_order_acquire)) {
  }
  append_locked(buf, static_cast<std::size_t>(n) < sizeof(buf)
                       ? static_cast<std::size_t>(n)
                       : sizeof(buf) - 1);
  spin().clear(std::memory_order_release);
}

inline std::uint64_t& tick0() {
  static std::uint64_t t0 = 0;
  return t0;
}

inline void flush() {
  while (spin().test_and_set(std::memory_order_acquire)) {
  }
  pending() = 0;
  flush_locked();
  spin().clear(std::memory_order_release);
}

// Tick-stamped checkpoint, so a gap between two consecutive marks localises
// the fault to a single step.  Deliberately does NOT flush: there are ~20 marks
// in dkDeviceCreate and each flush is an ~8 ms Eden FS round trip, so flushing
// per mark would put ~160 ms of instrumentation into the very window this file
// exists to measure.  The 16-line threshold and the explicit flush at the end
// of Init() cover it.
inline void mark(const char* what) {
  const std::uint64_t now = armGetSystemTick();
  if (tick0() == 0) tick0() = now;
  const std::uint64_t dt = now - tick0();
  linef("[%6llu.%03llu s] DEKO3D %s",
        static_cast<unsigned long long>(dt / 1000000000ull),
        static_cast<unsigned long long>((dt / 1000000ull) % 1000ull), what);
}

}  // namespace deko3d_trace
