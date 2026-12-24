// SPDX-License-Identifier: BSD-3-Clause
// deko3d_command_processor.cpp -- High-throughput 60 FPS ShiftGlue Xenos
// CommandProcessor + GraphicsSystem backed by Nintendo Switch deko3d.

#include "deko3d_command_processor.h"

#include "fh1_boot_splash.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#if defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif
#endif

#include <switch.h>
#include <xxhash.h>

#include <rex/bit.h>
#include <rex/cvar.h>
#include <rex/graphics/null/graphics_system.h>
#include <rex/graphics/pipeline/shader/interpreter.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/graphics/registers.h>
#include <rex/graphics/xenos.h>
#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>

REXCVAR_DEFINE_BOOL(deko3d_fxaa, false, "GPU",
                    "Enable FXAA 3.11 edge anti-aliasing (FH1 built-in post FXAA + swap blit).");
REXCVAR_DEFINE_BOOL(deko3d_fsr, true, "GPU",
                    "Enable AMD MIT FidelityFX FSR 1.0 (EASU + RCAS) spatial upscaling when "
                    "active frontbuffer is sub-720p (auto-bypasses at native 1280x720).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_DOUBLE(deko3d_fsr_sharpness, 0.75, "GPU",
                      "AMD MIT FSR 1.0 RCAS sharpening strength [0.0..1.0] (0.0 = EASU only).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_direct_ubo, false, "GPU",
                    "Write deko3d UBOs directly into CpuUncached DRAM instead of inline "
                    "dkCmdBufPushConstants (default false: inline Maxwell 0x8e4 pre-warms "
                    "C$/L2 on Tegra X1 and prevents stale-IMC white flashes).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_tiled_cache, false, "GPU",
                    "Enable Tegra X1 Maxwell hardware Tiled Caching (128x64 tiles in 512 KiB L2) "
                    "on >=640x360 color/depth render passes (default false: shadow/post flushes hurt net FPS).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_skip_dead_bloom, true, "GPU",
                    "Skip the 13 dead post-exposure bloom pyramid passes when disable_bloom=true "
                    "(clears bloom targets to black once, zero GPU cost thereafter).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_skip_dead_velocity, true, "GPU",
                    "Skip FH1's 2 dead 640x360 motion-blur velocity passes (0xE68FE55ECD482EC5 "
                    "& 0xECE830AC0333767F -> 0x1CA95000) when disable_motion_blur=true.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_offscreen_present, false, "GPU",
                    "Emulator QA: run full production deko3d 3D+SwapBlit pipeline into an "
                    "offscreen 1280x720 target without SurfaceFlinger Present (default false).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(deko3d_dump_frame_ppm, false, "GPU",
                    "Emulator QA: dump 1280x720 offscreen_present_ frames to "
                    "sdmc:/switch/fh1/logs/frame_<N>.ppm for visual verification (default false).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace fh1::deko3d {

namespace {

using namespace rex::graphics;

// Drain Cortex-A57 Write-Combining store buffers (CpuUncached upload/vtx/ib/desc/cmd
// memblocks) to PoC before handing GPFIFO entries to Maxwell on physical Tegra X1.
inline void DrainCpuWriteCombining() {
#if defined(__aarch64__) || defined(_M_ARM64)
  __asm__ volatile("dsb st" ::: "memory");
#endif
}

inline float FastExp2Int(int32_t exp) {
  if (exp < -126) return 0.0f;
  if (exp > 127) exp = 127;
  const uint32_t bits = static_cast<uint32_t>(exp + 127) << 23;
  float out = 1.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

class Deko3dShaderTranslation final : public rex::graphics::Shader::Translation {
 public:
  Deko3dShaderTranslation(rex::graphics::Shader& shader, uint64_t modification)
      : Translation(shader, modification) {}
  ~Deko3dShaderTranslation() override = default;
};

inline uint32_t AlignUpU32(uint32_t v, uint32_t a) {
  return (v + a - 1u) & ~(a - 1u);
}

inline uint64_t MakeStageHashKey(uint8_t stage, uint64_t hash) {
  return hash ^ (static_cast<uint64_t>(stage & 1u) << 63);
}

inline void SetBitRangeU32(uint32_t& mask, uint32_t lo, uint32_t hi) {
  if (lo > hi || lo >= 32u) return;
  if (hi >= 31u) hi = 31u;
  const uint32_t cnt = hi - lo + 1u;
  mask |= (cnt >= 32u) ? 0xFFFFFFFFu : (((1u << cnt) - 1u) << lo);
}

inline void SetBitRangeU64x4(std::array<uint64_t, 4>& words, uint32_t lo, uint32_t hi) {
  if (lo > hi || lo >= 256u) return;
  if (hi > 255u) hi = 255u;
  const uint32_t w0 = lo >> 6;
  const uint32_t w1 = hi >> 6;
  for (uint32_t w = w0; w <= w1; ++w) {
    const uint32_t b0 = (w == w0) ? (lo & 63u) : 0u;
    const uint32_t b1 = (w == w1) ? (hi & 63u) : 63u;
    const uint32_t cnt = b1 - b0 + 1u;
    words[w] |= (cnt >= 64u) ? ~0ULL : (((1ULL << cnt) - 1ULL) << b0);
  }
}

inline void SetBitRangeU32x3(uint32_t words[3], uint32_t lo, uint32_t hi) {
  if (lo > hi || lo >= 96u) return;
  if (hi > 95u) hi = 95u;
  const uint32_t w0 = lo >> 5;
  const uint32_t w1 = hi >> 5;
  for (uint32_t w = w0; w <= w1; ++w) {
    const uint32_t b0 = (w == w0) ? (lo & 31u) : 0u;
    const uint32_t b1 = (w == w1) ? (hi & 31u) : 31u;
    SetBitRangeU32(words[w], b0, b1);
  }
}

inline uint32_t HashU64ToSlot(uint64_t key, uint32_t mask) {
  const uint64_t h = key * 0x9E3779B97F4A7C15ULL;
  return static_cast<uint32_t>((h ^ (h >> 33)) & mask);
}

// 4-way unrolled ARM64 hardware CRC32C 64-bit hash with prefetch (~5x faster
// than XXH3_64bits on Cortex-A57, zero stack copy).
inline uint64_t FastCrc32cBlock64(const uint8_t* data, uint32_t size, uint64_t seed = 0) {
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
  uint32_t c0 = static_cast<uint32_t>(seed) ^ size;
  uint32_t c1 = static_cast<uint32_t>(seed >> 32) ^ 0x9E3779B9u;
  uint32_t c2 = c0 ^ 0x85EBCA6Bu;
  uint32_t c3 = c1 ^ 0xC2B2AE35u;
  uint32_t off = 0;
  // 64-byte (full cacheline) unrolled 4-way CRC32C with branchless prefetch lookahead.
  const uint32_t pf_limit = (size > 320u) ? (size - 256u) : 0u;
  for (; off + 64u <= pf_limit; off += 64u) {
    __builtin_prefetch(data + off + 256u, 0, 0);
    uint64_t w0, w1, w2, w3, w4, w5, w6, w7;
    std::memcpy(&w0, data + off + 0u, 8);
    std::memcpy(&w1, data + off + 8u, 8);
    std::memcpy(&w2, data + off + 16u, 8);
    std::memcpy(&w3, data + off + 24u, 8);
    std::memcpy(&w4, data + off + 32u, 8);
    std::memcpy(&w5, data + off + 40u, 8);
    std::memcpy(&w6, data + off + 48u, 8);
    std::memcpy(&w7, data + off + 56u, 8);
    c0 = __crc32cd(c0, w0);
    c1 = __crc32cd(c1, w1);
    c2 = __crc32cd(c2, w2);
    c3 = __crc32cd(c3, w3);
    c0 = __crc32cd(c0, w4);
    c1 = __crc32cd(c1, w5);
    c2 = __crc32cd(c2, w6);
    c3 = __crc32cd(c3, w7);
  }
  for (; off + 32u <= size; off += 32u) {
    uint64_t w0, w1, w2, w3;
    std::memcpy(&w0, data + off + 0u, 8);
    std::memcpy(&w1, data + off + 8u, 8);
    std::memcpy(&w2, data + off + 16u, 8);
    std::memcpy(&w3, data + off + 24u, 8);
    c0 = __crc32cd(c0, w0);
    c1 = __crc32cd(c1, w1);
    c2 = __crc32cd(c2, w2);
    c3 = __crc32cd(c3, w3);
  }
  for (; off + 8u <= size; off += 8u) {
    uint64_t w;
    std::memcpy(&w, data + off, 8);
    c0 = __crc32cd(c0, w);
  }
  for (; off + 4u <= size; off += 4u) {
    uint32_t w;
    std::memcpy(&w, data + off, 4);
    c1 = __crc32cw(c1, w);
  }
  for (; off < size; ++off) {
    c2 = __crc32cb(c2, data[off]);
  }
  // Combine 4 CRC32C lanes non-linearly (plain XOR would cancel identical words
  // across lanes due to GF(2) linearity on constant-filled buffers).
  uint64_t h0 = (static_cast<uint64_t>(c0) << 32) | static_cast<uint64_t>(c1);
  uint64_t h1 = (static_cast<uint64_t>(c2) << 32) | static_cast<uint64_t>(c3);
  h0 *= 0x9E3779B97F4A7C15ULL;
  h1 = (h1 ^ (h1 >> 31)) * 0xBF58476D1CE4E5B9ULL;
  uint64_t h = h0 + h1;
  h ^= h >> 33;
  h *= 0xFF51AFD7ED558CCDULL;
  return h ^ (h >> 33);
#else
  return XXH3_64bits_withSeed(data, size, seed);
#endif
}

// Pass 34: Hybrid ARM64 hardware CRC32C content hash:
// - For <= 256 KiB (covers 100% of FH1's dynamic VBs: 48 KiB Scaleform/minimap UI
//   rings 0x0A805000/0x0A815000, 32 KiB car dynamic VB 0x14088000, 252 KiB particle
//   VB 0x143E2A00, and all dynamic IBs): 100% byte-exact full-buffer CRC32C.
// - For > 256 KiB (multi-MB static track/terrain/car meshes): hash head 256 B, tail
//   256 B, and one 64 B cacheline in EVERY 4 KiB page (64x faster on 2-8 MiB VBs
//   while still covering every single memory page).
inline uint64_t FastBufferFingerprint(const uint8_t* data, uint32_t size) {
  if (!data || size == 0) return 0;
  if (size <= 262144u) {
    return FastCrc32cBlock64(data, size, size);
  }
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
  uint32_t c0 = size ^ 0x9E3779B9u;
  uint32_t c1 = (size >> 3) ^ 0x85EBCA6Bu;
  uint32_t c2 = c0 ^ 0xC2B2AE35u;
  uint32_t c3 = c1 ^ 0x27D4EB2Fu;
  auto mix64 = [&](const uint8_t* p) {
    uint64_t w0, w1, w2, w3, w4, w5, w6, w7;
    std::memcpy(&w0, p + 0u, 8);
    std::memcpy(&w1, p + 8u, 8);
    std::memcpy(&w2, p + 16u, 8);
    std::memcpy(&w3, p + 24u, 8);
    std::memcpy(&w4, p + 32u, 8);
    std::memcpy(&w5, p + 40u, 8);
    std::memcpy(&w6, p + 48u, 8);
    std::memcpy(&w7, p + 56u, 8);
    c0 = __crc32cd(c0, w0);
    c1 = __crc32cd(c1, w1);
    c2 = __crc32cd(c2, w2);
    c3 = __crc32cd(c3, w3);
    c0 = __crc32cd(c0, w4);
    c1 = __crc32cd(c1, w5);
    c2 = __crc32cd(c2, w6);
    c3 = __crc32cd(c3, w7);
  };
  // Head 256 B + tail 256 B
  for (uint32_t o = 0; o < 256u; o += 64u) mix64(data + o);
  for (uint32_t o = size - 256u; o < size; o += 64u) mix64(data + o);
  // One 64 B cacheline per 4 KiB page across the interior
  for (uint32_t off = 4096u; off + 64u < size - 256u; off += 4096u) {
    mix64(data + off);
  }
  uint64_t h0 = (static_cast<uint64_t>(c0) << 32) | static_cast<uint64_t>(c1);
  uint64_t h1 = (static_cast<uint64_t>(c2) << 32) | static_cast<uint64_t>(c3);
  h0 *= 0x9E3779B97F4A7C15ULL;
  h1 = (h1 ^ (h1 >> 31)) * 0xBF58476D1CE4E5B9ULL;
  uint64_t h = h0 + h1;
  h ^= h >> 33;
  h *= 0xFF51AFD7ED558CCDULL;
  return h ^ (h >> 33);
#else
  return FastCrc32cBlock64(data, size, size);
#endif
}

// Branchless ARM64 NEON dword array equality check with prefetch lookahead
// (used by HashShaderMicrocode's reload fast cache to verify unmodified ucode
// before skipping XXH3_64bits).
inline bool DwordsEqualFast(const uint32_t* __restrict a, const uint32_t* __restrict b,
                            uint32_t dword_count) {
  uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
  uint32x4_t acc = vdupq_n_u32(0);
  for (; i + 16u <= dword_count; i += 16u) {
    if (i + 32u < dword_count) {
      __builtin_prefetch(a + i + 32u, 0, 0);
      __builtin_prefetch(b + i + 32u, 0, 0);
    }
    uint32x4_t d0 = veorq_u32(vld1q_u32(a + i + 0u), vld1q_u32(b + i + 0u));
    uint32x4_t d1 = veorq_u32(vld1q_u32(a + i + 4u), vld1q_u32(b + i + 4u));
    uint32x4_t d2 = veorq_u32(vld1q_u32(a + i + 8u), vld1q_u32(b + i + 8u));
    uint32x4_t d3 = veorq_u32(vld1q_u32(a + i + 12u), vld1q_u32(b + i + 12u));
    acc = vorrq_u32(acc, vorrq_u32(vorrq_u32(d0, d1), vorrq_u32(d2, d3)));
    if (vmaxvq_u32(acc) != 0u) return false;
  }
  for (; i + 4u <= dword_count; i += 4u) {
    uint32x4_t d = veorq_u32(vld1q_u32(a + i), vld1q_u32(b + i));
    acc = vorrq_u32(acc, d);
  }
  if (vmaxvq_u32(acc) != 0u) return false;
#endif
  uint32_t tail = 0;
  for (; i < dword_count; ++i) {
    tail |= (a[i] ^ b[i]);
  }
  return tail == 0u;
}

// ARM64 NEON-vectorized 16-bit index buffer copy + endian swap.
void CopySwapIndices16(uint16_t* __restrict dst, const uint16_t* __restrict src,
                       uint32_t count, xenos::Endian endian) {
  if (endian == xenos::Endian::kNone) {
    std::memcpy(dst, src, count * sizeof(uint16_t));
    return;
  }
  if (endian == xenos::Endian::k8in16) {
    uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
    const auto* s8 = reinterpret_cast<const uint8_t*>(src);
    auto* d8 = reinterpret_cast<uint8_t*>(dst);
    for (; i + 8 <= count; i += 8) {
      uint8x16_t v = vld1q_u8(s8 + i * 2u);
      vst1q_u8(d8 + i * 2u, vrev16q_u8(v));
    }
#endif
    for (; i < count; ++i) {
      dst[i] = __builtin_bswap16(src[i]);
    }
    return;
  }
  for (uint32_t i = 0; i < count; ++i) {
    dst[i] = xenos::GpuSwap(src[i], endian);
  }
}

// ARM64 NEON-vectorized 32-bit index buffer copy + endian swap.
void CopySwapIndices32(uint32_t* __restrict dst, const uint32_t* __restrict src,
                       uint32_t count, xenos::Endian endian) {
  if (endian == xenos::Endian::kNone) {
    std::memcpy(dst, src, count * sizeof(uint32_t));
    return;
  }
  if (endian == xenos::Endian::k8in32) {
    uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
    const auto* s8 = reinterpret_cast<const uint8_t*>(src);
    auto* d8 = reinterpret_cast<uint8_t*>(dst);
    for (; i + 4 <= count; i += 4) {
      uint8x16_t v = vld1q_u8(s8 + i * 4u);
      vst1q_u8(d8 + i * 4u, vrev32q_u8(v));
    }
#endif
    for (; i < count; ++i) {
      dst[i] = __builtin_bswap32(src[i]);
    }
    return;
  }
  if (endian == xenos::Endian::k8in16) {
    uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
    const auto* s8 = reinterpret_cast<const uint8_t*>(src);
    auto* d8 = reinterpret_cast<uint8_t*>(dst);
    for (; i + 4 <= count; i += 4) {
      uint8x16_t v = vld1q_u8(s8 + i * 4u);
      vst1q_u8(d8 + i * 4u, vrev16q_u8(v));
    }
#endif
    for (; i < count; ++i) {
      dst[i] = xenos::GpuSwap(src[i], endian);
    }
    return;
  }
  if (endian == xenos::Endian::k16in32) {
    uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
    const auto* s16 = reinterpret_cast<const uint16_t*>(src);
    auto* d16 = reinterpret_cast<uint16_t*>(dst);
    for (; i + 4 <= count; i += 4) {
      uint16x8_t v = vld1q_u16(s16 + i * 2u);
      vst1q_u16(d16 + i * 2u, vrev32q_u16(v));
    }
#endif
    for (; i < count; ++i) {
      dst[i] = xenos::GpuSwap(src[i], endian);
    }
    return;
  }
  for (uint32_t i = 0; i < count; ++i) {
    dst[i] = xenos::GpuSwap(src[i], endian);
  }
}

DkCompareOp MapCompareOp(xenos::CompareFunction fn) {
  switch (fn) {
    case xenos::CompareFunction::kNever:        return DkCompareOp_Never;
    case xenos::CompareFunction::kLess:         return DkCompareOp_Less;
    case xenos::CompareFunction::kEqual:        return DkCompareOp_Equal;
    case xenos::CompareFunction::kLessEqual:    return DkCompareOp_Lequal;
    case xenos::CompareFunction::kGreater:      return DkCompareOp_Greater;
    case xenos::CompareFunction::kNotEqual:     return DkCompareOp_NotEqual;
    case xenos::CompareFunction::kGreaterEqual: return DkCompareOp_Gequal;
    case xenos::CompareFunction::kAlways:       return DkCompareOp_Always;
  }
  return DkCompareOp_Always;
}

DkStencilOp MapStencilOp(xenos::StencilOp op) {
  switch (op) {
    case xenos::StencilOp::kKeep:           return DkStencilOp_Keep;
    case xenos::StencilOp::kZero:           return DkStencilOp_Zero;
    case xenos::StencilOp::kReplace:        return DkStencilOp_Replace;
    case xenos::StencilOp::kIncrementClamp: return DkStencilOp_Incr;
    case xenos::StencilOp::kDecrementClamp: return DkStencilOp_Decr;
    case xenos::StencilOp::kInvert:         return DkStencilOp_Invert;
    case xenos::StencilOp::kIncrementWrap:  return DkStencilOp_IncrWrap;
    case xenos::StencilOp::kDecrementWrap:  return DkStencilOp_DecrWrap;
  }
  return DkStencilOp_Keep;
}

DkBlendOp MapBlendOp(xenos::BlendOp op) {
  switch (op) {
    case xenos::BlendOp::kAdd:         return DkBlendOp_Add;
    case xenos::BlendOp::kSubtract:    return DkBlendOp_Sub;
    case xenos::BlendOp::kRevSubtract: return DkBlendOp_RevSub;
    case xenos::BlendOp::kMin:         return DkBlendOp_Min;
    case xenos::BlendOp::kMax:         return DkBlendOp_Max;
  }
  return DkBlendOp_Add;
}

DkBlendFactor MapBlendFactor(xenos::BlendFactor f) {
  switch (f) {
    case xenos::BlendFactor::kZero:                  return DkBlendFactor_Zero;
    case xenos::BlendFactor::kOne:                   return DkBlendFactor_One;
    case xenos::BlendFactor::kSrcColor:              return DkBlendFactor_SrcColor;
    case xenos::BlendFactor::kOneMinusSrcColor:      return DkBlendFactor_InvSrcColor;
    case xenos::BlendFactor::kSrcAlpha:              return DkBlendFactor_SrcAlpha;
    case xenos::BlendFactor::kOneMinusSrcAlpha:      return DkBlendFactor_InvSrcAlpha;
    case xenos::BlendFactor::kDstColor:              return DkBlendFactor_DstColor;
    case xenos::BlendFactor::kOneMinusDstColor:      return DkBlendFactor_InvDstColor;
    case xenos::BlendFactor::kDstAlpha:              return DkBlendFactor_DstAlpha;
    case xenos::BlendFactor::kOneMinusDstAlpha:      return DkBlendFactor_InvDstAlpha;
    case xenos::BlendFactor::kConstantColor:         return DkBlendFactor_ConstColor;
    case xenos::BlendFactor::kOneMinusConstantColor: return DkBlendFactor_InvConstColor;
    case xenos::BlendFactor::kConstantAlpha:         return DkBlendFactor_ConstAlpha;
    case xenos::BlendFactor::kOneMinusConstantAlpha: return DkBlendFactor_InvConstAlpha;
    case xenos::BlendFactor::kSrcAlphaSaturate:      return DkBlendFactor_SrcAlphaSaturate;
  }
  return DkBlendFactor_Zero;
}

// Pass 28: Provably full-screen opaque FH1 post-process pixel shaders
// (confirmed via ordered frame census in rendering.toml:532-558 & real-Switch
// logs). Used exclusively to elide redundant ClearColorFloat -> DiscardColor
// when a single opaque kRectangleList quad covers 100% of pending_clear_scissor.
inline bool IsProvablyFullscreenPostPs(uint64_t hash) {
  switch (hash) {
    case 0x64AEAE9314A0118BULL:  // 1280x720 FXAA Console scene rewrite
    case 0x614588022744BF6BULL:  // 1280x720 final composite / tonemap / LUT
    case 0xFCC1E477D4363AF8ULL:  // 1280x720 final composite variant
    case 0xE17BECBE8BE65806ULL:  // 320x192 & 64x32 HDR scene reduction
    case 0xAE59F518D522BDD1ULL:  // 32x32 luminance reduction
    case 0xED74D20BC7DFB0F7ULL:  // 32x32 auto-exposure temporal history
    case 0x4D3934F366930540ULL:  // 320x192 glare/bloom history
    case 0xE68FE55ECD482EC5ULL:  // 640x360 DOF/mask producer
    case 0xECE830AC0333767FULL:  // 640x360 DOF/mask filter
      return true;
    default:
      return false;
  }
}

struct alignas(16) SwapBlitParams {
  float params[4];          // x = gamma_lut_enable, y = flip_y, z = uv_scale_x, w = uv_scale_y
  float fxaa_params[4];     // x = fxaa_enable, y = inv_w, z = inv_h, w = swap_rb
};
static_assert(sizeof(SwapBlitParams) == 32u);

std::atomic<uint32_t> g_deko3d_debug_errors{0};
std::atomic<uint32_t> g_ssbo_pipenop_patched{0};
std::atomic<uint32_t> g_blend_states_patched{0};

// Emit Maxwell 3D CmdInline(subch=0, method=0x780 + i*8, val=1) for RT 0..7
// (SET_BLEND_PER_TARGET_SEPARATE_ALPHA[i] = 1). Verified via libdeko3d.a
// disassembly: setup3DEngine() enables 0x4B9 (SET_BLEND_SEPARATE_FOR_DRAW_BUFFERS)
// but NEVER writes 0x780..0x7B8, causing Maxwell to ignore alpha blend ops/factors!
bool EmitSeparateAlphaBlendEnable(DkCmdBuf obj) {
  if (!obj) return false;
  auto* raw = reinterpret_cast<uint8_t*>(obj);
  uint32_t*& cmd_pos = *reinterpret_cast<uint32_t**>(raw + 112);
  uint32_t* const cmd_end = *reinterpret_cast<uint32_t* const*>(raw + 120);
  if (!cmd_pos || !cmd_end || cmd_end < cmd_pos + 8) return false;
  for (uint32_t i = 0; i < 8u; ++i) {
    cmd_pos[i] = 0x80010780u + (i << 3);
  }
  cmd_pos += 8;
  return true;
}

extern "C" void fh1_switch_boot_log_line(const char* line);

void AppendBootLogLine(const char* line) {
  if (!line) return;
  char buf[320];
  std::snprintf(buf, sizeof(buf), "[fh1-switch] %s", line);
  fh1_switch_boot_log_line(buf);
}

void Deko3dDebugCallback(void* /*userData*/, const char* context, DkResult result,
                         const char* message) {
  g_deko3d_debug_errors.fetch_add(1, std::memory_order_relaxed);
  REXGPU_ERROR("deko3d debug [{}] rc={}: {}", context ? context : "?",
               static_cast<int>(result), message ? message : "");
  std::FILE* f = std::fopen("sdmc:/switch/fh1/logs/fh1_deko3d_debug.log", "a");
  if (!f) {
    f = std::fopen("sdmc:/fh1_deko3d_debug.log", "a");
  }
  if (f) {
    std::fprintf(f, "[deko3d] ctx=%s rc=%d msg=%s\n",
                 context ? context : "?", static_cast<int>(result),
                 message ? message : "");
    std::fclose(f);
  }
  char bmsg[256];
  std::snprintf(bmsg, sizeof(bmsg), "gpu.deko3d_debug ctx=%s rc=%d msg=%s",
                context ? context : "?", static_cast<int>(result),
                message ? message : "");
  AppendBootLogLine(bmsg);
}

bool QueryVsyncCvar() {
  const std::string v = rex::cvar::GetFlagByName("vsync");
  if (!v.empty()) {
    return !(v == "false" || v == "0");
  }
  return true;
}

bool QueryDisableBloomCvar() {
  const std::string v = rex::cvar::GetFlagByName("disable_bloom");
  return (v == "true" || v == "1");
}

bool QueryDisableMotionBlurCvar() {
  const std::string v = rex::cvar::GetFlagByName("disable_motion_blur");
  return (v == "true" || v == "1");
}

}  // namespace

// Zero-initialize NvNotification before nvGpuChannelGetErrorNotification so
// libdeko3d's Queue::checkError() never reads uninitialized stack garbage when
// running under emulators that stub GetErrorNotification (or on error returns).
extern "C" Result __real_nvGpuChannelGetErrorNotification(NvGpuChannel* c,
                                                          NvNotification* notif);
extern "C" Result __wrap_nvGpuChannelGetErrorNotification(NvGpuChannel* c,
                                                          NvNotification* notif) {
  if (notif) {
    *notif = NvNotification{};
  }
  return __real_nvGpuChannelGetErrorNotification(c, notif);
}

// libdeko3d 0.5.0 emits CmdInline(3D, PipeNop{}, 0) between SelectDriverConstbuf
// and LoadConstbufData in dkCmdBufBindTextures, dkCmdBufBindImages, and
// dkCmdBufPushConstants, but omits it in dkCmdBufBindStorageBuffers! On real
// Tegra X1 Maxwell hardware, omitting PipeNop after the MME SelectDriverConstbuf
// macro can drop or misdirect the LoadConstbufData write to GraphicsDriverCbuf.
// Inject the exact 0x8000068B PipeNop word immediately after SelectDriverConstbuf
// (m_cmdPos @ +112, m_cmdEnd @ +120 verified via libdeko3d.a disassembly).
extern "C" void __real_dkCmdBufBindStorageBuffers(DkCmdBuf obj, DkStage stage,
                                                  uint32_t firstId,
                                                  DkBufExtents const buffers[],
                                                  uint32_t numBuffers);
extern "C" void __wrap_dkCmdBufBindStorageBuffers(DkCmdBuf obj, DkStage stage,
                                                  uint32_t firstId,
                                                  DkBufExtents const buffers[],
                                                  uint32_t numBuffers) {
  __real_dkCmdBufBindStorageBuffers(obj, stage, firstId, buffers, numBuffers);
  if (!obj || stage >= DkStage_Compute || numBuffers == 0) return;
  auto* raw = reinterpret_cast<uint8_t*>(obj);
  uint32_t*& cmd_pos = *reinterpret_cast<uint32_t**>(raw + 112);
  uint32_t* const cmd_end = *reinterpret_cast<uint32_t* const*>(raw + 120);
  const uint32_t nwords = 2u + numBuffers * 4u;
  if (!cmd_pos || !cmd_end || cmd_pos >= cmd_end) return;
  uint32_t* base = cmd_pos - nwords;
  if ((base[0] & 0xFFFFu) == 0x0E06u && (base[1] & 0xFFFFu) == 0x08E4u) {
    std::memmove(base + 2, base + 1,
                 static_cast<size_t>(nwords - 1u) * sizeof(uint32_t));
    base[1] = 0x8000068Bu;  // CmdInline(3D, PipeNop{}, 0)
    cmd_pos += 1;
    g_ssbo_pipenop_patched.fetch_add(1, std::memory_order_relaxed);
  }
}

// libdeko3d 0.5.0 Bug A (verified via libdeko3d.a <dkCmdBufBindBlendStates>+0xc0):
// `stp w1, w6, [x4, #20]` writes `dstColorBlendFactor` (w6) into method
// `0x786 + i*8` (SET_BLEND_PER_TARGET_FUNC_DST_ALPHA) instead of
// `dstAlphaBlendFactor`! Patch word [+6] of each emitted 7-dword 0x20060781+i*8
// command block using libdeko3d's exact blend-factor encoding.
extern "C" void __real_dkCmdBufBindBlendStates(DkCmdBuf obj, uint32_t firstId,
                                               DkBlendState const states[],
                                               uint32_t numStates);
extern "C" void __wrap_dkCmdBufBindBlendStates(DkCmdBuf obj, uint32_t firstId,
                                               DkBlendState const states[],
                                               uint32_t numStates) {
  __real_dkCmdBufBindBlendStates(obj, firstId, states, numStates);
  if (!obj || !states || numStates == 0) return;
  auto* raw = reinterpret_cast<uint8_t*>(obj);
  uint32_t* const cmd_pos = *reinterpret_cast<uint32_t* const*>(raw + 112);
  const uint32_t nwords = numStates * 7u;
  if (!cmd_pos) return;
  uint32_t* base = cmd_pos - nwords;
  for (uint32_t i = 0; i < numStates; ++i) {
    const uint32_t expected_hdr = 0x20060000u | ((0x781u + ((firstId + i) << 3)) & 0x1FFFu);
    if (base[i * 7u + 0u] != expected_hdr) continue;
    const uint32_t dst_a = static_cast<uint32_t>(states[i].dstAlphaBlendFactor) & 0x3Fu;
    const uint32_t hw_dst_a = (dst_a > 0x1Fu) ? ((dst_a & 0x1Fu) | 0xC000u) : dst_a;
    base[i * 7u + 6u] = hw_dst_a;
    g_blend_states_patched.fetch_add(1, std::memory_order_relaxed);
  }
}

Deko3dShader::Deko3dShader(rex::graphics::xenos::ShaderType shader_type,
                           uint64_t ucode_data_hash,
                           const uint32_t* ucode_dwords,
                           size_t ucode_dword_count,
                           const LoadedDkShader* dk_shader)
    : Shader(shader_type, ucode_data_hash, ucode_dwords, ucode_dword_count),
      dk_shader_(dk_shader) {}

rex::graphics::Shader::Translation* Deko3dShader::CreateTranslationInstance(
    uint64_t modification) {
  return new Deko3dShaderTranslation(*this, modification);
}

// ============================================================================
// Deko3dCommandProcessor
// ============================================================================

Deko3dCommandProcessor::Deko3dCommandProcessor(Deko3dGraphicsSystem* graphics_system,
                                               rex::system::KernelState* kernel_state,
                                               bool headless)
    : CommandProcessor(graphics_system, kernel_state),
      deko_gs_(graphics_system),
      headless_(headless) {
  // Single-pass FH1 predicated untiling: Tile 0 selects all bins and renders
  // the full screen height once; Tiles 1 & 2 skip duplicate 3D draws and only
  // resolve their horizontal bands into the full-height resolved target!
  untile_tiling_ = true;
  untile_select_all_ = true;
}

Deko3dCommandProcessor::~Deko3dCommandProcessor() {
  ShutdownContext();
}

bool Deko3dCommandProcessor::InitializeStandaloneForTest() {
  return SetupContext();
}

void Deko3dCommandProcessor::ShutdownStandaloneForTest() {
  ShutdownContext();
}

void Deko3dCommandProcessor::BumpDirtyEpochsForRange(uint32_t start_index,
                                                     uint32_t num_registers) {
  if (num_registers == 0) return;
  const uint32_t end_index = start_index + num_registers - 1u;
  if (end_index < XE_GPU_REG_SHADER_CONSTANT_000_X) return;
  if (start_index <= XE_GPU_REG_SHADER_CONSTANT_255_W &&
      end_index >= XE_GPU_REG_SHADER_CONSTANT_000_X) {
    ++vs_float_epoch_;
    const uint32_t lo =
        (start_index > XE_GPU_REG_SHADER_CONSTANT_000_X)
            ? ((start_index - XE_GPU_REG_SHADER_CONSTANT_000_X) >> 2)
            : 0u;
    const uint32_t hi =
        (end_index < XE_GPU_REG_SHADER_CONSTANT_255_W)
            ? ((end_index - XE_GPU_REG_SHADER_CONSTANT_000_X) >> 2)
            : 255u;
    SetBitRangeU64x4(pipe_cache_.vs_float_dirty_bits, lo, hi);
  }
  if (start_index <= XE_GPU_REG_SHADER_CONSTANT_511_W &&
      end_index >= XE_GPU_REG_SHADER_CONSTANT_256_X) {
    ++ps_float_epoch_;
    const uint32_t lo =
        (start_index > XE_GPU_REG_SHADER_CONSTANT_256_X)
            ? ((start_index - XE_GPU_REG_SHADER_CONSTANT_256_X) >> 2)
            : 0u;
    const uint32_t hi =
        (end_index < XE_GPU_REG_SHADER_CONSTANT_511_W)
            ? ((end_index - XE_GPU_REG_SHADER_CONSTANT_256_X) >> 2)
            : 255u;
    SetBitRangeU64x4(pipe_cache_.ps_float_dirty_bits, lo, hi);
  }
  if (start_index <= XE_GPU_REG_SHADER_CONSTANT_FETCH_31_5 &&
      end_index >= XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0) {
    ++fetch_epoch_;
    const uint32_t dw_lo =
        (start_index > XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0)
            ? (start_index - XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0)
            : 0u;
    const uint32_t dw_hi =
        (end_index < XE_GPU_REG_SHADER_CONSTANT_FETCH_31_5)
            ? (end_index - XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0)
            : 191u;
    SetBitRangeU32x3(pipe_cache_.vs_fetch_dirty_vf, dw_lo >> 1, dw_hi >> 1);
    const uint32_t tf_lo = dw_lo / 6u;
    const uint32_t tf_hi = dw_hi / 6u;
    uint32_t tf_bits = 0u;
    SetBitRangeU32(tf_bits, tf_lo, tf_hi);
    pipe_cache_.vs_fetch_dirty_tf |= tf_bits;
    pipe_cache_.ps_fetch_dirty_tf |= tf_bits;
    pipe_cache_.vs_tex_bind_dirty_tf |= tf_bits;
    pipe_cache_.ps_tex_bind_dirty_tf |= tf_bits;
    pipe_cache_.sys_sign_dirty_tf |= tf_bits;
    pipe_cache_.ps_uns_dirty_tf |= tf_bits;
  }
  if (start_index <= XE_GPU_REG_SHADER_CONSTANT_LOOP_31 &&
      end_index >= XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031) {
    ++bool_loop_epoch_;
  }
}

void Deko3dCommandProcessor::WriteRegister(uint32_t index, uint32_t value) {
  // Fast path: shader constant registers (0x4000..0x4927) have zero side effects.
  // Eliding unchanged writes directly avoids CommandProcessor::WriteRegister +
  // BumpDirtyEpochsForRange and cuts ~1,000 redundant UBO uploads/frame when
  // gpu_record_thread=false!
  if (index >= XE_GPU_REG_SHADER_CONSTANT_000_X &&
      index <= XE_GPU_REG_SHADER_CONSTANT_LOOP_31) {
    if (register_file_->values[index] == value) return;
    register_file_->values[index] = value;
    BumpDirtyEpochsForRange(index, 1u);
    return;
  }
  if (index >= XE_GPU_REG_DC_LUT_RW_MODE &&
      index <= XE_GPU_REG_DC_LUT_WRITE_EN_MASK) {
    // Pass 27/32: Serialize ALL guest PPC gamma-ramp register writes (including
    // DC_LUT_RW_MODE, DC_LUT_RW_INDEX component reset, WRITE_EN_MASK, SEQ_COLOR,
    // PWL_DATA, and 30_COLOR) against IssueSwap() LUT rebuilds on the recorder
    // thread (recursive_mutex safely handles base CommandProcessor writebacks).
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    CommandProcessor::WriteRegister(index, value);
    return;
  }
  CommandProcessor::WriteRegister(index, value);
  BumpDirtyEpochsForRange(index, 1u);
}

void Deko3dCommandProcessor::WriteRegistersFromMem(uint32_t start_index, uint32_t* base,
                                                   uint32_t num_registers) {
  if (num_registers == 0) return;
  const uint32_t end_excl = start_index + num_registers;
  // Fast path 1 (95% of all bulk PM4 SET_CONSTANT packets): 4-dword aligned
  // VS (0x4000..0x43FF) or PS (0x4400..0x47FF) float vectors. Compare 16 bytes
  // (2x u64) per vec4 with zero branches per dword and zero division!
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_000_X &&
      end_excl <= XE_GPU_REG_SHADER_CONSTANT_511_W + 1u &&
      ((start_index | num_registers) & 3u) == 0u) {
    uint32_t* dst = &register_file_->values[start_index];
    const uint32_t num_vecs = num_registers >> 2;
    const uint32_t first_vec_abs = (start_index - XE_GPU_REG_SHADER_CONSTANT_000_X) >> 2;
    if (first_vec_abs + num_vecs <= 256u) {
      // Pure VS float constant range.
      bool changed = false;
      for (uint32_t vi = 0; vi < num_vecs; ++vi) {
        const uint32_t off = vi << 2;
        if ((vi & 3u) == 0u && vi + 4u < num_vecs) {
          __builtin_prefetch(base + off + 16u, 0, 0);
        }
        const uint32_t s0 = __builtin_bswap32(base[off + 0]);
        const uint32_t s1 = __builtin_bswap32(base[off + 1]);
        const uint32_t s2 = __builtin_bswap32(base[off + 2]);
        const uint32_t s3 = __builtin_bswap32(base[off + 3]);
        if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1) |
             (dst[off + 2] ^ s2) | (dst[off + 3] ^ s3)) != 0u) {
          dst[off + 0] = s0; dst[off + 1] = s1;
          dst[off + 2] = s2; dst[off + 3] = s3;
          const uint32_t v = first_vec_abs + vi;
          pipe_cache_.vs_float_dirty_bits[v >> 6] |= (1ULL << (v & 63u));
          changed = true;
        }
      }
      if (changed) ++vs_float_epoch_;
      return;
    }
    if (first_vec_abs >= 256u) {
      // Pure PS float constant range.
      const uint32_t ps_first = first_vec_abs - 256u;
      bool changed = false;
      for (uint32_t vi = 0; vi < num_vecs; ++vi) {
        const uint32_t off = vi << 2;
        if ((vi & 3u) == 0u && vi + 4u < num_vecs) {
          __builtin_prefetch(base + off + 16u, 0, 0);
        }
        const uint32_t s0 = __builtin_bswap32(base[off + 0]);
        const uint32_t s1 = __builtin_bswap32(base[off + 1]);
        const uint32_t s2 = __builtin_bswap32(base[off + 2]);
        const uint32_t s3 = __builtin_bswap32(base[off + 3]);
        if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1) |
             (dst[off + 2] ^ s2) | (dst[off + 3] ^ s3)) != 0u) {
          dst[off + 0] = s0; dst[off + 1] = s1;
          dst[off + 2] = s2; dst[off + 3] = s3;
          const uint32_t v = ps_first + vi;
          pipe_cache_.ps_float_dirty_bits[v >> 6] |= (1ULL << (v & 63u));
          changed = true;
        }
      }
      if (changed) ++ps_float_epoch_;
      return;
    }
  }
  // Fast path 2: Fetch constants (0x4800..0x48BF), 2-dword aligned (vf pairs).
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 &&
      end_excl <= XE_GPU_REG_SHADER_CONSTANT_FETCH_31_5 + 1u &&
      ((start_index | num_registers) & 1u) == 0u) {
    uint32_t* dst = &register_file_->values[start_index];
    const uint32_t first_vf = (start_index - XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0) >> 1;
    const uint32_t num_vfs = num_registers >> 1;
    uint32_t tf_bits = 0u;
    bool changed = false;
    for (uint32_t i = 0; i < num_vfs; ++i) {
      const uint32_t off = i << 1;
      const uint32_t s0 = __builtin_bswap32(base[off + 0]);
      const uint32_t s1 = __builtin_bswap32(base[off + 1]);
      if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1)) != 0u) {
        dst[off + 0] = s0;
        dst[off + 1] = s1;
        const uint32_t vf = first_vf + i;
        pipe_cache_.vs_fetch_dirty_vf[vf >> 5] |= (1u << (vf & 31u));
        // Exact vf / 3 without integer division for vf in [0..95]:
        const uint32_t tf = (vf * 0x5556u) >> 16;
        tf_bits |= (1u << tf);
        changed = true;
      }
    }
    if (changed) {
      ++fetch_epoch_;
      pipe_cache_.vs_fetch_dirty_tf |= tf_bits;
      pipe_cache_.ps_fetch_dirty_tf |= tf_bits;
      pipe_cache_.vs_tex_bind_dirty_tf |= tf_bits;
      pipe_cache_.ps_tex_bind_dirty_tf |= tf_bits;
      pipe_cache_.sys_sign_dirty_tf |= tf_bits;
      pipe_cache_.ps_uns_dirty_tf |= tf_bits;
    }
    return;
  }
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_000_X &&
      uint64_t(start_index) + num_registers <=
          uint64_t(XE_GPU_REG_SHADER_CONSTANT_LOOP_31) + 1u) {
    rex::memory::copy_and_swap(&register_file_->values[start_index], base, num_registers);
    BumpDirtyEpochsForRange(start_index, num_registers);
    return;
  }
  CommandProcessor::WriteRegistersFromMem(start_index, base, num_registers);
  BumpDirtyEpochsForRange(start_index, num_registers);
}

