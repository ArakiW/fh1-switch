// fh1_deadlock_struct.cpp -- read the one guest global that the whole deadlock
// pivots on, every heartbeat, and say plainly whether the producer ever ran.
//
// WHY THIS REPLACED fh1_struct_hunt.cpp
//
// struct_hunt scanned blocked threads' stacks looking for a struct whose +52 held
// a handle. It found nothing across 1,045 thread-passes, and the reason turned out
// to be that the assumption was wrong, not the probe: the waiter recomputes its base
// rather than receiving it --
//
//     lis  r11,-31951        // 0x82A60000
//     addi r31,r11,25648     // r31 = 0x82A66440
//     ...
//     lwz  r3,52(r31)        // the wait handle
//
// so r31 is a compile-time constant that is never spilled and can never appear on a
// stack. There was nothing to find. The file is retired rather than left in the
// tree, because a probe whose premise is disproved is worse than no probe: it looks
// like evidence.
//
// THE STRUCT, NOW LOCATED (all static, from the recompiled guest C++)
//
//   sub_8247C530  (recomp.229.cpp:1188)  calls with r3=ptr, r4=0x40000000
//     -> sub_82A6CE18 (recomp.187.cpp)
//          -> sub_82A6CD10  writes +44 +52 +116 +120 +136 +140 +144 +148   (unconditional)
//          -> sub_82A68AE8  writes -25644 +44 +52 +188 +192 +200 +1124    (only when r3 < 0)
//   struct base 0x82A66440
//     +16  the critical section RtlEnterCriticalSection is called on
//     +52  the handle the 7 frozen threads are waiting on
//     +128, +212, +304  counters the waiter tests
//   sub_82A6C940 (recomp.37.cpp) reads +52 and calls NtWaitForSingleObjectEx
//
// THE ONE NUMBER THIS EXISTS TO PRODUCE
//
// Is the handle at 0x82A6646C nonzero?
//
//   zero     -> sub_8247C530 never ran. The chain is broken upstream of here and
//               the thing to find is whatever should have called it.
//   nonzero  -> the producer DID run and wrote a handle, and the seven threads are
//               waiting on an object that nobody ever releases. The thing to find is
//               then the release, which is a different search entirely.
//
// Static reachability cannot distinguish these two, and the difference decides what
// to chase next. This probe prints that value every heartbeat, so a run that never
// reaches this code still says so instead of leaving an empty file.
//
// Output is raw write(2) to its own fd, no stdio, no atexit, no signal handler: the
// harness ends runs with taskkill and on Windows TerminateProcess does none of
// those three, which is how a 420-second run produced zero lines from a
// counter wired that way.

#include <rex/memory.h>
#include <rex/ppc/context.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

