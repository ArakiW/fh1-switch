// SPDX-License-Identifier: BSD-3-Clause
// fh1_switch_natives.cpp -- Clean-room native ARM64 accelerators for hot FH1
// guest routines, routed via -Wl,--wrap=__imp__sub_* (direct calls) and strong
// sub_* definitions (indirect dispatch table entries).
//
// Targets verified exclusively from our own recompiled default.xex:
//   - sub_82A7B3C4: Unaligned 128-byte bulk memcpy (also eliminates the sole
//     non-volatile codegen hazard in generated vperm/stvlx128 byte loops).
//   - sub_82A7B0A0: Aligned 128-byte bulk memcpy.
//   - sub_82A7DBB8: Small/unaligned byte+word memcpy.
//   - sub_83000278: FMOD mono -> stereo NEON FMA gain-accumulate mix.
//   - sub_83000350: FMOD stereo -> stereo NEON FMA gain-accumulate mix.
//   - sub_82FAC780: FMOD half-float identity matrix check (0x3C00 / 0x0000).

#include <cstdint>
#include <cstring>

#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

#include "fh1_switch_natives_kernels.h"

extern "C" {
void __real___imp__sub_82A7B3C4(PPCContext& ctx, uint8_t* base);
void __real___imp__sub_82A7B0A0(PPCContext& ctx, uint8_t* base);
void __real___imp__sub_82A7DBB8(PPCContext& ctx, uint8_t* base);
void __real___imp__sub_83000278(PPCContext& ctx, uint8_t* base);
void __real___imp__sub_83000350(PPCContext& ctx, uint8_t* base);
void __real___imp__sub_82FAC780(PPCContext& ctx, uint8_t* base);
}

using namespace fh1::switch_natives;

// ----------------------------------------------------------------------------
// sub_82A7B3C4: Unaligned 128-byte bulk memcpy (r3=dst, r4=src, r5=len)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_82A7B3C4(PPCContext& ctx, uint8_t* base) {
  const uint32_t dst = ctx.r3.u32;
  const uint32_t src = ctx.r4.u32;
  const uint32_t len = ctx.r5.u32;
  if (len == 0u || (len & 127u) != 0u || (dst & 15u) != 0u ||
      !IsSafeGuestRamRange(dst, len) || !IsSafeGuestRamRange(src, len) ||
      RangesOverlap(dst, len, src, len)) {
    __real___imp__sub_82A7B3C4(ctx, base);
    return;
  }
  std::memcpy(base + dst, base + src, len);
  ctx.r3.s64 += static_cast<int64_t>(len);
  ctx.r4.s64 += static_cast<int64_t>(len) + 16;
  ctx.r5.s64 = 0;
}

extern "C" void sub_82A7B3C4(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_82A7B3C4(ctx, base);
}

// ----------------------------------------------------------------------------
// sub_82A7B0A0: Aligned 128-byte bulk memcpy (r3=dst, r4=src, r5=len)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_82A7B0A0(PPCContext& ctx, uint8_t* base) {
  const uint32_t dst = ctx.r3.u32;
  const uint32_t src = ctx.r4.u32;
  const uint32_t len = ctx.r5.u32;
  if (len == 0u || (len & 127u) != 0u || ((dst | src) & 15u) != 0u ||
      !IsSafeGuestRamRange(dst, len) || !IsSafeGuestRamRange(src, len) ||
      RangesOverlap(dst, len, src, len)) {
    __real___imp__sub_82A7B0A0(ctx, base);
    return;
  }
  std::memcpy(base + dst, base + src, len);
  ctx.r3.s64 += static_cast<int64_t>(len);
  ctx.r4.s64 += static_cast<int64_t>(len);
  ctx.r5.s64 = 0;
}

extern "C" void sub_82A7B0A0(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_82A7B0A0(ctx, base);
}

// ----------------------------------------------------------------------------
// sub_82A7DBB8: Small/unaligned memcpy (r3=dst preserved, r4=src, r5=len)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_82A7DBB8(PPCContext& ctx, uint8_t* base) {
  const uint32_t dst = ctx.r3.u32;
  const uint32_t src = ctx.r4.u32;
  const uint32_t len = ctx.r5.u32;
  if (len == 0u) {
    ctx.r6.u64 = ctx.r3.u64;
    return;
  }
  if (!IsSafeGuestRamRange(dst, len) || !IsSafeGuestRamRange(src, len) ||
      RangesOverlap(dst, len, src, len)) {
    __real___imp__sub_82A7DBB8(ctx, base);
    return;
  }
  std::memcpy(base + dst, base + src, len);
  ctx.r4.s64 += static_cast<int64_t>(len);
  ctx.r6.s64 = ctx.r3.s64 + static_cast<int64_t>(len);
}

