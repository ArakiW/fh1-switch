// SPDX-License-Identifier: BSD-3-Clause
// shim/sys/syscall.h - Switch newlib stub for spdlog.
//
// spdlog includes <sys/syscall.h> for gettid() (Linux-specific).
// Switch newlib does not provide this header; spdlog's gettid falls
// back to syscall(__NR_gettid) which is also unavailable on Switch.
// This shim provides a gettid() that returns 0 (single-threaded
// logging is fine on Switch). spdlog's os-inl.h picks up gettid()
// from this header and never uses the real syscall path.

#pragma once

#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

// Fallback thread id. Switch homebrew is single-process, multi-thread;
// threads share the same HOS process. We return the GetCurrentThreadId
// value, which is unique per thread within the process. Spdlog only
// uses this for log record tagging; any unique value works.
static inline long gettid(void) {
    // libnx's threadGet() exists but pulls in extra headers; this simple
    // approach is enough for spdlog's purpose.
    return (long)__builtin_thread_pointer();
}

#ifdef __cplusplus
}
#endif