#if FH1_DEADLOCK_STRUCT
namespace {

std::atomic<int> g_fd{-1};

int DsFd() {
  int fd = g_fd.load(std::memory_order_acquire);
  if (fd >= 0) {
    return fd;
  }
  int expected = -1;
  if (!g_fd.compare_exchange_strong(expected, -2, std::memory_order_acq_rel)) {
    return expected >= 0 ? expected : -1;
  }
  const int opened = ::open("sdmc:/fh1_deadlock_struct.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  g_fd.store(opened, std::memory_order_release);
  return opened;
}

void Dsf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

void Dsf(const char* fmt, ...) {
  const int fd = DsFd();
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

constexpr std::uint32_t kUnreadable = 0xDEADBEEFu;

std::uint32_t GuestWord(rex::memory::Memory* mem, std::uint32_t guest_address) {
  const uint8_t* p = mem->TranslateVirtual(guest_address);
  if (!p) {
    return kUnreadable;
  }
  return rex::memory::load_and_swap<std::uint32_t>(p);
}

// The base, taken from the GENERATED VALUE and not from the assembly comment.
//
// sub_82A6C940 (recomp.37.cpp) contains:
//     // lis r11,-31951
//     ctx.r11.s64 = -2093940736;
//     // addi r31,r11,25648
//     ctx.r31.s64 = ctx.r11.s64 + 25648;      // low 32 bits = 0x83316430
//     // lwz r3,52(r31)                        // handle  at 0x83316464
//
// The first version of this probe used 0x82A66440, read off a *different* `lis`
// in the same function, and printed sixteen plausible-looking values that were
// all garbage: 7F0BE040, 419AFF3C, 48017955, ... -- nothing shaped like a guest
// address or a handle. The values being wrong is the signal; the lesson is to take
// the emitted value and never a hand-decoded comment, because the two disagree
// whenever the sign extension crosses 32 bits.
//
// The self-test below exists so that a wrong address can never again cost a full
// build cycle to notice: it states outright whether the word at +52 is a handle,
// and the "OFFSET APPEARS WRONG" line is what to read first next time.
constexpr std::uint32_t kBase = 0x83316430u;
constexpr std::uint32_t kHandleOff = 52u;

bool LooksLikeHandle(std::uint32_t v) { return v >= 0xF8000000u && v <= 0xF8FFFFFFu; }

// The fields the writer and the waiter actually name, in the order they matter.
// +52 first because its value is the verdict; the rest are context for reading
// whether the producer got as far as it could.
struct Field {
  std::uint32_t off;
  const char* what;
};
constexpr Field kFields[] = {
    {52, "WAIT HANDLE  (the verdict)"},    {16, "critical section"},
    {44, "written by sub_82A6CD10"},
    {116, "written by sub_82A6CD10"},
    {120, "written by sub_82A6CD10"},
    {136, "written by sub_82A6CD10"},
    {140, "written by sub_82A6CD10"},
    {144, "written by sub_82A6CD10"},
    {148, "written by sub_82A6CD10"},
    {188, "written by sub_82A68AE8 (r3<0 only)"},
    {192, "written by sub_82A68AE8 (r3<0 only)"},
    {200, "written by sub_82A68AE8 (r3<0 only)"},
    {1124, "written by sub_82A68AE8 (r3<0 only)"},
    {128, "counter the waiter tests"},
    {212, "counter the waiter tests"},
    {304, "counter the waiter tests"},
};
constexpr int kFieldCount = static_cast<int>(sizeof(kFields) / sizeof(kFields[0]));

std::atomic<int> g_pass{0};

}  // namespace

void fh1_deadlock_struct_tick(rex::memory::Memory* mem) {
  if (!mem) {
    return;
  }
  const int fd = DsFd();
  if (fd < 0) {
    return;
  }
  const int pass = ++g_pass;

  const std::uint32_t handle = GuestWord(mem, kBase + kHandleOff);
  const bool shape_ok = LooksLikeHandle(handle);
  if (!shape_ok) {
    // Say so before anything else, and do not print the field table as if it
    // meant something. A table of garbage that looks like data is the failure mode
    // this line exists to prevent.
    Dsf("DEADLOCK-STRUCT pass=%d base=%08X  HANDLE=%08X  SELF-TEST FAIL: OFFSET APPEARS WRONG\n",
        pass, kBase, handle);
    Dsf("    +16 %08X   (critical section; a plausible value is 0x8xxxxxxx)\n",
        GuestWord(mem, kBase + 16));
    Dsf("    +52 %08X   (handle; must be 0xF8xxxxxx)\n", handle);
    return;
  }
  Dsf("DEADLOCK-STRUCT pass=%d base=%08X  HANDLE=%08X  %s\n", pass, kBase, handle,
      handle == 0u ? "ZERO -> producer sub_8247C530 never ran; chain breaks upstream"
                   : "NONZERO -> producer ran; the 7 waiters are on an object nobody releases");
  for (int i = 0; i < kFieldCount; ++i) {
    const std::uint32_t v = GuestWord(mem, kBase + kFields[i].off);
    Dsf("    +%-5u %08X   %s\n", kFields[i].off, v, kFields[i].what);
  }
}
#endif  // FH1_DEADLOCK_STRUCT
