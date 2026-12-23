// SPDX-License-Identifier: BSD-3-Clause
// fh1_switch_natives_kernels.h -- Clean-room ARM64/NEON kernels for hot FH1
// guest memory copy and FMOD DSP mixing helpers, derived strictly from our
// own recompiled default.xex ABIs and verified by selftest_main.cpp.

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#endif

namespace fh1::switch_natives {

inline bool IsSafeGuestRamRange(uint32_t addr, uint32_t len) {
  if (len == 0u) return true;
  const uint64_t end = static_cast<uint64_t>(addr) + static_cast<uint64_t>(len);
  if (end > 0x100000000ULL) return false;
  // Guard Xbox 360 MMIO / GPU register aperture [0x7F000000, 0x80000000).
  if (addr < 0x80000000u && end > 0x7F000000u) return false;
  return true;
}

inline bool RangesOverlap(uint32_t a, uint32_t a_len, uint32_t b, uint32_t b_len) {
  const uint64_t a_end = static_cast<uint64_t>(a) + a_len;
  const uint64_t b_end = static_cast<uint64_t>(b) + b_len;
  return (static_cast<uint64_t>(a) < b_end) && (static_cast<uint64_t>(b) < a_end);
}

inline uint16_t LoadBeU16(const uint8_t* p) {
  uint16_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return __builtin_bswap16(v);
}

inline uint32_t LoadBeU32(const uint8_t* p) {
  uint32_t v = 0;
  std::memcpy(&v, p, sizeof(v));
  return __builtin_bswap32(v);
}

inline float LoadBeF32(const uint8_t* p) {
  const uint32_t bits = LoadBeU32(p);
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(f));
  return f;
}

inline void StoreBeF32(uint8_t* p, float f) {
  uint32_t bits = 0;
  std::memcpy(&bits, &f, sizeof(bits));
  bits = __builtin_bswap32(bits);
  std::memcpy(p, &bits, sizeof(bits));
}

// Kernel for sub_83000278 (FMOD Mono -> Interleaved Stereo gain-accumulate):
//   dst[2*i + 0] = fma(src[i], gain_l, dst[2*i + 0])
//   dst[2*i + 1] = fma(src[i], gain_r, dst[2*i + 1])
// Inputs/outputs are big-endian IEEE-754 floats in guest RAM.
inline void FmodMixMonoToStereoBe(const uint8_t* __restrict src_be,
                                  uint8_t* __restrict dst_be,
                                  uint32_t count,
                                  float gain_l,
                                  float gain_r) {
  uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
  const float g_arr[4] = {gain_l, gain_r, gain_l, gain_r};
  const float32x4_t vgain = vld1q_f32(g_arr);
  for (; i + 4u <= count; i += 4u) {
    const uint8x16_t s_raw = vld1q_u8(src_be + static_cast<size_t>(i) * 4u);
    const float32x4_t s = vreinterpretq_f32_u8(vrev32q_u8(s_raw));
    const float32x4_t s_lo = vzip1q_f32(s, s);  // {s0, s0, s1, s1}
    const float32x4_t s_hi = vzip2q_f32(s, s);  // {s2, s2, s3, s3}

    uint8_t* d0_ptr = dst_be + static_cast<size_t>(i) * 8u;
    uint8_t* d1_ptr = d0_ptr + 16u;
    const float32x4_t d0 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(d0_ptr)));
    const float32x4_t d1 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(d1_ptr)));

    const float32x4_t r0 = vfmaq_f32(d0, s_lo, vgain);
    const float32x4_t r1 = vfmaq_f32(d1, s_hi, vgain);

    vst1q_u8(d0_ptr, vrev32q_u8(vreinterpretq_u8_f32(r0)));
    vst1q_u8(d1_ptr, vrev32q_u8(vreinterpretq_u8_f32(r1)));
  }
#endif
  for (; i < count; ++i) {
    const float s = LoadBeF32(src_be + static_cast<size_t>(i) * 4u);
    uint8_t* d = dst_be + static_cast<size_t>(i) * 8u;
    const float dl = LoadBeF32(d + 0u);
    const float dr = LoadBeF32(d + 4u);
    StoreBeF32(d + 0u, std::fmaf(s, gain_l, dl));
    StoreBeF32(d + 4u, std::fmaf(s, gain_r, dr));
  }
}

