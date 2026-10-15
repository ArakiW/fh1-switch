// SPDX-License-Identifier: BSD-3-Clause
// shim/endian.h - Switch newlib stub for SDL3.
//
// SDL3's SDL_endian.h does `#if defined(__linux__) || ...` and otherwise
// falls back to its own <SDL_endian.h>. Switch newlib does not ship
// <endian.h> (the BSD-style machine/endian.h is what newlib prefers).
// This shim provides the glibc-style macros that SDL3's checks expect.

#pragma once

#include <stdint.h>

#ifndef __BYTE_ORDER
#define __BYTE_ORDER    __ORDER_LITTLE_ENDIAN__
#endif
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN  __ORDER_LITTLE_ENDIAN__
#endif
#ifndef __BIG_ENDIAN
#define __BIG_ENDIAN     __ORDER_BIG_ENDIAN__
#endif
#ifndef __PDP_ENDIAN
#define __PDP_ENDIAN     __ORDER_PDP_ENDIAN__
#endif