void Deko3dCommandProcessor::WriteRegistersHost(uint32_t start_index, const uint32_t* values,
                                                uint32_t num_registers) {
  if (num_registers == 0) return;
  const uint32_t end_excl = start_index + num_registers;
  // Fast path 1: 4-dword aligned VS/PS float vectors in host order with
  // branchless unchanged-vec4 elision (speeds up DL-2.1 d3d_slice & replay!).
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_000_X &&
      end_excl <= XE_GPU_REG_SHADER_CONSTANT_511_W + 1u &&
      ((start_index | num_registers) & 3u) == 0u) {
    uint32_t* dst = &register_file_->values[start_index];
    const uint32_t num_vecs = num_registers >> 2;
    const uint32_t first_vec_abs = (start_index - XE_GPU_REG_SHADER_CONSTANT_000_X) >> 2;
    if (first_vec_abs + num_vecs <= 256u) {
      bool changed = false;
      for (uint32_t vi = 0; vi < num_vecs; ++vi) {
        const uint32_t off = vi << 2;
        if ((vi & 3u) == 0u && vi + 4u < num_vecs) {
          __builtin_prefetch(values + off + 16u, 0, 0);
        }
        const uint32_t s0 = values[off + 0], s1 = values[off + 1];
        const uint32_t s2 = values[off + 2], s3 = values[off + 3];
        if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1) |
             (dst[off + 2] ^ s2) | (dst[off + 3] ^ s3)) != 0u) {
          dst[off + 0] = s0; dst[off + 1] = s1;
          dst[off + 2] = s2; dst[off + 3] = s3;
          const uint32_t v = first_vec_abs + vi;
          pipe_cache_.vs_float_dirty_bits[v >> 6] |= (1ULL << (v & 63u));
          changed = true;
        }
      }
      if (changed) ++vs_float_epoch_;
      return;
    }
    if (first_vec_abs >= 256u) {
      const uint32_t ps_first = first_vec_abs - 256u;
      bool changed = false;
      for (uint32_t vi = 0; vi < num_vecs; ++vi) {
        const uint32_t off = vi << 2;
        if ((vi & 3u) == 0u && vi + 4u < num_vecs) {
          __builtin_prefetch(values + off + 16u, 0, 0);
        }
        const uint32_t s0 = values[off + 0], s1 = values[off + 1];
        const uint32_t s2 = values[off + 2], s3 = values[off + 3];
        if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1) |
             (dst[off + 2] ^ s2) | (dst[off + 3] ^ s3)) != 0u) {
          dst[off + 0] = s0; dst[off + 1] = s1;
          dst[off + 2] = s2; dst[off + 3] = s3;
          const uint32_t v = ps_first + vi;
          pipe_cache_.ps_float_dirty_bits[v >> 6] |= (1ULL << (v & 63u));
          changed = true;
        }
      }
      if (changed) ++ps_float_epoch_;
      return;
    }
  }
  // Fast path 2: Fetch constants (0x4800..0x48BF), 2-dword aligned.
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 &&
      end_excl <= XE_GPU_REG_SHADER_CONSTANT_FETCH_31_5 + 1u &&
      ((start_index | num_registers) & 1u) == 0u) {
    uint32_t* dst = &register_file_->values[start_index];
    const uint32_t first_vf = (start_index - XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0) >> 1;
    const uint32_t num_vfs = num_registers >> 1;
    uint32_t tf_bits = 0u;
    bool changed = false;
    for (uint32_t i = 0; i < num_vfs; ++i) {
      const uint32_t off = i << 1;
      const uint32_t s0 = values[off + 0], s1 = values[off + 1];
      if (((dst[off + 0] ^ s0) | (dst[off + 1] ^ s1)) != 0u) {
        dst[off + 0] = s0; dst[off + 1] = s1;
        const uint32_t vf = first_vf + i;
        pipe_cache_.vs_fetch_dirty_vf[vf >> 5] |= (1u << (vf & 31u));
        const uint32_t tf = (vf * 0x5556u) >> 16;
        tf_bits |= (1u << tf);
        changed = true;
      }
    }
    if (changed) {
      ++fetch_epoch_;
      pipe_cache_.vs_fetch_dirty_tf |= tf_bits;
      pipe_cache_.ps_fetch_dirty_tf |= tf_bits;
      pipe_cache_.vs_tex_bind_dirty_tf |= tf_bits;
      pipe_cache_.ps_tex_bind_dirty_tf |= tf_bits;
      pipe_cache_.sys_sign_dirty_tf |= tf_bits;
      pipe_cache_.ps_uns_dirty_tf |= tf_bits;
    }
    return;
  }
  if (start_index >= XE_GPU_REG_SHADER_CONSTANT_000_X &&
      uint64_t(start_index) + num_registers <=
          uint64_t(XE_GPU_REG_SHADER_CONSTANT_LOOP_31) + 1u) {
    std::memcpy(&register_file_->values[start_index], values,
                static_cast<size_t>(num_registers) * sizeof(uint32_t));
    BumpDirtyEpochsForRange(start_index, num_registers);
    return;
  }
  WriteRegistersHostBase(start_index, values, num_registers);
  BumpDirtyEpochsForRange(start_index, num_registers);
}

void Deko3dCommandProcessor::ClearCaches() {
  CommandProcessor::ClearCaches();
  static_vtx_reset_pending_ = true;
  static_ib_reset_pending_ = true;
  pipe_cache_.Invalidate();
  rt_cache_.InvalidateBoundTargets();
  texture_cache_.InvalidateFastCache();
}

void Deko3dCommandProcessor::InvalidateGpuMemory() {
  CommandProcessor::InvalidateGpuMemory();
  static_vtx_reset_pending_ = true;
  static_ib_reset_pending_ = true;
}

bool Deko3dCommandProcessor::SetupContext() {
  if (device_) return true;
  auto log_step = [&](const char* msg) {
    if (!headless_) AppendBootLogLine(msg);
  };
  log_step("gpu.setup.begin");

  DkDeviceMaker dm;
  dkDeviceMakerDefaults(&dm);
  dm.flags = DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne;
  dm.cbDebug = Deko3dDebugCallback;
  device_ = dkDeviceCreate(&dm);
  if (!device_) {
    log_step("gpu.setup.error.device_create");
    REXGPU_ERROR("Deko3dCommandProcessor: dkDeviceCreate failed");
    return false;
  }
  log_step("gpu.setup.device_ok");

  const uint32_t image_slab = headless_ ? (16U * 1024U * 1024U) : Deko3dSlabPool::kDefaultImageSlabSize;
  const uint32_t upload_sz  = headless_ ? (4U * 1024U * 1024U)  : Deko3dSlabPool::kDefaultUploadRingSize;
  const uint32_t code_sz    = headless_ ? (2U * 1024U * 1024U)  : Deko3dSlabPool::kDefaultCodeHeapSize;
  if (!slab_pool_.Initialize(device_, image_slab, Deko3dSlabPool::kDefaultMaxImageSlabs,
                             upload_sz, code_sz)) {
    log_step("gpu.setup.error.slab_pool");
    REXGPU_ERROR("Deko3dCommandProcessor: Deko3dSlabPool::Initialize failed");
    ShutdownContext();
    return false;
  }
  log_step("gpu.setup.slab_ok");

  // Double-buffered Command Buffer + Graphics Queue (Pass 30: kFramesInFlight=2
  // pairs with 3-core concurrency + quad-buffered swapchain + split 3D/Blit for
  // full CPU/GPU overlap at 16.6 ms lower latency & faster 2-frame auto-exposure).
  {
    cmd_per_frame_ = headless_ ? (1U * 1024U * 1024U) : kCmdMemPerFrame;
    const uint32_t total_cmd_mem = cmd_per_frame_ * kFramesInFlight;
    DkMemBlockMaker cm;
    dkMemBlockMakerDefaults(&cm, device_, total_cmd_mem);
    cm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    cmd_mem_ = dkMemBlockCreate(&cm);
    if (!cmd_mem_) {
      REXGPU_ERROR("Deko3dCommandProcessor: command memblock alloc failed");
      ShutdownContext();
      return false;
    }

    DkCmdBufMaker cbm;
    dkCmdBufMakerDefaults(&cbm, device_);
    cbm.userData = this;
    cbm.cbAddMem = &Deko3dCommandProcessor::OnCmdBufAddMem;
    cmdbuf_ = dkCmdBufCreate(&cbm);
    if (!cmdbuf_) {
      REXGPU_ERROR("Deko3dCommandProcessor: dkCmdBufCreate failed");
      ShutdownContext();
      return false;
    }

    // Pass 24: Dedicated tiny command buffer for SwapBlit so the entire
    // off-screen 3D scene (`cmdbuf_`) submits and flushes to Maxwell BEFORE
    // `dkQueueAcquireImage` inserts a display release fence!
    DkMemBlockMaker bcm;
    dkMemBlockMakerDefaults(&bcm, device_, kBlitCmdPerFrame * kFramesInFlight);
    bcm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    blit_cmd_mem_ = dkMemBlockCreate(&bcm);
    if (!blit_cmd_mem_) {
      REXGPU_ERROR("Deko3dCommandProcessor: blit command memblock alloc failed");
      ShutdownContext();
      return false;
    }
    DkCmdBufMaker bcbm;
    dkCmdBufMakerDefaults(&bcbm, device_);
    blit_cmdbuf_ = dkCmdBufCreate(&bcbm);
    if (!blit_cmdbuf_) {
      REXGPU_ERROR("Deko3dCommandProcessor: blit dkCmdBufCreate failed");
      ShutdownContext();
      return false;
    }

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, device_);
    qm.flags = DkQueueFlags_Graphics;
    queue_ = dkQueueCreate(&qm);
    if (!queue_) {
      REXGPU_ERROR("Deko3dCommandProcessor: dkQueueCreate failed");
      ShutdownContext();
      return false;
    }

    // Pass 25: Hardware Maxwell GPU timestamp buffer (CpuUncached|GpuUncached, 4 KiB).
    DkMemBlockMaker tsm;
    dkMemBlockMakerDefaults(&tsm, device_, DK_MEMBLOCK_ALIGNMENT);
    tsm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuUncached;
    ts_mem_ = dkMemBlockCreate(&tsm);
    if (ts_mem_) {
      ts_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(ts_mem_));
      ts_gpu_ = dkMemBlockGetGpuAddr(ts_mem_);
      std::memset(ts_cpu_, 0, DK_MEMBLOCK_ALIGNMENT);
    }
    ts_slot_recorded_.fill(false);
    prof_active_this_frame_ = false;
    prof_slot_mask_ = 0;
    prof_pending_slot_ = -1;
    prof_pending_frame_ = 0;
  }

  // Unified 64 MiB GPU XeSharedMemory SSBO (48 MiB persistent static VB cache
  // + 2x8 MiB double-buffered dynamic VB slice), bound ONCE per frame!
  {
    static_vtx_size_   = headless_ ? (2U * 1024U * 1024U) : kStaticVtxPoolSize;
    dyn_vtx_per_frame_ = headless_ ? (1U * 1024U * 1024U) : kDynVtxPerFrame;
    vtx_total_size_    = static_vtx_size_ + dyn_vtx_per_frame_ * kFramesInFlight;
    DkMemBlockMaker vm;
    dkMemBlockMakerDefaults(&vm, device_, vtx_total_size_);
    vm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    vtx_mem_ = dkMemBlockCreate(&vm);
    if (!vtx_mem_) {
      REXGPU_ERROR("Deko3dCommandProcessor: unified vertex memblock alloc failed ({} B)",
                   vtx_total_size_);
      ShutdownContext();
      return false;
    }
    vtx_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(vtx_mem_));
    vtx_gpu_ = dkMemBlockGetGpuAddr(vtx_mem_);
    static_vtx_cursor_ = 0;
    dyn_vtx_slice_off_ = static_vtx_size_;
    dyn_vtx_cursor_ = 0;
    static_vtx_reset_pending_ = false;
  }

  // Dedicated 12 MiB GPU Index Buffer pool (8 MiB static IB cache + 2x2 MiB dynamic).
  {
    static_ib_size_   = headless_ ? (1U * 1024U * 1024U) : kStaticIbPoolSize;
    dyn_ib_per_frame_ = headless_ ? (512U * 1024U)       : kDynIbPerFrame;
    const uint32_t total_ib_mem =
        AlignUpU32(static_ib_size_ + dyn_ib_per_frame_ * kFramesInFlight, DK_MEMBLOCK_ALIGNMENT);
    DkMemBlockMaker ibm;
    dkMemBlockMakerDefaults(&ibm, device_, total_ib_mem);
    ibm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    ib_mem_ = dkMemBlockCreate(&ibm);
    if (!ib_mem_) {
      REXGPU_ERROR("Deko3dCommandProcessor: index buffer memblock alloc failed");
      ShutdownContext();
      return false;
    }
    ib_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(ib_mem_));
    ib_gpu_ = dkMemBlockGetGpuAddr(ib_mem_);
    static_ib_cursor_ = 0;
    dyn_ib_slice_off_ = static_ib_size_;
    dyn_ib_cursor_ = 0;
    static_ib_reset_pending_ = false;
  }

  frame_slot_ = 0;
  frame_number_ = 1;
  frame_fence_pending_.fill(false);
  {
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    gamma_ramp_written_ = false;
    gamma_ramp_is_pwl_ = false;
    gamma_lut_dirty_ = true;
    gamma_lut_uploaded_ = false;
  }
  cockpit_trace_state_ = 0;
  cockpit_draw_lines_ = 0;
  cockpit_needle_lines_ = 0;
  cockpit_unmatched_skips_ = 0;
  direct_ubo_enabled_ = REXCVAR_GET(deko3d_direct_ubo);
  tiled_cache_enabled_ = REXCVAR_GET(deko3d_tiled_cache);
  fxaa_enabled_ = REXCVAR_GET(deko3d_fxaa);
  rt_cache_.SetTiledCacheEnabled(tiled_cache_enabled_);
  const bool disable_bloom_on =
      (test_disable_bloom_override_ >= 0) ? (test_disable_bloom_override_ != 0)
                                          : QueryDisableBloomCvar();
  bloom_skip_enabled_ = REXCVAR_GET(deko3d_skip_dead_bloom) && disable_bloom_on;
  bloom_skip_armed_ = false;
  bloom_skip_draws_cur_ = 0u;
  const bool disable_mblur_on =
      (test_disable_motion_blur_override_ >= 0) ? (test_disable_motion_blur_override_ != 0)
                                                : QueryDisableMotionBlurCvar();
  velocity_skip_enabled_ = REXCVAR_GET(deko3d_skip_dead_velocity) && disable_mblur_on;
  velocity_resolve_skip_pending_ = false;
  pipe_cache_.Invalidate();
  perf_window_start_ = std::chrono::steady_clock::now();
  have_last_swap_end_ = false;
  perf_window_frames_ = 0;
  perf_window_draws_ = 0;
  perf_window_record_us_ = 0;
  perf_window_rec_cpu_ticks_ = 0;
  perf_window_gpu_ns_ = 0;
  perf_window_gpu_samples_ = 0;
  perf_window_fence_us_ = 0;
  perf_window_acq_us_ = 0;
  perf_window_gap_us_ = 0;
  perf_window_cmd_ovf_ = 0;
  perf_window_tex_new_base_ = 0;
  perf_window_tex_reup_base_ = 0;
  perf_window_up_ovf_base_ = 0;
  perf_window_ubo_emitted_base_ = 0;
  perf_window_ubo_skipped_base_ = 0;
  cmd_overflow_total_ = 0;
  frame_draws_cur_ = 0;
  ClearFrameVbCache();
  ClearFrameIbCache();
  first_3d_trace_state_ = 0;
  live_draw_trace_lines_ = 0;
  unmatched_shaders_logged_ = 0;
  unmatched_shaders_dumped_ = 0;

  // Create triple-buffered Swapchain FIRST and immediately DMA-present the
  // '由 ArakiW 敬献' boot splash before the ~84 MiB fh1_shaders.dkpk preload
  // so the display stays smoothly populated throughout shader & XEX loading.
  // Use plain Generic_16BX2 (no HwCompression) so CopyBufferToImage splash DMA,
  // 3D SwapBlit, and dkQueuePresentImage all share one uncompressed layout.
  log_step("gpu.setup.pools_ok");
  vsync_enabled_ = QueryVsyncCvar();
  const bool offscreen_only = headless_ || REXCVAR_GET(deko3d_offscreen_present);
  if (!offscreen_only) {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = DkImageType_2D;
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent |
               DkImageFlags_Usage2DEngine;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = kSwapWidth;
    lm.dimensions[1] = kSwapHeight;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    const uint32_t img_size =
        AlignUpU32(static_cast<uint32_t>(dkImageLayoutGetSize(&layout)),
                   static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout)));
    const uint32_t total_swap_mem =
        AlignUpU32(img_size * kNumSwapchainBuffers, DK_MEMBLOCK_ALIGNMENT);

    DkMemBlockMaker sm;
    dkMemBlockMakerDefaults(&sm, device_, total_swap_mem);
    sm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    swap_mem_ = dkMemBlockCreate(&sm);
    if (!swap_mem_) {
      log_step("gpu.setup.error.swap_mem");
      REXGPU_ERROR("Deko3dCommandProcessor: swapchain memblock alloc failed");
      ShutdownContext();
      return false;
    }

    const DkImage* img_ptrs[kNumSwapchainBuffers]{};
    for (uint32_t i = 0; i < kNumSwapchainBuffers; ++i) {
      dkImageInitialize(&swap_images_[i], &layout, swap_mem_, i * img_size);
      img_ptrs[i] = &swap_images_[i];
    }

    const uint32_t dbg_before = g_deko3d_debug_errors.load(std::memory_order_relaxed);
    DkSwapchainMaker scm;
    dkSwapchainMakerDefaults(&scm, device_, nwindowGetDefault(), img_ptrs, kNumSwapchainBuffers);
    swapchain_ = dkSwapchainCreate(&scm);
    if (g_deko3d_debug_errors.load(std::memory_order_relaxed) != dbg_before) {
      // libdeko3d's dkSwapchainCreate returns a deleted pointer on failure if
      // cbDebug returns instead of aborting! Clear it so we never UAF.
      swapchain_ = nullptr;
    }
    if (!swapchain_) {
      log_step("gpu.setup.warn.swapchain_fallback_headless");
      REXGPU_WARN("Deko3dCommandProcessor: dkSwapchainCreate failed; falling back to offscreen");
      headless_ = true;
    } else {
      log_step("gpu.setup.swapchain_ok");
      dkSwapchainSetSwapInterval(swapchain_, vsync_enabled_ ? 1u : 0u);
      // Present boot splash onto swapchain via pure 2D DMA copy (zero 3D state).
      std::vector<uint8_t> splash_rgba;
      uint32_t sw = 0, sh = 0;
      if (fh1::switch_platform::DecodeBootSplashRgba(splash_rgba, sw, sh) &&
          sw == kSwapWidth && sh == kSwapHeight) {
        slab_pool_.SetUploadFrameSlice(0, kFramesInFlight);
        UploadAlloc up =
            slab_pool_.AllocUpload(static_cast<uint32_t>(splash_rgba.size()), 0x100u);
        if (up.valid()) {
          std::memcpy(up.cpu_ptr, splash_rgba.data(), splash_rgba.size());
          const int slot = dkQueueAcquireImage(queue_, swapchain_);
          if (slot >= 0 && slot < static_cast<int>(kNumSwapchainBuffers)) {
            dkCmdBufClear(cmdbuf_);
            dkCmdBufAddMemory(cmdbuf_, cmd_mem_, 0, cmd_per_frame_);
            DkCopyBuf src_buf{up.gpu_addr, 0, 0};
            DkImageView dst_view{};
            dkImageViewDefaults(&dst_view, &swap_images_[slot]);
            DkImageRect dst_rect{0, 0, 0, kSwapWidth, kSwapHeight, 1};
            dkCmdBufCopyBufferToImage(cmdbuf_, &src_buf, &dst_view, &dst_rect, 0);
            dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_L2Cache);
            DkCmdList list = dkCmdBufFinishList(cmdbuf_);
            DrainCpuWriteCombining();
            dkQueueSubmitCommands(queue_, list);
            dkQueuePresentImage(queue_, swapchain_, slot);
            dkQueueWaitIdle(queue_);
          }
          slab_pool_.SetUploadFrameSlice(0, kFramesInFlight);
        }
        log_step("gpu.setup.splash_presented");
      }
    }
  }

  if (!shader_pack_.Initialize(&slab_pool_, nullptr, /*preload_payload=*/!headless_)) {
    log_step("gpu.setup.error.shader_pack");
    REXGPU_ERROR("Deko3dCommandProcessor: Deko3dShaderPack::Initialize failed");
    ShutdownContext();
    return false;
  }
  log_step("gpu.setup.dkpk_ok");
  if (shader_pack_.test_xenos_vs()) {
    builtin_test_vs_.shader = *shader_pack_.test_xenos_vs();
    builtin_test_vs_.entry.stage = kDkpkStageVertex;
    builtin_test_vs_.entry.ubo_mask =
        (1u << kUboSystemConstants) | (1u << kUboFloatVertex) | (1u << kUboFetch);
    builtin_test_vs_.entry.float_const_count = 1;
    builtin_test_vs_.entry.float_bitmap[0] = 1ULL;
    builtin_test_vs_.entry.vertex_fetch_bitmap[0] = 1u;  // slot 0
    builtin_test_vs_.entry.flags = kDkpkFlagUsesSharedMemory;
    builtin_test_vs_.valid = true;
  }
  if (shader_pack_.test_xenos_ps()) {
    builtin_test_ps_.shader = *shader_pack_.test_xenos_ps();
    builtin_test_ps_.entry.stage = kDkpkStagePixel;
    builtin_test_ps_.entry.ubo_mask = (1u << kUboFloatPixel);
    builtin_test_ps_.entry.float_const_count = 1;
    builtin_test_ps_.entry.float_bitmap[0] = 1ULL;
    builtin_test_ps_.entry.flags = (1u << kDkpkFlagColorTargetShift);
    builtin_test_ps_.entry.interpolator_count = 1u;
    builtin_test_ps_.valid = true;
  }

  if (!texture_cache_.Initialize(device_, &slab_pool_, memory_)) {
    log_step("gpu.setup.error.tex_cache");
    REXGPU_ERROR("Deko3dCommandProcessor: Deko3dTextureCache::Initialize failed");
    ShutdownContext();
    return false;
  }
  if (!rt_cache_.Initialize(device_, &slab_pool_, &texture_cache_, &shader_pack_)) {
    log_step("gpu.setup.error.rt_cache");
    REXGPU_ERROR("Deko3dCommandProcessor: Deko3dRtCache::Initialize failed");
    ShutdownContext();
    return false;
  }
  texture_cache_.SetPreCopyCallback(
      [](void* ctx, DkCmdBuf cb) {
        static_cast<Deko3dRtCache*>(ctx)->FlushTiledCache(cb, true);
      },
      &rt_cache_);
  log_step("gpu.setup.ready");

  if (headless_ || REXCVAR_GET(deko3d_offscreen_present)) {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = DkImageType_2D;
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = kSwapWidth;
    lm.dimensions[1] = kSwapHeight;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    offscreen_present_alloc_ = slab_pool_.AllocImage(
        static_cast<uint32_t>(dkImageLayoutGetSize(&layout)),
        static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout)));
    if (offscreen_present_alloc_.valid()) {
      dkImageInitialize(&offscreen_present_, &layout,
                        offscreen_present_alloc_.mem_block,
                        offscreen_present_alloc_.offset);
    }
  }

  // Pass 35: Allocate uncompressed 1280x720 RGBA8 intermediate targets for AMD MIT
  // FSR 1.0 EASU -> RCAS (2 x 3.6 MiB = 7.2 MiB, immutable persistent 2D descriptors).
  {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = DkImageType_2D;
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = kSwapWidth;
    lm.dimensions[1] = kSwapHeight;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    const uint32_t sz = static_cast<uint32_t>(dkImageLayoutGetSize(&layout));
    const uint32_t al = static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout));
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
      fsr_easu_allocs_[i] = slab_pool_.AllocImage(sz, al);
      if (fsr_easu_allocs_[i].valid()) {
        dkImageInitialize(&fsr_easu_images_[i], &layout,
                          fsr_easu_allocs_[i].mem_block,
                          fsr_easu_allocs_[i].offset);
        fsr_easu_desc_ids_[i] = texture_cache_.RegisterCopySource2D(fsr_easu_images_[i], false);
      } else {
        fsr_easu_desc_ids_[i] = UINT32_MAX;
      }
    }
  }

  REXGPU_INFO("Deko3dCommandProcessor: ready (headless={}, dkpk_v2={}, swap_bufs={}, vsync={}, "
              "vtx_static={}MiB, ib_static={}MiB, record_thread_supported=1)",
              headless_ ? 1 : 0, shader_pack_.pack_entry_count(),
              kNumSwapchainBuffers, vsync_enabled_ ? 1 : 0,
              static_vtx_size_ / (1024u * 1024u), static_ib_size_ / (1024u * 1024u));
  return true;
}

void Deko3dCommandProcessor::ShutdownContext() {
  shader_cache_.clear();
  synthetic_shaders_.clear();
  ClearFrameVbCache();
  if (++static_vb_fast_gen_ == 0) {
    for (auto& s : fast_static_vb_) s.gen = 0;
    static_vb_fast_gen_ = 1;
  }
  static_vb_cache_.clear();
  vb_stability_.clear();
  ClearFrameIbCache();
  if (++static_ib_fast_gen_ == 0) {
    for (auto& s : fast_static_ib_) s.gen = 0;
    static_ib_fast_gen_ = 1;
  }
  static_ib_cache_.clear();
  ib_stability_.clear();
  pipe_cache_.Invalidate();

  if (queue_) {
    dkQueueWaitIdle(queue_);
  }
  frame_fence_pending_.fill(false);

  if (swapchain_) {
    dkSwapchainDestroy(swapchain_);
    swapchain_ = nullptr;
  }
  if (swap_mem_) {
    dkMemBlockDestroy(swap_mem_);
    swap_mem_ = nullptr;
  }
  if (offscreen_present_alloc_.valid()) {
    slab_pool_.FreeImage(offscreen_present_alloc_);
    offscreen_present_alloc_ = {};
  }
  for (uint32_t i = 0; i < kFramesInFlight; ++i) {
    if (fsr_easu_allocs_[i].valid()) {
      slab_pool_.FreeImage(fsr_easu_allocs_[i]);
      fsr_easu_allocs_[i] = {};
    }
    fsr_easu_desc_ids_[i] = UINT32_MAX;
  }

  rt_cache_.Shutdown();
  texture_cache_.Shutdown();
  shader_pack_.Shutdown();

  if (ib_mem_) {
    dkMemBlockDestroy(ib_mem_);
    ib_mem_ = nullptr;
    ib_cpu_ = nullptr;
    ib_gpu_ = 0;
  }
  if (vtx_mem_) {
    dkMemBlockDestroy(vtx_mem_);
    vtx_mem_ = nullptr;
    vtx_cpu_ = nullptr;
    vtx_gpu_ = 0;
  }
  if (queue_) {
    dkQueueDestroy(queue_);
    queue_ = nullptr;
  }
  if (cmdbuf_) {
    dkCmdBufDestroy(cmdbuf_);
    cmdbuf_ = nullptr;
  }
  if (blit_cmdbuf_) {
    dkCmdBufDestroy(blit_cmdbuf_);
    blit_cmdbuf_ = nullptr;
  }
  if (blit_cmd_mem_) {
    dkMemBlockDestroy(blit_cmd_mem_);
    blit_cmd_mem_ = nullptr;
  }
  if (ts_mem_) {
    dkMemBlockDestroy(ts_mem_);
    ts_mem_ = nullptr;
    ts_cpu_ = nullptr;
    ts_gpu_ = 0;
  }
  ts_slot_recorded_.fill(false);
  for (uint32_t s = 0; s < kFramesInFlight; ++s) {
    FreeOverflowCmdMemSlot(s);
  }
  if (cmd_mem_) {
    dkMemBlockDestroy(cmd_mem_);
    cmd_mem_ = nullptr;
  }
  slab_pool_.Shutdown();
  if (device_) {
    dkDeviceDestroy(device_);
    device_ = nullptr;
  }
  frame_recording_ = false;
}

void Deko3dCommandProcessor::BindBuiltinTestShaderHash(uint8_t stage, uint64_t ucode_hash) {
  const uint64_t key = MakeStageHashKey(stage, ucode_hash);
  synthetic_shaders_[key] = (stage == kDkpkStageVertex) ? &builtin_test_vs_ : &builtin_test_ps_;
}

uint64_t Deko3dCommandProcessor::TestFastBufferFingerprint(const uint8_t* data, uint32_t size) {
  return FastBufferFingerprint(data, size);
}

bool Deko3dCommandProcessor::TestVerifyPrimRestartNormalize(bool* out_32_ok, bool* out_16_ok) {
  if (out_32_ok) *out_32_ok = false;
  if (out_16_ok) *out_16_ok = false;
  if (!ib_cpu_ || !ib_gpu_ || !test_phys_base_ || test_phys_size_ < 4096u) return false;
  EnsureFrameBegun();

  // 1. 32-bit big-endian (k8in32) IB containing Xenos 24-bit restart 0x00FFFFFF
  //    (plus high-byte tag 0xAA000005 which Xenos masks to 0x00000005).
  const uint32_t off32 = 1024u;
  const uint32_t raw32[7] = {
      __builtin_bswap32(0u),
      __builtin_bswap32(1u),
      __builtin_bswap32(2u),
      __builtin_bswap32(0x00FFFFFFu),
      __builtin_bswap32(3u),
      __builtin_bswap32(4u),
      __builtin_bswap32(0xAA000005u),
  };
  std::memcpy(test_phys_base_ + off32, raw32, sizeof(raw32));
  IndexBufferInfo ib32{};
  ib32.guest_base = off32;
  ib32.format = xenos::IndexFormat::kInt32;
  ib32.endianness = xenos::Endian::k8in32;
  ib32.count = 7u;
  DkIdxFormat fmt32 = DkIdxFormat_Uint16;
  uint32_t cnt32 = 0;
  const DkGpuAddr gpu32 = StageIndexBuffer(ib32, 7u, false, true, 0x00FFFFFFu, &fmt32, &cnt32);
  bool ok32 = false;
  if (gpu32 >= ib_gpu_ && fmt32 == DkIdxFormat_Uint32 && cnt32 == 7u) {
    const uint32_t* staged = reinterpret_cast<const uint32_t*>(ib_cpu_ + (gpu32 - ib_gpu_));
    ok32 = (staged[0] == 0u && staged[1] == 1u && staged[2] == 2u &&
            staged[3] == 0xFFFFFFFFu && staged[4] == 3u && staged[5] == 4u &&
            staged[6] == 5u);
  }

  // 2. 16-bit big-endian (k8in16) IB with non-0xFFFF reset sentinel 0x1234 -> 0xFFFF.
  const uint32_t off16 = 1280u;
  const uint16_t raw16[5] = {
      __builtin_bswap16(10u),
      __builtin_bswap16(11u),
      __builtin_bswap16(0x1234u),
      __builtin_bswap16(12u),
      __builtin_bswap16(13u),
  };
  std::memcpy(test_phys_base_ + off16, raw16, sizeof(raw16));
  IndexBufferInfo ib16{};
  ib16.guest_base = off16;
  ib16.format = xenos::IndexFormat::kInt16;
  ib16.endianness = xenos::Endian::k8in16;
  ib16.count = 5u;
  DkIdxFormat fmt16 = DkIdxFormat_Uint32;
  uint32_t cnt16 = 0;
  const DkGpuAddr gpu16 = StageIndexBuffer(ib16, 5u, false, true, 0x1234u, &fmt16, &cnt16);
  bool ok16 = false;
  if (gpu16 >= ib_gpu_ && fmt16 == DkIdxFormat_Uint16 && cnt16 == 5u) {
    const uint16_t* staged = reinterpret_cast<const uint16_t*>(ib_cpu_ + (gpu16 - ib_gpu_));
    ok16 = (staged[0] == 10u && staged[1] == 11u && staged[2] == 0xFFFFu &&
            staged[3] == 12u && staged[4] == 13u);
  }

  if (out_32_ok) *out_32_ok = ok32;
  if (out_16_ok) *out_16_ok = ok16;
  return ok32 && ok16;
}

uint64_t Deko3dCommandProcessor::HashShaderMicrocode(const uint32_t* host_address,
                                                     uint32_t dword_count) const {
  if (!host_address || dword_count == 0) return 0;
  // Pass 33: Lock-free thread-local 512-entry direct-mapped shader-reload cache.
  // XXH3_64bits is a pure function of (ucode[0..dword_count-1], dword_count), so
  // verifying full dword equality with branchless ARM64 NEON + prefetch guarantees
  // 100% mathematical equivalence with XXH3_64bits while avoiding repeated hashing
  // of FH1's ~250 shaders on every PM4_IM_LOAD!
  constexpr uint32_t kUcodeHashSlots = 512u;
  constexpr uint32_t kMaxCachedUcodeDwords = 2048u;
  struct UcodeHashSlot {
    const uint32_t* host_ptr = nullptr;
    uint32_t dword_count = 0;
    uint64_t hash = 0;
    std::vector<uint32_t> copy;
  };
  if (dword_count <= kMaxCachedUcodeDwords) {
    thread_local std::array<UcodeHashSlot, kUcodeHashSlots> tl_cache{};
    const uintptr_t p = reinterpret_cast<uintptr_t>(host_address);
    const uint32_t idx =
        static_cast<uint32_t>(((p >> 6) ^ (p >> 15) ^ dword_count) & (kUcodeHashSlots - 1u));
    UcodeHashSlot& slot = tl_cache[idx];
    if (slot.host_ptr == host_address && slot.dword_count == dword_count &&
        slot.copy.size() == dword_count &&
        DwordsEqualFast(host_address, slot.copy.data(), dword_count)) {
      shader_hash_fast_hits_.fetch_add(1u, std::memory_order_relaxed);
      return slot.hash;
    }
    const uint64_t h =
        XXH3_64bits(host_address, static_cast<size_t>(dword_count) * sizeof(uint32_t));
    slot.host_ptr = host_address;
    slot.dword_count = dword_count;
    slot.hash = h;
    slot.copy.assign(host_address, host_address + dword_count);
    return h;
  }
  return XXH3_64bits(host_address, static_cast<size_t>(dword_count) * sizeof(uint32_t));
}