extern "C" void sub_82A7DBB8(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_82A7DBB8(ctx, base);
}

// ----------------------------------------------------------------------------
// sub_83000278: FMOD Mono -> Stereo gain-accumulate (r3=src, r4=dst, r5=cnt, f1=gL, f2=gR)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_83000278(PPCContext& ctx, uint8_t* base) {
  const uint32_t src = ctx.r3.u32;
  const uint32_t dst = ctx.r4.u32;
  const uint32_t count = ctx.r5.u32;
  if (count == 0u) return;
  const uint64_t src_bytes64 = static_cast<uint64_t>(count) * 4ULL;
  const uint64_t dst_bytes64 = static_cast<uint64_t>(count) * 8ULL;
  if (dst_bytes64 > 0x10000000ULL ||
      (count >= 8u && ((src | dst) & 0xFu) != 0u) ||
      !IsSafeGuestRamRange(src, static_cast<uint32_t>(src_bytes64)) ||
      !IsSafeGuestRamRange(dst, static_cast<uint32_t>(dst_bytes64)) ||
      RangesOverlap(src, static_cast<uint32_t>(src_bytes64),
                    dst, static_cast<uint32_t>(dst_bytes64))) {
    __real___imp__sub_83000278(ctx, base);
    return;
  }
  const float gain_l = static_cast<float>(ctx.f1.f64);
  const float gain_r = static_cast<float>(ctx.f2.f64);
  FmodMixMonoToStereoBe(base + src, base + dst, count, gain_l, gain_r);
}

extern "C" void sub_83000278(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_83000278(ctx, base);
}

// ----------------------------------------------------------------------------
// sub_83000350: FMOD Stereo -> Stereo gain-accumulate (r3=src, r4=dst, r5=cnt, f1=gL, f2=gR)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_83000350(PPCContext& ctx, uint8_t* base) {
  const uint32_t src = ctx.r3.u32;
  const uint32_t dst = ctx.r4.u32;
  const uint32_t count = ctx.r5.u32;
  if (count == 0u) return;
  const uint64_t bytes64 = static_cast<uint64_t>(count) * 8ULL;
  if (bytes64 > 0x10000000ULL ||
      (count >= 8u && ((src | dst) & 0xFu) != 0u) ||
      !IsSafeGuestRamRange(src, static_cast<uint32_t>(bytes64)) ||
      !IsSafeGuestRamRange(dst, static_cast<uint32_t>(bytes64)) ||
      (src != dst && RangesOverlap(src, static_cast<uint32_t>(bytes64),
                                   dst, static_cast<uint32_t>(bytes64)))) {
    __real___imp__sub_83000350(ctx, base);
    return;
  }
  const float gain_l = static_cast<float>(ctx.f1.f64);
  const float gain_r = static_cast<float>(ctx.f2.f64);
  FmodMixStereoToStereoBe(base + src, base + dst, count, gain_l, gain_r);
}

extern "C" void sub_83000350(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_83000350(ctx, base);
}

// ----------------------------------------------------------------------------
// sub_82FAC780: FMOD half-float identity matrix check (r3=obj, r4=rows, r5=cols)
// ----------------------------------------------------------------------------
extern "C" void __wrap___imp__sub_82FAC780(PPCContext& ctx, uint8_t* base) {
  const uint32_t obj = ctx.r3.u32;
  const int32_t rows = ctx.r4.s32;
  const int32_t cols = ctx.r5.s32;
  if (rows > 64 || cols > 64 || !IsSafeGuestRamRange(obj, 160u)) {
    __real___imp__sub_82FAC780(ctx, base);
    return;
  }
  ctx.r3.s64 = FmodIsIdentityMatrixBe(base, obj, rows, cols);
}

extern "C" void sub_82FAC780(PPCContext& ctx, uint8_t* base) {
  __wrap___imp__sub_82FAC780(ctx, base);
}
