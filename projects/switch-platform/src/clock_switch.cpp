// SPDX-License-Identifier: BSD-3-Clause
// clock_switch.cpp -- Horizon OS rex::chrono::Clock using ARM64 CNTVCT_EL0 (19.2 MHz).

#include <switch.h>
#include <sys/time.h>

#include <rex/chrono/clock.h>
#include <rex/platform.h>

static_assert(REX_PLATFORM_SWITCH, "This file is Switch-only");

namespace rex::chrono {

uint64_t Clock::host_tick_frequency_platform() {
  const uint64_t freq = armGetSystemTickFreq();
  return freq ? freq : 19200000ULL;
}

uint64_t Clock::host_tick_count_platform() {
  return armGetSystemTick();
}

uint64_t Clock::QueryHostSystemTime() {
  constexpr uint64_t kSecondsPerDay = 3600ULL * 24ULL;
  constexpr uint64_t kSeconds1601To1970 = (369ULL * 365ULL + 89ULL) * kSecondsPerDay;

  timeval now{};
  if (gettimeofday(&now, nullptr) != 0) {
    now.tv_sec = 1704067200;  // 2024-01-01 fallback
    now.tv_usec = 0;
  }
  return static_cast<uint64_t>(
      (static_cast<int64_t>(now.tv_sec) + static_cast<int64_t>(kSeconds1601To1970)) * 10000000LL +
      static_cast<int64_t>(now.tv_usec) * 10LL);
}

uint64_t Clock::QueryHostUptimeMillis() {
  const uint64_t ticks = armGetSystemTick();
  const uint64_t freq = host_tick_frequency_platform();
  // Avoid overflow for long uptimes by splitting seconds and remainder.
  const uint64_t secs = ticks / freq;
  const uint64_t rem = ticks % freq;
  return secs * 1000ULL + (rem * 1000ULL) / freq;
}

}  // namespace rex::chrono