rex::graphics::Shader* Deko3dCommandProcessor::LoadShader(
    rex::graphics::xenos::ShaderType shader_type,
    uint32_t guest_address,
    const uint32_t* host_address,
    uint32_t dword_count) {
  const uint64_t hash = HashShaderMicrocode(host_address, dword_count);
  return LoadShaderHashed(shader_type, guest_address, host_address, dword_count, hash);
}

rex::graphics::Shader* Deko3dCommandProcessor::LoadShaderHashed(
    rex::graphics::xenos::ShaderType shader_type,
    uint32_t /*guest_address*/,
    const uint32_t* host_address,
    uint32_t dword_count,
    uint64_t hash) {
  if (!host_address || dword_count == 0) return nullptr;
  const uint8_t stage = (shader_type == xenos::ShaderType::kVertex)
                            ? kDkpkStageVertex
                            : kDkpkStagePixel;
  const uint64_t key = MakeStageHashKey(stage, hash);
  auto it = shader_cache_.find(key);
  if (it != shader_cache_.end()) {
    return it->second.get();
  }

  const LoadedDkShader* dk_shader = nullptr;
  auto sit = synthetic_shaders_.find(key);
  if (sit != synthetic_shaders_.end()) {
    dk_shader = sit->second;
  } else {
    dk_shader = shader_pack_.FindOrUpload(stage, hash);
  }
  if (dk_shader && dk_shader->valid) {
    shaders_matched_dkpk_.fetch_add(1, std::memory_order_relaxed);
  } else if (!headless_ && unmatched_shaders_logged_ < 32u) {
    char ubuf[160];
    std::snprintf(ubuf, sizeof(ubuf),
                  "[deko3d-trace] unmatched_shader stage=%s hash=0x%016llX dwords=%u",
                  (stage == kDkpkStageVertex) ? "VS" : "PS",
                  static_cast<unsigned long long>(hash), dword_count);
    fh1_switch_boot_log_line(ubuf);
    ++unmatched_shaders_logged_;
    // Pass 24: Capture raw Xenos ucode of any unmatched runtime-patched shader
    // (capped at 32 small files) so future packs can precompile it directly.
    if (unmatched_shaders_dumped_ < 32u && dword_count <= 2048u) {
      ::mkdir("sdmc:/switch/fh1/logs", 0777);
      ::mkdir("sdmc:/switch/fh1/logs/shader_misses", 0777);
      char mpath[192];
      std::snprintf(mpath, sizeof(mpath),
                    "sdmc:/switch/fh1/logs/shader_misses/%s_%016llX_%u.bin",
                    (stage == kDkpkStageVertex) ? "vs" : "ps",
                    static_cast<unsigned long long>(hash), dword_count);
      if (std::FILE* mf = std::fopen(mpath, "wb")) {
        std::fwrite(host_address, sizeof(uint32_t), dword_count, mf);
        std::fclose(mf);
        ++unmatched_shaders_dumped_;
      }
    }
  }

  auto shader = std::make_unique<Deko3dShader>(shader_type, hash, host_address,
                                               dword_count, dk_shader);
  auto* raw = shader.get();
  shader_cache_.emplace(key, std::move(shader));
  shaders_loaded_.fetch_add(1, std::memory_order_relaxed);
  return raw;
}

const LoadedDkShader* Deko3dCommandProcessor::GetOrProbeEarlyZPs(Deko3dShader* ps) {
  if (!ps || !ps->has_dksh()) return nullptr;
  if (ps->early_z_probed()) return ps->dk_shader_early_z();
  const LoadedDkShader* ez =
      shader_pack_.FindOrUpload(kDkpkStagePixelEarlyZ, ps->ucode_data_hash());
  ps->set_dk_shader_early_z((ez && ez->valid) ? ez : nullptr);
  return ps->dk_shader_early_z();
}

const LoadedDkShader* Deko3dCommandProcessor::GetOrProbeDepthAlphaPs(Deko3dShader* ps) {
  if (!ps || !ps->has_dksh()) return nullptr;
  if (ps->depth_alpha_probed()) return ps->dk_shader_depth_alpha();
  const LoadedDkShader* da =
      shader_pack_.FindOrUpload(kDkpkStagePixelDepthAlpha, ps->ucode_data_hash());
  ps->set_dk_shader_depth_alpha((da && da->valid) ? da : nullptr);
  return ps->dk_shader_depth_alpha();
}

const LoadedDkShader* Deko3dCommandProcessor::GetOrProbeEarlyZUnsignedPs(Deko3dShader* ps) {
  if (!ps || !ps->has_dksh()) return nullptr;
  if (ps->early_z_uns_probed()) return ps->dk_shader_early_z_uns();
  const LoadedDkShader* ezu =
      shader_pack_.FindOrUpload(kDkpkStagePixelEarlyZUnsigned, ps->ucode_data_hash());
  ps->set_dk_shader_early_z_uns((ezu && ezu->valid) ? ezu : nullptr);
  return ps->dk_shader_early_z_uns();
}

const LoadedDkShader* Deko3dCommandProcessor::GetOrProbeStdUnsignedPs(Deko3dShader* ps) {
  if (!ps || !ps->has_dksh()) return nullptr;
  if (ps->std_uns_probed()) return ps->dk_shader_std_uns();
  const LoadedDkShader* su =
      shader_pack_.FindOrUpload(kDkpkStagePixelUnsigned, ps->ucode_data_hash());
  ps->set_dk_shader_std_uns((su && su->valid) ? su : nullptr);
  return ps->dk_shader_std_uns();
}

bool Deko3dCommandProcessor::ArePsTexturesAllUnsigned(
    const rex::graphics::RegisterFile& regs, uint32_t used_tex_mask) const {
  if (used_tex_mask == 0u) return false;
  uint32_t rem = used_tex_mask;
  uint32_t i = 0;
  while (rex::bit_scan_forward(rem, &i)) {
    rem &= ~(1u << i);
    auto fetch = regs.GetTextureFetch(i);
    if (fetch.type != xenos::FetchConstantType::kTexture) continue;
    if (texture_cache_.ShouldClearGammaSign(fetch)) {
      fetch.sign_x = xenos::TextureSign::kUnsigned;
      fetch.sign_y = xenos::TextureSign::kUnsigned;
      fetch.sign_z = xenos::TextureSign::kUnsigned;
    }
    if (texture_util::SwizzleSigns(fetch) != 0u) {
      return false;
    }
  }
  return true;
}

uint64_t Deko3dCommandProcessor::ComputeFetchExpBiasSignature(
    const rex::graphics::RegisterFile& regs, uint32_t used_tex_mask) const {
  if (used_tex_mask == 0u || !texture_cache_.has_resolved_exp_bias()) return 0u;
  uint64_t sig = 0u;
  uint32_t m = used_tex_mask;
  const uint32_t* fetch_base = &regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0];
  while (m) {
    const uint32_t slot = static_cast<uint32_t>(__builtin_ctz(m));
    m &= m - 1u;
    const uint32_t w0 = fetch_base[slot * 6u + 0u];
    if ((w0 & 0x3u) != static_cast<uint32_t>(xenos::FetchConstantType::kTexture)) continue;
    const uint32_t base_addr = fetch_base[slot * 6u + 1u] & 0xFFFFF000u;
    const int8_t bias = texture_cache_.LookupResolvedExpBias(base_addr);
    if (bias != 0) {
      const uint64_t token =
          ((uint64_t(slot + 1u) << 8) | uint64_t(static_cast<uint8_t>(bias))) *
          0x9E3779B97F4A7C15ULL;
      sig ^= (token ^ (token >> 29));
      if (sig == 0u) sig = 1u;
    }
  }
  return sig;
}

void Deko3dCommandProcessor::OnCmdBufAddMem(void* user_data, DkCmdBuf cmdbuf,
                                            size_t min_req_size) {
  auto* self = static_cast<Deko3dCommandProcessor*>(user_data);
  if (!self || !self->device_ || !cmdbuf) return;
  constexpr uint32_t kMinOverflowCmdMem = 2U * 1024U * 1024U;  // 2 MiB chunks
  const uint32_t req = AlignUpU32(
      std::max<uint32_t>(static_cast<uint32_t>(min_req_size), kMinOverflowCmdMem),
      DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker cm;
  dkMemBlockMakerDefaults(&cm, self->device_, req);
  cm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  DkMemBlock block = dkMemBlockCreate(&cm);
  if (!block) {
    REXGPU_ERROR("Deko3dCommandProcessor: overflow cmdmem alloc failed ({} B)", req);
    return;
  }
  self->overflow_cmd_mems_[self->frame_slot_ % kFramesInFlight].push_back(block);
  ++self->perf_window_cmd_ovf_;
  ++self->cmd_overflow_total_;
  dkCmdBufAddMemory(cmdbuf, block, 0, req);
}

void Deko3dCommandProcessor::FreeOverflowCmdMemSlot(uint32_t slot) {
  auto& vec = overflow_cmd_mems_[slot % kFramesInFlight];
  for (DkMemBlock b : vec) {
    if (b) dkMemBlockDestroy(b);
  }
  vec.clear();
}

void Deko3dCommandProcessor::EnsureFrameBegun() {
  if (frame_recording_ || !cmdbuf_) return;

  const auto enter_tp = std::chrono::steady_clock::now();
  if (have_last_swap_end_) {
    const auto gap = std::chrono::duration_cast<std::chrono::microseconds>(
        enter_tp - last_swap_end_tp_).count();
    if (gap > 0) perf_window_gap_us_ += static_cast<uint64_t>(gap);
  }

  if (frame_fence_pending_[frame_slot_]) {
    dkFenceWait(&frame_fences_[frame_slot_], -1);
    frame_fence_pending_[frame_slot_] = false;
  }
  const auto post_fence_tp = std::chrono::steady_clock::now();
  perf_window_fence_us_ += static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(post_fence_tp - enter_tp).count());
  frame_rec_begin_tp_ = post_fence_tp;
  direct_ubo_enabled_ = REXCVAR_GET(deko3d_direct_ubo);
  tiled_cache_enabled_ = REXCVAR_GET(deko3d_tiled_cache);
  fxaa_enabled_ = REXCVAR_GET(deko3d_fxaa);
  rt_cache_.SetTiledCacheEnabled(tiled_cache_enabled_);
  const bool disable_bloom_on =
      (test_disable_bloom_override_ >= 0) ? (test_disable_bloom_override_ != 0)
                                          : QueryDisableBloomCvar();
  bloom_skip_enabled_ = REXCVAR_GET(deko3d_skip_dead_bloom) && disable_bloom_on;
  bloom_skip_armed_ = false;
  bloom_skip_draws_cur_ = 0u;
  const bool disable_mblur_on =
      (test_disable_motion_blur_override_ >= 0) ? (test_disable_motion_blur_override_ != 0)
                                                : QueryDisableMotionBlurCvar();
  velocity_skip_enabled_ = REXCVAR_GET(deko3d_skip_dead_velocity) && disable_mblur_on;
  velocity_resolve_skip_pending_ = false;

  // Harvest completed hardware Maxwell GPU timestamp from this finished slot (zero stall).
  if (ts_cpu_ && ts_slot_recorded_[frame_slot_]) {
    const auto* ts = reinterpret_cast<const volatile uint64_t*>(ts_cpu_ + frame_slot_ * 32u);
    const uint64_t start_ts = ts[1];
    const uint64_t end_ts = ts[3];
    if (end_ts > start_ts) {
      const uint64_t ns = dkTimestampToNs(end_ts - start_ts);
      if (ns > 0 && ns < 500'000'000ULL) {
        perf_window_gpu_ns_ += ns;
        ++perf_window_gpu_samples_;
      }
    }
    ts_slot_recorded_[frame_slot_] = false;
  }

  // Pass 26: Harvest 1-shot Maxwell GPU per-phase hardware timestamps (zero stall).
  if (ts_cpu_ && prof_pending_slot_ == static_cast<int32_t>(frame_slot_)) {
    const auto* pts = reinterpret_cast<const volatile uint64_t*>(ts_cpu_ + kGpuProfTsOffset);
    auto ts_val = [&](uint32_t idx) -> uint64_t { return pts[idx * 2u + 1u]; };
    auto delta_ms = [&](uint32_t a, uint32_t b) -> double {
      if ((prof_slot_mask_ & (1u << a)) == 0u || (prof_slot_mask_ & (1u << b)) == 0u) return 0.0;
      const uint64_t ta = ts_val(a), tb = ts_val(b);
      return (tb > ta) ? (static_cast<double>(dkTimestampToNs(tb - ta)) / 1e6) : 0.0;
    };
    const double tot_ms = delta_ms(0, 5);
    const double pre_ms = delta_ms(0, 1);
    const double main_ms = delta_ms(1, 2);
    const double res_ms = delta_ms(2, 3);
    const double post_ms = (prof_slot_mask_ & (1u << 4)) ? delta_ms(3, 4) : 0.0;
    const double ui_ms = (prof_slot_mask_ & (1u << 4)) ? delta_ms(4, 5) : delta_ms(3, 5);
    char gbuf[256];
    std::snprintf(gbuf, sizeof(gbuf),
                  "[deko3d-gpu-prof] frame=%llu total=%.2f pre=%.2f main=%.2f res=%.2f "
                  "post=%.2f ui=%.2f draws=%u/%u/%u mask=0x%X",
                  static_cast<unsigned long long>(prof_pending_frame_),
                  tot_ms, pre_ms, main_ms, res_ms, post_ms, ui_ms,
                  prof_draws_main_, prof_draws_post_, prof_draws_total_, prof_slot_mask_);
    fh1_switch_boot_log_line(gbuf);
    prof_pending_slot_ = -1;
    prof_slot_mask_ = 0;
  }

  FreeOverflowCmdMemSlot(frame_slot_);
  // Drain completed <=4096-texel GPU->CPU HDR readbacks for this completed slot
  // with zero GPU stall!
  rt_cache_.DrainCompletedReadbacks(frame_slot_, memory_, test_phys_base_, test_phys_size_);

  // Safely reclaim persistent static VB/IB pools at frame boundary if exhausted.
  if (static_vtx_reset_pending_ || static_ib_reset_pending_) {
    bool any_pending = false;
    for (uint32_t s = 0; s < kFramesInFlight; ++s) {
      if (frame_fence_pending_[s]) {
        any_pending = true;
        break;
      }
    }
    if (queue_ && any_pending) {
      dkQueueWaitIdle(queue_);
      frame_fence_pending_.fill(false);
    }
    if (static_vtx_reset_pending_) {
      if (++static_vb_fast_gen_ == 0) {
        for (auto& s : fast_static_vb_) s.gen = 0;
        static_vb_fast_gen_ = 1;
      }
      static_vb_cache_.clear();
      vb_stability_.clear();
      static_vtx_cursor_ = 0;
      static_vtx_reset_pending_ = false;
    }
    if (static_ib_reset_pending_) {
      if (++static_ib_fast_gen_ == 0) {
        for (auto& s : fast_static_ib_) s.gen = 0;
        static_ib_fast_gen_ = 1;
      }
      static_ib_cache_.clear();
      ib_stability_.clear();
      static_ib_cursor_ = 0;
      static_ib_reset_pending_ = false;
    }
  }

  slab_pool_.SetUploadFrameSlice(frame_slot_, kFramesInFlight);
  dyn_vtx_slice_off_ = static_vtx_size_ + frame_slot_ * dyn_vtx_per_frame_;
  dyn_vtx_cursor_ = 0;
  ClearFrameVbCache();

  dyn_ib_slice_off_ = static_ib_size_ + frame_slot_ * dyn_ib_per_frame_;
  dyn_ib_cursor_ = 0;
  ClearFrameIbCache();

  ++frame_number_;
  const bool trigger_daytime_prof =
      !prof_daytime_done_ && frame_number_ >= 1800ULL &&
      prev_frame_draws_ >= 400u && prev_frame_draws_ <= 1150u;
  prof_active_this_frame_ =
      (!headless_ && ts_gpu_ != 0 && prof_pending_slot_ < 0 &&
       (frame_number_ == 2400ULL || frame_number_ == 4800ULL ||
        frame_number_ == 7800ULL || trigger_daytime_prof));
  if (prof_active_this_frame_) {
    if (trigger_daytime_prof) prof_daytime_done_ = true;
    prof_slot_mask_ = 0u;
    prof_draws_main_ = 0u;
    prof_draws_post_ = 0u;
    prof_draws_total_ = 0u;
  }
  texture_cache_.BeginFrame();
  rt_cache_.InvalidateBoundTargets();
  rt_cache_.ResetFrameBarrierState();
  pipe_cache_.Invalidate();

  dkCmdBufClear(cmdbuf_);
  dkCmdBufAddMemory(cmdbuf_, cmd_mem_, frame_slot_ * cmd_per_frame_, cmd_per_frame_);
  if (ts_gpu_) {
    dkCmdBufReportCounter(cmdbuf_, DkCounter_TimestampPipelineTop, ts_gpu_ + frame_slot_ * 32u);
    if (prof_active_this_frame_) {
      dkCmdBufReportCounter(cmdbuf_, DkCounter_TimestampPipelineTop, ts_gpu_ + kGpuProfTsOffset);
      prof_slot_mask_ |= (1u << 0);
    }
  }
  EmitSeparateAlphaBlendEnable(cmdbuf_);
  texture_cache_.BindDescriptorSets(cmdbuf_);

  // Bind the unified XeSharedMemory SSBO ONCE per frame for both VS and PS
  // BEFORE the per-frame barrier so GraphicsDriverCbuf updates and CPU-written
  // UBOs/SSBO/descriptors are 100% coherent with Maxwell constant & L2 caches.
  dkCmdBufBindStorageBuffer(cmdbuf_, DkStage_Vertex, kSsboSharedMemory,
                            vtx_gpu_, vtx_total_size_);
  dkCmdBufBindStorageBuffer(cmdbuf_, DkStage_Fragment, kSsboSharedMemory,
                            vtx_gpu_, vtx_total_size_);
  // Pass 32: Use DkBarrier_Full (GPFIFO_SYNC | NO_PREFETCH) for Image/Descriptors/L2
  // FIRST, followed by DkBarrier_None + DkInvalidateFlags_Shader (0x90110369) AFTER
  // L2_SYSMEM_INVALIDATE completes (a single dkCmdBufBarrier emits 0x90110369 BEFORE
  // L2 invalidation, risking stale Maxwell SM IMC/I$/D$ lines from Frame N-2!).
  dkCmdBufBarrier(cmdbuf_, DkBarrier_Full,
                  DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors |
                  DkInvalidateFlags_L2Cache);
  dkCmdBufBarrier(cmdbuf_, DkBarrier_None, DkInvalidateFlags_Shader);

  // Establish clean 1x MSAA, optional Maxwell TiledCache tile size (128x64),
  // disabled TessCtrl/TessEval/GS stages, and empty fixed-function VAO state
  // ONCE per frame (all Xenos vertex shaders fetch via SSBO 0).
  if (tiled_cache_enabled_) {
    dkCmdBufSetTileSize(cmdbuf_, 128u, 64u);
    dkCmdBufTiledCacheOp(cmdbuf_, DkTiledCacheOp_Disable);
  }
  dkCmdBufBindShaders(cmdbuf_,
                      DkStageFlag_TessCtrl | DkStageFlag_TessEval | DkStageFlag_Geometry,
                      nullptr, 0);
  DkMultisampleState ms;
  dkMultisampleStateDefaults(&ms);
  dkCmdBufBindMultisampleState(cmdbuf_, &ms);
  dkCmdBufBindVtxAttribState(cmdbuf_, nullptr, 0);
  dkCmdBufBindVtxBufferState(cmdbuf_, nullptr, 0);

  frame_recording_ = true;
}

void Deko3dCommandProcessor::WriteUbo(const UploadAlloc& dst, const void* src,
                                      uint32_t payload_bytes, uint32_t ubo_bytes) {
  if (direct_ubo_enabled_) {
    std::memcpy(dst.cpu_ptr, src, payload_bytes);
  } else {
    constexpr uint32_t kMaxPushChunk = 2048u;
    const auto* bytes = static_cast<const uint8_t*>(src);
    for (uint32_t off = 0; off < payload_bytes; off += kMaxPushChunk) {
      const uint32_t chunk = std::min(kMaxPushChunk, payload_bytes - off);
      dkCmdBufPushConstants(cmdbuf_, dst.gpu_addr, ubo_bytes, off, chunk, bytes + off);
    }
  }
}

void Deko3dCommandProcessor::WriteUboSlice(const UploadAlloc& dst, const void* src,
                                           uint32_t offset_bytes, uint32_t slice_bytes,
                                           uint32_t ubo_bytes) {
  if (direct_ubo_enabled_) {
    std::memcpy(static_cast<uint8_t*>(dst.cpu_ptr) + offset_bytes, src, slice_bytes);
  } else {
    constexpr uint32_t kMaxPushChunk = 2048u;
    const auto* bytes = static_cast<const uint8_t*>(src);
    for (uint32_t off = 0; off < slice_bytes; off += kMaxPushChunk) {
      const uint32_t chunk = std::min(kMaxPushChunk, slice_bytes - off);
      dkCmdBufPushConstants(cmdbuf_, dst.gpu_addr, ubo_bytes, offset_bytes + off, chunk, bytes + off);
    }
  }
}

void Deko3dCommandProcessor::ClearFrameVbCache() {
  ++frame_vb_gen_;
  if (frame_vb_gen_ == 0) {
    for (auto& s : frame_vb_table_) s.gen = 0;
    frame_vb_gen_ = 1;
  }
  frame_vb_count_ = 0;
}

Deko3dCommandProcessor::FrameVbEntry* Deko3dCommandProcessor::FindFrameVb(uint64_t key) {
  constexpr uint32_t kMask = kFrameCacheTableSize - 1u;
  uint32_t idx = HashU64ToSlot(key, kMask);
  for (uint32_t p = 0; p < kFrameCacheMaxProbe; ++p) {
    auto& slot = frame_vb_table_[idx];
    if (slot.gen != frame_vb_gen_) return nullptr;
    if (slot.key == key) return &slot.val;
    idx = (idx + 1u) & kMask;
  }
  return nullptr;
}

void Deko3dCommandProcessor::PutFrameVb(uint64_t key, const FrameVbEntry& val) {
  constexpr uint32_t kMask = kFrameCacheTableSize - 1u;
  uint32_t idx = HashU64ToSlot(key, kMask);
  for (uint32_t p = 0; p < kFrameCacheMaxProbe; ++p) {
    auto& slot = frame_vb_table_[idx];
    if (slot.gen != frame_vb_gen_) {
      if (frame_vb_count_ >= (kFrameCacheTableSize * 3u) / 4u) return;
      slot.gen = frame_vb_gen_;
      slot.key = key;
      slot.val = val;
      ++frame_vb_count_;
      return;
    }
    if (slot.key == key) {
      slot.val = val;
      return;
    }
    idx = (idx + 1u) & kMask;
  }
}

void Deko3dCommandProcessor::ClearFrameIbCache() {
  ++frame_ib_gen_;
  if (frame_ib_gen_ == 0) {
    for (auto& s : frame_ib_table_) s.gen = 0;
    frame_ib_gen_ = 1;
  }
  frame_ib_count_ = 0;
}

Deko3dCommandProcessor::FrameIbEntry* Deko3dCommandProcessor::FindFrameIb(const IbKey& key) {
  constexpr uint32_t kMask = kFrameCacheTableSize - 1u;
  uint32_t idx = static_cast<uint32_t>(IbKeyHash{}(key)) & kMask;
  for (uint32_t p = 0; p < kFrameCacheMaxProbe; ++p) {
    auto& slot = frame_ib_table_[idx];
    if (slot.gen != frame_ib_gen_) return nullptr;
    if (slot.key == key) return &slot.val;
    idx = (idx + 1u) & kMask;
  }
  return nullptr;
}

void Deko3dCommandProcessor::PutFrameIb(const IbKey& key, const FrameIbEntry& val) {
  constexpr uint32_t kMask = kFrameCacheTableSize - 1u;
  uint32_t idx = static_cast<uint32_t>(IbKeyHash{}(key)) & kMask;
  for (uint32_t p = 0; p < kFrameCacheMaxProbe; ++p) {
    auto& slot = frame_ib_table_[idx];
    if (slot.gen != frame_ib_gen_) {
      if (frame_ib_count_ >= (kFrameCacheTableSize * 3u) / 4u) return;
      slot.gen = frame_ib_gen_;
      slot.key = key;
      slot.val = val;
      ++frame_ib_count_;
      return;
    }
    if (slot.key == key) {
      slot.val = val;
      return;
    }
    idx = (idx + 1u) & kMask;
  }
}

