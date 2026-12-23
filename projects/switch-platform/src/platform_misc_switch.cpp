// SPDX-License-Identifier: BSD-3-Clause
// platform_misc_switch.cpp -- Horizon OS implementations for small core platform
// helpers (atomic, dbg, console, env, seh, socket, system).

#include <switch.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <string_view>

#include <sys/ioctl.h>
#include <unistd.h>

#include <rex/dbg.h>
#include <rex/net/socket.h>
#include <rex/platform.h>
#include <rex/platform/console.h>
#include <rex/platform/env.h>
#include <rex/platform/exceptions.h>
#include <rex/platform/seh.h>
#include <rex/system.h>
#include <rex/thread/atomic.h>

static_assert(REX_PLATFORM_SWITCH, "This file is Switch-only");

// ---------------------------------------------------------------------------
// Crash-safe FAT32 boot log (open/append/close per line so Horizon OS SDMC FS
// commits file size immediately and never hits exclusive-write lock errors).
// ---------------------------------------------------------------------------
namespace {
std::mutex& BootLogMutex() {
  static std::mutex m;
  return m;
}
std::atomic<bool> g_boot_log_enabled{false};
constexpr const char* kBootLogPath = "sdmc:/switch/fh1/logs/fh1_switch.log";
}  // namespace

extern "C" void fh1_switch_boot_log_init() {
  std::lock_guard<std::mutex> lock(BootLogMutex());
  if (std::FILE* f = std::fopen(kBootLogPath, "w")) {
    std::fclose(f);
    g_boot_log_enabled.store(true, std::memory_order_release);
  }
}

extern "C" void fh1_switch_boot_log_line(const char* line) {
  if (!line || !g_boot_log_enabled.load(std::memory_order_acquire)) return;
  std::lock_guard<std::mutex> lock(BootLogMutex());
  if (std::FILE* f = std::fopen(kBootLogPath, "a")) {
    std::fputs(line, f);
    const size_t n = std::char_traits<char>::length(line);
    if (n == 0 || line[n - 1] != '\n') {
      std::fputc('\n', f);
    }
    std::fflush(f);
    std::fclose(f);
  }
}

// ---------------------------------------------------------------------------
// rex::thread atomic helpers
// ---------------------------------------------------------------------------
namespace rex::thread {

int32_t atomic_inc(volatile int32_t* value) {
  return __sync_add_and_fetch(value, 1);
}
int32_t atomic_dec(volatile int32_t* value) {
  return __sync_sub_and_fetch(value, 1);
}
int32_t atomic_exchange(int32_t new_value, volatile int32_t* value) {
  return __atomic_exchange_n(value, new_value, __ATOMIC_SEQ_CST);
}
int64_t atomic_exchange(int64_t new_value, volatile int64_t* value) {
  return __atomic_exchange_n(value, new_value, __ATOMIC_SEQ_CST);
}
int32_t atomic_exchange_add(int32_t amount, volatile int32_t* value) {
  return __sync_fetch_and_add(value, amount);
}
int64_t atomic_exchange_add(int64_t amount, volatile int64_t* value) {
  return __sync_fetch_and_add(value, amount);
}
bool atomic_cas(int32_t old_value, int32_t new_value, volatile int32_t* value) {
  return __sync_bool_compare_and_swap(value, old_value, new_value);
}
bool atomic_cas(int64_t old_value, int64_t new_value, volatile int64_t* value) {
  return __sync_bool_compare_and_swap(value, old_value, new_value);
}
void atomic_store_release(int32_t new_value, volatile int32_t* value) {
  __atomic_store_n(value, new_value, __ATOMIC_RELEASE);
}

}  // namespace rex::thread

