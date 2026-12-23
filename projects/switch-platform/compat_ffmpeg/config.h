// SPDX-License-Identifier: LGPL-2.1-or-later
// compat_ffmpeg/config.h -- Nintendo Switch (Horizon OS / AArch64 NEON) FFmpeg config.
// Wraps ShiftGlue's checked-in config_android_aarch64.h and disables Linux-only syscalls.

#pragma once

#include "config_android_aarch64.h"

#undef HAVE_LINUX_PERF_EVENT_H
#define HAVE_LINUX_PERF_EVENT_H 0

#undef HAVE_SYS_RESOURCE_H
#define HAVE_SYS_RESOURCE_H 0

#undef HAVE_GETRUSAGE
#define HAVE_GETRUSAGE 0

#undef HAVE_MMAP
#define HAVE_MMAP 0

#undef HAVE_MPROTECT
#define HAVE_MPROTECT 0

#undef HAVE_SCHED_GETAFFINITY
#define HAVE_SCHED_GETAFFINITY 0

#undef HAVE_GETAUXVAL
#define HAVE_GETAUXVAL 0

#undef HAVE_PRCTL
#define HAVE_PRCTL 0

#undef HAVE_PTHREAD_SETNAME_NP
#define HAVE_PTHREAD_SETNAME_NP 0

#undef HAVE_PTHREAD_CANCEL
#define HAVE_PTHREAD_CANCEL 0

#undef HAVE_SYSCONF
#define HAVE_SYSCONF 0

#undef HAVE_ARC4RANDOM
#define HAVE_ARC4RANDOM 0

#undef HAVE_MKSTEMP
#define HAVE_MKSTEMP 0