void Deko3dCommandProcessor::SyncPerfAtomics() const {
  const_cast<std::atomic<uint64_t>&>(draws_issued_).store(draws_issued_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(draws_recorded_gpu_).store(draws_recorded_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(copies_issued_).store(copies_issued_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(static_vb_hits_).store(static_vb_hits_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(dyn_vb_copies_).store(dyn_vb_copies_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(static_ib_hits_).store(static_ib_hits_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(dyn_ib_swaps_).store(dyn_ib_swaps_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(state_binds_emitted_).store(state_binds_emitted_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(state_binds_skipped_).store(state_binds_skipped_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(ubo_uploads_emitted_).store(ubo_uploads_emitted_local_, std::memory_order_relaxed);
  const_cast<std::atomic<uint64_t>&>(ubo_uploads_skipped_).store(ubo_uploads_skipped_local_, std::memory_order_relaxed);
}

void Deko3dCommandProcessor::ResetFrameForBenchmark() {
  if (!frame_recording_) return;
  SyncPerfAtomics();
  rt_cache_.DrainCompletedReadbacks(frame_slot_, memory_, test_phys_base_, test_phys_size_);
  frame_slot_ = (frame_slot_ + 1u) % kFramesInFlight;
  frame_recording_ = false;
  bloom_skip_armed_ = false;
  bloom_skip_draws_cur_ = 0u;
  bloom_disarm_logged_ = false;
  last_blit_slot_ = 0;
  last_blit_words_ = 0;
  swap_fb_miss_count_ = 0;
  dyn_vb_overflow_count_ = 0;
  gamma_lut_uploads_ = 0;
  gamma_lut_white_frames_ = 0;
  gamma_lut_min_rgb_ = 0;
  gamma_lut_max_rgb_ = 255;
  anomaly_logs_emitted_ = 0;
}

void Deko3dCommandProcessor::PopulateSystemConstants(
    Deko3dSystemConstants& sc,
    xenos::PrimitiveType prim_type,
    uint32_t index_count,
    const draw_util::ViewportInfo& vp_info,
    bool primitive_polygonal,
    uint32_t used_texture_mask) const {
  const auto& regs = *register_file_;
  const auto vte = regs.Get<reg::PA_CL_VTE_CNTL>();
  const auto rb_colorcontrol = regs.Get<reg::RB_COLORCONTROL>();
  const auto rb_depth_info = regs.Get<reg::RB_DEPTH_INFO>();
  const auto rb_surface_info = regs.Get<reg::RB_SURFACE_INFO>();

  uint32_t flags = 0;
  if (vte.vtx_xy_fmt) flags |= kSysFlag_XYDividedByW;
  if (vte.vtx_z_fmt)  flags |= kSysFlag_ZDividedByW;
  if (vte.vtx_w0_fmt) flags |= kSysFlag_WNotReciprocal;
  if (primitive_polygonal) {
    flags |= kSysFlag_PrimitivePolygonal;
  }
  if (draw_util::IsPrimitiveLine(regs)) {
    flags |= kSysFlag_PrimitiveLine;
  }
  if (rb_depth_info.depth_format == xenos::DepthRenderTargetFormat::kD24FS8) {
    flags |= kSysFlag_DepthFloat24;
  }
  xenos::CompareFunction alpha_func =
      rb_colorcontrol.alpha_test_enable ? rb_colorcontrol.alpha_func
                                        : xenos::CompareFunction::kAlways;
  float alpha_ref = regs.Get<float>(XE_GPU_REG_RB_ALPHA_REF);
  // Precompiled fh1_shaders.dkpk PS use DepthStencilMode::kNoModifiers (no
  // gl_SampleMask output), while always emitting kSysFlag_AlphaPassIf* OpKill.
  // Emulate Xenos alpha_to_mask_enable via alpha-test >= 0.5 when alpha_test
  // is disabled so foliage/grass/tree billboards cut out cleanly instead of
  // rendering as solid opaque rectangular cards!
  if (!rb_colorcontrol.alpha_test_enable && rb_colorcontrol.alpha_to_mask_enable) {
    alpha_func = xenos::CompareFunction::kGreaterEqual;
    alpha_ref = 0.5f;
  }
  flags |= static_cast<uint32_t>(alpha_func) << kSysFlag_AlphaPassIfLess_Shift;

  static constexpr Register kColorRegs[4] = {
      XE_GPU_REG_RB_COLOR_INFO, XE_GPU_REG_RB_COLOR1_INFO,
      XE_GPU_REG_RB_COLOR2_INFO, XE_GPU_REG_RB_COLOR3_INFO,
  };
  for (uint32_t i = 0; i < 4; ++i) {
    const auto ci = regs.Get<reg::RB_COLOR_INFO>(kColorRegs[i]);
    if (ci.color_format == xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA) {
      flags |= (kSysFlag_ConvertColor0ToGamma << i);
    }
    sc.color_exp_bias[i] = FastExp2Int(ci.color_exp_bias);
  }
  if (!REXCVAR_GET(deko3d_fxaa)) {
    flags |= kSysFlag_SkipPostFxaa;
  }
  if (bloom_skip_enabled_) {
    flags |= kSysFlag_SkipBloomFetch;
  }
  sc.flags = flags;

  sc.line_loop_closing_index =
      (prim_type == xenos::PrimitiveType::kLineLoop) ? index_count : 0u;
  sc.vertex_base_index = regs.Get<int32_t>(XE_GPU_REG_VGT_INDX_OFFSET);
  sc.vertex_index_reset = regs[XE_GPU_REG_VGT_MULTI_PRIM_IB_RESET_INDX];
  sc.vertex_index_min = regs[XE_GPU_REG_VGT_MIN_VTX_INDX];
  sc.vertex_index_max = regs[XE_GPU_REG_VGT_MAX_VTX_INDX];
  if (sc.vertex_index_max < sc.vertex_index_min) {
    sc.vertex_index_max = 0xFFFFFFFFu;
  }

  // Pack active user clip planes (PA_CL_UCP_0..5) matching SpirvShaderTranslator.
  const auto pa_cl_clip_cntl = regs.Get<reg::PA_CL_CLIP_CNTL>();
  if (!pa_cl_clip_cntl.clip_disable && pa_cl_clip_cntl.ucp_ena != 0) {
    uint32_t ucp_rem = pa_cl_clip_cntl.ucp_ena;
    uint32_t ucp_idx = 0;
    uint32_t dst_slot = 0;
    while (rex::bit_scan_forward(ucp_rem, &ucp_idx)) {
      ucp_rem &= ~(1u << ucp_idx);
      std::memcpy(sc.user_clip_planes[dst_slot++],
                  &regs.values[XE_GPU_REG_PA_CL_UCP_0_X + ucp_idx * 4u],
                  4u * sizeof(float));
    }
  }

  // Populate polygon offset constants for shader access if referenced.
  const auto su_mode = regs.Get<reg::PA_SU_SC_MODE_CNTL>();
  if (primitive_polygonal) {
    if (su_mode.poly_offset_front_enable) {
      sc.edram_poly_offset_front_scale =
          regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_SCALE) *
          xenos::kPolygonOffsetScaleSubpixelUnit;
      sc.edram_poly_offset_front_offset =
          regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_OFFSET);
    }
    if (su_mode.poly_offset_back_enable) {
      sc.edram_poly_offset_back_scale =
          regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_BACK_SCALE) *
          xenos::kPolygonOffsetScaleSubpixelUnit;
      sc.edram_poly_offset_back_offset =
          regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_BACK_OFFSET);
    }
  } else if (su_mode.poly_offset_para_enable) {
    sc.edram_poly_offset_front_scale =
        regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_SCALE) *
        xenos::kPolygonOffsetScaleSubpixelUnit;
    sc.edram_poly_offset_front_offset =
        regs.Get<float>(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_OFFSET);
    sc.edram_poly_offset_back_scale = sc.edram_poly_offset_front_scale;
    sc.edram_poly_offset_back_offset = sc.edram_poly_offset_front_offset;
  }

  for (uint32_t i = 0; i < 3; ++i) {
    sc.ndc_scale[i] = vp_info.ndc_scale[i];
    sc.ndc_offset[i] = vp_info.ndc_offset[i];
  }

  if (prim_type == xenos::PrimitiveType::kPointList) {
    const auto pt_mm = regs.Get<reg::PA_SU_POINT_MINMAX>();
    const auto pt_sz = regs.Get<reg::PA_SU_POINT_SIZE>();
    sc.point_vertex_diameter_min = static_cast<float>(pt_mm.min_size) * (2.0f / 16.0f);
    sc.point_vertex_diameter_max = static_cast<float>(pt_mm.max_size) * (2.0f / 16.0f);
    sc.point_constant_diameter[0] = static_cast<float>(pt_sz.width) * (2.0f / 16.0f);
    sc.point_constant_diameter[1] = static_cast<float>(pt_sz.height) * (2.0f / 16.0f);
    sc.point_screen_diameter_to_ndc_radius[0] =
        1.0f / static_cast<float>(std::max(vp_info.xy_extent[0], 1u));
    sc.point_screen_diameter_to_ndc_radius[1] =
        1.0f / static_cast<float>(std::max(vp_info.xy_extent[1], 1u));
  }

  sc.alpha_test_reference = alpha_ref;
  uint32_t a2m = rb_colorcontrol.alpha_to_mask_enable
                     ? (0x100u | ((rb_colorcontrol.value >> 24) & 0xFFu))
                     : 0u;
  if (a2m && rb_surface_info.msaa_samples > xenos::MsaaSamples::k1X) {
    a2m = 0x1AAu;
  }
  sc.alpha_to_mask = a2m;

  // Pass 25: Zero shaders in Pass 21+ fh1_shaders.dkpk read texture_swizzles
  // (hardware Maxwell TIC swizzle handles all component swizzles at 0 cycles!).
  // Only populate texture_swizzled_signs for stages that actually read signs
  // (PS_EarlyZ_Uns & PS_Std_Uns fold signs to 0u at compile time -> mask == 0!).
  uint32_t rem = used_texture_mask;
  uint32_t i = 0;
  while (rex::bit_scan_forward(rem, &i)) {
    rem &= ~(1u << i);
    auto fetch = regs.GetTextureFetch(i);
    if (texture_cache_.ShouldClearGammaSign(fetch)) {
      fetch.sign_x = xenos::TextureSign::kUnsigned;
      fetch.sign_y = xenos::TextureSign::kUnsigned;
      fetch.sign_z = xenos::TextureSign::kUnsigned;
    }
    const uint32_t signs = texture_util::SwizzleSigns(fetch);
    sc.texture_swizzled_signs[i >> 2] |= (signs << ((i & 3u) * 8u));
  }
}

bool Deko3dCommandProcessor::StageSharedVertexBuffers(
    uint32_t* fetch_dwords_48x4, const uint32_t vertex_fetch_bitmap[3],
    bool* out_any_dynamic, bool* out_any_restaged,
    uint32_t* out_rewritten_tex_mask) {
  if (out_any_dynamic) *out_any_dynamic = false;
  if (out_any_restaged) *out_any_restaged = false;
  if (out_rewritten_tex_mask) *out_rewritten_tex_mask = 0u;
  if (!vtx_cpu_ || (!memory_ && !test_phys_base_)) return false;

  const bool have_bitmap =
      (vertex_fetch_bitmap[0] | vertex_fetch_bitmap[1] | vertex_fetch_bitmap[2]) != 0u;
  // NEVER blindly scan all 96 slots when a vertex shader has zero vertex fetches
  // (e.g. post-process/sky/tonemap fullscreen passes): power-of-two texture word 2
  // ((w-1) | ((h-1)<<13)) has low 2 bits == 3 (FetchConstantType::kVertex) and
  // would be corrupted with a garbage VB slab offset in kUboFetch!
  if (!have_bitmap) return false;

  bool any_staged = false;
  for (uint32_t word_idx = 0; word_idx < 3u; ++word_idx) {
    uint32_t bits = vertex_fetch_bitmap[word_idx];
    uint32_t bit = 0;
    while (rex::bit_scan_forward(bits, &bit)) {
      bits &= bits - 1u;
      const uint32_t vf = word_idx * 32u + bit;
      const uint32_t w0 = fetch_dwords_48x4[vf * 2 + 0];
      const uint32_t w1 = fetch_dwords_48x4[vf * 2 + 1];
      const uint32_t type = w0 & 0x3u;
      if (type != static_cast<uint32_t>(xenos::FetchConstantType::kVertex)) continue;
      const uint32_t guest_addr = w0 & ~0x3u;
      const uint32_t size_dwords = (w1 >> 2) & 0x00FFFFFFu;
      if (guest_addr == 0 || size_dwords == 0) continue;

      uint32_t byte_size =
          std::min<uint32_t>(size_dwords * 4u, std::max(static_vtx_size_, dyn_vtx_per_frame_));
      if (memory_) {
        const uint32_t phys_off = guest_addr & 0x1FFFFFFFu;
        const uint32_t avail = 0x20000000u - phys_off;
        if (avail == 0) continue;
        if (byte_size > avail) byte_size = avail;
      }
      const uint64_t cache_key = (uint64_t(guest_addr) << 32) | byte_size;

      // 0. Direct-mapped cross-frame L1 static VB cache (~4 ns, zero unordered_map,
      //    zero TranslatePhysical, zero hashing on 31/32 frames for proven-static meshes!).
      const uint32_t sv_idx = HashU64ToSlot(cache_key, kStaticFastTableSize - 1u);
      auto& sve = fast_static_vb_[sv_idx];
      if (sve.gen == static_vb_fast_gen_ && sve.key == cache_key &&
          frame_number_ < sve.valid_until_frame) {
        fetch_dwords_48x4[vf * 2 + 0] = (sve.offset & ~0x3u) | type;
        any_staged = true;
        if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
        ++static_vb_hits_local_;
        continue;
      }

      const uint8_t* src = nullptr;
      if (memory_) {
        src = memory_->TranslatePhysical(guest_addr);
      } else if (test_phys_base_ && guest_addr + byte_size <= test_phys_size_) {
        src = test_phys_base_ + guest_addr;
      }

      // 1. Check flat open-addressed per-frame cache first (zero malloc, L1-resident):
      //    - Static buffers: O(1) hit with ZERO hashing.
      //    - Dynamic buffers: full ARM64 CRC32C detects any intra-frame mid-buffer
      //      CPU overwrite (Scaleform/UI/minimap/particle ring buffers).
      uint64_t cached_fp = 0;
      bool have_fp = false;
      if (FrameVbEntry* fit = FindFrameVb(cache_key)) {
        if (fit->is_static) {
          fetch_dwords_48x4[vf * 2 + 0] = (fit->offset & ~0x3u) | type;
          any_staged = true;
          if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
          ++static_vb_hits_local_;
          continue;
        }
        if (out_any_dynamic) *out_any_dynamic = true;
        if (src) {
          cached_fp = FastBufferFingerprint(src, byte_size);
          have_fp = true;
          if (cached_fp == fit->fingerprint) {
            fetch_dwords_48x4[vf * 2 + 0] = (fit->offset & ~0x3u) | type;
            any_staged = true;
            if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
            ++static_vb_hits_local_;
            continue;
          }
          // Buffer mutated within the same frame: permanently blacklist from static promotion!
          if (byte_size >= 4096u) {
            auto& st = vb_stability_[cache_key];
            st.mutated = true;
            st.stable_frames = 0;
            st.fingerprint = cached_fp;
            st.last_seen_frame = frame_number_;
          }
        }
      }

      if (!src) continue;

      // 2. Check persistent 96 MiB static VB pool with adaptive-decay full-CRC32C validation:
      //    newly promoted buffers check every frame; proven-static meshes (>=16
      //    unchanged frames) revalidate every 16..32 frames via fast_static_vb_!
      if (auto sit = static_vb_cache_.find(cache_key); sit != static_vb_cache_.end()) {
        bool still_valid = true;
        const uint64_t interval =
            (sit->second.unchanged_checks < 2u)
                ? 1ULL
                : ((sit->second.unchanged_checks < 6u) ? 16ULL : 32ULL);
        if (frame_number_ >= sit->second.last_checked_frame + interval) {
          const uint64_t fp = have_fp ? cached_fp : FastBufferFingerprint(src, byte_size);
          cached_fp = fp;
          have_fp = true;
          sit->second.last_checked_frame = frame_number_;
          if (fp != sit->second.fingerprint) {
            still_valid = false;
            if (sve.gen == static_vb_fast_gen_ && sve.key == cache_key) {
              sve.gen = 0;
            }
            static_vb_cache_.erase(sit);
            // Evicted due to content mutation -> blacklist from future static promotion
            // so dynamic ring buffers (UI/minimap/particles) never get re-promoted!
            auto& st = vb_stability_[cache_key];
            st.mutated = true;
            st.stable_frames = 0;
            st.fingerprint = fp;
            st.last_seen_frame = frame_number_;
          } else if (sit->second.unchanged_checks < 65000u) {
            ++sit->second.unchanged_checks;
          }
        }
        if (still_valid) {
          const uint32_t off = sit->second.offset;
          const uint64_t next_interval =
              (sit->second.unchanged_checks < 2u)
                  ? 1ULL
                  : ((sit->second.unchanged_checks < 6u) ? 16ULL : 32ULL);
          sve.gen = static_vb_fast_gen_;
          sve.offset = off;
          sve.key = cache_key;
          sve.valid_until_frame = sit->second.last_checked_frame + next_interval;
          PutFrameVb(cache_key, FrameVbEntry{off, sit->second.fingerprint, true});
          fetch_dwords_48x4[vf * 2 + 0] = (off & ~0x3u) | type;
          any_staged = true;
          if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
          ++static_vb_hits_local_;
          continue;
        }
      }

      // 3. Track stability for larger mesh buffers (>= 4 KiB): require 6 consecutive
      //    identical full-CRC32C frames AND zero prior mutations so double/triple-buffered
      //    UI/minimap/particle rings are never misclassified as static!
      const uint64_t fp = have_fp ? cached_fp : FastBufferFingerprint(src, byte_size);
      uint32_t staged_off = UINT32_MAX;
      bool promoted_static = false;
      if (byte_size >= 4096u && !static_vtx_reset_pending_) {
        auto& st = vb_stability_[cache_key];
        if (!st.mutated) {
          if (st.last_seen_frame == 0) {
            st.fingerprint = fp;
            st.stable_frames = 1;
            st.last_seen_frame = frame_number_;
          } else if (st.fingerprint != fp) {
            // Content changed at the same (guest_addr, byte_size) -> dynamic buffer!
            st.mutated = true;
            st.stable_frames = 0;
            st.fingerprint = fp;
            st.last_seen_frame = frame_number_;
          } else if (st.last_seen_frame != frame_number_) {
            if (st.last_seen_frame + 1ULL == frame_number_) {
              ++st.stable_frames;
            } else {
              st.stable_frames = 1;
            }
            st.last_seen_frame = frame_number_;
          }
          constexpr uint32_t kNeedStableFrames = 6u;
          if (!st.mutated && st.stable_frames >= kNeedStableFrames) {
            const uint32_t aligned = AlignUpU32(static_vtx_cursor_, 16u);
            if (aligned + byte_size <= static_vtx_size_) {
              std::memcpy(vtx_cpu_ + aligned, src, byte_size);
              staged_off = aligned;
              static_vtx_cursor_ = aligned + byte_size;
              static_vb_cache_.emplace(cache_key, StaticVbEntry{staged_off, fp, frame_number_});
              ++dyn_vb_copies_local_;
              promoted_static = true;
            } else {
              static_vtx_reset_pending_ = true;
            }
          }
        }
      }

      // 4. Otherwise stage into this frame's double-buffered dynamic slice.
      if (staged_off == UINT32_MAX) {
        if (out_any_dynamic) *out_any_dynamic = true;
        const uint32_t aligned = AlignUpU32(dyn_vtx_cursor_, 16u);
        if (aligned + byte_size > dyn_vtx_per_frame_) {
          // Never leave a raw Xbox 360 physical address in XeFetchConstants (would
          // out-of-bounds fault Maxwell on our 72 MiB SSBO!); zero size instead.
          ++dyn_vb_overflow_count_;
          fetch_dwords_48x4[vf * 2 + 0] = type;
          fetch_dwords_48x4[vf * 2 + 1] = 0u;
          any_staged = true;
          if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
          if (out_any_restaged) *out_any_restaged = true;
          continue;
        }
        staged_off = dyn_vtx_slice_off_ + aligned;
        std::memcpy(vtx_cpu_ + staged_off, src, byte_size);
        dyn_vtx_cursor_ = aligned + byte_size;
        ++dyn_vb_copies_local_;
      }

      if (out_any_restaged) *out_any_restaged = true;
      PutFrameVb(cache_key, FrameVbEntry{staged_off, fp, promoted_static});
      fetch_dwords_48x4[vf * 2 + 0] = (staged_off & ~0x3u) | type;
      any_staged = true;
      if (out_rewritten_tex_mask) *out_rewritten_tex_mask |= (1u << (vf / 3u));
    }
  }
  return any_staged;
}

DkGpuAddr Deko3dCommandProcessor::StageIndexBuffer(
    const IndexBufferInfo& ib_info, uint32_t index_count, bool expand_quads,
    bool normalize_reset, uint32_t guest_reset_index,
    DkIdxFormat* out_fmt, uint32_t* out_count) {
  if (!ib_cpu_ || index_count == 0) return 0;
  const bool is_32 = (ib_info.format == xenos::IndexFormat::kInt32);
  const uint32_t elem_sz = is_32 ? 4u : 2u;
  const uint32_t guest_bytes = index_count * elem_sz;

  const uint8_t* guest_ib = nullptr;
  if (memory_) {
    const uint32_t phys_off = ib_info.guest_base & 0x1FFFFFFFu;
    if (phys_off + guest_bytes > 0x20000000u) return 0;
    guest_ib = memory_->TranslatePhysical(ib_info.guest_base);
  } else if (test_phys_base_ && ib_info.guest_base + guest_bytes <= test_phys_size_) {
    guest_ib = test_phys_base_ + ib_info.guest_base;
  }
  if (!guest_ib) return 0;

  const bool do_quads = expand_quads && index_count >= 4u;
  const uint32_t out_indices = do_quads ? ((index_count / 4u) * 6u) : index_count;
  const uint32_t out_bytes = out_indices * (do_quads ? 4u : elem_sz);
  *out_fmt = (do_quads || is_32) ? DkIdxFormat_Uint32 : DkIdxFormat_Uint16;
  *out_count = out_indices;

  // Normalize non-canonical Xenos primitive restart indices (e.g. FH1's 24-bit
  // 0x00FFFFFF in 32-bit spinning wheel/rim/tire IBs!) to canonical 0xFFFFFFFF
  // (32-bit) / 0xFFFF (16-bit), which works identically on both Tegra X1 Maxwell
  // hardware and Vulkan backends (which only restart on 0xFFFF / 0xFFFFFFFF!).
  const bool need_replace_32 =
      !do_quads && is_32 && normalize_reset && (guest_reset_index != 0xFFFFFFFFu);
  const bool need_replace_16 =
      !do_quads && !is_32 && normalize_reset && (guest_reset_index < 0xFFFFu);
  const uint32_t key_norm_reset =
      (need_replace_32 || need_replace_16) ? guest_reset_index : 0xFFFFFFFFu;

  const IbKey key{ib_info.guest_base, index_count, key_norm_reset,
                  static_cast<uint8_t>(is_32 ? 1 : 0),
                  static_cast<uint8_t>(ib_info.endianness),
                  static_cast<uint8_t>(do_quads ? 1 : 0)};

  // 0. Direct-mapped cross-frame L1 static IB cache (~4 ns, zero unordered_map,
  //    zero hashing on 31/32 frames!).
  const uint32_t si_idx = static_cast<uint32_t>(IbKeyHash{}(key)) & (kStaticFastTableSize - 1u);
  auto& sie = fast_static_ib_[si_idx];
  if (sie.gen == static_ib_fast_gen_ && sie.key == key &&
      frame_number_ < sie.valid_until_frame) {
    ++static_ib_hits_local_;
    return sie.gpu_addr;
  }

  // 1. Flat open-addressed per-frame IB cache hit (zero malloc, L1-resident).
  uint64_t cached_fp = 0;
  bool have_fp = false;
  if (FrameIbEntry* fit = FindFrameIb(key)) {
    if (fit->is_static) {
      ++static_ib_hits_local_;
      return fit->gpu_addr;
    }
    cached_fp = FastBufferFingerprint(guest_ib, guest_bytes);
    have_fp = true;
    if (cached_fp == fit->fingerprint) {
      ++static_ib_hits_local_;
      return fit->gpu_addr;
    }
    if (guest_bytes >= 512u) {
      auto& st = ib_stability_[key];
      st.mutated = true;
      st.stable_frames = 0;
      st.fingerprint = cached_fp;
      st.last_seen_frame = frame_number_;
    }
  }

  // 2. Persistent static IB cache hit with adaptive-decay full-CRC32C validation.
  if (auto sit = static_ib_cache_.find(key); sit != static_ib_cache_.end()) {
    bool ok = true;
    const uint64_t interval =
        (sit->second.unchanged_checks < 2u)
            ? 1ULL
            : ((sit->second.unchanged_checks < 6u) ? 16ULL : 32ULL);
    if (frame_number_ >= sit->second.last_checked_frame + interval) {
      const uint64_t fp = have_fp ? cached_fp : FastBufferFingerprint(guest_ib, guest_bytes);
      cached_fp = fp;
      have_fp = true;
      sit->second.last_checked_frame = frame_number_;
      if (fp != sit->second.fingerprint) {
        ok = false;
        if (sie.gen == static_ib_fast_gen_ && sie.key == key) {
          sie.gen = 0;
        }
        static_ib_cache_.erase(sit);
        auto& st = ib_stability_[key];
        st.mutated = true;
        st.stable_frames = 0;
        st.fingerprint = fp;
        st.last_seen_frame = frame_number_;
      } else if (sit->second.unchanged_checks < 65000u) {
        ++sit->second.unchanged_checks;
      }
    }
    if (ok) {
      const uint64_t next_interval =
          (sit->second.unchanged_checks < 2u)
              ? 1ULL
              : ((sit->second.unchanged_checks < 6u) ? 16ULL : 32ULL);
      sie.gen = static_ib_fast_gen_;
      sie.key = key;
      sie.gpu_addr = sit->second.gpu_addr;
      sie.valid_until_frame = sit->second.last_checked_frame + next_interval;
      PutFrameIb(key, FrameIbEntry{sit->second.gpu_addr, sit->second.fingerprint, true});
      ++static_ib_hits_local_;
      return sit->second.gpu_addr;
    }
  }

  // Decide destination: static IB pool (if stable >= 6 frames & never mutated) or dynamic slice.
  uint8_t* dst_cpu = nullptr;
  DkGpuAddr dst_gpu = 0;
  bool promoted_static = false;
  const uint64_t fp = have_fp ? cached_fp : FastBufferFingerprint(guest_ib, guest_bytes);

  if (guest_bytes >= 512u && !static_ib_reset_pending_) {
    auto& st = ib_stability_[key];
    if (!st.mutated) {
      if (st.last_seen_frame == 0) {
        st.fingerprint = fp;
        st.stable_frames = 1;
        st.last_seen_frame = frame_number_;
      } else if (st.fingerprint != fp) {
        st.mutated = true;
        st.stable_frames = 0;
        st.fingerprint = fp;
        st.last_seen_frame = frame_number_;
      } else if (st.last_seen_frame != frame_number_) {
        if (st.last_seen_frame + 1ULL == frame_number_) {
          ++st.stable_frames;
        } else {
          st.stable_frames = 1;
        }
        st.last_seen_frame = frame_number_;
      }
      if (!st.mutated && st.stable_frames >= 6u) {
        const uint32_t aligned = AlignUpU32(static_ib_cursor_, 16u);
        if (aligned + out_bytes <= static_ib_size_) {
          dst_cpu = ib_cpu_ + aligned;
          dst_gpu = ib_gpu_ + aligned;
          static_ib_cursor_ = aligned + out_bytes;
          promoted_static = true;
        } else {
          static_ib_reset_pending_ = true;
        }
      }
    }
  }

  if (!dst_cpu) {
    const uint32_t aligned = AlignUpU32(dyn_ib_cursor_, 16u);
    if (aligned + out_bytes <= dyn_ib_per_frame_) {
      const uint32_t off = dyn_ib_slice_off_ + aligned;
      dst_cpu = ib_cpu_ + off;
      dst_gpu = ib_gpu_ + off;
      dyn_ib_cursor_ = aligned + out_bytes;
    } else {
      UploadAlloc up = slab_pool_.AllocUpload(out_bytes, 16u);
      if (!up.valid()) return 0;
      dst_cpu = static_cast<uint8_t*>(up.cpu_ptr);
      dst_gpu = up.gpu_addr;
    }
  }

  if (do_quads) {
    const uint32_t num_quads = index_count / 4u;
    auto* dst = reinterpret_cast<uint32_t*>(dst_cpu);
    for (uint32_t q = 0; q < num_quads; ++q) {
      uint32_t qi[4];
      if (is_32) {
        const auto* src = reinterpret_cast<const uint32_t*>(guest_ib) + q * 4u;
        for (uint32_t k = 0; k < 4; ++k) qi[k] = xenos::GpuSwap(src[k], ib_info.endianness);
      } else {
        const auto* src = reinterpret_cast<const uint16_t*>(guest_ib) + q * 4u;
        for (uint32_t k = 0; k < 4; ++k) qi[k] = xenos::GpuSwap(src[k], ib_info.endianness);
      }
      dst[q * 6 + 0] = qi[0];
      dst[q * 6 + 1] = qi[1];
      dst[q * 6 + 2] = qi[2];
      dst[q * 6 + 3] = qi[0];
      dst[q * 6 + 4] = qi[2];
      dst[q * 6 + 5] = qi[3];
    }
  } else if (is_32) {
    auto* dst32 = reinterpret_cast<uint32_t*>(dst_cpu);
    const auto* src32 = reinterpret_cast<const uint32_t*>(guest_ib);
    CopySwapIndices32(dst32, src32, index_count, ib_info.endianness);
    if (need_replace_32) {
      const uint32_t target24 = guest_reset_index & xenos::kVertexIndexMask;
      for (uint32_t i = 0; i < index_count; ++i) {
        const uint32_t v24 = dst32[i] & xenos::kVertexIndexMask;
        dst32[i] = (v24 == target24) ? 0xFFFFFFFFu : v24;
      }
    }
  } else {
    auto* dst16 = reinterpret_cast<uint16_t*>(dst_cpu);
    const auto* src16 = reinterpret_cast<const uint16_t*>(guest_ib);
    CopySwapIndices16(dst16, src16, index_count, ib_info.endianness);
    if (need_replace_16) {
      const uint16_t target16 = static_cast<uint16_t>(guest_reset_index);
      for (uint32_t i = 0; i < index_count; ++i) {
        if (dst16[i] == target16) dst16[i] = 0xFFFFu;
      }
    }
  }

  ++dyn_ib_swaps_local_;
  if (promoted_static) {
    static_ib_cache_.emplace(key, StaticIbEntry{dst_gpu, fp, frame_number_});
  }
  PutFrameIb(key, FrameIbEntry{dst_gpu, fp, promoted_static});
  return dst_gpu;
}

void Deko3dCommandProcessor::UploadPackedFloatConstants(
    DkStage stage, uint32_t ubo_slot, uint32_t base_reg_index, const DkpkEntry& entry) {
  const uint32_t raw_cnt = std::min<uint32_t>(entry.float_const_count, 256u);
  if (raw_cnt == 0) return;

  const uint32_t payload_bytes = raw_cnt * 16u;
  const uint32_t ubo_bytes = AlignUpU32(payload_bytes, DK_UNIFORM_BUF_ALIGNMENT);
  UploadAlloc fc = slab_pool_.AllocUpload(ubo_bytes, DK_UNIFORM_BUF_ALIGNMENT);
  if (!fc.valid()) return;

  const uint32_t* reg_base = &register_file_->values[base_reg_index];
  const bool has_bitmap =
      !(entry.flags & kDkpkFlagFloatDynamic) &&
      ((entry.float_bitmap[0] | entry.float_bitmap[1] |
        entry.float_bitmap[2] | entry.float_bitmap[3]) != 0ULL);

  // When deko3d_skip_dead_velocity skips FH1's 640x360 velocity buffer passes,
  // 0x1CA95000 remains zero (0.0 -> signed -1.0 max diagonal smear!). Zeroing
  // FinalComposite's motion-blur scale float activates Pass 25's 1-tap fast
  // path (crystal-sharp 720p visuals + 6x fewer 1280x720 HDR fetches!).
  uint32_t zero_vel_slot = UINT32_MAX;
  if (velocity_skip_enabled_ && stage == DkStage_Fragment) {
    if (entry.ucode_hash == 0x614588022744BF6BULL && raw_cnt > 10u) {
      zero_vel_slot = 10u;
    } else if (entry.ucode_hash == 0xFCC1E477D4363AF8ULL && raw_cnt > 6u) {
      zero_vel_slot = 6u;
    }
  }

  if (direct_ubo_enabled_) {
    // Pack directly into write-only UploadAlloc (eliminates stack packed_buf
    // copy, inline command-buffer bloat, and Maxwell 3D PipeNop stalls!).
    auto* dst = static_cast<uint8_t*>(fc.cpu_ptr);
    if (!has_bitmap) {
      std::memcpy(dst, reg_base, payload_bytes);
    } else {
      uint32_t packed_idx = 0;
      for (uint32_t blk = 0; blk < 4u; ++blk) {
        uint64_t bits = entry.float_bitmap[blk];
        if (!bits) continue;
        uint32_t bit = 0;
        while (rex::bit_scan_forward(bits, &bit)) {
          bits &= bits - 1ULL;
          if (packed_idx >= raw_cnt) break;
          const uint32_t c_idx = blk * 64u + bit;
          std::memcpy(dst + packed_idx * 16u, reg_base + c_idx * 4u, 16u);
          ++packed_idx;
        }
      }
    }
    if (zero_vel_slot != UINT32_MAX) {
      const uint32_t zero_f = 0u;
      std::memcpy(dst + zero_vel_slot * 16u, &zero_f, 4u);
    }
  } else {
    alignas(16) uint8_t packed_buf[256u * 16u];
    const void* push_src = reg_base;
    if (has_bitmap) {
      uint32_t packed_idx = 0;
      for (uint32_t blk = 0; blk < 4u; ++blk) {
        uint64_t bits = entry.float_bitmap[blk];
        if (!bits) continue;
        uint32_t bit = 0;
        while (rex::bit_scan_forward(bits, &bit)) {
          bits &= bits - 1ULL;
          if (packed_idx >= raw_cnt) break;
          const uint32_t c_idx = blk * 64u + bit;
          std::memcpy(packed_buf + packed_idx * 16u, reg_base + c_idx * 4u, 16u);
          ++packed_idx;
        }
      }
      push_src = packed_buf;
    } else if (zero_vel_slot != UINT32_MAX) {
      std::memcpy(packed_buf, reg_base, payload_bytes);
      push_src = packed_buf;
    }
    if (zero_vel_slot != UINT32_MAX) {
      const uint32_t zero_f = 0u;
      std::memcpy(packed_buf + zero_vel_slot * 16u, &zero_f, 4u);
    }
    constexpr uint32_t kMaxPushChunk = 2048u;
    const auto* push_bytes = static_cast<const uint8_t*>(push_src);
    for (uint32_t off = 0; off < payload_bytes; off += kMaxPushChunk) {
      const uint32_t chunk = std::min(kMaxPushChunk, payload_bytes - off);
      dkCmdBufPushConstants(cmdbuf_, fc.gpu_addr, ubo_bytes, off, chunk, push_bytes + off);
    }
  }
  dkCmdBufBindUniformBuffer(cmdbuf_, stage, ubo_slot, fc.gpu_addr, ubo_bytes);
  ++ubo_uploads_emitted_local_;
}

void Deko3dCommandProcessor::BindPipelineStates(
    const draw_util::ViewportInfo& vp_info,
    const draw_util::Scissor& scissor,
    reg::RB_DEPTHCONTROL dc,
    uint32_t normalized_color_mask,
    bool primitive_polygonal,
    bool disable_cull,
    float vp_untile_dx,
    float vp_untile_dy) {
  const auto& regs = *register_file_;
  rt_cache_.InvalidateCopyPipeline();

  DkViewport vp{};
  vp.x = static_cast<float>(vp_info.xy_offset[0]) + vp_untile_dx;
  vp.y = static_cast<float>(vp_info.xy_offset[1]) + vp_untile_dy;
  vp.width = static_cast<float>(std::max(vp_info.xy_extent[0], 1u));
  vp.height = static_cast<float>(std::max(vp_info.xy_extent[1], 1u));
  vp.near = vp_info.z_min;
  vp.far = vp_info.z_max;
  if (!pipe_cache_.vp_valid || std::memcmp(&pipe_cache_.vp, &vp, sizeof(vp)) != 0) {
    dkCmdBufSetViewports(cmdbuf_, 0, &vp, 1);
    pipe_cache_.vp = vp;
    pipe_cache_.vp_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  DkScissor sc{scissor.offset[0], scissor.offset[1], scissor.extent[0], scissor.extent[1]};
  if (!pipe_cache_.sc_valid || std::memcmp(&pipe_cache_.sc, &sc, sizeof(sc)) != 0) {
    dkCmdBufSetScissors(cmdbuf_, 0, &sc, 1);
    pipe_cache_.sc = sc;
    pipe_cache_.sc_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  const auto su_mode = regs.Get<reg::PA_SU_SC_MODE_CNTL>();
  DkRasterizerState rs;
  dkRasterizerStateDefaults(&rs);
  if (disable_cull || !primitive_polygonal) {
    rs.cullMode = DkFace_None;
    rs.polygonModeFront = DkPolygonMode_Fill;
    rs.polygonModeBack = DkPolygonMode_Fill;
  } else {
    if (su_mode.cull_front && su_mode.cull_back) {
      rs.cullMode = DkFace_FrontAndBack;
    } else if (su_mode.cull_front) {
      rs.cullMode = DkFace_Front;
    } else if (su_mode.cull_back) {
      rs.cullMode = DkFace_Back;
    } else {
      rs.cullMode = DkFace_None;
    }
    if (su_mode.poly_mode == xenos::PolygonModeEnable::kDualMode) {
      auto map_poly = [](xenos::PolygonType pt) -> DkPolygonMode {
        switch (pt) {
          case xenos::PolygonType::kPoints:    return DkPolygonMode_Point;
          case xenos::PolygonType::kLines:     return DkPolygonMode_Line;
          case xenos::PolygonType::kTriangles: return DkPolygonMode_Fill;
        }
        return DkPolygonMode_Fill;
      };
      rs.polygonModeFront = map_poly(su_mode.polymode_front_ptype);
      rs.polygonModeBack = map_poly(su_mode.polymode_back_ptype);
    } else {
      rs.polygonModeFront = DkPolygonMode_Fill;
      rs.polygonModeBack = DkPolygonMode_Fill;
    }
  }
  // Hardware depth bias (eliminates shadow acne & road/decal Z-fighting).
  float depth_bias_slope = 0.0f;
  float depth_bias_const = 0.0f;
  draw_util::GetPreferredFacePolygonOffset(regs, primitive_polygonal,
                                           depth_bias_slope, depth_bias_const);
  depth_bias_const *=
      (regs.Get<reg::RB_DEPTH_INFO>().depth_format == xenos::DepthRenderTargetFormat::kD24S8)
          ? draw_util::kD3D10PolygonOffsetFactorUnorm24
          : draw_util::kD3D10PolygonOffsetFactorFloat24;
  depth_bias_slope *= xenos::kPolygonOffsetScaleSubpixelUnit;
  const bool depth_bias_on = (depth_bias_const != 0.0f || depth_bias_slope != 0.0f);

  rs.frontFace = su_mode.face ? DkFrontFace_CW : DkFrontFace_CCW;
  rs.provokingVertex = su_mode.provoking_vtx_last ? DkProvokingVertex_Last
                                                  : DkProvokingVertex_First;
  rs.depthClampEnable = regs.Get<reg::PA_CL_CLIP_CNTL>().clip_disable != 0;
  rs.depthBiasEnableMask = depth_bias_on ? static_cast<uint32_t>(DkPolygonFlag_All) : 0u;
  if (!pipe_cache_.rs_valid || std::memcmp(&pipe_cache_.rs, &rs, sizeof(rs)) != 0) {
    dkCmdBufBindRasterizerState(cmdbuf_, &rs);
    pipe_cache_.rs = rs;
    pipe_cache_.rs_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  if (depth_bias_on) {
    if (!pipe_cache_.depth_bias_valid ||
        std::memcmp(&pipe_cache_.depth_bias_const, &depth_bias_const, sizeof(float)) != 0 ||
        std::memcmp(&pipe_cache_.depth_bias_slope, &depth_bias_slope, sizeof(float)) != 0) {
      dkCmdBufSetDepthBias(cmdbuf_, depth_bias_const, 0.0f, depth_bias_slope);
      pipe_cache_.depth_bias_const = depth_bias_const;
      pipe_cache_.depth_bias_slope = depth_bias_slope;
      pipe_cache_.depth_bias_valid = true;
      ++state_binds_emitted_local_;
    } else {
      ++state_binds_skipped_local_;
    }
  }

  // Primitive restart is emitted right before DrawIndexed so it accounts for
  // index width (16-bit vs 32-bit), topology (strips/fans only), and canonical
  // 0xFFFF / 0xFFFFFFFF restart index normalization.

  DkColorWriteState cws;
  dkColorWriteStateDefaults(&cws);
  DkColorState cs;
  dkColorStateDefaults(&cs);
  DkBlendState bs[4]{};
  static constexpr Register kBlendRegs[4] = {
      XE_GPU_REG_RB_BLENDCONTROL0, XE_GPU_REG_RB_BLENDCONTROL1,
      XE_GPU_REG_RB_BLENDCONTROL2, XE_GPU_REG_RB_BLENDCONTROL3,
  };
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t rt_mask = (normalized_color_mask >> (i * 4u)) & 0xFu;
    dkColorWriteStateSetMask(&cws, i, rt_mask);
    const auto bc = regs.Get<reg::RB_BLENDCONTROL>(kBlendRegs[i]);
    dkBlendStateDefaults(&bs[i]);
    const bool blend_on =
        (rt_mask != 0) &&
        !(bc.color_srcblend == xenos::BlendFactor::kOne &&
          bc.color_destblend == xenos::BlendFactor::kZero &&
          bc.color_comb_fcn == xenos::BlendOp::kAdd &&
          bc.alpha_srcblend == xenos::BlendFactor::kOne &&
          bc.alpha_destblend == xenos::BlendFactor::kZero &&
          bc.alpha_comb_fcn == xenos::BlendOp::kAdd);
    dkColorStateSetBlendEnable(&cs, i, blend_on);
    dkBlendStateSetOps(&bs[i], MapBlendOp(bc.color_comb_fcn), MapBlendOp(bc.alpha_comb_fcn));
    dkBlendStateSetFactors(&bs[i],
                           MapBlendFactor(bc.color_srcblend), MapBlendFactor(bc.color_destblend),
                           MapBlendFactor(bc.alpha_srcblend), MapBlendFactor(bc.alpha_destblend));
  }
  const float bconst[4] = {
      regs.Get<float>(XE_GPU_REG_RB_BLEND_RED),
      regs.Get<float>(XE_GPU_REG_RB_BLEND_GREEN),
      regs.Get<float>(XE_GPU_REG_RB_BLEND_BLUE),
      regs.Get<float>(XE_GPU_REG_RB_BLEND_ALPHA),
  };
  const bool color_changed =
      !pipe_cache_.color_valid ||
      std::memcmp(&pipe_cache_.cs, &cs, sizeof(cs)) != 0 ||
      std::memcmp(&pipe_cache_.cws, &cws, sizeof(cws)) != 0 ||
      std::memcmp(pipe_cache_.bs, bs, sizeof(bs)) != 0 ||
      std::memcmp(pipe_cache_.blend_const, bconst, sizeof(bconst)) != 0;
  if (color_changed) {
    dkCmdBufBindColorState(cmdbuf_, &cs);
    dkCmdBufBindColorWriteState(cmdbuf_, &cws);
    dkCmdBufBindBlendStates(cmdbuf_, 0, bs, 4);
    dkCmdBufSetBlendConst(cmdbuf_, bconst[0], bconst[1], bconst[2], bconst[3]);
    pipe_cache_.cs = cs;
    pipe_cache_.cws = cws;
    std::memcpy(pipe_cache_.bs, bs, sizeof(bs));
    std::memcpy(pipe_cache_.blend_const, bconst, sizeof(bconst));
    pipe_cache_.color_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  DkDepthStencilState dss;
  dkDepthStencilStateDefaults(&dss);
  dss.depthTestEnable = dc.z_enable != 0;
  dss.depthWriteEnable = dc.z_write_enable != 0;
  dss.depthCompareOp = (dss.depthTestEnable || dss.depthWriteEnable)
                           ? MapCompareOp(dc.zfunc)
                           : DkCompareOp_Always;
  dss.stencilTestEnable = dc.stencil_enable != 0;
  dss.stencilFrontCompareOp = MapCompareOp(dc.stencilfunc);
  dss.stencilFrontFailOp = MapStencilOp(dc.stencilfail);
  dss.stencilFrontPassOp = MapStencilOp(dc.stencilzpass);
  dss.stencilFrontDepthFailOp = MapStencilOp(dc.stencilzfail);
  // Pass 24: Match vulkan/pipeline_cache.cpp:2791 & d3d12/pipeline_cache.cpp:2667:
  // non-polygonal primitives (kRectangleList, kPointList, lines) have NO back-face
  // stencil on Xenos! Ignoring `primitive_polygonal` caused FH1's car depth stamp
  // (VS 0x18EA40EB, kRectangleList via rect_list_gs) to evaluate stale back-face
  // stencil (`ALWAYS`) on back-facing strip triangles and stamp depth=1.0 across
  // the entire 1280x720 screen in Cockpit View, hiding the entire outside world!
  const bool stencil_backface = primitive_polygonal && (dc.backface_enable != 0);
  if (stencil_backface) {
    dss.stencilBackCompareOp = MapCompareOp(dc.stencilfunc_bf);
    dss.stencilBackFailOp = MapStencilOp(dc.stencilfail_bf);
    dss.stencilBackPassOp = MapStencilOp(dc.stencilzpass_bf);
    dss.stencilBackDepthFailOp = MapStencilOp(dc.stencilzfail_bf);
  } else {
    dss.stencilBackCompareOp = dss.stencilFrontCompareOp;
    dss.stencilBackFailOp = dss.stencilFrontFailOp;
    dss.stencilBackPassOp = dss.stencilFrontPassOp;
    dss.stencilBackDepthFailOp = dss.stencilFrontDepthFailOp;
  }
  if (!pipe_cache_.dss_valid || std::memcmp(&pipe_cache_.dss, &dss, sizeof(dss)) != 0) {
    dkCmdBufBindDepthStencilState(cmdbuf_, &dss);
    pipe_cache_.dss = dss;
    pipe_cache_.dss_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  if (dc.stencil_enable) {
    const auto srm = regs.Get<reg::RB_STENCILREFMASK>();
    const auto srm_bf = regs.Get<reg::RB_STENCILREFMASK>(XE_GPU_REG_RB_STENCILREFMASK_BF);
    const uint8_t sf[3] = {
        static_cast<uint8_t>(srm.stencilwritemask),
        static_cast<uint8_t>(srm.stencilref),
        static_cast<uint8_t>(srm.stencilmask),
    };
    const uint8_t sb[3] = {
        static_cast<uint8_t>(stencil_backface ? srm_bf.stencilwritemask : srm.stencilwritemask),
        static_cast<uint8_t>(stencil_backface ? srm_bf.stencilref : srm.stencilref),
        static_cast<uint8_t>(stencil_backface ? srm_bf.stencilmask : srm.stencilmask),
    };
    if (!pipe_cache_.stencil_valid ||
        std::memcmp(pipe_cache_.stencil_front, sf, 3) != 0 ||
        std::memcmp(pipe_cache_.stencil_back, sb, 3) != 0) {
      dkCmdBufSetStencil(cmdbuf_, DkFace_Front, sf[0], sf[1], sf[2]);
      dkCmdBufSetStencil(cmdbuf_, DkFace_Back, sb[0], sb[1], sb[2]);
      std::memcpy(pipe_cache_.stencil_front, sf, 3);
      std::memcpy(pipe_cache_.stencil_back, sb, 3);
      pipe_cache_.stencil_valid = true;
      ++state_binds_emitted_local_;
    } else {
      ++state_binds_skipped_local_;
    }
  }
}

bool Deko3dCommandProcessor::TryExecuteDepthOnlyRectClear(
    xenos::PrimitiveType prim_type,
    uint32_t index_count,
    const IndexBufferInfo* index_buffer_info,
    Deko3dShader* vs,
    const LoadedDkShader* ps_dk,
    uint32_t normalized_color_mask,
    reg::RB_DEPTHCONTROL normalized_depth_ctrl) {
  if (!vs || !memory_ || prim_type != xenos::PrimitiveType::kRectangleList ||
      index_buffer_info != nullptr || index_count < 3u || index_count > 24u ||
      (index_count % 3u) != 0u || normalized_color_mask != 0u) {
    return false;
  }
  if (!normalized_depth_ctrl.z_enable || !normalized_depth_ctrl.z_write_enable ||
      normalized_depth_ctrl.zfunc != xenos::CompareFunction::kAlways) {
    return false;
  }
  const auto& regs = *register_file_;
  const auto rb_mode = regs.Get<reg::RB_MODECONTROL>().edram_mode;
  if (rb_mode != xenos::EdramMode::kColorDepth && rb_mode != xenos::EdramMode::kDepthOnly) {
    return false;
  }
  const auto color_control = regs.Get<reg::RB_COLORCONTROL>();
  if (color_control.alpha_to_mask_enable ||
      (regs[XE_GPU_REG_PA_SC_AA_MASK] & 0xFFFFu) != 0xFFFFu) {
    return false;
  }
  if (ps_dk &&
      ((ps_dk->entry.flags & (kDkpkFlagKillsPixels | kDkpkFlagWritesDepth)) ||
       (color_control.alpha_test_enable &&
        color_control.alpha_func != xenos::CompareFunction::kAlways))) {
    return false;
  }
  const auto su_mode = regs.Get<reg::PA_SU_SC_MODE_CNTL>();
  if (su_mode.cull_front || su_mode.cull_back ||
      su_mode.poly_mode != xenos::PolygonModeEnable::kDisabled) {
    return false;
  }

  uint8_t stencil_mask = 0u;
  uint8_t stencil_ref = 0u;
  if (normalized_depth_ctrl.stencil_enable) {
    // kRectangleList is non-polygonal: only front stencil applies on Xenos.
    if (normalized_depth_ctrl.stencilfunc != xenos::CompareFunction::kAlways) {
      return false;
    }
    const auto srm = regs.Get<reg::RB_STENCILREFMASK>();
    if (normalized_depth_ctrl.stencilzpass == xenos::StencilOp::kReplace) {
      stencil_mask = static_cast<uint8_t>(srm.stencilwritemask);
      stencil_ref = static_cast<uint8_t>(srm.stencilref);
    } else if (normalized_depth_ctrl.stencilzpass == xenos::StencilOp::kZero) {
      stencil_mask = static_cast<uint8_t>(srm.stencilwritemask);
      stencil_ref = 0u;
    } else if (normalized_depth_ctrl.stencilzpass == xenos::StencilOp::kKeep) {
      stencil_mask = 0u;
    } else {
      return false;
    }
  }

  // Lightweight bounds & texture-fetch check directly on raw Xenos ucode so
  // we can invoke ShaderInterpreter without linking Shader::AnalyzeUcode.
  const uint32_t* ucode = vs->ucode_dwords();
  const size_t ucode_dwords = vs->ucode_dword_count();
  if (!ucode || ucode_dwords < 3u || (ucode_dwords % 3u) != 0u) {
    return false;
  }
  {
    const uint32_t max_slots = static_cast<uint32_t>(ucode_dwords / 3u);
    uint32_t first_exec_addr = max_slots;
    bool found_end = false;
    for (uint32_t cf_i = 0; cf_i < 64u && (cf_i >> 1) < first_exec_addr; ++cf_i) {
      const uint32_t pair_slot = cf_i >> 1;
      if (pair_slot >= max_slots) return false;
      const uint32_t* cf_pair = &ucode[3u * pair_slot];
      ucode::ControlFlowInstruction cf{};
      if (cf_i & 1u) {
        cf.dword_0 = (cf_pair[1] >> 16) | (cf_pair[2] << 16);
        cf.dword_1 = cf_pair[2] >> 16;
      } else {
        cf.dword_0 = cf_pair[0];
        cf.dword_1 = cf_pair[1] & 0xFFFFu;
      }
      const auto op = cf.opcode();
      if (op == ucode::ControlFlowOpcode::kExec ||
          op == ucode::ControlFlowOpcode::kExecEnd ||
          op == ucode::ControlFlowOpcode::kCondExec ||
          op == ucode::ControlFlowOpcode::kCondExecEnd ||
          op == ucode::ControlFlowOpcode::kCondExecPred ||
          op == ucode::ControlFlowOpcode::kCondExecPredEnd ||
          op == ucode::ControlFlowOpcode::kCondExecPredClean ||
          op == ucode::ControlFlowOpcode::kCondExecPredCleanEnd) {
        const auto& cf_exec = *reinterpret_cast<const ucode::ControlFlowExecInstruction*>(&cf);
        const uint32_t addr = cf_exec.address();
        const uint32_t cnt = cf_exec.count();
        if (addr < first_exec_addr) first_exec_addr = addr;
        if (addr + cnt > max_slots) return false;
        for (uint32_t ei = 0; ei < cnt; ++ei) {
          if ((cf_exec.sequence() >> (ei << 1)) & 0b01u) {
            const auto& fi =
                *reinterpret_cast<const ucode::FetchInstruction*>(&ucode[3u * (addr + ei)]);
            if (fi.opcode() != ucode::FetchOpcode::kVertexFetch) {
              return false;  // Texture fetch not supported in ShaderInterpreter.
            }
          }
        }
      }
      if (ucode::DoesControlFlowOpcodeEndShader(op)) {
        found_end = true;
        break;
      }
    }
    if (!found_end) return false;
  }

  class PosSink final : public ShaderInterpreter::ExportSink {
   public:
    void Export(ucode::ExportRegister export_register, const float* value,
                uint32_t value_mask) override {
      if (export_register == ucode::ExportRegister::kVSPosition) {
        for (uint32_t i = 0; i < 4u; ++i) {
          if (value_mask & (1u << i)) pos[i] = value[i];
        }
        pos_mask |= value_mask;
      } else if (export_register == ucode::ExportRegister::kVSPointSizeEdgeFlagKillVertex &&
                 (value_mask & 0b0100u) &&
                 (rex::memory::Reinterpret<uint32_t>(value[2]) & ~(UINT32_C(1) << 31))) {
        killed = true;
      }
    }
    float pos[4]{};
    uint32_t pos_mask = 0;
    bool killed = false;
  };

  const uint32_t index_offset = regs.Get<reg::VGT_INDX_OFFSET>().indx_offset;
  const uint32_t min_index = regs.Get<reg::VGT_MIN_VTX_INDX>().min_indx;
  const uint32_t max_index = regs.Get<reg::VGT_MAX_VTX_INDX>().max_indx;
  const auto vte = regs.Get<reg::PA_CL_VTE_CNTL>();
  const bool clip = !regs.Get<reg::PA_CL_CLIP_CNTL>().clip_disable;
  const float scale[3] = {
      vte.vport_x_scale_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_XSCALE) : 1.0f,
      vte.vport_y_scale_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_YSCALE) : 1.0f,
      vte.vport_z_scale_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_ZSCALE) : 1.0f,
  };
  float offset[3] = {
      vte.vport_x_offset_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_XOFFSET) : 0.0f,
      vte.vport_y_offset_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_YOFFSET) : 0.0f,
      vte.vport_z_offset_ena ? regs.Get<float>(XE_GPU_REG_PA_CL_VPORT_ZOFFSET) : 0.0f,
  };
  const auto window_offset = regs.Get<reg::PA_SC_WINDOW_OFFSET>();
  if (su_mode.vtx_window_offset_enable) {
    offset[0] += static_cast<float>(window_offset.window_x_offset);
    offset[1] += static_cast<float>(window_offset.window_y_offset);
  }
  draw_util::Scissor scissor{};
  draw_util::GetScissor(regs, scissor, true);
  if (untile_tiling_) {
    const int32_t untile_rows = -static_cast<int32_t>(window_offset.window_y_offset);
    offset[0] -= static_cast<float>(window_offset.window_x_offset);
    offset[1] += static_cast<float>(untile_rows);
    scissor.offset[0] = static_cast<uint32_t>(
        std::max<int32_t>(0, int32_t(scissor.offset[0]) - int32_t(window_offset.window_x_offset)));
    scissor.offset[1] = static_cast<uint32_t>(
        std::max<int32_t>(0, int32_t(scissor.offset[1]) + untile_rows));
  }
  const float pixel_offset =
      (regs.Get<reg::PA_SU_VTX_CNTL>().pix_center == xenos::PixelCenter::kD3DZero) ? 0.5f : 0.0f;

  ShaderInterpreter interp(regs, *memory_);
  interp.SetShader(vs->type(), ucode);
  PosSink sink;
  interp.SetExportSink(&sink);

  std::vector<Deko3dRtCache::DepthClearRect> rects;
  rects.reserve(index_count / 3u);
  bool have_z = false;
  float z_ref = 1.0f;
  for (uint32_t first = 0; first < index_count; first += 3u) {
    float corners[3][2]{};
    for (uint32_t i = 0; i < 3u; ++i) {
      sink = PosSink{};
      interp.temp_registers()[0] = static_cast<float>(
          std::min(max_index, std::max(min_index, (first + i + index_offset) & 0xFFFFFFu)));
      interp.Execute();
      if (sink.killed || (sink.pos_mask & 0b1111u) != 0b1111u) {
        return false;
      }
      float p[3] = {sink.pos[0], sink.pos[1], sink.pos[2]};
      const float w = sink.pos[3];
      if (!vte.vtx_xy_fmt || !vte.vtx_z_fmt) {
        if (!(w > 0.0f)) return false;
      }
      if (!vte.vtx_xy_fmt) {
        p[0] /= w;
        p[1] /= w;
      }
      if (!vte.vtx_z_fmt) {
        p[2] /= w;
      }
      if (clip && !(p[2] >= 0.0f && p[2] <= 1.0f)) {
        return false;
      }
      const float z_win = p[2] * scale[2] + offset[2];
      if (!std::isfinite(z_win)) return false;
      if (!have_z) {
        z_ref = z_win;
        have_z = true;
      } else if (std::fabs(z_win - z_ref) > 1e-4f) {
        return false;
      }
      for (uint32_t j = 0; j < 2u; ++j) {
        corners[i][j] = p[j] * scale[j] + offset[j];
        if (!std::isfinite(corners[i][j])) return false;
      }
    }
    float bounds[4]{};
    for (uint32_t j = 0; j < 2u; ++j) {
      const float a = corners[0][j], b = corners[1][j], c = corners[2][j];
      const bool two_vals = (a == b || b == c || a == c) && !(a == b && b == c);
      if (!two_vals) return false;
      bounds[j] = std::min({a, b, c});
      bounds[2 + j] = std::max({a, b, c});
    }
    int32_t r0[2]{}, r1[2]{};
    for (uint32_t j = 0; j < 2u; ++j) {
      const float low = bounds[j] + pixel_offset;
      const float high = bounds[2 + j] + pixel_offset;
      r0[j] = static_cast<int32_t>(std::floor(low));
      r1[j] = static_cast<int32_t>(std::ceil(high));
      if (clip) {
        const float vp_lo = offset[j] + pixel_offset - std::fabs(scale[j]);
        const float vp_hi = offset[j] + pixel_offset + std::fabs(scale[j]);
        r0[j] = std::max(r0[j], static_cast<int32_t>(std::floor(vp_lo)));
        r1[j] = std::min(r1[j], static_cast<int32_t>(std::ceil(vp_hi)));
      }
      if (scissor.extent[j] > 0) {
        r0[j] = std::max(r0[j], static_cast<int32_t>(scissor.offset[j]));
        r1[j] = std::min(r1[j], static_cast<int32_t>(scissor.offset[j] + scissor.extent[j]));
      }
      r0[j] = std::max(r0[j], 0);
      if (r1[j] < r0[j]) r1[j] = r0[j];
    }
    if (r1[0] > r0[0] && r1[1] > r0[1]) {
      rects.push_back(Deko3dRtCache::DepthClearRect{
          static_cast<uint32_t>(r0[0]), static_cast<uint32_t>(r0[1]),
          static_cast<uint32_t>(r1[0] - r0[0]), static_cast<uint32_t>(r1[1] - r0[1])});
    }
  }
  interp.SetExportSink(nullptr);
  if (!have_z) return false;
  if (rects.empty()) return true;  // Completely scissored away.

  const auto depth_info = regs.Get<reg::RB_DEPTH_INFO>();
  // Pass 29: Skip the 2 tiny 80x48 / 40x32 EDRAM tile-0 depth scratch clears
  // issued inside the dead bloom pyramid (zero visual impact when bloom skipped).
  if (bloom_skip_armed_) {
    if (depth_info.depth_base == 0u &&
        depth_info.depth_format == xenos::DepthRenderTargetFormat::kD24S8 &&
        rects.size() == 1u && rects[0].w <= 160u && rects[0].h <= 96u) {
      ++bloom_drc_skipped_local_;
      return true;
    }
    bloom_skip_armed_ = false;
  }
  const float host_depth =
      (depth_info.depth_format == xenos::DepthRenderTargetFormat::kD24FS8)
          ? std::clamp(z_ref * 0.5f, 0.0f, 1.0f)
          : std::clamp(z_ref, 0.0f, 1.0f);

  EnsureFrameBegun();
  if (!rt_cache_.ExecuteDepthOnlyRectClears(cmdbuf_, regs, rects, host_depth,
                                            stencil_mask, stencil_ref)) {
    return false;
  }
  pipe_cache_.sc_valid = false;
  pipe_cache_.pipe_memo_valid = false;
  return true;
}

bool Deko3dCommandProcessor::IssueDraw(xenos::PrimitiveType prim_type,
                                       uint32_t index_count,
                                       IndexBufferInfo* index_buffer_info,
                                       bool /*major_mode_explicit*/) {
  if (register_file_->Get<reg::RB_MODECONTROL>().edram_mode == xenos::EdramMode::kCopy) {
    return IssueCopy();
  }
  const uint64_t draw_seq = draws_issued_local_++;
  if (draw_seq == 0 && !headless_) {
    char dbuf[160];
    std::snprintf(dbuf, sizeof(dbuf), "gpu.first_draw prim=%u cnt=%u ib=%d",
                  static_cast<unsigned>(prim_type), index_count,
                  index_buffer_info ? 1 : 0);
    AppendBootLogLine(dbuf);
  }
  if (!cmdbuf_ || index_count == 0) return true;
  const uint64_t rec_cpu_t0 = armGetSystemTick();
  struct RecCpuGuard {
    uint64_t t0;
    uint64_t* accum;
    ~RecCpuGuard() { *accum += (armGetSystemTick() - t0); }
  } rec_cpu_guard{rec_cpu_t0, &perf_window_rec_cpu_ticks_};

  auto* vs = static_cast<Deko3dShader*>(active_vertex_shader_);
  auto* ps = static_cast<Deko3dShader*>(active_pixel_shader_);
  const LoadedDkShader* vs_dk = (vs && vs->has_dksh()) ? vs->dk_shader() : nullptr;
  const LoadedDkShader* ps_dk = (ps && ps->has_dksh()) ? ps->dk_shader() : nullptr;

  const auto& regs = *register_file_;
  // Single-pass FH1 predicated untiling: drop Tile 1/2 duplicate 3D draws in O(1)
  // because Tile 0 already rendered all bins across the full untiled screen height!
  // Uses DrawTilingPass() (snapshotted on decoder thread into DrawRecord) so
  // split-thread recording never races with decoder PM4_SET_BIN_SELECT updates.
  const auto window_offset = regs.Get<reg::PA_SC_WINDOW_OFFSET>();
  const int32_t tiling_pass = DrawTilingPass();
  if (untile_tiling_ && window_offset.window_y_offset != 0 && tiling_pass != 0) {
    ++untile_skipped_draws_;
    return true;
  }

  const uint32_t ps_rt_mask =
      ps_dk ? ((ps_dk->entry.flags & kDkpkFlagColorTargetMask) >> kDkpkFlagColorTargetShift)
            : 0u;
  const uint32_t normalized_color_mask =
      draw_util::GetNormalizedColorMask(regs, ps_rt_mask ? ps_rt_mask : 0xFu);
  auto normalized_depth_ctrl = draw_util::GetNormalizedDepthControl(regs);
  draw_util::ApplyFh1GlowDepthTest(regs, normalized_color_mask, normalized_depth_ctrl);

  // Pass 24: Hardware-execute Xenos depth-only kRectangleList clears (such as
  // D3D9's runtime clear VS 0x1E6883FCCDE1F688, which is NOT in disc .fxobj
  // packs!) via ShaderInterpreter BEFORE checking `if (!vs_dk)`! Fixes:
  //   1) Shadow-map atlas clears at tile 720 (4x D24S8 -> 1x 1040x1024 D24S8),
  //   2) Night/race tile-720 4x D24S8 (depth=1, stencil=0xFF) -> 8_8_8_8 color
  //      0xFFFFFFFF EDRAM alias (eliminates dusk/night cyan road & green hills!),
  //   3) Z-prepass / shadow-cascade depth-stencil clears at tile 0.
  if (prim_type == xenos::PrimitiveType::kRectangleList &&
      normalized_color_mask == 0u &&
      normalized_depth_ctrl.z_enable && normalized_depth_ctrl.z_write_enable &&
      normalized_depth_ctrl.zfunc == xenos::CompareFunction::kAlways) {
    if (TryExecuteDepthOnlyRectClear(prim_type, index_count, index_buffer_info, vs, ps_dk,
                                     normalized_color_mask, normalized_depth_ctrl)) {
      return true;
    }
  }

  if (!vs_dk) {
    if (cockpit_trace_state_ == 2) ++cockpit_unmatched_skips_;
    return true;
  }

  const bool primitive_polygonal = draw_util::IsPrimitivePolygonal(false, prim_type);

  // Pass 23: Drop no-op draws (depth, stencil, and all color writes disabled,
  // matching d3d12/command_processor.cpp:2386; FH1 emits hundreds per frame!).
  if (!normalized_depth_ctrl.z_enable && !normalized_depth_ctrl.stencil_enable &&
      normalized_color_mask == 0u) {
    ++noop_draws_skipped_;
    return true;
  }

  // Pass 29/30: Dead Bloom Pyramid Draw Elision (when disable_bloom=true and
  // armed immediately after the 32x32 k_32_FLOAT CPU auto-exposure readback).
  if (bloom_skip_armed_) {
    const bool bloom_d_used =
        normalized_depth_ctrl.z_enable != 0 ||
        normalized_depth_ctrl.z_write_enable != 0 ||
        normalized_depth_ctrl.stencil_enable != 0 ||
        (ps_dk && (ps_dk->entry.flags & kDkpkFlagWritesDepth) != 0);
    const auto c0_b = regs.Get<reg::RB_COLOR_INFO>(XE_GPU_REG_RB_COLOR_INFO);
    const bool bloom_prim_ok =
        (prim_type == xenos::PrimitiveType::kRectangleList ||
         prim_type == xenos::PrimitiveType::kTriangleList ||
         prim_type == xenos::PrimitiveType::kTriangleStrip ||
         prim_type == xenos::PrimitiveType::kQuadList);
    const bool bloom_mask_ok =
        ((normalized_color_mask & ~0xFu) == 0u) && ((normalized_color_mask & 0x7u) == 0x7u);
    const bool is_bloom_quad =
        bloom_prim_ok &&
        index_count <= 48u &&
        bloom_mask_ok &&
        !bloom_d_used &&
        c0_b.color_base == 0u &&
        xenos::GetStorageColorFormat(c0_b.color_format) ==
            xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT &&
        bloom_skip_draws_cur_ < 13u;
    if (is_bloom_quad) {
      ++bloom_skip_draws_cur_;
      ++bloom_draws_skipped_local_;
      return true;
    }
    if (!headless_ && !bloom_disarm_logged_ && bloom_skip_draws_cur_ == 0u) {
      bloom_disarm_logged_ = true;
      char bbuf[256];
      std::snprintf(bbuf, sizeof(bbuf),
                    "[deko3d-bloom] disarm.draw f=%llu prim=%u cnt=%u mask=0x%x d=%d "
                    "c0=(b=%u raw=%u->%u) ps=0x%016llX",
                    static_cast<unsigned long long>(frame_number_),
                    static_cast<unsigned>(prim_type), index_count, normalized_color_mask,
                    bloom_d_used ? 1 : 0,
                    static_cast<unsigned>(c0_b.color_base),
                    static_cast<unsigned>(c0_b.color_format),
                    static_cast<unsigned>(xenos::GetStorageColorFormat(c0_b.color_format)),
                    static_cast<unsigned long long>(ps_dk ? ps_dk->entry.ucode_hash : 0ULL));
      fh1_switch_boot_log_line(bbuf);
    }
    bloom_skip_armed_ = false;
  }

  // Pass 31: Ensure BeginFrame() has refreshed per-frame toggles (including
  // velocity_skip_enabled_ & bloom_skip_enabled_) before the dead-velocity
  // fast-skip check on frame-start draws.
  if (!frame_recording_) {
    EnsureFrameBegun();
    rec_cpu_guard.t0 = armGetSystemTick();
  }

  // Pass 31: Dead Motion-Blur Velocity Pass Elision (when disable_motion_blur=true,
  // FinalComposite's Pass 25 fast path skips all velocity reads, so FH1's 2x 640x360
  // velocity producer/dilator passes 0xE68FE55ECD482EC5 & 0xECE830AC0333767F are 100% dead!).
  if (velocity_skip_enabled_ && ps_dk &&
      (ps_dk->entry.ucode_hash == 0xE68FE55ECD482EC5ULL ||
       ps_dk->entry.ucode_hash == 0xECE830AC0333767FULL)) {
    const bool vel_d_used =
        normalized_depth_ctrl.z_enable != 0 ||
        normalized_depth_ctrl.z_write_enable != 0 ||
        normalized_depth_ctrl.stencil_enable != 0;
    const auto c0_v = regs.Get<reg::RB_COLOR_INFO>(XE_GPU_REG_RB_COLOR_INFO);
    if (!vel_d_used && index_count <= 6u && c0_v.color_base == 0u &&
        xenos::GetStorageColorFormat(c0_v.color_format) ==
            xenos::ColorRenderTargetFormat::k_8_8_8_8) {
      velocity_resolve_skip_pending_ = true;
      ++velocity_draws_skipped_local_;
      return true;
    }
  }
  velocity_resolve_skip_pending_ = false;

  // Keep the pixel shader whenever coverage depends on alpha (alpha-test or
  // alpha-to-mask, which execute inside PS via kSysFlag_AlphaPassIf* even when
  // Xenos ucode has no explicit kill op), otherwise foliage/fences/signs cast
  // solid square silhouettes in depth-only Z-prepass & shadow maps!
  // Pass 23/31 6-Way Optimal PS Dispatch:
  //   1. Depth-only opaque draws (color_mask==0, !alpha_coverage, !kills, !writes_depth)
  //      strip PS completely (2x rasterization rate).
  //   2. Depth-only alpha-tested/texkill draws (color_mask==0, !writes_depth) bind the
  //      color-stripped DepthAlpha PS (RGB PBR lighting/reflections DCE'd by uam).
  //   3. Opaque color draws (!alpha_coverage, !kills, !writes_depth) bind Early-Z PS:
  //      PS_EarlyZ_Uns (stage 4, unsigned + PWL-gamma folded out) when all used textures
  //      are unsigned and no bound RT uses k_8_8_8_8_GAMMA, else PS_EarlyZ (stage 2).
  //   4. Alpha-tested / depth-writing color draws bind PS_Std_Uns (stage 5) when all
  //      used textures are unsigned and no bound RT uses k_8_8_8_8_GAMMA, else PS_std.
  const bool alpha_coverage =
      ((ps_rt_mask ? ps_rt_mask : 1u) & 1u) &&
      draw_util::DoesCoverageDependOnAlpha(regs.Get<reg::RB_COLORCONTROL>());
  bool any_rt_gamma = false;
  if (normalized_color_mask != 0u) {
    static constexpr Register kGammaColorRegs[4] = {
        XE_GPU_REG_RB_COLOR_INFO, XE_GPU_REG_RB_COLOR1_INFO,
        XE_GPU_REG_RB_COLOR2_INFO, XE_GPU_REG_RB_COLOR3_INFO,
    };
    for (uint32_t rt_i = 0; rt_i < 4u; ++rt_i) {
      if ((normalized_color_mask & (0xFu << (rt_i * 4u))) &&
          regs.Get<reg::RB_COLOR_INFO>(kGammaColorRegs[rt_i]).color_format ==
              xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA) {
        any_rt_gamma = true;
        break;
      }
    }
  }
  auto check_ps_all_unsigned = [&](uint32_t mask) -> bool {
    const uint64_t ep = texture_cache_.cache_epoch();
    if (pipe_cache_.ps_uns_valid && pipe_cache_.ps_uns_mask == mask &&
        pipe_cache_.ps_uns_tex_epoch == ep && (pipe_cache_.ps_uns_dirty_tf & mask) == 0u) {
      return pipe_cache_.ps_uns_result;
    }
    const bool res = ArePsTexturesAllUnsigned(regs, mask);
    pipe_cache_.ps_uns_valid = true;
    pipe_cache_.ps_uns_result = res;
    pipe_cache_.ps_uns_mask = mask;
    pipe_cache_.ps_uns_tex_epoch = ep;
    pipe_cache_.ps_uns_dirty_tf &= ~mask;
    return res;
  };
  if (ps_dk && normalized_color_mask == 0 && !alpha_coverage &&
      !(ps_dk->entry.flags & (kDkpkFlagKillsPixels | kDkpkFlagWritesDepth))) {
    ps_dk = nullptr;
  } else if (ps_dk && normalized_color_mask == 0 &&
             !(ps_dk->entry.flags & kDkpkFlagWritesDepth)) {
    if (const LoadedDkShader* da = GetOrProbeDepthAlphaPs(ps)) {
      ps_dk = da;
      ++depth_alpha_draws_;
    }
  } else if (ps_dk && !alpha_coverage &&
             !(ps_dk->entry.flags & (kDkpkFlagKillsPixels | kDkpkFlagWritesDepth))) {
    const bool all_uns =
        !any_rt_gamma && check_ps_all_unsigned(ps_dk->entry.used_texture_mask);
    if (all_uns) {
      if (const LoadedDkShader* ezu = GetOrProbeEarlyZUnsignedPs(ps)) {
        ps_dk = ezu;
        ++early_z_draws_;
        ++unsigned_ps_draws_;
      } else if (const LoadedDkShader* ez = GetOrProbeEarlyZPs(ps)) {
        ps_dk = ez;
        ++early_z_draws_;
      }
    } else if (const LoadedDkShader* ez = GetOrProbeEarlyZPs(ps)) {
      ps_dk = ez;
      ++early_z_draws_;
    }
  } else if (ps_dk && !any_rt_gamma &&
             check_ps_all_unsigned(ps_dk->entry.used_texture_mask)) {
    if (const LoadedDkShader* su = GetOrProbeStdUnsignedPs(ps)) {
      ps_dk = su;
      ++unsigned_ps_draws_;
    }
  }

  EnsureFrameBegun();
  // Re-anchor rec_cpu timer after EnsureFrameBegun() so dkFenceWait sleep is
  // counted solely in fence_ms, not active recorder CPU time!
  rec_cpu_guard.t0 = armGetSystemTick();

  const int32_t untile_rows = untile_tiling_ ? -int32_t(window_offset.window_y_offset) : 0;
  const uint32_t surf_pitch = regs.Get<reg::RB_SURFACE_INFO>().surface_pitch;
  const bool untile_first_tile =
      untile_tiling_ && untile_select_all_ && (tiling_pass == 0) &&
      (surf_pitch >= 640u);
  const uint32_t full_untile_h = fh1_scene_height() ? fh1_scene_height() : 720u;
  const uint32_t min_rt_h =
      untile_first_tile ? full_untile_h
                        : ((untile_rows > 0) ? (static_cast<uint32_t>(untile_rows) + 256u) : 0u);

  const bool ps_writes_depth =
      ps_dk && ((ps_dk->entry.flags & kDkpkFlagWritesDepth) != 0);
  const bool need_depth =
      normalized_depth_ctrl.z_enable != 0 ||
      normalized_depth_ctrl.z_write_enable != 0 ||
      normalized_depth_ctrl.stencil_enable != 0 ||
      ps_writes_depth;
  const bool reads_depth =
      normalized_depth_ctrl.z_enable != 0 &&
      normalized_depth_ctrl.zfunc != xenos::CompareFunction::kAlways &&
      normalized_depth_ctrl.zfunc != xenos::CompareFunction::kNever;
  // Pass 28: Elide redundant ClearColorFloat -> DiscardColor when a single
  // opaque fullscreen post-process quad covers 100% of RT0's pending_clear_scissor.
  DkScissor elide_cover_sc{};
  const DkScissor* elide_cover_ptr = nullptr;
  if (rt_cache_.pending_clear_count() > 0u &&
      prim_type == xenos::PrimitiveType::kRectangleList &&
      index_count == 3u &&
      normalized_color_mask == 0xFu &&
      !need_depth && !alpha_coverage &&
      ps_dk && IsProvablyFullscreenPostPs(ps_dk->entry.ucode_hash)) {
    const auto bc0 = regs.Get<reg::RB_BLENDCONTROL>(XE_GPU_REG_RB_BLENDCONTROL0);
    const bool rt0_opaque =
        (bc0.color_srcblend == xenos::BlendFactor::kOne &&
         bc0.color_destblend == xenos::BlendFactor::kZero &&
         bc0.color_comb_fcn == xenos::BlendOp::kAdd &&
         bc0.alpha_srcblend == xenos::BlendFactor::kOne &&
         bc0.alpha_destblend == xenos::BlendFactor::kZero &&
         bc0.alpha_comb_fcn == xenos::BlendOp::kAdd);
    if (rt0_opaque) {
      draw_util::Scissor post_sc{};
      draw_util::GetScissor(regs, post_sc, true);
      if (post_sc.extent[0] > 0 && post_sc.extent[1] > 0) {
        elide_cover_sc = DkScissor{post_sc.offset[0], post_sc.offset[1],
                                   post_sc.extent[0], post_sc.extent[1]};
        elide_cover_ptr = &elide_cover_sc;
      }
    }
  }
  uint32_t rt_w = kSwapWidth, rt_h = kSwapHeight;
  bool rt_cleared_any = false;
  bool shared_depth_alias = false;
  rt_cache_.BindRenderTargets(cmdbuf_, regs, normalized_color_mask, &rt_w, &rt_h,
                              &rt_cleared_any, min_rt_h, need_depth, render_state_epoch_,
                              &shared_depth_alias, /*allow_shared_depth_alias=*/!reads_depth,
                              elide_cover_ptr);
  if (rt_cleared_any) {
    // Deferred ZCULL-safe clears set the scissor rectangle before clearing.
    pipe_cache_.sc_valid = false;
    pipe_cache_.pipe_memo_valid = false;
  }

  const bool use_rect_gs = (prim_type == xenos::PrimitiveType::kRectangleList &&
                            shader_pack_.rect_list_gs() != nullptr);
  const bool use_point_gs = (prim_type == xenos::PrimitiveType::kPointList &&
                             shader_pack_.point_sprite_gs() != nullptr);
  const bool disable_cull = use_rect_gs || use_point_gs;
  const uint8_t pipe_flags =
      static_cast<uint8_t>((primitive_polygonal ? 1u : 0u) |
                           (disable_cull ? 2u : 0u) |
                           (ps_writes_depth ? 4u : 0u) |
                           (untile_first_tile ? 8u : 0u) |
                           (shared_depth_alias ? 16u : 0u));

  // O(1) memoization of ViewportInfo + Scissor + BindPipelineStates keyed on
  // CommandProcessor::render_state_epoch_ (which ignores per-draw registers
  // and unchanged writes!).
  if (pipe_cache_.pipe_memo_valid &&
      pipe_cache_.pipe_memo_render_epoch == render_state_epoch_ &&
      pipe_cache_.pipe_memo_color_mask == normalized_color_mask &&
      pipe_cache_.pipe_memo_depth_ctrl == normalized_depth_ctrl.value &&
      pipe_cache_.pipe_memo_rt_w == rt_w &&
      pipe_cache_.pipe_memo_rt_h == rt_h &&
      pipe_cache_.pipe_memo_flags == pipe_flags) {
    state_binds_skipped_local_ += 5u;
  } else {
    draw_util::ViewportInfo vp_info{};
    // Under DkDeviceFlags_OriginUpperLeft, libdeko3d sets VIEWPORT_SCALE_Y =
    // -0.5 * vp.height (identical to Direct3D 12: clip +Y is top, window y=0 is
    // top), so origin_bottom_left MUST be true (matching d3d12/command_processor.cpp)!
    const uint32_t vp_scale = shared_depth_alias ? 2u : 1u;
    draw_util::GetHostViewportInfo(
        regs, vp_scale, vp_scale, /*origin_bottom_left=*/true, 4096, 4096,
        /*allow_reverse_z=*/true, normalized_depth_ctrl,
        /*convert_z_to_float24=*/false, /*full_float24_in_0_to_1=*/true,
        ps_writes_depth, vp_info);

    draw_util::Scissor scissor{};
    draw_util::GetScissor(regs, scissor, true);
    if (shared_depth_alias) {
      scissor.offset[0] *= 2u;
      scissor.offset[1] *= 2u;
      scissor.extent[0] *= 2u;
      scissor.extent[1] *= 2u;
    }
    float vp_untile_dx = 0.0f;
    float vp_untile_dy = 0.0f;
    if (untile_tiling_) {
      vp_untile_dx = -static_cast<float>(window_offset.window_x_offset);
      vp_untile_dy = static_cast<float>(untile_rows);
      scissor.offset[0] = static_cast<uint32_t>(
          std::max<int32_t>(0, int32_t(scissor.offset[0]) - int32_t(window_offset.window_x_offset)));
      scissor.offset[1] = static_cast<uint32_t>(
          std::max<int32_t>(0, int32_t(scissor.offset[1]) + untile_rows));
      if (untile_first_tile && full_untile_h > scissor.offset[1] + scissor.extent[1]) {
        scissor.extent[1] = full_untile_h - scissor.offset[1];
      }
    }
    if (scissor.extent[0] == 0 || scissor.extent[1] == 0) {
      scissor.offset[0] = 0;
      scissor.offset[1] = 0;
      scissor.extent[0] = rt_w;
      scissor.extent[1] = rt_h;
    }

    BindPipelineStates(vp_info, scissor, normalized_depth_ctrl, normalized_color_mask,
                       primitive_polygonal, disable_cull, vp_untile_dx, vp_untile_dy);
    pipe_cache_.cached_vp_info = vp_info;
    pipe_cache_.pipe_memo_render_epoch = render_state_epoch_;
    pipe_cache_.pipe_memo_color_mask = normalized_color_mask;
    pipe_cache_.pipe_memo_depth_ctrl = normalized_depth_ctrl.value;
    pipe_cache_.pipe_memo_rt_w = rt_w;
    pipe_cache_.pipe_memo_rt_h = rt_h;
    pipe_cache_.pipe_memo_flags = pipe_flags;
    pipe_cache_.pipe_memo_valid = true;
  }

  if (!headless_ && first_3d_trace_state_ == 3 && live_draw_trace_lines_ < 8u &&
      (untile_first_tile || window_offset.window_y_offset != 0 || tiling_pass >= 0)) {
    char dbuf[256];
    std::snprintf(dbuf, sizeof(dbuf),
                  "[deko3d-trace] draw#%u rt=%ux%u tp=%d wy=%d uft=%d vp=(%.0f,%.0f %.0fx%.0f) "
                  "sc=(%u,%u %ux%u) ndc_sy=%.2f a2m=%d",
                  frame_draws_cur_, rt_w, rt_h, tiling_pass,
                  static_cast<int>(window_offset.window_y_offset), untile_first_tile ? 1 : 0,
                  pipe_cache_.vp.x, pipe_cache_.vp.y, pipe_cache_.vp.width, pipe_cache_.vp.height,
                  pipe_cache_.sc.x, pipe_cache_.sc.y, pipe_cache_.sc.width, pipe_cache_.sc.height,
                  pipe_cache_.cached_vp_info.ndc_scale[1],
                  regs.Get<reg::RB_COLORCONTROL>().alpha_to_mask_enable ? 1 : 0);
    fh1_switch_boot_log_line(dbuf);
    ++live_draw_trace_lines_;
  }

  if (!headless_ && cockpit_trace_state_ == 2 && cockpit_draw_lines_ < 36u) {
    const auto d_dbg = regs.Get<reg::RB_DEPTH_INFO>();
    const bool is_main_scene = (d_dbg.depth_base == 1024u);
    const bool interesting =
        is_main_scene &&
        ((normalized_color_mask == 0u) ||
         (normalized_depth_ctrl.stencil_enable != 0) ||
         (prim_type == xenos::PrimitiveType::kRectangleList) ||
         (cockpit_draw_lines_ < 8u));
    if (interesting) {
      const auto c0_dbg = regs.Get<reg::RB_COLOR_INFO>(XE_GPU_REG_RB_COLOR_INFO);
      char cbuf[352];
      std::snprintf(cbuf, sizeof(cbuf),
                    "[deko3d-cockpit] draw#%u prim=%u cnt=%u vs=0x%016llX ps=0x%016llX(stg=%u) "
                    "rt=%ux%u c0=%u d=%u z=%u/%u/f%u st=%u(f%u/b%u bf=%u r=%02x/%02x) "
                    "vpz=%.2f..%.2f mask=0x%x",
                    frame_draws_cur_, static_cast<unsigned>(prim_type), index_count,
                    static_cast<unsigned long long>(vs_dk ? vs_dk->entry.ucode_hash : 0ULL),
                    static_cast<unsigned long long>(ps_dk ? ps_dk->entry.ucode_hash : 0ULL),
                    ps_dk ? static_cast<unsigned>(ps_dk->entry.stage) : 9u,
                    rt_w, rt_h,
                    static_cast<unsigned>(c0_dbg.color_base),
                    static_cast<unsigned>(d_dbg.depth_base),
                    normalized_depth_ctrl.z_enable ? 1u : 0u,
                    normalized_depth_ctrl.z_write_enable ? 1u : 0u,
                    static_cast<unsigned>(normalized_depth_ctrl.zfunc),
                    normalized_depth_ctrl.stencil_enable ? 1u : 0u,
                    static_cast<unsigned>(pipe_cache_.dss.stencilFrontCompareOp),
                    static_cast<unsigned>(pipe_cache_.dss.stencilBackCompareOp),
                    normalized_depth_ctrl.backface_enable ? 1u : 0u,
                    static_cast<unsigned>(pipe_cache_.stencil_front[1]),
                    static_cast<unsigned>(pipe_cache_.stencil_back[1]),
                    pipe_cache_.vp.near, pipe_cache_.vp.far,
                    normalized_color_mask);
      fh1_switch_boot_log_line(cbuf);
      ++cockpit_draw_lines_;
    }
  }

  // Pass 28: Interpolator-tiered Geometry Shaders (18-29 GPRs for ic<=1 vs
  // 209 GPRs previously!) + per-stage delta dkCmdBufBindShaders (skips redundant
  // TessCtrl/TessEval/GS disables & 0x8000047C resets on PS-only switches!).
  const uint32_t gs_interp_cnt =
      ps_dk ? static_cast<uint32_t>(ps_dk->entry.interpolator_count) : 0u;
  const DkShader* want_vs = &vs_dk->shader;
  const DkShader* want_gs =
      use_rect_gs ? shader_pack_.rect_list_gs(gs_interp_cnt)
                  : (use_point_gs ? shader_pack_.point_sprite_gs(gs_interp_cnt) : nullptr);
  const DkShader* want_ps = ps_dk ? &ps_dk->shader : nullptr;

  if (!pipe_cache_.valid || pipe_cache_.vs != want_vs ||
      pipe_cache_.gs != want_gs || pipe_cache_.ps != want_ps) {
    const DkShader* stages[3]{};
    uint32_t stage_cnt = 0;
    uint32_t stage_mask = 0;
    if (!pipe_cache_.valid) {
      stage_mask = DkStageFlag_Vertex | DkStageFlag_Geometry | DkStageFlag_Fragment;
      stages[stage_cnt++] = want_vs;
      if (want_gs) stages[stage_cnt++] = want_gs;
      if (want_ps) stages[stage_cnt++] = want_ps;
    } else {
      if (pipe_cache_.vs != want_vs) {
        stage_mask |= DkStageFlag_Vertex;
        stages[stage_cnt++] = want_vs;
      }
      if (pipe_cache_.gs != want_gs) {
        stage_mask |= DkStageFlag_Geometry;
        if (want_gs) stages[stage_cnt++] = want_gs;
      }
      if (pipe_cache_.ps != want_ps) {
        stage_mask |= DkStageFlag_Fragment;
        if (want_ps) stages[stage_cnt++] = want_ps;
      }
    }
    dkCmdBufBindShaders(cmdbuf_, stage_mask, stages, stage_cnt);
    pipe_cache_.vs = want_vs;
    pipe_cache_.gs = want_gs;
    pipe_cache_.ps = want_ps;
    pipe_cache_.gs_unbound_known = (want_gs == nullptr);
    pipe_cache_.ps_unbound_known = (want_ps == nullptr);
    pipe_cache_.valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  // UBO 0: Deko3dSystemConstants (Pass 25: texture_swizzles dead with HW TIC;
  // PS_EarlyZ_Uns & PS_Std_Uns fold texture_swizzled_signs to 0u -> ~95% elided!).
  const uint32_t vs_tex_mask = vs_dk->entry.used_texture_mask;
  const uint32_t ps_tex_mask = ps_dk ? ps_dk->entry.used_texture_mask : 0u;
  const bool ps_reads_signs =
      ps_dk != nullptr &&
      ps_dk->entry.stage != kDkpkStagePixelEarlyZUnsigned &&
      ps_dk->entry.stage != kDkpkStagePixelUnsigned;
  const uint32_t sys_sign_tex_mask =
      vs_tex_mask | (ps_reads_signs ? ps_tex_mask : 0u);
  const uint32_t line_loop_cnt =
      (prim_type == xenos::PrimitiveType::kLineLoop) ? index_count : 0u;
  const uint8_t sys_flags =
      static_cast<uint8_t>((primitive_polygonal ? 1u : 0u) |
                           (ps_writes_depth ? 2u : 0u) |
                           (untile_first_tile ? 4u : 0u) |
                           (fxaa_enabled_ ? 8u : 0u) |
                           (bloom_skip_enabled_ ? 16u : 0u));
  const bool sys_memo_hit =
      pipe_cache_.sys_ubo_valid &&
      pipe_cache_.sys_memo_render_epoch == render_state_epoch_ &&
      (sys_sign_tex_mask == 0u ||
       (pipe_cache_.sys_memo_sign_tex_mask == sys_sign_tex_mask &&
        (pipe_cache_.sys_sign_dirty_tf & sys_sign_tex_mask) == 0u)) &&
      pipe_cache_.sys_memo_depth_ctrl == normalized_depth_ctrl.value &&
      pipe_cache_.sys_memo_line_loop_cnt == line_loop_cnt &&
      pipe_cache_.sys_memo_prim == static_cast<uint8_t>(prim_type) &&
      pipe_cache_.sys_memo_flags == sys_flags;

  bool sys_changed = false;
  Deko3dSystemConstants sc{};
  if (!sys_memo_hit) {
    PopulateSystemConstants(sc, prim_type, index_count, pipe_cache_.cached_vp_info,
                            primitive_polygonal, sys_sign_tex_mask);
    sys_changed =
        !pipe_cache_.sys_ubo_valid ||
        std::memcmp(&pipe_cache_.sys_sc, &sc, sizeof(sc)) != 0;
  }
  if (sys_changed) {
    const uint32_t sys_sz = AlignUpU32(sizeof(sc), DK_UNIFORM_BUF_ALIGNMENT);
    UploadAlloc sys_ubo = slab_pool_.AllocUpload(sys_sz, DK_UNIFORM_BUF_ALIGNMENT);
    if (!sys_ubo.valid()) return true;
    WriteUbo(sys_ubo, &sc, sizeof(sc), sys_sz);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, kUboSystemConstants,
                              sys_ubo.gpu_addr, sys_sz);
    if (use_point_gs) {
      dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Geometry, kUboSystemConstants,
                                sys_ubo.gpu_addr, sys_sz);
    }
    if (ps_dk) {
      dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, kUboSystemConstants,
                                sys_ubo.gpu_addr, sys_sz);
    }
    pipe_cache_.sys_sc = sc;
    pipe_cache_.sys_ubo_gpu = sys_ubo.gpu_addr;
    pipe_cache_.sys_ubo_size = sys_sz;
    pipe_cache_.sys_ubo_valid = true;
    pipe_cache_.sys_bound_gs = use_point_gs;
    pipe_cache_.sys_bound_ps = (ps_dk != nullptr);
    pipe_cache_.sys_memo_render_epoch = render_state_epoch_;
    pipe_cache_.sys_memo_sign_tex_mask = sys_sign_tex_mask;
    pipe_cache_.sys_sign_dirty_tf &= ~sys_sign_tex_mask;
    pipe_cache_.sys_memo_depth_ctrl = normalized_depth_ctrl.value;
    pipe_cache_.sys_memo_line_loop_cnt = line_loop_cnt;
    pipe_cache_.sys_memo_prim = static_cast<uint8_t>(prim_type);
    pipe_cache_.sys_memo_flags = sys_flags;
    ++ubo_uploads_emitted_local_;
    ++sys_ubo_uploads_;
  } else {
    if (!sys_memo_hit) {
      pipe_cache_.sys_memo_render_epoch = render_state_epoch_;
      pipe_cache_.sys_memo_sign_tex_mask = sys_sign_tex_mask;
      pipe_cache_.sys_sign_dirty_tf &= ~sys_sign_tex_mask;
      pipe_cache_.sys_memo_depth_ctrl = normalized_depth_ctrl.value;
      pipe_cache_.sys_memo_line_loop_cnt = line_loop_cnt;
      pipe_cache_.sys_memo_prim = static_cast<uint8_t>(prim_type);
      pipe_cache_.sys_memo_flags = sys_flags;
    }
    if (use_point_gs && !pipe_cache_.sys_bound_gs) {
      dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Geometry, kUboSystemConstants,
                                pipe_cache_.sys_ubo_gpu, pipe_cache_.sys_ubo_size);
      pipe_cache_.sys_bound_gs = true;
    }
    if (ps_dk && !pipe_cache_.sys_bound_ps) {
      dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, kUboSystemConstants,
                                pipe_cache_.sys_ubo_gpu, pipe_cache_.sys_ubo_size);
      pipe_cache_.sys_bound_ps = true;
    }
    ++ubo_uploads_skipped_local_;
  }

  // UBO 1 (VS) & UBO 2 (PS): Packed float constants with Pass 25 per-vector
  // dirty-bitmask filtering (ignores writes to float constants unused by the
  // active shader in 4 bitwise ANDs!).
  if (vs_dk->entry.ubo_mask & (1u << kUboFloatVertex)) {
    bool need_vs_float = (pipe_cache_.vs_float_shader != vs_dk);
    if (!need_vs_float && pipe_cache_.vs_float_epoch != vs_float_epoch_) {
      if ((vs_dk->entry.flags & kDkpkFlagFloatDynamic) ||
          ((vs_dk->entry.float_bitmap[0] | vs_dk->entry.float_bitmap[1] |
            vs_dk->entry.float_bitmap[2] | vs_dk->entry.float_bitmap[3]) == 0ULL)) {
        need_vs_float = true;
      } else {
        const uint64_t overlap =
            (pipe_cache_.vs_float_dirty_bits[0] & vs_dk->entry.float_bitmap[0]) |
            (pipe_cache_.vs_float_dirty_bits[1] & vs_dk->entry.float_bitmap[1]) |
            (pipe_cache_.vs_float_dirty_bits[2] & vs_dk->entry.float_bitmap[2]) |
            (pipe_cache_.vs_float_dirty_bits[3] & vs_dk->entry.float_bitmap[3]);
        need_vs_float = (overlap != 0ULL);
        if (!need_vs_float) ++vs_float_dirty_skips_;
      }
    }
    if (need_vs_float) {
      UploadPackedFloatConstants(DkStage_Vertex, kUboFloatVertex,
                                 XE_GPU_REG_SHADER_CONSTANT_000_X, vs_dk->entry);
      pipe_cache_.vs_float_epoch = vs_float_epoch_;
      pipe_cache_.vs_float_shader = vs_dk;
      pipe_cache_.vs_float_dirty_bits.fill(0ULL);
    } else {
      pipe_cache_.vs_float_epoch = vs_float_epoch_;
      ++ubo_uploads_skipped_local_;
    }
  }
  if (ps_dk && (ps_dk->entry.ubo_mask & (1u << kUboFloatPixel))) {
    bool need_ps_float = (pipe_cache_.ps_float_shader != ps_dk);
    if (!need_ps_float && pipe_cache_.ps_float_epoch != ps_float_epoch_) {
      if ((ps_dk->entry.flags & kDkpkFlagFloatDynamic) ||
          ((ps_dk->entry.float_bitmap[0] | ps_dk->entry.float_bitmap[1] |
            ps_dk->entry.float_bitmap[2] | ps_dk->entry.float_bitmap[3]) == 0ULL)) {
        need_ps_float = true;
      } else {
        const uint64_t overlap =
            (pipe_cache_.ps_float_dirty_bits[0] & ps_dk->entry.float_bitmap[0]) |
            (pipe_cache_.ps_float_dirty_bits[1] & ps_dk->entry.float_bitmap[1]) |
            (pipe_cache_.ps_float_dirty_bits[2] & ps_dk->entry.float_bitmap[2]) |
            (pipe_cache_.ps_float_dirty_bits[3] & ps_dk->entry.float_bitmap[3]);
        need_ps_float = (overlap != 0ULL);
        if (!need_ps_float) ++ps_float_dirty_skips_;
      }
    }
    if (need_ps_float) {
      UploadPackedFloatConstants(DkStage_Fragment, kUboFloatPixel,
                                 XE_GPU_REG_SHADER_CONSTANT_256_X, ps_dk->entry);
      pipe_cache_.ps_float_epoch = ps_float_epoch_;
      pipe_cache_.ps_float_shader = ps_dk;
      pipe_cache_.ps_float_dirty_bits.fill(0ULL);
    } else {
      pipe_cache_.ps_float_epoch = ps_float_epoch_;
      ++ubo_uploads_skipped_local_;
    }
  }

  // UBO 3: Bool & Loop constants (elided via bool_loop_epoch_!).
  if ((vs_dk->entry.ubo_mask | (ps_dk ? ps_dk->entry.ubo_mask : 0u)) & (1u << kUboBoolLoop)) {
    if (pipe_cache_.bl_epoch != bool_loop_epoch_ ||
        (ps_dk != nullptr && !pipe_cache_.bl_bound_ps)) {
      const uint32_t bl_sz = AlignUpU32(160u, DK_UNIFORM_BUF_ALIGNMENT);
      UploadAlloc bl = slab_pool_.AllocUpload(bl_sz, DK_UNIFORM_BUF_ALIGNMENT);
      if (bl.valid()) {
        uint32_t bl_data[40]{};
        std::memcpy(bl_data, &regs.values[XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031], 32u);
        std::memcpy(bl_data + 8, &regs.values[XE_GPU_REG_SHADER_CONSTANT_LOOP_00], 128u);
        WriteUbo(bl, bl_data, sizeof(bl_data), bl_sz);
        dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, kUboBoolLoop, bl.gpu_addr, bl_sz);
        if (ps_dk) {
          dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, kUboBoolLoop, bl.gpu_addr, bl_sz);
        }
        pipe_cache_.bl_epoch = bool_loop_epoch_;
        pipe_cache_.bl_bound_ps = (ps_dk != nullptr);
        ++ubo_uploads_emitted_local_;
      }
    } else {
      ++ubo_uploads_skipped_local_;
    }
  }

  // Pass 25 UBO 4 (VS & PS independent + byte-span trimmed push constants!):
  //   - All 11,208 FH1 VS only use vf89,90,94,95 (bytes 712..768) + tf16..17,
  //     so VS pushes only 64 B instead of 768 B (12x smaller) and is NEVER
  //     dirtied by PS material texture updates (FETCH_00..15)!
  //   - All 2,259 FH1 PS only use tf0..15 (bytes 0..384), so PS pushes directly
  //     from register_file_ (zero fetch_copy memcpy) and is NEVER dirtied by VS
  //     vertex buffer updates (FETCH_29..31)!
  const uint64_t cur_tex_epoch = texture_cache_.cache_epoch();
  const bool vs_uses_fetch = (vs_dk->entry.ubo_mask & (1u << kUboFetch)) != 0u;
  if (vs_uses_fetch) {
    const uint32_t* vfb = vs_dk->entry.vertex_fetch_bitmap;
    const bool vs_vfb_dirty =
        ((pipe_cache_.vs_fetch_dirty_vf[0] & vfb[0]) |
         (pipe_cache_.vs_fetch_dirty_vf[1] & vfb[1]) |
         (pipe_cache_.vs_fetch_dirty_vf[2] & vfb[2])) != 0u;
    const bool vs_tex_dirty = (pipe_cache_.vs_fetch_dirty_tf & vs_tex_mask) != 0u;
    const bool vs_exp_stale =
        !pipe_cache_.vs_fetch_valid ||
        pipe_cache_.vs_fetch_tex_mask != vs_tex_mask ||
        vs_tex_dirty ||
        pipe_cache_.vs_fetch_exp_epoch != cur_tex_epoch;
    const uint64_t vs_exp_sig =
        vs_exp_stale ? ComputeFetchExpBiasSignature(regs, vs_tex_mask)
                     : pipe_cache_.vs_fetch_exp_sig;
    const bool vs_fetch_changed =
        !pipe_cache_.vs_fetch_valid ||
        std::memcmp(pipe_cache_.vs_fetch_vfb, vfb, 12u) != 0 ||
        pipe_cache_.vs_fetch_tex_mask != vs_tex_mask ||
        vs_vfb_dirty || vs_tex_dirty ||
        (vs_exp_sig != pipe_cache_.vs_fetch_exp_sig);
    if (vs_fetch_changed || pipe_cache_.vs_fetch_has_dynamic_vb) {
      // Compute tight dword span [min_dw, max_dw) actually read by this VS.
      uint32_t min_dw = 192u, max_dw = 0u;
      for (uint32_t w = 0; w < 3u; ++w) {
        uint32_t bits = vfb[w];
        if (!bits) continue;
        const uint32_t lo = static_cast<uint32_t>(__builtin_ctz(bits));
        const uint32_t hi = 31u - static_cast<uint32_t>(__builtin_clz(bits));
        min_dw = std::min(min_dw, (w * 32u + lo) * 2u);
        max_dw = std::max(max_dw, (w * 32u + hi + 1u) * 2u);
      }
      if (vs_tex_mask != 0u) {
        const uint32_t lo = static_cast<uint32_t>(__builtin_ctz(vs_tex_mask));
        const uint32_t hi = 31u - static_cast<uint32_t>(__builtin_clz(vs_tex_mask));
        min_dw = std::min(min_dw, lo * 6u);
        max_dw = std::max(max_dw, (hi + 1u) * 6u);
      }
      if (min_dw >= max_dw) {
        min_dw = 0u;
        max_dw = 192u;
      }
      const uint32_t push_off = (min_dw * 4u) & ~15u;
      const uint32_t push_end = std::min<uint32_t>(AlignUpU32(max_dw * 4u, 16u), 768u);
      const uint32_t push_sz = push_end - push_off;
      const uint32_t ubo_sz = AlignUpU32(push_end, DK_UNIFORM_BUF_ALIGNMENT);

      alignas(16) uint32_t fetch_copy[192];
      const uint32_t copy_dw_off = push_off >> 2;
      const uint32_t copy_dw_cnt = push_sz >> 2;
      std::memcpy(fetch_copy + copy_dw_off,
                  &regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + copy_dw_off],
                  copy_dw_cnt * sizeof(uint32_t));
      if (headless_ && copy_dw_off == 0u && copy_dw_cnt >= 2u) {
        last_draw_snap_.fetch0_raw = fetch_copy[0];
        last_draw_snap_.fetch1_raw = fetch_copy[1];
      }
      bool any_dynamic_vb = false;
      bool any_restaged_vb = false;
      StageSharedVertexBuffers(fetch_copy, vfb, &any_dynamic_vb, &any_restaged_vb, nullptr);
      if (vs_exp_sig != 0u) {
        uint32_t m = vs_tex_mask;
        while (m) {
          const uint32_t slot = static_cast<uint32_t>(__builtin_ctz(m));
          m &= m - 1u;
          const uint32_t dw3_idx = slot * 6u + 3u;
          if (dw3_idx < copy_dw_off || dw3_idx >= copy_dw_off + copy_dw_cnt) continue;
          const auto fetch = regs.GetTextureFetch(slot);
          if (fetch.type != xenos::FetchConstantType::kTexture) continue;
          const int8_t bias = texture_cache_.LookupResolvedExpBias(fetch.base_address << 12);
          if (bias != 0) {
            int32_t cur = static_cast<int32_t>((fetch_copy[dw3_idx] >> 13u) & 0x3Fu);
            if (cur & 0x20) cur -= 64;
            const int32_t patched = std::clamp(cur + static_cast<int32_t>(bias), -32, 31);
            fetch_copy[dw3_idx] = (fetch_copy[dw3_idx] & ~(0x3Fu << 13u)) |
                                  ((static_cast<uint32_t>(patched) & 0x3Fu) << 13u);
          }
        }
      }
      if (headless_ && copy_dw_off == 0u && copy_dw_cnt >= 1u) {
        last_draw_snap_.fetch0_staged = fetch_copy[0];
      }
      if (vs_fetch_changed || any_restaged_vb) {
        UploadAlloc fetch_ubo = slab_pool_.AllocUpload(ubo_sz, DK_UNIFORM_BUF_ALIGNMENT);
        if (fetch_ubo.valid()) {
          WriteUboSlice(fetch_ubo, fetch_copy + copy_dw_off, push_off, push_sz, ubo_sz);
          dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, kUboFetch,
                                    fetch_ubo.gpu_addr, ubo_sz);
          pipe_cache_.vs_fetch_valid = true;
          std::memcpy(pipe_cache_.vs_fetch_vfb, vfb, 12u);
          pipe_cache_.vs_fetch_tex_mask = vs_tex_mask;
          pipe_cache_.vs_fetch_dirty_vf[0] &= ~vfb[0];
          pipe_cache_.vs_fetch_dirty_vf[1] &= ~vfb[1];
          pipe_cache_.vs_fetch_dirty_vf[2] &= ~vfb[2];
          pipe_cache_.vs_fetch_dirty_tf &= ~vs_tex_mask;
          pipe_cache_.vs_fetch_has_dynamic_vb = any_dynamic_vb;
          pipe_cache_.vs_fetch_exp_sig = vs_exp_sig;
          pipe_cache_.vs_fetch_exp_epoch = cur_tex_epoch;
          last_vs_fetch_push_off_ = push_off;
          last_vs_fetch_push_sz_ = push_sz;
          ++ubo_uploads_emitted_local_;
          ++vs_fetch_uploads_;
        }
      } else {
        pipe_cache_.vs_fetch_has_dynamic_vb = any_dynamic_vb;
        ++ubo_uploads_skipped_local_;
      }
    } else {
      ++ubo_uploads_skipped_local_;
    }
  }

  const bool ps_uses_fetch =
      (ps_dk != nullptr) && ((ps_dk->entry.ubo_mask & (1u << kUboFetch)) != 0u) &&
      (ps_tex_mask != 0u);
  if (ps_uses_fetch) {
    const bool ps_tex_dirty = (pipe_cache_.ps_fetch_dirty_tf & ps_tex_mask) != 0u;
    const bool ps_exp_stale =
        !pipe_cache_.ps_fetch_valid ||
        ((ps_tex_mask & ~pipe_cache_.ps_fetch_covered_mask) != 0u) ||
        ps_tex_dirty ||
        pipe_cache_.ps_fetch_exp_epoch != cur_tex_epoch;
    const uint64_t ps_exp_sig =
        ps_exp_stale ? ComputeFetchExpBiasSignature(regs, ps_tex_mask)
                     : pipe_cache_.ps_fetch_exp_sig;
    const bool ps_fetch_changed =
        !pipe_cache_.ps_fetch_valid ||
        ((ps_tex_mask & ~pipe_cache_.ps_fetch_covered_mask) != 0u) ||
        ps_tex_dirty ||
        (ps_exp_sig != pipe_cache_.ps_fetch_exp_sig);
    if (ps_fetch_changed) {
      const uint32_t lo = static_cast<uint32_t>(__builtin_ctz(ps_tex_mask));
      const uint32_t hi = 31u - static_cast<uint32_t>(__builtin_clz(ps_tex_mask));
      const uint32_t push_off = (lo * 24u) & ~15u;
      const uint32_t push_end = std::min<uint32_t>(AlignUpU32((hi + 1u) * 24u, 16u), 768u);
      const uint32_t push_sz = push_end - push_off;
      const uint32_t ubo_sz = AlignUpU32(push_end, DK_UNIFORM_BUF_ALIGNMENT);
      UploadAlloc ps_fetch_ubo = slab_pool_.AllocUpload(ubo_sz, DK_UNIFORM_BUF_ALIGNMENT);
      if (ps_fetch_ubo.valid()) {
        if (ps_exp_sig == 0u) {
          const uint8_t* raw_fetch_bytes =
              reinterpret_cast<const uint8_t*>(&regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0]);
          WriteUboSlice(ps_fetch_ubo, raw_fetch_bytes + push_off, push_off, push_sz, ubo_sz);
          last_ps_fetch_patched_dw3_ = 0u;
          last_ps_fetch_exp_sig_ = 0u;
        } else {
          alignas(16) uint32_t ps_fetch_copy[192];
          const uint32_t copy_dw_off = push_off >> 2;
          const uint32_t copy_dw_cnt = push_sz >> 2;
          std::memcpy(ps_fetch_copy + copy_dw_off,
                      &regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + copy_dw_off],
                      copy_dw_cnt * sizeof(uint32_t));
          uint32_t first_patched = 0u;
          uint32_t m = ps_tex_mask;
          while (m) {
            const uint32_t slot = static_cast<uint32_t>(__builtin_ctz(m));
            m &= m - 1u;
            const uint32_t dw3_idx = slot * 6u + 3u;
            if (dw3_idx < copy_dw_off || dw3_idx >= copy_dw_off + copy_dw_cnt) continue;
            const auto fetch = regs.GetTextureFetch(slot);
            if (fetch.type != xenos::FetchConstantType::kTexture) continue;
            const int8_t bias = texture_cache_.LookupResolvedExpBias(fetch.base_address << 12);
            if (bias != 0) {
              int32_t cur = static_cast<int32_t>((ps_fetch_copy[dw3_idx] >> 13u) & 0x3Fu);
              if (cur & 0x20) cur -= 64;
              const int32_t patched = std::clamp(cur + static_cast<int32_t>(bias), -32, 31);
              ps_fetch_copy[dw3_idx] = (ps_fetch_copy[dw3_idx] & ~(0x3Fu << 13u)) |
                                       ((static_cast<uint32_t>(patched) & 0x3Fu) << 13u);
              if (first_patched == 0u) first_patched = ps_fetch_copy[dw3_idx];
            }
          }
          WriteUboSlice(ps_fetch_ubo, ps_fetch_copy + copy_dw_off, push_off, push_sz, ubo_sz);
          last_ps_fetch_patched_dw3_ = first_patched;
          last_ps_fetch_exp_sig_ = ps_exp_sig;
        }
        dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, kUboFetch,
                                  ps_fetch_ubo.gpu_addr, ubo_sz);
        pipe_cache_.ps_fetch_valid = true;
        pipe_cache_.ps_fetch_covered_mask = ps_tex_mask;
        pipe_cache_.ps_fetch_dirty_tf &= ~ps_tex_mask;
        pipe_cache_.ps_fetch_exp_sig = ps_exp_sig;
        pipe_cache_.ps_fetch_exp_epoch = cur_tex_epoch;
        last_ps_fetch_push_off_ = push_off;
        last_ps_fetch_push_sz_ = push_sz;
        ++ubo_uploads_emitted_local_;
        ++ps_fetch_uploads_;
      }
    } else {
      ++ubo_uploads_skipped_local_;
    }
  }

  // Deduplicated + per-slot dirty-bitmask memoized texture/sampler binding for VS and PS.
  const uint64_t tex_cache_epoch = texture_cache_.cache_epoch();
  auto bind_stage_textures = [&](DkStage dk_stage, const LoadedDkShader* sh,
                                 bool& memo_valid, const LoadedDkShader*& memo_sh,
                                 uint32_t& dirty_tf_mask, uint64_t& memo_tex_ep,
                                 uint32_t& cached_cnt,
                                 std::array<DkResHandle, kMaxCombinedSamplersPerStage>& cached_h) {
    if (!sh) return;
    const uint32_t sh_mask = sh->entry.used_texture_mask;
    if (memo_valid && memo_sh == sh && (dirty_tf_mask & sh_mask) == 0u &&
        memo_tex_ep == tex_cache_epoch) {
      ++state_binds_skipped_local_;
      return;
    }
    if (!sh->bindings || sh->binding_count == 0) {
      if (dk_stage == DkStage_Fragment) {
        const DkResHandle fb = texture_cache_.MakeSwapHandle(texture_cache_.fallback_image_id());
        if (cached_cnt != 1u || cached_h[0] != fb) {
          dkCmdBufBindTextures(cmdbuf_, dk_stage, 0, &fb, 1);
          cached_cnt = 1u;
          cached_h[0] = fb;
          ++state_binds_emitted_local_;
        } else {
          ++state_binds_skipped_local_;
        }
      }
      memo_valid = true;
      memo_sh = sh;
      dirty_tf_mask &= ~sh_mask;
      memo_tex_ep = tex_cache_epoch;
      return;
    }
    const uint32_t n = std::min<uint32_t>(sh->binding_count, kMaxCombinedSamplersPerStage);
    const bool skip_signed_bindings =
        (sh->entry.stage == kDkpkStagePixelEarlyZUnsigned ||
         sh->entry.stage == kDkpkStagePixelUnsigned);
    const DkResHandle fb_unused =
        texture_cache_.MakeSwapHandle(texture_cache_.fallback_image_id());
    DkResHandle handles[kMaxCombinedSamplersPerStage]{};
    const bool incremental =
        memo_valid && memo_sh == sh && memo_tex_ep == tex_cache_epoch && cached_cnt == n;
    if (incremental) {
      std::memcpy(handles, cached_h.data(), n * sizeof(DkResHandle));
      for (uint32_t i = 0; i < n; ++i) {
        const auto& b = sh->bindings[i];
        const uint32_t slot = b.fetch_constant & 31u;
        if ((dirty_tf_mask & (1u << slot)) == 0u) continue;
        if (skip_signed_bindings && b.is_signed) {
          handles[i] = fb_unused;
          continue;
        }
        const auto fetch = regs.GetTextureFetch(slot);
        handles[i] = texture_cache_.RequestCombinedHandle(cmdbuf_, fetch, b);
      }
      // If a new upload/eviction bumped cache_epoch mid-loop, refresh all slots
      // so no cached handle from before an eviction can remain stale.
      if (texture_cache_.cache_epoch() != tex_cache_epoch) {
        for (uint32_t i = 0; i < n; ++i) {
          const auto& b = sh->bindings[i];
          if (skip_signed_bindings && b.is_signed) {
            handles[i] = fb_unused;
            continue;
          }
          const auto fetch = regs.GetTextureFetch(b.fetch_constant & 31u);
          handles[i] = texture_cache_.RequestCombinedHandle(cmdbuf_, fetch, b);
        }
      }
    } else {
      for (uint32_t i = 0; i < n; ++i) {
        const auto& b = sh->bindings[i];
        if (skip_signed_bindings && b.is_signed) {
          handles[i] = fb_unused;
          continue;
        }
        const auto fetch = regs.GetTextureFetch(b.fetch_constant & 31u);
        handles[i] = texture_cache_.RequestCombinedHandle(cmdbuf_, fetch, b);
      }
    }
    if (cached_cnt != n || std::memcmp(cached_h.data(), handles, n * sizeof(DkResHandle)) != 0) {
      dkCmdBufBindTextures(cmdbuf_, dk_stage, 0, handles, n);
      cached_cnt = n;
      std::memcpy(cached_h.data(), handles, n * sizeof(DkResHandle));
      ++state_binds_emitted_local_;
    } else {
      ++state_binds_skipped_local_;
    }
    memo_valid = true;
    memo_sh = sh;
    dirty_tf_mask &= ~sh_mask;
    memo_tex_ep = texture_cache_.cache_epoch();
  };
  bind_stage_textures(DkStage_Vertex, vs_dk,
                      pipe_cache_.vs_tex_valid, pipe_cache_.vs_tex_shader,
                      pipe_cache_.vs_tex_bind_dirty_tf, pipe_cache_.vs_tex_cache_epoch,
                      pipe_cache_.vs_tex_count, pipe_cache_.vs_tex_handles);
  bind_stage_textures(DkStage_Fragment, ps_dk,
                      pipe_cache_.ps_tex_valid, pipe_cache_.ps_tex_shader,
                      pipe_cache_.ps_tex_bind_dirty_tf, pipe_cache_.ps_tex_cache_epoch,
                      pipe_cache_.ps_tex_count, pipe_cache_.ps_tex_handles);
  if (texture_cache_.has_pending_upload_barrier()) {
    rt_cache_.FlushTiledCache(cmdbuf_, true);
    texture_cache_.FlushPendingUploadBarrier(cmdbuf_);
  }

  // Map Xenos primitive type & issue Maxwell draw!
  DkPrimitive dk_prim = DkPrimitive_Triangles;
  bool expand_quads = false;
  switch (prim_type) {
    case xenos::PrimitiveType::kPointList:     dk_prim = DkPrimitive_Points; break;
    case xenos::PrimitiveType::kLineList:      dk_prim = DkPrimitive_Lines; break;
    case xenos::PrimitiveType::kLineStrip:     dk_prim = DkPrimitive_LineStrip; break;
    case xenos::PrimitiveType::kLineLoop:      dk_prim = DkPrimitive_LineLoop; break;
    case xenos::PrimitiveType::kTriangleList:  dk_prim = DkPrimitive_Triangles; break;
    case xenos::PrimitiveType::kTriangleStrip: dk_prim = DkPrimitive_TriangleStrip; break;
    case xenos::PrimitiveType::kTriangleFan:   dk_prim = DkPrimitive_TriangleFan; break;
    case xenos::PrimitiveType::kQuadList:
      dk_prim = DkPrimitive_Triangles;
      expand_quads = true;
      break;
    case xenos::PrimitiveType::kRectangleList:
      dk_prim = DkPrimitive_Triangles;
      break;
    default:
      dk_prim = DkPrimitive_Triangles;
      break;
  }

  const uint32_t prof_w = fh1_scene_width() ? fh1_scene_width() : 1280u;
  const uint32_t prof_h = fh1_scene_height() ? fh1_scene_height() : 720u;
  if (prof_active_this_frame_ && (prof_slot_mask_ & (1u << 1)) == 0u &&
      rt_w >= prof_w && rt_h >= prof_h &&
      (untile_first_tile || regs.Get<reg::RB_DEPTH_INFO>().depth_base == 1024u)) {
    dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + kGpuProfTsOffset + 16u);
    prof_slot_mask_ |= (1u << 1);
  }

  const bool has_ib =
      (index_buffer_info && index_buffer_info->guest_base && index_buffer_info->count > 0 &&
       (memory_ || test_phys_base_));
  // Pass 27/29: 1-shot cockpit dashboard needle X-ray diagnostic (zero runtime
  // overhead once 16 draws are captured; fires on EITHER the armed cockpit trace
  // frame OR the first cockpit frame >= 1600 so starting in Cockpit/Night View
  // still captures Bug #1's exact live GPU inputs for 0xD827BBC1DED52E59 &
  // 0x400B7A0A7F88C68B!).
  if (!headless_ && cockpit_needle_lines_ < 16u &&
      cockpit_trace_state_ == 2 &&
      vs_dk &&
      (vs_dk->entry.ucode_hash == 0xD827BBC1DED52E59ULL ||
       vs_dk->entry.ucode_hash == 0x400B7A0A7F88C68BULL)) {
    const auto rb_cc = regs.Get<reg::RB_COLORCONTROL>();
    const auto cl_cc = regs.Get<reg::PA_CL_CLIP_CNTL>();
    uint32_t i0 = 0xFFFFu, i1 = 0xFFFFu, i2 = 0xFFFFu;
    uint32_t ib_base = 0, ib_fmt = 0, ib_end = 0;
    if (has_ib && memory_) {
      ib_base = index_buffer_info->guest_base;
      ib_fmt = static_cast<uint32_t>(index_buffer_info->format);
      ib_end = static_cast<uint32_t>(index_buffer_info->endianness);
      const uint8_t* gib = memory_->TranslatePhysical(ib_base);
      if (gib) {
        if (index_buffer_info->format == xenos::IndexFormat::kInt32) {
          const auto* p32 = reinterpret_cast<const uint32_t*>(gib);
          if (index_count >= 1u) i0 = xenos::GpuSwap(p32[0], index_buffer_info->endianness);
          if (index_count >= 2u) i1 = xenos::GpuSwap(p32[1], index_buffer_info->endianness);
          if (index_count >= 3u) i2 = xenos::GpuSwap(p32[2], index_buffer_info->endianness);
        } else {
          const auto* p16 = reinterpret_cast<const uint16_t*>(gib);
          if (index_count >= 1u) i0 = xenos::GpuSwap(p16[0], index_buffer_info->endianness);
          if (index_count >= 2u) i1 = xenos::GpuSwap(p16[1], index_buffer_info->endianness);
          if (index_count >= 3u) i2 = xenos::GpuSwap(p16[2], index_buffer_info->endianness);
        }
      }
    }
    const uint32_t vf95_0 = regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + 95u * 2u + 0u];
    const uint32_t vf95_1 = regs.values[XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + 95u * 2u + 1u];
    float ps_c3[4]{0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t ps_c3_reg = 0xFFFFu;
    if (ps_dk) {
      uint32_t seen = 0;
      for (uint32_t w = 0; w < 4u && ps_c3_reg == 0xFFFFu; ++w) {
        uint64_t m = ps_dk->entry.float_bitmap[w];
        while (m) {
          const uint32_t bit = static_cast<uint32_t>(__builtin_ctzll(m));
          m &= m - 1ULL;
          if (seen == 3u) {
            ps_c3_reg = w * 64u + bit;
            std::memcpy(ps_c3, &regs.values[XE_GPU_REG_SHADER_CONSTANT_256_X + ps_c3_reg * 4u], 16u);
            break;
          }
          ++seen;
        }
      }
    }
    char nbuf1[384];
    std::snprintf(
        nbuf1, sizeof(nbuf1),
        "[deko3d-needle] f=%llu d#%u cnt=%u vs=%08llX ps=%08llX(s%u) cull=%u ff=%u bias=%u(%.2f,%.2f) "
        "bld=%x(%u,%u) at=%u(f%u r=%.2f a2m=%u) ucp=%u/%02x vgt=(%d,%u..%u rst=%x/%u) "
        "ib=%08X(f%u e%u %u,%u,%u) vf95=%08X:%08X psc3[%u]=(%.2f,%.2f)",
        static_cast<unsigned long long>(frame_number_), frame_draws_cur_, index_count,
        static_cast<unsigned long long>(vs_dk->entry.ucode_hash & 0xFFFFFFFFULL),
        static_cast<unsigned long long>(ps_dk ? (ps_dk->entry.ucode_hash & 0xFFFFFFFFULL) : 0ULL),
        ps_dk ? static_cast<unsigned>(ps_dk->entry.stage) : 9u,
        static_cast<unsigned>(pipe_cache_.rs.cullMode),
        static_cast<unsigned>(pipe_cache_.rs.frontFace),
        static_cast<unsigned>(pipe_cache_.rs.depthBiasEnableMask),
        pipe_cache_.depth_bias_const, pipe_cache_.depth_bias_slope,
        static_cast<unsigned>(pipe_cache_.cs.blendEnableMask),
        static_cast<unsigned>(pipe_cache_.bs[0].srcColorBlendFactor),
        static_cast<unsigned>(pipe_cache_.bs[0].dstColorBlendFactor),
        rb_cc.alpha_test_enable ? 1u : 0u, static_cast<unsigned>(rb_cc.alpha_func),
        pipe_cache_.sys_sc.alpha_test_reference, rb_cc.alpha_to_mask_enable ? 1u : 0u,
        cl_cc.clip_disable ? 1u : 0u, static_cast<unsigned>(cl_cc.ucp_ena),
        pipe_cache_.sys_sc.vertex_base_index, pipe_cache_.sys_sc.vertex_index_min,
        pipe_cache_.sys_sc.vertex_index_max, pipe_cache_.sys_sc.vertex_index_reset,
        pipe_cache_.prim_restart_enable ? 1u : 0u,
        ib_base, ib_fmt, ib_end, i0, i1, i2, vf95_0, vf95_1, ps_c3_reg, ps_c3[0], ps_c3[3]);
    fh1_switch_boot_log_line(nbuf1);

    float vc[4][4]{};
    float vc116[4]{}, vc124[4]{};
    std::memcpy(vc, &regs.values[XE_GPU_REG_SHADER_CONSTANT_000_X], sizeof(vc));
    std::memcpy(vc116, &regs.values[XE_GPU_REG_SHADER_CONSTANT_000_X + 116u * 4u], 16u);
    std::memcpy(vc124, &regs.values[XE_GPU_REG_SHADER_CONSTANT_000_X + 124u * 4u], 16u);
    char nbuf2[384];
    std::snprintf(
        nbuf2, sizeof(nbuf2),
        "[deko3d-needle2] d#%u c0=(%.3f,%.3f,%.3f,%.3f) c1=(%.3f,%.3f,%.3f,%.3f) "
        "c2=(%.3f,%.3f,%.3f,%.3f) c3=(%.3f,%.3f,%.3f,%.3f) c116=(%.3f,%.3f,%.3f,%.3f) "
        "c124=(%.3f,%.3f,%.3f,%.3f)",
        frame_draws_cur_,
        vc[0][0], vc[0][1], vc[0][2], vc[0][3],
        vc[1][0], vc[1][1], vc[1][2], vc[1][3],
        vc[2][0], vc[2][1], vc[2][2], vc[2][3],
        vc[3][0], vc[3][1], vc[3][2], vc[3][3],
        vc116[0], vc116[1], vc116[2], vc116[3],
        vc124[0], vc124[1], vc124[2], vc124[3]);
    fh1_switch_boot_log_line(nbuf2);
    ++cockpit_needle_lines_;
  }
  // Canonical hardware primitive restart (matches Xenos PrimitiveProcessor:
  // strips/fans only; 16-bit requires guest_reset <= 0xFFFF -> 0xFFFF;
  // 32-bit normalizes 24-bit guest_reset such as FH1's 0x00FFFFFF -> 0xFFFFFFFF).
  const bool prim_supports_restart =
      (prim_type == xenos::PrimitiveType::kLineStrip ||
       prim_type == xenos::PrimitiveType::kTriangleFan ||
       prim_type == xenos::PrimitiveType::kTriangleStrip ||
       prim_type == xenos::PrimitiveType::kLineLoop ||
       prim_type == xenos::PrimitiveType::kQuadStrip ||
       prim_type == xenos::PrimitiveType::kPolygon ||
       prim_type == xenos::PrimitiveType::k2DLineStrip ||
       prim_type == xenos::PrimitiveType::k2DTriStrip);
  const uint32_t guest_reset_raw = regs[XE_GPU_REG_VGT_MULTI_PRIM_IB_RESET_INDX];
  bool eff_pr_on = false;
  uint32_t eff_pr_idx = 0xFFFFu;
  uint32_t ib_guest_reset = 0xFFFFFFFFu;
  if (has_ib && !expand_quads && prim_supports_restart &&
      (regs.Get<reg::PA_SU_SC_MODE_CNTL>().multi_prim_ib_ena != 0)) {
    if (index_buffer_info->format == xenos::IndexFormat::kInt32) {
      eff_pr_on = true;
      eff_pr_idx = 0xFFFFFFFFu;
      ib_guest_reset = guest_reset_raw & xenos::kVertexIndexMask;
    } else if (guest_reset_raw <= 0xFFFFu) {
      eff_pr_on = true;
      eff_pr_idx = 0xFFFFu;
      ib_guest_reset = guest_reset_raw;
    }
  }
  if (!pipe_cache_.prim_restart_valid ||
      pipe_cache_.prim_restart_enable != eff_pr_on ||
      (eff_pr_on && pipe_cache_.prim_restart_index != eff_pr_idx)) {
    dkCmdBufSetPrimitiveRestart(cmdbuf_, eff_pr_on, eff_pr_idx);
    pipe_cache_.prim_restart_enable = eff_pr_on;
    pipe_cache_.prim_restart_index = eff_pr_idx;
    pipe_cache_.prim_restart_valid = true;
    ++state_binds_emitted_local_;
  } else {
    ++state_binds_skipped_local_;
  }

  if (has_ib) {
    DkIdxFormat idx_fmt = DkIdxFormat_Uint16;
    uint32_t draw_cnt = index_count;
    const DkGpuAddr ib_gpu =
        StageIndexBuffer(*index_buffer_info, index_count, expand_quads,
                         eff_pr_on, ib_guest_reset, &idx_fmt, &draw_cnt);
    if (!ib_gpu) return true;
    dkCmdBufBindIdxBuffer(cmdbuf_, idx_fmt, ib_gpu);
    dkCmdBufDrawIndexed(cmdbuf_, dk_prim, draw_cnt, 1, 0, 0, 0);
  } else if (expand_quads && index_count >= 4) {
    const uint32_t num_quads = index_count / 4u;
    const uint32_t tri_indices = num_quads * 6u;
    UploadAlloc ib_up = slab_pool_.AllocUpload(tri_indices * sizeof(uint32_t), 16u);
    if (ib_up.valid()) {
      auto* idx = static_cast<uint32_t*>(ib_up.cpu_ptr);
      for (uint32_t q = 0; q < num_quads; ++q) {
        const uint32_t b = q * 4u;
        idx[q * 6 + 0] = b + 0;
        idx[q * 6 + 1] = b + 1;
        idx[q * 6 + 2] = b + 2;
        idx[q * 6 + 3] = b + 0;
        idx[q * 6 + 4] = b + 2;
        idx[q * 6 + 5] = b + 3;
      }
      dkCmdBufBindIdxBuffer(cmdbuf_, DkIdxFormat_Uint32, ib_up.gpu_addr);
      dkCmdBufDrawIndexed(cmdbuf_, DkPrimitive_Triangles, tri_indices, 1, 0, 0, 0);
    }
  } else {
    dkCmdBufDraw(cmdbuf_, dk_prim, index_count, 1, 0, 0);
  }

  rt_cache_.MarkRtDirty();
  ++draws_recorded_local_;
  ++perf_window_draws_;
  ++frame_draws_cur_;
  // Only capture last_draw_snap_ in headless render-test mode: reading from
  // vtx_cpu_ (DkMemBlockFlags_CpuUncached) stalls Cortex-A57 WC buffers!
  if (headless_) {
    last_draw_snap_.prim = static_cast<uint32_t>(prim_type);
    last_draw_snap_.index_count = index_count;
    last_draw_snap_.has_ib = has_ib ? 1u : 0u;
    last_draw_snap_.norm_mask = normalized_color_mask;
    last_draw_snap_.rt_w = rt_w;
    last_draw_snap_.rt_h = rt_h;
    last_draw_snap_.has_vs = want_vs ? 1u : 0u;
    last_draw_snap_.has_gs = want_gs ? 1u : 0u;
    last_draw_snap_.has_ps = want_ps ? 1u : 0u;
    last_draw_snap_.vs_entry = want_vs ? (dkShaderIsValid(want_vs) ? (100u + static_cast<uint32_t>(dkShaderGetStage(want_vs))) : 0u) : 0u;
    last_draw_snap_.ps_entry = want_ps ? (dkShaderIsValid(want_ps) ? (100u + static_cast<uint32_t>(dkShaderGetStage(want_ps))) : 0u) : 0u;
    last_draw_snap_.vp = pipe_cache_.vp;
    last_draw_snap_.sc = pipe_cache_.sc;
    for (int k = 0; k < 3; ++k) {
      last_draw_snap_.ndc_scale[k] = pipe_cache_.sys_sc.ndc_scale[k];
      last_draw_snap_.ndc_offset[k] = pipe_cache_.sys_sc.ndc_offset[k];
    }
    last_draw_snap_.cws_masks = pipe_cache_.cws.masks;
    last_draw_snap_.blend_mask = pipe_cache_.cs.blendEnableMask;
    last_draw_snap_.cull_mode = static_cast<uint32_t>(pipe_cache_.rs.cullMode);
    last_draw_snap_.poly_front = static_cast<uint32_t>(pipe_cache_.rs.polygonModeFront);
    last_draw_snap_.z_enable = pipe_cache_.dss.depthTestEnable;
    last_draw_snap_.st_enable = pipe_cache_.dss.stencilTestEnable;
    std::memcpy(last_draw_snap_.vs_c0, &regs.values[XE_GPU_REG_SHADER_CONSTANT_000_X], 16u);
    std::memcpy(last_draw_snap_.ps_c0, &regs.values[XE_GPU_REG_SHADER_CONSTANT_256_X], 16u);
    const uint32_t vb_off = last_draw_snap_.fetch0_staged & ~0x3u;
    if (vtx_cpu_ && vb_off + 32u <= vtx_total_size_) {
      std::memcpy(last_draw_snap_.v0, vtx_cpu_ + vb_off, 32u);
    } else {
      std::memset(last_draw_snap_.v0, 0, sizeof(last_draw_snap_.v0));
    }
  }
  return true;
}

