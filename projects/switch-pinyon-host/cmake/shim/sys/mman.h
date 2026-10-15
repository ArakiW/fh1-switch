// SPDX-License-Identifier: BSD-3-Clause
// shim/sys/mman.h - Switch newlib shim for FFmpeg / SDL3.
//
// Switch newlib does not provide <sys/mman.h> (no mmap on HOS; the
// kernel's memory mapping primitives are different). ReXGlue's FFmpeg
// fork and SDL3 unconditionally include <sys/mman.h> for `mmap`,
// `munmap`, `mprotect`. On Switch, mmap is unused because we set
// -UHAVE_MMAP / -UHAVE_MAPVIEWOFFILE; this shim just declares the
// symbols so the headers compile, and the actual code paths that
// reference them are excluded by the HAVE_* macros.
//
// To use: pass -isystem <this dir> BEFORE -isystem <libnx/include>
// so the shim wins the #include "sys/mman.h" lookup.

#pragma once

#include <stddef.h>
#include <sys/types.h>

// Switch newlib does not provide the POSIX mmap() protection / flag
// constants. Define the ones FFmpeg's source code references. The actual
// mmap()/munmap() calls are never made on Switch (HAVE_MMAP=0), so
// these values are only used in static analysis / header resolution.
#ifndef PROT_READ
#define PROT_READ       0x1
#endif
#ifndef PROT_WRITE
#define PROT_WRITE      0x2
#endif
#ifndef PROT_EXEC
#define PROT_EXEC       0x4
#endif
#ifndef PROT_NONE
#define PROT_NONE       0x0
#endif
#ifndef MAP_SHARED
#define MAP_SHARED      0x01
#endif
#ifndef MAP_PRIVATE
#define MAP_PRIVATE     0x02
#endif
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS   0x20
#endif
#ifndef MAP_FAILED
#define MAP_FAILED      ((void*)-1)
#endif
#ifndef MS_SYNC
#define MS_SYNC         4
#endif
#ifndef MS_INVALIDATE
#define MS_INVALIDATE   2
#endif

#ifdef __cplusplus
extern "C" {
#endif

// mmap / munmap / mprotect signatures match POSIX. The Switch kernel
// has its own primitive (svcMapMemory) but we do not link it here;
// callers must therefore be excluded via HAVE_MMAP.
void* mmap(void* addr, size_t length, int prot, int flags, int fd, long offset);
int   munmap(void* addr, size_t length);
int   mprotect(void* addr, size_t length, int prot);

// shm_open / shm_unlink also referenced in some FFmpeg paths.
int   shm_open(const char* name, int oflag, mode_t mode);
int   shm_unlink(const char* name);

#ifdef __cplusplus
}
#endif