// SPDX-License-Identifier: BSD-3-Clause
// switch_rex_func.h -- GCC-compatible DEFINE_REX_FUNC weak-alias definition.
// GCC requires __attribute__((weak, noinline, alias(...))) to follow extern "C"
// rather than precede it, otherwise the alias attribute is silently dropped.
#pragma once

#include <rex/ppc/func.h>

#ifndef DEFINE_REX_FUNC
#define DEFINE_REX_FUNC(name)                                        \
  extern "C" REX_FUNC(__imp__##name);                                \
  extern "C" __attribute__((weak, noinline, alias("__imp__" #name))) \
  REX_FUNC(name);                                                    \
  extern "C" REX_FUNC(__imp__##name)
#endif