bool Deko3dCommandProcessor::IssueCopy() {
  const uint64_t copy_seq = copies_issued_local_++;
  if (copy_seq == 0 && !headless_) {
    AppendBootLogLine("gpu.first_copy");
  }
  if (!cmdbuf_) return true;
  EnsureFrameBegun();
  const uint64_t copy_t0 = armGetSystemTick();
  bool prof_is_full_resolve = false;
  bool prof_is_depth_resolve = false;
  uint32_t prof_draws_before = frame_draws_cur_;
  if (prof_active_this_frame_ && (prof_slot_mask_ & (1u << 1)) != 0u && register_file_) {
    const auto cctrl = register_file_->Get<reg::RB_COPY_CONTROL>();
    const auto si = register_file_->Get<reg::RB_SURFACE_INFO>();
    const auto dp = register_file_->Get<reg::RB_COPY_DEST_PITCH>();
    const uint32_t prof_scene_w = fh1_scene_width() ? fh1_scene_width() : 1280u;
    prof_is_depth_resolve = (cctrl.copy_src_select >= 4u);
    prof_is_full_resolve = (si.surface_pitch >= prof_scene_w &&
                            (dp.copy_dest_pitch == 0u || dp.copy_dest_pitch >= prof_scene_w));
    if (prof_is_full_resolve && (prof_slot_mask_ & (1u << 2)) == 0u) {
      dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + kGpuProfTsOffset + 2u * 16u);
      prof_slot_mask_ |= (1u << 2);
      prof_draws_main_ = frame_draws_cur_;
    }
  }
  uint32_t sm_base = 0, sm_len = 0;
  bool mutated_pipeline = true;
  bool bloom_skipped = false;
  bool did_auto_exp_rb = false;
  bool empty_resolve = false;
  bool velocity_skipped = false;
  const bool want_vel_skip = velocity_resolve_skip_pending_;
  velocity_resolve_skip_pending_ = false;
  const bool ok = rt_cache_.PerformCopyResolve(
      cmdbuf_, *register_file_, memory_, frame_slot_,
      fh1_scene_width(), fh1_scene_height(),
      &sm_base, &sm_len, &mutated_pipeline,
      test_phys_base_ != nullptr, untile_tiling_, DrawTilingPass(),
      direct_ubo_enabled_, untile_select_all_, frame_number_,
      bloom_skip_armed_, &bloom_skipped, &did_auto_exp_rb, &empty_resolve,
      want_vel_skip, &velocity_skipped);
  if (did_auto_exp_rb && bloom_skip_enabled_) {
    bloom_skip_armed_ = true;
    bloom_skip_draws_cur_ = 0u;
  } else if (bloom_skip_armed_ && !bloom_skipped && !empty_resolve) {
    if (!headless_ && !bloom_disarm_logged_ && bloom_skip_draws_cur_ == 0u && register_file_) {
      bloom_disarm_logged_ = true;
      const auto cc = register_file_->Get<reg::RB_COPY_CONTROL>();
      const auto cdi = register_file_->Get<reg::RB_COPY_DEST_INFO>();
      const auto c0 = register_file_->Get<reg::RB_COLOR_INFO>(XE_GPU_REG_RB_COLOR_INFO);
      char bbuf[256];
      std::snprintf(bbuf, sizeof(bbuf),
                    "[deko3d-bloom] disarm.copy f=%llu src_sel=%u c0=(b=%u raw=%u) "
                    "dst=0x%08X fmt=%u eb=%d",
                    static_cast<unsigned long long>(frame_number_),
                    static_cast<unsigned>(cc.copy_src_select),
                    static_cast<unsigned>(c0.color_base),
                    static_cast<unsigned>(c0.color_format),
                    (*register_file_)[XE_GPU_REG_RB_COPY_DEST_BASE] & ~0xFFFu,
                    static_cast<unsigned>(cdi.copy_dest_format),
                    static_cast<int>(cdi.copy_dest_exp_bias));
      fh1_switch_boot_log_line(bbuf);
    }
    bloom_skip_armed_ = false;
  }
  if (prof_active_this_frame_ && prof_is_full_resolve && !prof_is_depth_resolve) {
    if ((prof_slot_mask_ & (1u << 3)) == 0u) {
      dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + kGpuProfTsOffset + 3u * 16u);
      prof_slot_mask_ |= (1u << 3);
    } else if ((prof_slot_mask_ & (1u << 4)) == 0u && prof_draws_before > prof_draws_main_) {
      // Pass 28: Only close post-chain (L180..L227) AFTER actual post draws ran
      // (ignores Tile 1/2 untile skips that had 0 draws between slot 3 and slot 4!).
      dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + kGpuProfTsOffset + 4u * 16u);
      prof_slot_mask_ |= (1u << 4);
      prof_draws_post_ = prof_draws_before - prof_draws_main_;
    }
  }
  if (sm_base != 0 && sm_len != 0) {
    set_fh1_shadow_mask(sm_base, sm_len);
    // Pass 23: Auto-arm 1-shot [deko3d-cockpit] X-ray trace on the first frame
    // shadows re-enable after daytime shadows-off (SkipShadowMapUnlessCockpit)!
    if (!headless_ && cockpit_trace_state_ == 0 &&
        texture_cache_.shadow_mask_lit_hits() >= 50ULL) {
      cockpit_trace_state_ = 1;
      fh1_switch_boot_log_line("[deko3d-cockpit] armed (shadow_mask re-resolved in cockpit view)");
    }
  }
  if (mutated_pipeline) {
    // 3D-engine resolve only touches shaders, vp, sc, rs, color, dss, FS UBO 0,
    // and FS tex 0 — preserve VS/PS float, bool/loop, fetch UBOs and VS textures!
    pipe_cache_.InvalidateAfterResolve();
  }
  perf_window_rec_cpu_ticks_ += (armGetSystemTick() - copy_t0);
  return ok;
}

