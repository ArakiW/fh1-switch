// SPDX-License-Identifier: BSD-3-Clause
// compat_include/sys/syscall.h -- Minimal POSIX syscall shim for Switch newlib.
#pragma once
#include <cstdint>
#include <switch.h>

#ifndef SYS_gettid
#define SYS_gettid 178
#endif

static inline long syscall(long number, ...) {
  if (number == SYS_gettid) {
    return static_cast<long>(reinterpret_cast<uintptr_t>(threadGetSelf()));
  }
  return -1;
}