// Kernel for sub_83000350 (FMOD Stereo -> Interleaved Stereo gain-accumulate):
//   dst[2*i + 0] = fma(src[2*i + 0], gain_l, dst[2*i + 0])
//   dst[2*i + 1] = fma(src[2*i + 1], gain_r, dst[2*i + 1])
// Supports in-place aliasing (src_be == dst_be) as well as disjoint buffers.
inline void FmodMixStereoToStereoBe(const uint8_t* src_be,
                                    uint8_t* dst_be,
                                    uint32_t count,
                                    float gain_l,
                                    float gain_r) {
  uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
  const float g_arr[4] = {gain_l, gain_r, gain_l, gain_r};
  const float32x4_t vgain = vld1q_f32(g_arr);
  for (; i + 4u <= count; i += 4u) {
    const size_t off0 = static_cast<size_t>(i) * 8u;
    const size_t off1 = off0 + 16u;
    const float32x4_t s0 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(src_be + off0)));
    const float32x4_t d0 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(dst_be + off0)));
    const float32x4_t s1 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(src_be + off1)));
    const float32x4_t d1 = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(dst_be + off1)));
    const float32x4_t r0 = vfmaq_f32(d0, s0, vgain);
    const float32x4_t r1 = vfmaq_f32(d1, s1, vgain);
    vst1q_u8(dst_be + off0, vrev32q_u8(vreinterpretq_u8_f32(r0)));
    vst1q_u8(dst_be + off1, vrev32q_u8(vreinterpretq_u8_f32(r1)));
  }
  for (; i + 2u <= count; i += 2u) {
    const size_t off = static_cast<size_t>(i) * 8u;
    const float32x4_t s = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(src_be + off)));
    const float32x4_t d = vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(dst_be + off)));
    const float32x4_t r = vfmaq_f32(d, s, vgain);
    vst1q_u8(dst_be + off, vrev32q_u8(vreinterpretq_u8_f32(r)));
  }
#endif
  for (; i < count; ++i) {
    const size_t off = static_cast<size_t>(i) * 8u;
    const float sl = LoadBeF32(src_be + off + 0u);
    const float sr = LoadBeF32(src_be + off + 4u);
    const float dl = LoadBeF32(dst_be + off + 0u);
    const float dr = LoadBeF32(dst_be + off + 4u);
    StoreBeF32(dst_be + off + 0u, std::fmaf(sl, gain_l, dl));
    StoreBeF32(dst_be + off + 4u, std::fmaf(sr, gain_r, dr));
  }
}

// Kernel for sub_82FAC780 (FMOD half-float mix matrix identity check):
//   - Returns 37 if rows != cols.
//   - Returns 65 if u16[obj+144] != 0 or f32[obj+148] != 1.0f (incl. NaN).
//   - For each row r in [0..rows-1], col c in [0..cols-1]:
//     row_ptr = u32[obj + 40 + r*4], h = u16[row_ptr + c*2]
//     diagonal must be IEEE fp16 1.0 (0x3C00), off-diagonal must be 0x0000;
//     else returns 65.
//   - Returns 0 if identity.
inline int32_t FmodIsIdentityMatrixBe(const uint8_t* base, uint32_t obj_addr,
                                      int32_t rows, int32_t cols) {
  if (cols != rows) return 37;
  if (LoadBeU16(base + obj_addr + 144u) != 0u) return 65;
  const float scale = LoadBeF32(base + obj_addr + 148u);
  if (!(scale == 1.0f)) return 65;
  if (rows <= 0) return 0;
  for (int32_t r = 0; r < rows; ++r) {
    const uint32_t row_ptr = LoadBeU32(base + obj_addr + 40u + static_cast<uint32_t>(r) * 4u);
    const uint8_t* row_mem = base + row_ptr;
    for (int32_t c = 0; c < cols; ++c) {
      const uint16_t h16 = LoadBeU16(row_mem + static_cast<uint32_t>(c) * 2u);
      const uint16_t expect = (r == c) ? 0x3C00u : 0x0000u;
      if (h16 != expect) return 65;
    }
  }
  return 0;
}

}  // namespace fh1::switch_natives