void Deko3dCommandProcessor::IssueSwap(uint32_t frontbuffer_ptr,
                                       uint32_t frontbuffer_width,
                                       uint32_t frontbuffer_height) {
  const uint64_t seq = swaps_issued_.fetch_add(1, std::memory_order_relaxed);

  if (cmdbuf_ && queue_ && shader_pack_.swap_vs() && shader_pack_.swap_ps()) {
    EnsureFrameBegun();

    uint32_t fb_img_id = texture_cache_.fallback_image_id();
    uint32_t resolved_w = frontbuffer_width, resolved_h = frontbuffer_height;
    bool swap_rb = false;
    const bool found_resolved =
        texture_cache_.FindResolvedSurface(frontbuffer_ptr, &fb_img_id, &resolved_w, &resolved_h);
    if (!found_resolved) {
      ++swap_fb_miss_count_;
      if (!headless_ && frame_number_ > 60ULL && anomaly_logs_emitted_ < 8u) {
        ++anomaly_logs_emitted_;
        char abuf[200];
        std::snprintf(abuf, sizeof(abuf),
                      "[deko3d-anomaly] swap_fb_miss f=%llu ptr=0x%08X fb=%ux%u draws=%u",
                      static_cast<unsigned long long>(frame_number_),
                      frontbuffer_ptr, frontbuffer_width, frontbuffer_height, frame_draws_cur_);
        fh1_switch_boot_log_line(abuf);
      }
    }
    uint32_t fetch_w = 0, fetch_h = 0;
    if (register_file_) {
      // VdSwap writes the frontbuffer's texture fetch constant into FETCH_00_0..5
      // right before PM4_XE_SWAP. Honor its BGRA swizzle (matching Vulkan's
      // swap_source_needs_rb_swap in vulkan/texture_cache.cpp:1563-1573) AND its
      // active dimensions (960x540 / 1120x630 during scaled races vs 1280x720
      // during Bink movies / MapRender) on BOTH GPU-resolved and CPU-written RTs!
      const auto swap_fetch = register_file_->GetTextureFetch(0);
      if (swap_fetch.type == xenos::FetchConstantType::kTexture &&
          swap_fetch.base_address != 0 &&
          (static_cast<uint32_t>(swap_fetch.base_address) << 12) == (frontbuffer_ptr & ~0xFFFu)) {
        fetch_w = swap_fetch.size_2d.width + 1u;
        fetch_h = swap_fetch.size_2d.height + 1u;
        const uint32_t host_swz = Deko3dTextureCache::ComputeHostTextureSwizzle(swap_fetch);
        const uint32_t c0 = (host_swz >> 0) & 0x7u;
        const uint32_t c1 = (host_swz >> 3) & 0x7u;
        const uint32_t c2 = (host_swz >> 6) & 0x7u;
        swap_rb = (c0 == xenos::XE_GPU_TEXTURE_SWIZZLE_B &&
                   c1 == xenos::XE_GPU_TEXTURE_SWIZZLE_G &&
                   c2 == xenos::XE_GPU_TEXTURE_SWIZZLE_R);
        if (!found_resolved) {
          rt_cache_.FlushTiledCache(cmdbuf_, true);
          DkpkSamplerBinding sb{};
          sb.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          sb.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
          sb.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
          sb.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);
          sb.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kDisabled);
          const DkResHandle sh = texture_cache_.RequestCombinedHandle(cmdbuf_, swap_fetch, sb);
          if (texture_cache_.has_pending_upload_barrier()) {
            rt_cache_.FlushTiledCache(cmdbuf_, true);
            texture_cache_.FlushPendingUploadBarrier(cmdbuf_);
          }
          fb_img_id = static_cast<uint32_t>(sh) & 0xFFFFFu;
          resolved_w = swap_fetch.size_2d.width + 1u;
          resolved_h = swap_fetch.size_2d.height + 1u;
        }
      }
    }

    // Hot-apply VSync CVar toggle if changed at runtime.
    if (!headless_ && swapchain_) {
      const bool want_vsync = QueryVsyncCvar();
      if (want_vsync != vsync_enabled_) {
        vsync_enabled_ = want_vsync;
        dkSwapchainSetSwapInterval(swapchain_, vsync_enabled_ ? 1u : 0u);
      }
    }

    // Pass 24 (60 FPS VBlank Unlock): Finish & submit ALL off-screen 3D work
    // in `cmdbuf_` and immediately flush to Maxwell BEFORE `dkQueueAcquireImage`!
    // Pass 25: Emit end-of-3D hardware Maxwell DkCounter_Timestamp right before
    // finish so `gpu=` reports pure Maxwell 3D scene ms without VBlank wait!
    // Pass 28/30: Flush & disable Maxwell Tiled Caching, then emit a full
    // GPFIFO + Image + L2Cache barrier BEFORE splitting to `blit_cmdbuf_` so
    // ALL 3D ROP/L2 frontbuffer writes are 100% visible across the submit!
    rt_cache_.FlushTiledCache(cmdbuf_, true);
    dkCmdBufBarrier(cmdbuf_, DkBarrier_Full,
                    DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    if (ts_gpu_) {
      dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + frame_slot_ * 32u + 16u);
      ts_slot_recorded_[frame_slot_] = true;
      if (prof_active_this_frame_) {
        dkCmdBufReportCounter(cmdbuf_, DkCounter_Timestamp, ts_gpu_ + kGpuProfTsOffset + 5u * 16u);
        prof_slot_mask_ |= (1u << 5);
        prof_draws_total_ = frame_draws_cur_;
        prof_pending_slot_ = static_cast<int32_t>(frame_slot_);
        prof_pending_frame_ = frame_number_;
        prof_active_this_frame_ = false;
      }
    }
    DkCmdList scene_cmdlist = dkCmdBufFinishList(cmdbuf_);
    DrainCpuWriteCombining();
    dkQueueSubmitCommands(queue_, scene_cmdlist);
    dkQueueFlush(queue_);

    int slot = -1;
    const DkImage* target_img = nullptr;
    const auto pre_acq_tp = std::chrono::steady_clock::now();
    perf_window_record_us_ += static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(pre_acq_tp - frame_rec_begin_tp_).count());
    if (!headless_ && swapchain_) {
      slot = dkQueueAcquireImage(queue_, swapchain_);
      if (slot >= 0 && slot < static_cast<int>(kNumSwapchainBuffers)) {
        target_img = &swap_images_[slot];
      }
    } else if (offscreen_present_alloc_.valid()) {
      target_img = &offscreen_present_;
    }
    const auto post_acq_tp = std::chrono::steady_clock::now();
    perf_window_acq_us_ += static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(post_acq_tp - pre_acq_tp).count());

    if (target_img && blit_cmdbuf_ && blit_cmd_mem_) {
      dkCmdBufClear(blit_cmdbuf_);
      dkCmdBufAddMemory(blit_cmdbuf_, blit_cmd_mem_,
                        frame_slot_ * kBlitCmdPerFrame, kBlitCmdPerFrame);
      texture_cache_.BindDescriptorSets(blit_cmdbuf_);

      DkImageView target_view{};
      dkImageViewDefaults(&target_view, target_img);
      const DkImageView* ptr = &target_view;
      dkCmdBufBindRenderTargets(blit_cmdbuf_, &ptr, 1, nullptr);

      DkViewport vp{0.0f, 0.0f, static_cast<float>(kSwapWidth), static_cast<float>(kSwapHeight),
                    0.0f, 1.0f};
      DkScissor sc{0, 0, kSwapWidth, kSwapHeight};
      dkCmdBufSetViewports(blit_cmdbuf_, 0, &vp, 1);
      dkCmdBufSetScissors(blit_cmdbuf_, 0, &sc, 1);

      DkMultisampleState ms;
      dkMultisampleStateDefaults(&ms);
      dkCmdBufBindMultisampleState(blit_cmdbuf_, &ms);

      DkRasterizerState rs;
      dkRasterizerStateDefaults(&rs);
      rs.cullMode = DkFace_None;
      dkCmdBufBindRasterizerState(blit_cmdbuf_, &rs);

      DkColorState cs;
      dkColorStateDefaults(&cs);
      dkCmdBufBindColorState(blit_cmdbuf_, &cs);
      DkColorWriteState cws;
      dkColorWriteStateDefaults(&cws);
      dkCmdBufBindColorWriteState(blit_cmdbuf_, &cws);
      DkBlendState bs;
      dkBlendStateDefaults(&bs);
      dkCmdBufBindBlendStates(blit_cmdbuf_, 0, &bs, 1);

      DkDepthStencilState dss;
      dkDepthStencilStateDefaults(&dss);
      dss.depthTestEnable = false;
      dss.depthWriteEnable = false;
      dkCmdBufBindDepthStencilState(blit_cmdbuf_, &dss);

      const DkShader* shs[2] = {shader_pack_.swap_vs(), shader_pack_.swap_ps()};
      dkCmdBufBindShaders(blit_cmdbuf_, DkStageFlag_GraphicsMask, shs, 2);

      // Compute exact sub-rect active dimensions strictly honoring BOTH VdSwap
      // and FETCH_00 (960x540 / 1120x630 during sub-720p races even on a 720p-
      // allocated backing RT, and 1280x720 during 720p Bink movies / MapRender!).
      const uint32_t rw = std::max(resolved_w, 1u);
      const uint32_t rh = std::max(resolved_h, 1u);
      const uint32_t sw = fh1_scene_width();
      const uint32_t sh = fh1_scene_height();
      uint32_t active_w =
          (frontbuffer_width > 0 && frontbuffer_width <= rw)
              ? frontbuffer_width
              : ((frontbuffer_width == 0 && sw > 0 && sw < rw) ? sw : rw);
      uint32_t active_h =
          (frontbuffer_height > 0 && frontbuffer_height <= rh)
              ? frontbuffer_height
              : ((frontbuffer_height == 0 && sh > 0 && sh < rh) ? sh : rh);
      if (fetch_w > 0 && fetch_w < active_w) active_w = fetch_w;
      if (fetch_h > 0 && fetch_h < active_h) active_h = fetch_h;
      const float uv_sx = static_cast<float>(active_w) / static_cast<float>(rw);
      const float uv_sy = static_cast<float>(active_h) / static_cast<float>(rh);
      const uint32_t fxaa_w = std::max(active_w, 1u);
      const uint32_t fxaa_h = std::max(active_h, 1u);
      last_swap_active_w_ = active_w;
      last_swap_active_h_ = active_h;

      const bool fxaa_on = REXCVAR_GET(deko3d_fxaa);
      SwapBlitParams sp{};
      bool swap_gamma_on = false;
      bool need_gamma_upload = false;
      uint8_t local_gamma_u8[256 * 4]{};
      {
        // Pass 27: Hold gamma_lut_mutex_ across gamma ramp read + rebuild +
        // copy so concurrent guest PPC VdSetDisplayGamma writes never produce
        // a torn/all-white LUT frame on SwapBlit!
        // Pass 28: Quantize to 256x1 RGBA8 texture uploaded ONLY on LUT change
        // (eliminates divergent UBO LDC serialization & 4 KiB per-frame push!).
        std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
        swap_gamma_on = gamma_ramp_written_;
        sp.params[0] = swap_gamma_on ? 1.0f : 0.0f;
        if (gamma_lut_dirty_ || !gamma_lut_uploaded_) {
          if (gamma_ramp_written_ && gamma_ramp_is_pwl_) {
            const reg::DC_LUT_PWL_DATA* pwl = gamma_ramp_pwl_rgb();
            for (uint32_t i = 0; i < 256; ++i) {
              const uint32_t seg = std::min<uint32_t>(i >> 1, 127u);
              const float frac = (i & 1u) ? 0.5f : 0.0f;
              for (uint32_t ch = 0; ch < 3; ++ch) {
                const auto& e = pwl[seg * 3u + ch];
                const float val =
                    (static_cast<float>(e.base) + frac * static_cast<float>(e.delta)) / 65535.0f;
                cached_gamma_lut_[i][ch] = std::clamp(val, 0.0f, 1.0f);
              }
              cached_gamma_lut_[i][3] = 1.0f;
            }
          } else if (gamma_ramp_written_) {
            const reg::DC_LUT_30_COLOR* tbl = gamma_ramp_256_entry_table();
            for (uint32_t i = 0; i < 256; ++i) {
              cached_gamma_lut_[i][0] = static_cast<float>(tbl[i].color_10_red) / 1023.0f;
              cached_gamma_lut_[i][1] = static_cast<float>(tbl[i].color_10_green) / 1023.0f;
              cached_gamma_lut_[i][2] = static_cast<float>(tbl[i].color_10_blue) / 1023.0f;
              cached_gamma_lut_[i][3] = 1.0f;
            }
          } else {
            for (uint32_t i = 0; i < 256; ++i) {
              const float v = static_cast<float>(i) / 255.0f;
              cached_gamma_lut_[i][0] = v;
              cached_gamma_lut_[i][1] = v;
              cached_gamma_lut_[i][2] = v;
              cached_gamma_lut_[i][3] = 1.0f;
            }
          }
          uint8_t lut_min = 255u;
          uint8_t lut_max = 0u;
          for (uint32_t i = 0; i < 256; ++i) {
            const uint8_t r8 = static_cast<uint8_t>(std::clamp(static_cast<int>(cached_gamma_lut_[i][0] * 255.0f + 0.5f), 0, 255));
            const uint8_t g8 = static_cast<uint8_t>(std::clamp(static_cast<int>(cached_gamma_lut_[i][1] * 255.0f + 0.5f), 0, 255));
            const uint8_t b8 = static_cast<uint8_t>(std::clamp(static_cast<int>(cached_gamma_lut_[i][2] * 255.0f + 0.5f), 0, 255));
            cached_gamma_lut_u8_[i * 4u + 0u] = r8;
            cached_gamma_lut_u8_[i * 4u + 1u] = g8;
            cached_gamma_lut_u8_[i * 4u + 2u] = b8;
            cached_gamma_lut_u8_[i * 4u + 3u] = 255u;
            lut_min = std::min(lut_min, std::min(r8, std::min(g8, b8)));
            lut_max = std::max(lut_max, std::max(r8, std::max(g8, b8)));
          }
          gamma_lut_min_rgb_ = lut_min;
          gamma_lut_max_rgb_ = lut_max;
          ++gamma_lut_uploads_;
          std::memcpy(local_gamma_u8, cached_gamma_lut_u8_, sizeof(local_gamma_u8));
          gamma_lut_dirty_ = false;
          gamma_lut_uploaded_ = true;
          need_gamma_upload = true;
        }
        if (swap_gamma_on && gamma_lut_min_rgb_ >= 240u) {
          ++gamma_lut_white_frames_;
          if (!headless_ && anomaly_logs_emitted_ < 8u) {
            ++anomaly_logs_emitted_;
            char abuf[200];
            std::snprintf(abuf, sizeof(abuf),
                          "[deko3d-anomaly] white_gamma_lut f=%llu pwl=%d min=%u max=%u uploads=%u",
                          static_cast<unsigned long long>(frame_number_),
                          gamma_ramp_is_pwl_ ? 1 : 0,
                          static_cast<unsigned>(gamma_lut_min_rgb_),
                          static_cast<unsigned>(gamma_lut_max_rgb_),
                          gamma_lut_uploads_);
            fh1_switch_boot_log_line(abuf);
          }
        }
      }
      if (need_gamma_upload) {
        texture_cache_.UploadGammaLut(blit_cmdbuf_, local_gamma_u8);
      }

      const bool use_fsr =
          REXCVAR_GET(deko3d_fsr) &&
          (active_w < kSwapWidth || active_h < kSwapHeight) &&
          shader_pack_.fsr_easu_ps() != nullptr &&
          shader_pack_.fsr_rcas_ps() != nullptr;
      last_swap_used_fsr_ = use_fsr;

      if (use_fsr) {
        // Pass 35: AMD MIT FidelityFX FSR 1.0 (12-tap EASU -> optional 5-tap RCAS)
        // on Maxwell ROP path (zero extra copy, zero UsageLoadStore swapchain risk,
        // auto-bypasses on native 720p Bink movies & MapRender!).
        struct FsrEasuParams {
          int32_t sizes[4];   // active_w, active_h, kSwapWidth, kSwapHeight
          float   options[4]; // gamma_lut_enable, flip_y, swap_rb, 0.0f
        };
        struct FsrRcasParams {
          int32_t sizes[4];   // kSwapWidth, kSwapHeight, 0, 0
          float   options[4]; // sharpness [0..1], 0, 0, 0
        };
        static_assert(sizeof(FsrEasuParams) == 32u);
        static_assert(sizeof(FsrRcasParams) == 32u);

        const float rcas_sharp = static_cast<float>(
            std::clamp(REXCVAR_GET(deko3d_fsr_sharpness), 0.0, 1.0));
        const bool do_rcas = (rcas_sharp > 0.01f) &&
                             fsr_easu_allocs_[frame_slot_].valid() &&
                             fsr_easu_desc_ids_[frame_slot_] != UINT32_MAX;

        // Pass 1: EASU (+ swap_rb + Gamma LUT) -> fsr_easu_images_[slot] (or target_img if RCAS off)
        if (do_rcas) {
          DkImageView easu_view{};
          dkImageViewDefaults(&easu_view, &fsr_easu_images_[frame_slot_]);
          const DkImageView* eptr = &easu_view;
          dkCmdBufBindRenderTargets(blit_cmdbuf_, &eptr, 1, nullptr);
        }
        const DkShader* easu_shs[2] = {shader_pack_.swap_vs(), shader_pack_.fsr_easu_ps()};
        dkCmdBufBindShaders(blit_cmdbuf_, DkStageFlag_GraphicsMask, easu_shs, 2);

        FsrEasuParams ep{};
        ep.sizes[0] = static_cast<int32_t>(active_w);
        ep.sizes[1] = static_cast<int32_t>(active_h);
        ep.sizes[2] = static_cast<int32_t>(kSwapWidth);
        ep.sizes[3] = static_cast<int32_t>(kSwapHeight);
        ep.options[0] = swap_gamma_on ? 1.0f : 0.0f;
        ep.options[1] = 0.0f;
        ep.options[2] = swap_rb ? 1.0f : 0.0f;
        ep.options[3] = 0.0f;
        const uint32_t ep_sz = AlignUpU32(sizeof(ep), DK_UNIFORM_BUF_ALIGNMENT);
        UploadAlloc ep_up = slab_pool_.AllocUpload(ep_sz, DK_UNIFORM_BUF_ALIGNMENT);
        if (ep_up.valid()) {
          dkCmdBufPushConstants(blit_cmdbuf_, ep_up.gpu_addr, ep_sz, 0, sizeof(ep), &ep);
          dkCmdBufBindUniformBuffer(blit_cmdbuf_, DkStage_Fragment, 0, ep_up.gpu_addr, ep_sz);
        }
        dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_Full,
                        DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache |
                        DkInvalidateFlags_Descriptors);
        dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_None, DkInvalidateFlags_Shader);
        const DkResHandle hs[2] = {
            texture_cache_.MakeSwapHandle(fb_img_id),
            texture_cache_.gamma_lut_handle(),
        };
        dkCmdBufBindTextures(blit_cmdbuf_, DkStage_Fragment, 0, hs, 2);
        dkCmdBufDraw(blit_cmdbuf_, DkPrimitive_Triangles, 3, 1, 0, 0);

        if (do_rcas) {
          // Pass 2: 5-tap RCAS sharpening directly into swapchain target_img!
          dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_Full,
                          DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache |
                          DkInvalidateFlags_Descriptors);
          dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_None, DkInvalidateFlags_Shader);

          DkImageView out_view{};
          dkImageViewDefaults(&out_view, target_img);
          const DkImageView* optr = &out_view;
          dkCmdBufBindRenderTargets(blit_cmdbuf_, &optr, 1, nullptr);

          const DkShader* rcas_shs[2] = {shader_pack_.swap_vs(), shader_pack_.fsr_rcas_ps()};
          dkCmdBufBindShaders(blit_cmdbuf_, DkStageFlag_GraphicsMask, rcas_shs, 2);

          FsrRcasParams rp{};
          rp.sizes[0] = static_cast<int32_t>(kSwapWidth);
          rp.sizes[1] = static_cast<int32_t>(kSwapHeight);
          rp.options[0] = rcas_sharp;
          const uint32_t rp_sz = AlignUpU32(sizeof(rp), DK_UNIFORM_BUF_ALIGNMENT);
          UploadAlloc rp_up = slab_pool_.AllocUpload(rp_sz, DK_UNIFORM_BUF_ALIGNMENT);
          if (rp_up.valid()) {
            dkCmdBufPushConstants(blit_cmdbuf_, rp_up.gpu_addr, rp_sz, 0, sizeof(rp), &rp);
            dkCmdBufBindUniformBuffer(blit_cmdbuf_, DkStage_Fragment, 0, rp_up.gpu_addr, rp_sz);
          }
          const DkResHandle rcas_h = texture_cache_.MakeNearestHandle(fsr_easu_desc_ids_[frame_slot_]);
          dkCmdBufBindTextures(blit_cmdbuf_, DkStage_Fragment, 0, &rcas_h, 1);
          dkCmdBufDraw(blit_cmdbuf_, DkPrimitive_Triangles, 3, 1, 0, 0);
        }
      } else {
        sp.params[1] = 0.0f;
        sp.params[2] = uv_sx;
        sp.params[3] = uv_sy;
        sp.fxaa_params[0] = fxaa_on ? 1.0f : 0.0f;
        sp.fxaa_params[1] = 1.0f / static_cast<float>(fxaa_w);
        sp.fxaa_params[2] = 1.0f / static_cast<float>(fxaa_h);
        sp.fxaa_params[3] = swap_rb ? 1.0f : 0.0f;
        const uint32_t sp_sz = AlignUpU32(sizeof(sp), DK_UNIFORM_BUF_ALIGNMENT);
        UploadAlloc sp_up = slab_pool_.AllocUpload(sp_sz, DK_UNIFORM_BUF_ALIGNMENT);
        if (sp_up.valid()) {
          // Pass 32: ALWAYS push the 32 B SwapBlitParams inline via Maxwell 0x8e4
          // (CB_DATA) so SwapBlit can NEVER read stale SMM IMC Constant Cache lines
          // or undrained WC memory across the cmdbuf_/blit_cmdbuf_ split.
          dkCmdBufPushConstants(blit_cmdbuf_, sp_up.gpu_addr, sp_sz, 0, sizeof(sp), &sp);
          dkCmdBufBindUniformBuffer(blit_cmdbuf_, DkStage_Fragment, 0, sp_up.gpu_addr, sp_sz);
        }

        // Pass 30/32: Explicit pre-draw DkBarrier_Full + Image + L2Cache + Descriptors
        // followed by DkInvalidateFlags_Shader (0x90110369) inside blit_cmdbuf_
        // guarantees 100% ROP->L2->TEX + IMC/C$ coherency on physical Tegra X1 hardware
        // across the cmdbuf_/blit_cmdbuf_ submission boundary!
        dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_Full,
                        DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache |
                        DkInvalidateFlags_Descriptors);
        dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_None, DkInvalidateFlags_Shader);
        const DkResHandle hs[2] = {
            texture_cache_.MakeSwapHandle(fb_img_id),
            texture_cache_.gamma_lut_handle(),
        };
        dkCmdBufBindTextures(blit_cmdbuf_, DkStage_Fragment, 0, hs, 2);
        dkCmdBufDraw(blit_cmdbuf_, DkPrimitive_Triangles, 3, 1, 0, 0);
      }
      dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_Full,
                      DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
      {
        auto* raw_b = reinterpret_cast<const uint8_t*>(blit_cmdbuf_);
        const uint32_t* const b_pos = *reinterpret_cast<const uint32_t* const*>(raw_b + 112);
        const auto* b_base = static_cast<const uint32_t*>(dkMemBlockGetCpuAddr(blit_cmd_mem_));
        const uint32_t* const b_slice = b_base + (frame_slot_ * kBlitCmdPerFrame) / sizeof(uint32_t);
        last_blit_slot_ = frame_slot_;
        last_blit_words_ = (b_base && b_pos > b_slice)
                               ? static_cast<uint32_t>(b_pos - b_slice)
                               : 0u;
      }
      DkCmdList blit_cmdlist = dkCmdBufFinishList(blit_cmdbuf_);
      DrainCpuWriteCombining();
      dkQueueSubmitCommands(queue_, blit_cmdlist);
    }

    dkQueueSignalFence(queue_, &frame_fences_[frame_slot_], true);
    frame_fence_pending_[frame_slot_] = true;

    if (seq == 0 && !headless_) {
      SyncPerfAtomics();
      char fbuf[256];
      std::snprintf(fbuf, sizeof(fbuf),
                    "gpu.first_frame_presented fb=%ux%u resolved=%ux%u draws=%llu shaders=%llu/%llu",
                    frontbuffer_width, frontbuffer_height, resolved_w, resolved_h,
                    static_cast<unsigned long long>(draws_recorded_local_),
                    static_cast<unsigned long long>(shaders_matched_dkpk_.load()),
                    static_cast<unsigned long long>(shaders_loaded_.load()));
      AppendBootLogLine(fbuf);
    }
    const auto now = std::chrono::steady_clock::now();
    perf_window_record_us_ += static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(now - post_acq_tp).count());
    ++perf_window_frames_;
    if (!headless_ && cockpit_trace_state_ == 2) {
      char cbuf[256];
      std::snprintf(cbuf, sizeof(cbuf),
                    "[deko3d-cockpit] swap ptr=0x%08X fb=%ux%u draws=%u draw_lines=%u "
                    "unmatched_skips=%u sda=%llu",
                    frontbuffer_ptr, frontbuffer_width, frontbuffer_height,
                    frame_draws_cur_, cockpit_draw_lines_, cockpit_unmatched_skips_,
                    static_cast<unsigned long long>(rt_cache_.shared_depth_alias_hits()));
      fh1_switch_boot_log_line(cbuf);
      rt_cache_.SetOneShotTraceEnabled(false);
      texture_cache_.SetOneShotTraceEnabled(false);
      cockpit_trace_state_ = 3;
    } else if (!headless_ && cockpit_trace_state_ == 1) {
      cockpit_trace_state_ = 2;
      cockpit_draw_lines_ = 0;
      cockpit_needle_lines_ = 0;
      cockpit_unmatched_skips_ = 0;
      rt_cache_.SetOneShotTraceEnabled(true, 160u);
      texture_cache_.SetOneShotTraceEnabled(true);
    } else if (!headless_ && (first_3d_trace_state_ == 1 || first_3d_trace_state_ == 3)) {
      char sbuf[288];
      std::snprintf(sbuf, sizeof(sbuf),
                    "[deko3d-trace] swap(%s) ptr=0x%08X fb=%ux%u res=%ux%u found=%d swap_rb=%d "
                    "gamma=%d fxaa=%d draws=%u empty_res=%llu sh=%llu/%llu",
                    (first_3d_trace_state_ == 3) ? "live" : "3d",
                    frontbuffer_ptr, frontbuffer_width, frontbuffer_height,
                    resolved_w, resolved_h, found_resolved ? 1 : 0, swap_rb ? 1 : 0,
                    gamma_ramp_written_ ? 1 : 0, REXCVAR_GET(deko3d_fxaa) ? 1 : 0,
                    frame_draws_cur_,
                    static_cast<unsigned long long>(rt_cache_.empty_resolves_skipped()),
                    static_cast<unsigned long long>(shaders_matched_dkpk_.load()),
                    static_cast<unsigned long long>(shaders_loaded_.load()));
      fh1_switch_boot_log_line(sbuf);
      rt_cache_.SetOneShotTraceEnabled(false);
      texture_cache_.SetOneShotTraceEnabled(false);
      first_3d_trace_state_ = (first_3d_trace_state_ == 1) ? 2 : 4;
    } else if (!headless_ && first_3d_trace_state_ == 0 && frame_draws_cur_ >= 100u) {
      first_3d_trace_state_ = 1;
      rt_cache_.SetOneShotTraceEnabled(true);
      texture_cache_.SetOneShotTraceEnabled(true);
    } else if (!headless_ && first_3d_trace_state_ == 2 && frame_draws_cur_ >= 400u) {
      first_3d_trace_state_ = 3;
      live_draw_trace_lines_ = 0;
      rt_cache_.SetOneShotTraceEnabled(true);
      texture_cache_.SetOneShotTraceEnabled(true);
    }
    prev_frame_draws_ = frame_draws_cur_;
    frame_draws_cur_ = 0;
    bloom_skip_armed_ = false;
    bloom_skip_draws_cur_ = 0u;

    const uint64_t perf_window_target =
        REXCVAR_GET(deko3d_offscreen_present) ? 120ULL : 300ULL;
    if (perf_window_frames_ >= perf_window_target) {
      SyncPerfAtomics();
      const double win_sec = std::chrono::duration<double>(now - perf_window_start_).count();
      const double fps = (win_sec > 0.001) ? (static_cast<double>(perf_window_frames_) / win_sec) : 0.0;
      const double inv_f = 1.0 / (static_cast<double>(perf_window_frames_) * 1000.0);
      const double rec_ms = static_cast<double>(perf_window_record_us_) * inv_f;
      const double rec_cpu_ms =
          (static_cast<double>(perf_window_rec_cpu_ticks_) / 19200.0) /
          static_cast<double>(perf_window_frames_);
      const double gpu_ms =
          (perf_window_gpu_samples_ > 0)
              ? (static_cast<double>(perf_window_gpu_ns_) /
                 (static_cast<double>(perf_window_gpu_samples_) * 1e6))
              : 0.0;
      const double fence_ms = static_cast<double>(perf_window_fence_us_) * inv_f;
      const double acq_ms = static_cast<double>(perf_window_acq_us_) * inv_f;
      const double gap_ms = static_cast<double>(perf_window_gap_us_) * inv_f;
      const double avg_draws =
          static_cast<double>(perf_window_draws_) / static_cast<double>(perf_window_frames_);
      const double avg_ubo_e =
          static_cast<double>(ubo_uploads_emitted_local_ - perf_window_ubo_emitted_base_) /
          static_cast<double>(perf_window_frames_);
      const double avg_ubo_s =
          static_cast<double>(ubo_uploads_skipped_local_ - perf_window_ubo_skipped_base_) /
          static_cast<double>(perf_window_frames_);
      const SlabPoolStats st = slab_pool_.GetStats();
      const uint64_t cur_tex_new = texture_cache_.textures_uploaded_count();
      const uint64_t cur_tex_reup = texture_cache_.dynamic_reupload_count();
      const uint64_t d_tex_new = cur_tex_new - perf_window_tex_new_base_;
      const uint64_t d_tex_reup = cur_tex_reup - perf_window_tex_reup_base_;
      const uint64_t d_up_ovf = st.upload_overflow_allocs - perf_window_up_ovf_base_;
      char pbuf[768];
      std::snprintf(pbuf, sizeof(pbuf),
                    "[deko3d-perf] frame=%llu fps=%.1f gpu=%.2f rec=%.2f/%.2f fence=%.2f acq=%.2f gap=%.2f "
                    "draws=%.0f ubo=%.0f/%.0f zc=%llu(+%llu) ut=%llu/%llu/%llu bel=%llu ovf=%u/%llu hwc=%u "
                    "ez=%llu/%llu uns=%llu drc=%llu/%llu tc=%llu/%llu clre=%llu bsk=%llu/%llu vsk=%llu/%llu tex=%u(+%llu/%llu c=%llu) sm=%d/%llu "
                    "sh=%llu/%llu slab=%.1f dbg=%u qerr=%d lut=%u..%u(u%u/w%u) fbm=%llu vovf=%llu",
                    static_cast<unsigned long long>(seq + 1), fps, gpu_ms,
                    rec_ms, rec_cpu_ms, fence_ms, acq_ms, gap_ms, avg_draws,
                    avg_ubo_e, avg_ubo_s,
                    static_cast<unsigned long long>(rt_cache_.zero_copy_resolves()),
                    static_cast<unsigned long long>(rt_cache_.zero_copy_exp_bias_resolves()),
                    static_cast<unsigned long long>(untile_skipped_draws_),
                    static_cast<unsigned long long>(rt_cache_.band_resolves_stitched()),
                    static_cast<unsigned long long>(rt_cache_.untile_resolves_skipped()),
                    static_cast<unsigned long long>(rt_cache_.resolve_barriers_elided()),
                    perf_window_cmd_ovf_,
                    static_cast<unsigned long long>(d_up_ovf),
                    rt_cache_.hw_compressed_rt_count(),
                    static_cast<unsigned long long>(early_z_draws_),
                    static_cast<unsigned long long>(depth_alpha_draws_),
                    static_cast<unsigned long long>(unsigned_ps_draws_),
                    static_cast<unsigned long long>(rt_cache_.depth_rect_clears_executed()),
                    static_cast<unsigned long long>(rt_cache_.tile720_color_alias_clears()),
                    static_cast<unsigned long long>(rt_cache_.tiled_cache_enables()),
                    static_cast<unsigned long long>(rt_cache_.tiled_cache_flushes()),
                    static_cast<unsigned long long>(rt_cache_.deferred_clears_elided()),
                    static_cast<unsigned long long>(bloom_draws_skipped_local_),
                    static_cast<unsigned long long>(rt_cache_.bloom_resolves_skipped()),
                    static_cast<unsigned long long>(velocity_draws_skipped_local_),
                    static_cast<unsigned long long>(rt_cache_.velocity_resolves_skipped()),
                    texture_cache_.cached_texture_count(),
                    static_cast<unsigned long long>(d_tex_new),
                    static_cast<unsigned long long>(d_tex_reup),
                    static_cast<unsigned long long>(texture_cache_.mip_clamped_textures_count()),
                    texture_cache_.shadow_mask_detected() ? 1 : 0,
                    static_cast<unsigned long long>(texture_cache_.shadow_mask_lit_hits()),
                    static_cast<unsigned long long>(shaders_matched_dkpk_.load()),
                    static_cast<unsigned long long>(shaders_loaded_.load()),
                    static_cast<double>(st.image_live_bytes) / (1024.0 * 1024.0),
                    DebugCallbackErrorCount(),
                    IsQueueInErrorState() ? 1 : 0,
                    static_cast<unsigned>(gamma_lut_min_rgb_),
                    static_cast<unsigned>(gamma_lut_max_rgb_),
                    gamma_lut_uploads_,
                    gamma_lut_white_frames_,
                    static_cast<unsigned long long>(swap_fb_miss_count_),
                    static_cast<unsigned long long>(dyn_vb_overflow_count_));
      fh1_switch_boot_log_line(pbuf);
      perf_window_start_ = now;
      perf_window_frames_ = 0;
      perf_window_draws_ = 0;
      perf_window_record_us_ = 0;
      perf_window_rec_cpu_ticks_ = 0;
      perf_window_gpu_ns_ = 0;
      perf_window_gpu_samples_ = 0;
      perf_window_fence_us_ = 0;
      perf_window_acq_us_ = 0;
      perf_window_gap_us_ = 0;
      perf_window_cmd_ovf_ = 0;
      perf_window_tex_new_base_ = cur_tex_new;
      perf_window_tex_reup_base_ = cur_tex_reup;
      perf_window_up_ovf_base_ = st.upload_overflow_allocs;
      perf_window_ubo_emitted_base_ = ubo_uploads_emitted_local_;
      perf_window_ubo_skipped_base_ = ubo_uploads_skipped_local_;
    }

    if (!headless_ && swapchain_ && slot >= 0) {
      dkQueuePresentImage(queue_, swapchain_, slot);
    } else if (!headless_ && REXCVAR_GET(deko3d_offscreen_present)) {
      dkQueueFlush(queue_);
      const uint64_t fnum = seq + 1ULL;
      if (REXCVAR_GET(deko3d_dump_frame_ppm) && offscreen_present_alloc_.valid() &&
          (fnum == 1080ULL || fnum == 1440ULL || fnum == 1920ULL ||
           fnum == 2160ULL || fnum == 3600ULL || fnum == 4080ULL)) {
        dkQueueWaitIdle(queue_);
        frame_fence_pending_[frame_slot_] = false;
        const uint32_t img_bytes = kSwapWidth * kSwapHeight * 4u;
        UploadAlloc rb = slab_pool_.AllocUpload(img_bytes, 0x100u);
        if (rb.valid()) {
          dkCmdBufClear(blit_cmdbuf_);
          dkCmdBufAddMemory(blit_cmdbuf_, blit_cmd_mem_,
                            frame_slot_ * kBlitCmdPerFrame, kBlitCmdPerFrame);
          DkImageView src_view{};
          dkImageViewDefaults(&src_view, &offscreen_present_);
          src_view.type = DkImageType_2D;
          src_view.layerOffset = 0;
          src_view.layerCount = 1;
          DkImageRect rect{0, 0, 0, kSwapWidth, kSwapHeight, 1};
          DkCopyBuf dst{rb.gpu_addr, kSwapWidth * 4u, kSwapHeight};
          dkCmdBufCopyImageToBuffer(blit_cmdbuf_, &src_view, &rect, &dst, 0);
          dkCmdBufBarrier(blit_cmdbuf_, DkBarrier_Full, DkInvalidateFlags_L2Cache);
          DkCmdList dlist = dkCmdBufFinishList(blit_cmdbuf_);
          DrainCpuWriteCombining();
          dkQueueSubmitCommands(queue_, dlist);
          dkQueueFlush(queue_);
          dkQueueWaitIdle(queue_);
          char ppath[160];
          std::snprintf(ppath, sizeof(ppath),
                        "sdmc:/switch/fh1/logs/frame_%llu.ppm",
                        static_cast<unsigned long long>(fnum));
          if (std::FILE* pf = std::fopen(ppath, "wb")) {
            std::fprintf(pf, "P6\n%u %u\n255\n", kSwapWidth, kSwapHeight);
            const auto* rgba = static_cast<const uint8_t*>(rb.cpu_ptr);
            std::vector<uint8_t> row_rgb(kSwapWidth * 3u);
            for (uint32_t y = 0; y < kSwapHeight; ++y) {
              const uint8_t* src_row = rgba + static_cast<size_t>(y) * kSwapWidth * 4u;
              for (uint32_t x = 0; x < kSwapWidth; ++x) {
                row_rgb[x * 3u + 0u] = src_row[x * 4u + 0u];
                row_rgb[x * 3u + 1u] = src_row[x * 4u + 1u];
                row_rgb[x * 3u + 2u] = src_row[x * 4u + 2u];
              }
              std::fwrite(row_rgb.data(), 1, row_rgb.size(), pf);
            }
            std::fclose(pf);
            char dmsg[160];
            std::snprintf(dmsg, sizeof(dmsg), "gpu.dump_ppm frame=%llu path=%s",
                          static_cast<unsigned long long>(fnum), ppath);
            AppendBootLogLine(dmsg);
          }
        }
      }
    } else {
      dkQueueFlush(queue_);
      dkQueueWaitIdle(queue_);
      frame_fence_pending_[frame_slot_] = false;
    }
    frame_slot_ = (frame_slot_ + 1u) % kFramesInFlight;
    frame_recording_ = false;
    last_swap_end_tp_ = std::chrono::steady_clock::now();
    have_last_swap_end_ = true;
  }

  const auto& renderer = deko_gs_->native_guest_output_renderer();
  if (renderer.IsRegistered()) {
    rex::system::NativeGuestOutputRenderContext context;
    context.backend = rex::system::NativeGuestOutputBackend::kNull;
    context.phase = rex::system::NativeGuestOutputPhase::kPresented;
    context.guest_output_width = frontbuffer_width;
    context.guest_output_height = frontbuffer_height;
    context.display_width = kSwapWidth;
    context.display_height = kSwapHeight;
    context.frame_sequence = seq;
    context.presenter = rex::system::NativeGuestOutputPresenter::kNull;
    renderer.Invoke(context);
  }
}