// ---------------------------------------------------------------------------
// rex::debug
// ---------------------------------------------------------------------------
namespace rex::debug {

bool IsDebuggerAttached() {
  return false;
}

extern "C" char _start[];

void Break() {
  const uintptr_t lr = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
  const uintptr_t base = reinterpret_cast<uintptr_t>(_start);
  const uint64_t lr_off = (lr >= base) ? static_cast<uint64_t>(lr - base) : 0ULL;
  char buf[160];
  std::snprintf(buf, sizeof(buf),
                "[fh1-switch] fatal.rex_debug_break lr=0x%016llX lr_off=0x%llX",
                static_cast<unsigned long long>(lr),
                static_cast<unsigned long long>(lr_off));
  fh1_switch_boot_log_line(buf);
  svcBreak(BreakReason_Panic, 0, 0);
}

namespace detail {
void DebugPrint(const char* s) {
  if (!s) return;
  svcOutputDebugString(s, std::char_traits<char>::length(s));
  std::fputs(s, stderr);
  std::fputc('\n', stderr);
}
}  // namespace detail

}  // namespace rex::debug

// ---------------------------------------------------------------------------
// rex::platform::console
// ---------------------------------------------------------------------------
namespace rex::platform::console {

bool is_tty(FILE* /*stream*/) {
  return false;
}

bool enable_ansi_escapes(FILE* stream) {
  return stream != nullptr;
}

void set_utf8_output_codepage() {}

}  // namespace rex::platform::console

// ---------------------------------------------------------------------------
// rex::platform::env
// ---------------------------------------------------------------------------
namespace rex::platform::env {

std::optional<std::string> get(std::string_view name) {
  std::string key(name);
  const char* val = std::getenv(key.c_str());
  if (!val) return std::nullopt;
  return std::string(val);
}

bool set(std::string_view name, std::string_view value) {
  std::string key(name);
  std::string val(value);
  return ::setenv(key.c_str(), val.c_str(), 1) == 0;
}

bool unset(std::string_view name) {
  std::string key(name);
  return ::unsetenv(key.c_str()) == 0;
}

}  // namespace rex::platform::env

// ---------------------------------------------------------------------------
// rex::platform SEH state (Horizon OS uses __libnx_exception_entry, not signals)
// ---------------------------------------------------------------------------
namespace rex::platform {

static thread_local SehThreadState tls_seh_state;
static thread_local bool tls_seh_active = false;

SehThreadState& seh_thread_state() {
  return tls_seh_state;
}

int seh_filter(uint32_t /*code*/, void* /*ep*/) {
  return 0;
}

[[noreturn]] void seh_rethrow() {
  std::abort();
}

void seh_initialize() {
  g_seh_initialized.store(true, std::memory_order_release);
}

bool& seh_active() {
  return tls_seh_active;
}

}  // namespace rex::platform

// ---------------------------------------------------------------------------
// rex::net socket helpers
// ---------------------------------------------------------------------------
namespace rex::net {

int socket_close(SocketHandle handle) {
  return ::close(static_cast<int>(handle));
}

int socket_ioctl(SocketHandle handle, uint32_t cmd, uint8_t* arg) {
  return ::ioctl(static_cast<int>(handle), static_cast<int>(cmd), arg);
}

}  // namespace rex::net

// ---------------------------------------------------------------------------
// rex::ShowSimpleMessageBox
// ---------------------------------------------------------------------------
namespace rex {

void ShowSimpleMessageBox(SimpleMessageBoxType type, std::string_view message) {
  const char* level = "INFO";
  switch (type) {
    case SimpleMessageBoxType::Help:
      level = "INFO";
      break;
    case SimpleMessageBoxType::Warning:
      level = "WARNING";
      break;
    case SimpleMessageBoxType::Error:
      level = "ERROR";
      break;
  }
  std::fprintf(stderr, "[%s] %.*s\n", level, static_cast<int>(message.size()),
               message.data());
  std::fflush(stderr);
  char buf[512];
  std::snprintf(buf, sizeof(buf), "[fh1-switch] msgbox.%s %.*s", level,
                static_cast<int>(message.size()), message.data());
  fh1_switch_boot_log_line(buf);
}

}  // namespace rex