uint32_t Deko3dCommandProcessor::DebugCallbackErrorCount() const {
  return g_deko3d_debug_errors.load(std::memory_order_relaxed);
}

uint32_t Deko3dCommandProcessor::BlendStatesPatchedCount() const {
  return g_blend_states_patched.load(std::memory_order_relaxed);
}

bool Deko3dCommandProcessor::TestVerifyBlendHook(uint32_t out_patched_dst_a[3],
                                                 bool* out_sep_alpha_ok) {
  if (!cmdbuf_ || !out_patched_dst_a || !out_sep_alpha_ok) return false;
  EnsureFrameBegun();
  auto* raw = reinterpret_cast<uint8_t*>(cmdbuf_);
  uint32_t* const before_sep = *reinterpret_cast<uint32_t* const*>(raw + 112);
  const bool emitted_sep = EmitSeparateAlphaBlendEnable(cmdbuf_);
  uint32_t* const after_sep = *reinterpret_cast<uint32_t* const*>(raw + 112);
  bool sep_ok = emitted_sep && (after_sep == before_sep + 8);
  if (sep_ok) {
    for (uint32_t i = 0; i < 8u; ++i) {
      if (before_sep[i] != (0x80010780u + (i << 3))) sep_ok = false;
    }
  }
  *out_sep_alpha_ok = sep_ok;

  DkBlendState test_bs[3]{};
  dkBlendStateDefaults(&test_bs[0]);
  dkBlendStateSetFactors(&test_bs[0], DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha,
                         DkBlendFactor_Zero, DkBlendFactor_Zero);
  dkBlendStateDefaults(&test_bs[1]);
  dkBlendStateSetFactors(&test_bs[1], DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha,
                         DkBlendFactor_SrcAlpha, DkBlendFactor_One);
  dkBlendStateDefaults(&test_bs[2]);
  dkBlendStateSetFactors(&test_bs[2], DkBlendFactor_One, DkBlendFactor_Zero,
                         DkBlendFactor_ConstAlpha, DkBlendFactor_InvConstAlpha);
  dkCmdBufBindBlendStates(cmdbuf_, 0, test_bs, 3);
  uint32_t* const after_bs = *reinterpret_cast<uint32_t* const*>(raw + 112);
  if (after_bs != after_sep + 21) return false;
  for (uint32_t i = 0; i < 3u; ++i) {
    out_patched_dst_a[i] = after_sep[i * 7u + 6u];
  }
  return true;
}

uint32_t Deko3dCommandProcessor::swap_blit_params_size() const {
  return static_cast<uint32_t>(sizeof(SwapBlitParams));
}

bool Deko3dCommandProcessor::TestScanCmdBufWords(const uint32_t* needles, uint32_t count,
                                                 uint32_t* out_found_mask) const {
  if (!cmdbuf_ || !cmd_mem_ || !needles || count == 0 || count > 32u || !out_found_mask) {
    return false;
  }
  auto* raw = reinterpret_cast<const uint8_t*>(cmdbuf_);
  const uint32_t* const cmd_pos = *reinterpret_cast<const uint32_t* const*>(raw + 112);
  const auto* base = static_cast<const uint32_t*>(dkMemBlockGetCpuAddr(cmd_mem_));
  if (!base || !cmd_pos) return false;
  const uint32_t* const slice_begin = base + (frame_slot_ * cmd_per_frame_) / sizeof(uint32_t);
  if (cmd_pos <= slice_begin) {
    *out_found_mask = 0u;
    return true;
  }
  const size_t n_words = static_cast<size_t>(cmd_pos - slice_begin);
  uint32_t mask = 0u;
  for (size_t i = 0; i < n_words; ++i) {
    const uint32_t w = slice_begin[i];
    for (uint32_t k = 0; k < count; ++k) {
      if (w == needles[k]) mask |= (1u << k);
    }
  }
  *out_found_mask = mask;
  return true;
}

bool Deko3dCommandProcessor::TestScanLastBlitCmdBufWords(const uint32_t* needles, uint32_t count,
                                                         uint32_t* out_found_mask) const {
  if (!blit_cmd_mem_ || !needles || count == 0 || count > 32u || !out_found_mask) {
    return false;
  }
  const auto* base = static_cast<const uint32_t*>(dkMemBlockGetCpuAddr(blit_cmd_mem_));
  if (!base || last_blit_words_ == 0) {
    *out_found_mask = 0u;
    return true;
  }
  const uint32_t max_words = kBlitCmdPerFrame / sizeof(uint32_t);
  const uint32_t n_words = std::min(last_blit_words_, max_words);
  const uint32_t* const slice =
      base + ((last_blit_slot_ % kFramesInFlight) * kBlitCmdPerFrame) / sizeof(uint32_t);
  uint32_t mask = 0u;
  for (uint32_t i = 0; i < n_words; ++i) {
    const uint32_t w = slice[i];
    for (uint32_t k = 0; k < count; ++k) {
      if (w == needles[k]) mask |= (1u << k);
    }
  }
  *out_found_mask = mask;
  return true;
}

void Deko3dCommandProcessor::DebugFormatLastDraw(char* out, size_t cap) const {
  if (!out || cap == 0) return;
  const auto& s = last_draw_snap_;
  std::snprintf(
      out, cap,
      "prim=%u cnt=%u ib=%u mask=0x%x rt=%ux%u sh=%u/%u/%u(e=0x%x/0x%x) "
      "vp=(%.0f,%.0f,%.0f,%.0f,%.2f..%.2f) sc=(%u,%u,%u,%u) "
      "ndc_s=(%.2f,%.2f,%.2f) ndc_o=(%.2f,%.2f,%.2f) "
      "cws=0x%x bl=%u cull=%u poly=%u z=%u st=%u "
      "f0=0x%x->0x%x f1=0x%x vtx=0x%llx/%u "
      "v0=(%.1f,%.1f,%.1f,%.1f|%.2f,%.2f,%.2f,%.2f) "
      "c0v=(%.1f,%.1f,%.1f,%.1f) c0p=(%.1f,%.1f,%.1f,%.1f) pn=%u",
      s.prim, s.index_count, s.has_ib, s.norm_mask, s.rt_w, s.rt_h,
      s.has_vs, s.has_gs, s.has_ps, s.vs_entry, s.ps_entry,
      s.vp.x, s.vp.y, s.vp.width, s.vp.height, s.vp.near, s.vp.far,
      s.sc.x, s.sc.y, s.sc.width, s.sc.height,
      s.ndc_scale[0], s.ndc_scale[1], s.ndc_scale[2],
      s.ndc_offset[0], s.ndc_offset[1], s.ndc_offset[2],
      s.cws_masks, s.blend_mask, s.cull_mode, s.poly_front, s.z_enable, s.st_enable,
      s.fetch0_raw, s.fetch0_staged, s.fetch1_raw,
      static_cast<unsigned long long>(vtx_gpu_), vtx_total_size_,
      s.v0[0], s.v0[1], s.v0[2], s.v0[3], s.v0[4], s.v0[5], s.v0[6], s.v0[7],
      s.vs_c0[0], s.vs_c0[1], s.vs_c0[2], s.vs_c0[3],
      s.ps_c0[0], s.ps_c0[1], s.ps_c0[2], s.ps_c0[3],
      g_ssbo_pipenop_patched.load(std::memory_order_relaxed));
}

bool Deko3dCommandProcessor::ReadbackImagePixel(const DkImage* img, uint32_t x, uint32_t y,
                                                uint8_t rgba_out[4]) {
  if (!cmdbuf_ || !queue_ || !img || x >= kSwapWidth || y >= kSwapHeight) {
    return false;
  }
  UploadAlloc rb = slab_pool_.AllocUpload(256u, 0x100);
  if (!rb.valid()) return false;
  std::memset(rb.cpu_ptr, 0, 256u);

  dkCmdBufClear(cmdbuf_);
  dkCmdBufAddMemory(cmdbuf_, cmd_mem_, frame_slot_ * cmd_per_frame_, cmd_per_frame_);
  DkImageView src_view{};
  dkImageViewDefaults(&src_view, img);
  src_view.type = DkImageType_2D;
  src_view.layerOffset = 0;
  src_view.layerCount = 1;
  DkImageRect rect{x, y, 0, 1, 1, 1};
  DkCopyBuf dst{rb.gpu_addr, 0, 0};
  dkCmdBufCopyImageToBuffer(cmdbuf_, &src_view, &rect, &dst, 0);
  dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_L2Cache);
  DkCmdList list = dkCmdBufFinishList(cmdbuf_);
  dkQueueSubmitCommands(queue_, list);
  dkQueueFlush(queue_);
  dkQueueWaitIdle(queue_);

  std::memcpy(rgba_out, rb.cpu_ptr, 4);
  return true;
}

bool Deko3dCommandProcessor::ReadbackImage3DPixel(const DkImage* img, uint32_t x, uint32_t y,
                                                  uint32_t z, uint8_t rgba_out[4]) {
  if (!cmdbuf_ || !queue_ || !img) {
    return false;
  }
  UploadAlloc rb = slab_pool_.AllocUpload(256u, 0x100);
  if (!rb.valid()) return false;
  std::memset(rb.cpu_ptr, 0, 256u);

  dkCmdBufClear(cmdbuf_);
  dkCmdBufAddMemory(cmdbuf_, cmd_mem_, frame_slot_ * cmd_per_frame_, cmd_per_frame_);
  DkImageView src_view{};
  dkImageViewDefaults(&src_view, img);
  src_view.type = DkImageType_3D;
  src_view.layerOffset = 0;
  src_view.layerCount = 1;
  DkImageRect rect{x, y, z, 1, 1, 1};
  DkCopyBuf dst{rb.gpu_addr, 0, 0};
  dkCmdBufCopyImageToBuffer(cmdbuf_, &src_view, &rect, &dst, 0);
  dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_L2Cache);
  DkCmdList list = dkCmdBufFinishList(cmdbuf_);
  dkQueueSubmitCommands(queue_, list);
  dkQueueFlush(queue_);
  dkQueueWaitIdle(queue_);

  std::memcpy(rgba_out, rb.cpu_ptr, 4);
  return true;
}

bool Deko3dCommandProcessor::ReadbackPresentedPixel(uint32_t x, uint32_t y, uint8_t rgba_out[4]) {
  if (!offscreen_present_alloc_.valid()) return false;
  return ReadbackImagePixel(&offscreen_present_, x, y, rgba_out);
}

bool Deko3dCommandProcessor::TestClearColorRt0AndReadback(float r, float g, float b, float a,
                                                          uint8_t rgba_out[4]) {
  const DkImage* rt0 = rt_cache_.last_color_rt0_image();
  if (!cmdbuf_ || !queue_ || !rt0) return false;
  dkCmdBufClear(cmdbuf_);
  dkCmdBufAddMemory(cmdbuf_, cmd_mem_, frame_slot_ * cmd_per_frame_, cmd_per_frame_);
  DkImageView view{};
  dkImageViewDefaults(&view, rt0);
  view.type = DkImageType_2D;
  view.layerOffset = 0;
  view.layerCount = 1;
  const DkImageView* ptr = &view;
  dkCmdBufBindRenderTargets(cmdbuf_, &ptr, 1, nullptr);
  DkScissor sc{0, 0, kSwapWidth, kSwapHeight};
  dkCmdBufSetScissors(cmdbuf_, 0, &sc, 1);
  dkCmdBufClearColorFloat(cmdbuf_, 0, DkColorMask_RGBA, r, g, b, a);
  dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_Image);
  DkCmdList list = dkCmdBufFinishList(cmdbuf_);
  dkQueueSubmitCommands(queue_, list);
  dkQueueFlush(queue_);
  dkQueueWaitIdle(queue_);
  return ReadbackImagePixel(rt0, 640, 360, rgba_out);
}

void Deko3dCommandProcessor::DebugRunRt5Isolation(char* out, size_t cap) {
  if (!out || cap == 0) return;
  const DkImage* rt0 = rt_cache_.last_color_rt0_image();
  if (!cmdbuf_ || !queue_ || !rt0 || !shader_pack_.test_xenos_vs() ||
      !shader_pack_.test_xenos_ps() || !shader_pack_.diag_ubo0_vs() ||
      !shader_pack_.diag_ubo4_vs() || !shader_pack_.diag_ssbo_c0_vs() ||
      !shader_pack_.diag_ssbo_dyn_vs()) {
    std::snprintf(out, cap, "unavailable");
    return;
  }

  // Write a known RGB sentinel (0.75, 0.50, 0.25, 1.0) at vtx_cpu_[0..15] for P4_ssbo_c0.
  if (vtx_cpu_ && vtx_total_size_ >= 16u) {
    const float c0_sentinel[4] = {0.75f, 0.50f, 0.25f, 1.0f};
    std::memcpy(vtx_cpu_, c0_sentinel, sizeof(c0_sentinel));
  }

  auto run_probe = [&](const DkShader* vs, bool use_push_const,
                       const float ndc_rgb[3], uint8_t rgba_out[4]) -> bool {
    std::memset(rgba_out, 0, 4);
    dkCmdBufClear(cmdbuf_);
    dkCmdBufAddMemory(cmdbuf_, cmd_mem_, frame_slot_ * cmd_per_frame_, cmd_per_frame_);
    texture_cache_.BindDescriptorSets(cmdbuf_);
    dkCmdBufBindStorageBuffer(cmdbuf_, DkStage_Vertex, kSsboSharedMemory,
                              vtx_gpu_, vtx_total_size_);
    dkCmdBufBindStorageBuffer(cmdbuf_, DkStage_Fragment, kSsboSharedMemory,
                              vtx_gpu_, vtx_total_size_);
    dkCmdBufBarrier(cmdbuf_, DkBarrier_Primitives,
                    DkInvalidateFlags_Shader | DkInvalidateFlags_Descriptors |
                    DkInvalidateFlags_L2Cache);

    DkImageView view{};
    dkImageViewDefaults(&view, rt0);
    view.type = DkImageType_2D;
    view.layerOffset = 0;
    view.layerCount = 1;
    const DkImageView* ptr = &view;
    dkCmdBufBindRenderTargets(cmdbuf_, &ptr, 1, nullptr);

    DkViewport vp{0.0f, 0.0f, static_cast<float>(kSwapWidth), static_cast<float>(kSwapHeight),
                  0.0f, 1.0f};
    DkScissor sc{0, 0, kSwapWidth, kSwapHeight};
    dkCmdBufSetViewports(cmdbuf_, 0, &vp, 1);
    dkCmdBufSetScissors(cmdbuf_, 0, &sc, 1);
    dkCmdBufClearColorFloat(cmdbuf_, 0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 0.0f);

    DkMultisampleState ms;
    dkMultisampleStateDefaults(&ms);
    dkCmdBufBindMultisampleState(cmdbuf_, &ms);
    dkCmdBufBindVtxAttribState(cmdbuf_, nullptr, 0);
    dkCmdBufBindVtxBufferState(cmdbuf_, nullptr, 0);

    DkRasterizerState rs;
    dkRasterizerStateDefaults(&rs);
    rs.cullMode = DkFace_None;
    dkCmdBufBindRasterizerState(cmdbuf_, &rs);

    DkColorState cs;
    dkColorStateDefaults(&cs);
    dkCmdBufBindColorState(cmdbuf_, &cs);
    DkColorWriteState cws;
    dkColorWriteStateDefaults(&cws);
    dkCmdBufBindColorWriteState(cmdbuf_, &cws);
    DkBlendState bs;
    dkBlendStateDefaults(&bs);
    dkCmdBufBindBlendStates(cmdbuf_, 0, &bs, 1);

    DkDepthStencilState dss;
    dkDepthStencilStateDefaults(&dss);
    dss.depthTestEnable = false;
    dss.depthWriteEnable = false;
    dkCmdBufBindDepthStencilState(cmdbuf_, &dss);

    const DkShader* shs[2] = {vs, shader_pack_.test_xenos_ps()};
    dkCmdBufBindShaders(cmdbuf_, DkStageFlag_GraphicsMask, shs, 2);

    Deko3dSystemConstants sysc{};
    sysc.ndc_scale[0] = ndc_rgb[0];
    sysc.ndc_scale[1] = ndc_rgb[1];
    sysc.ndc_scale[2] = ndc_rgb[2];
    const uint32_t sys_sz = AlignUpU32(sizeof(sysc), DK_UNIFORM_BUF_ALIGNMENT);
    UploadAlloc u_sys = slab_pool_.AllocUpload(sys_sz, DK_UNIFORM_BUF_ALIGNMENT);
    UploadAlloc u_vfc = slab_pool_.AllocUpload(256u, DK_UNIFORM_BUF_ALIGNMENT);
    UploadAlloc u_pfc = slab_pool_.AllocUpload(256u, DK_UNIFORM_BUF_ALIGNMENT);
    UploadAlloc u_fetch = slab_pool_.AllocUpload(768u, DK_UNIFORM_BUF_ALIGNMENT);
    if (!u_sys.valid() || !u_vfc.valid() || !u_pfc.valid() || !u_fetch.valid()) return false;

    const float c0v[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float c0p[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    uint32_t fw[192]{};
    fw[0] = last_draw_snap_.fetch0_staged;
    fw[1] = 24u << 2;

    if (use_push_const) {
      dkCmdBufPushConstants(cmdbuf_, u_sys.gpu_addr, sys_sz, 0, sizeof(sysc), &sysc);
      dkCmdBufPushConstants(cmdbuf_, u_vfc.gpu_addr, 256u, 0, sizeof(c0v), c0v);
      dkCmdBufPushConstants(cmdbuf_, u_pfc.gpu_addr, 256u, 0, sizeof(c0p), c0p);
      dkCmdBufPushConstants(cmdbuf_, u_fetch.gpu_addr, 768u, 0, sizeof(fw), fw);
    } else {
      std::memset(u_sys.cpu_ptr, 0, sys_sz);
      std::memcpy(u_sys.cpu_ptr, &sysc, sizeof(sysc));
      std::memset(u_vfc.cpu_ptr, 0, 256u); std::memcpy(u_vfc.cpu_ptr, c0v, sizeof(c0v));
      std::memset(u_pfc.cpu_ptr, 0, 256u); std::memcpy(u_pfc.cpu_ptr, c0p, sizeof(c0p));
      std::memcpy(u_fetch.cpu_ptr, fw, sizeof(fw));
    }
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, 0, u_sys.gpu_addr, sys_sz);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, 1, u_vfc.gpu_addr, 256u);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, 2, u_pfc.gpu_addr, 256u);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, 4, u_fetch.gpu_addr, 768u);

    const DkResHandle fb = texture_cache_.MakeSwapHandle(texture_cache_.fallback_image_id());
    dkCmdBufBindTextures(cmdbuf_, DkStage_Fragment, 0, &fb, 1);
    dkCmdBufDraw(cmdbuf_, DkPrimitive_Triangles, 3, 1, 0, 0);
    dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_Image);
    DkCmdList list = dkCmdBufFinishList(cmdbuf_);
    dkQueueSubmitCommands(queue_, list);
    dkQueueFlush(queue_);
    dkQueueWaitIdle(queue_);
    return ReadbackImagePixel(rt0, 640, 360, rgba_out);
  };

  const float rgb_test[3] = {0.75f, 0.50f, 0.25f};
  const float rgb_one[3]  = {1.0f, 1.0f, 1.0f};
  uint8_t p1[4]{}, p2[4]{}, p3[4]{}, p4[4]{}, p5[4]{}, p6[4]{};
  run_probe(shader_pack_.diag_ubo0_vs(),     false, rgb_test, p1);
  run_probe(shader_pack_.diag_ubo0_vs(),     true,  rgb_test, p2);
  run_probe(shader_pack_.diag_ubo4_vs(),     true,  rgb_one,  p3);
  run_probe(shader_pack_.diag_ssbo_c0_vs(),  true,  rgb_one,  p4);
  run_probe(shader_pack_.diag_ssbo_dyn_vs(), true,  rgb_one,  p5);
  run_probe(shader_pack_.test_xenos_vs(),    true,  rgb_one,  p6);

  std::snprintf(
      out, cap,
      "P1_ubo0_cpu=(%u,%u,%u,%u) P2_ubo0_pc=(%u,%u,%u,%u) "
      "P3_ubo4=(%u,%u,%u,%u) P4_ssbo_c0=(%u,%u,%u,%u) "
      "P5_ssbo_dyn=(%u,%u,%u,%u) P6_tevs_pc=(%u,%u,%u,%u) pipenop=%u",
      p1[0], p1[1], p1[2], p1[3], p2[0], p2[1], p2[2], p2[3],
      p3[0], p3[1], p3[2], p3[3], p4[0], p4[1], p4[2], p4[3],
      p5[0], p5[1], p5[2], p5[3], p6[0], p6[1], p6[2], p6[3],
      g_ssbo_pipenop_patched.load(std::memory_order_relaxed));
}

Deko3dFrameCounters Deko3dCommandProcessor::counters() const {
  SyncPerfAtomics();
  Deko3dFrameCounters c;
  c.shaders_loaded = shaders_loaded_.load(std::memory_order_relaxed);
  c.shaders_matched_dkpk = shaders_matched_dkpk_.load(std::memory_order_relaxed);
  c.draws_issued = draws_issued_local_;
  c.draws_recorded_gpu = draws_recorded_local_;
  c.copies_issued = copies_issued_local_;
  c.swaps_issued = swaps_issued_.load(std::memory_order_relaxed);
  c.static_vb_hits = static_vb_hits_local_;
  c.dyn_vb_copies = dyn_vb_copies_local_;
  c.static_ib_hits = static_ib_hits_local_;
  c.dyn_ib_swaps = dyn_ib_swaps_local_;
  c.state_binds_emitted = state_binds_emitted_local_;
  c.state_binds_skipped = state_binds_skipped_local_;
  c.rt_binds_emitted = rt_cache_.rt_binds_emitted();
  c.rt_binds_skipped = rt_cache_.rt_binds_skipped();
  c.ubo_uploads_emitted = ubo_uploads_emitted_local_;
  c.ubo_uploads_skipped = ubo_uploads_skipped_local_;
  c.zero_copy_resolves = rt_cache_.zero_copy_resolves();
  c.band_resolves_stitched = rt_cache_.band_resolves_stitched();
  c.untile_skipped_draws = untile_skipped_draws_;
  c.deferred_clears = rt_cache_.deferred_clears_executed();
  c.small_readbacks_queued = rt_cache_.small_readbacks_queued();
  c.small_readbacks_completed = rt_cache_.small_readbacks_completed();
  c.fast_tex_cache_hits = texture_cache_.fast_cache_hits();
  c.cmd_overflow_allocs = cmd_overflow_total_;
  c.early_z_draws = early_z_draws_;
  c.depth_alpha_draws = depth_alpha_draws_;
  c.unsigned_ps_draws = unsigned_ps_draws_;
  c.noop_draws_skipped = noop_draws_skipped_;
  c.untile_resolves_skipped = rt_cache_.untile_resolves_skipped();
  c.resolve_barriers_elided = rt_cache_.resolve_barriers_elided();
  c.shared_depth_alias_hits = rt_cache_.shared_depth_alias_hits();
  c.depth_rect_clears_executed = rt_cache_.depth_rect_clears_executed();
  c.tile720_color_alias_clears = rt_cache_.tile720_color_alias_clears();
  c.vs_fetch_uploads = vs_fetch_uploads_;
  c.ps_fetch_uploads = ps_fetch_uploads_;
  c.vs_float_dirty_skips = vs_float_dirty_skips_;
  c.ps_float_dirty_skips = ps_float_dirty_skips_;
  c.sys_ubo_uploads = sys_ubo_uploads_;
  c.shader_hash_fast_hits = shader_hash_fast_hits_.load(std::memory_order_relaxed);
  return c;
}

// ============================================================================
// Deko3dGraphicsSystem
// ============================================================================

Deko3dGraphicsSystem::Deko3dGraphicsSystem(bool headless) : headless_(headless) {}

Deko3dGraphicsSystem::~Deko3dGraphicsSystem() = default;

rex::X_STATUS Deko3dGraphicsSystem::SetupPresentation(::rex::ui::WindowedAppContext* app_context) {
  app_context_ = app_context;
  REXGPU_INFO("Deko3dGraphicsSystem: SetupPresentation (headless={})", headless_ ? 1 : 0);
  return static_cast<rex::X_STATUS>(0x00000000U);
}

void Deko3dGraphicsSystem::CreateProvider(bool /*with_presentation*/) {}

std::unique_ptr<rex::graphics::CommandProcessor> Deko3dGraphicsSystem::CreateCommandProcessor() {
  return std::make_unique<Deko3dCommandProcessor>(this, kernel_state_, headless_);
}

}  // namespace fh1::deko3d

// ============================================================================
// Static Switch GPU Plugin Factory (consumed by ShiftGlue LoadGpuPlugin)
// ============================================================================

extern "C" {

uint32_t rex_gpu_abi_version() {
  return rex::system::kGpuPluginAbiVersion;
}

const char* rex_gpu_backend_name() {
  return "deko3d";
}

rex::system::IGraphicsSystem* rex_gpu_create(uint32_t abi_version,
                                             const rex::system::GpuCreateInfo* info) {
  if (abi_version != rex::system::kGpuPluginAbiVersion) {
    return nullptr;
  }
  const char* backend = (info && info->backend) ? info->backend : "deko3d";
  if (std::strcmp(backend, "null") == 0) {
    return new rex::graphics::null::NullGraphicsSystem();
  }
  if (std::strcmp(backend, "deko3d") == 0 ||
      std::strcmp(backend, "deko3d-headless") == 0 ||
      std::strcmp(backend, "any") == 0) {
    bool headless = (std::strcmp(backend, "deko3d-headless") == 0);
    if (std::FILE* cfg = std::fopen("sdmc:/switch/fh1/fh1_deko3d.cfg", "r")) {
      char line[64] = {};
      if (std::fgets(line, sizeof(line), cfg)) {
        if (std::strstr(line, "headless=1")) headless = true;
        else if (std::strstr(line, "headless=0")) headless = false;
      }
      std::fclose(cfg);
    }
    return new fh1::deko3d::Deko3dGraphicsSystem(headless);
  }
  return nullptr;
}

}  // extern "C"
