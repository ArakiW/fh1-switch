// SPDX-License-Identifier: BSD-3-Clause
// deko3d_texture_cache.cpp -- High-performance Xenos texture untiling (ARM64
// NEON endian swap, specialized block untiling, full mip chain, signed/depth/
// CTX1/DXT3A, adaptive-decay dynamic revalidation), LRU GPU DkImage cache,
// dimension-safe fallbacks, EDRAM-resolved surface registration, and FH1 lit
// shadow-mask override.

#include "deko3d_texture_cache.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#if defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif
#endif

#include <xxhash.h>

#include <rex/cvar.h>
#include <rex/graphics/pipeline/texture/info.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/logging.h>
#include <rex/math.h>

REXCVAR_DEFINE_INT32(deko3d_max_anisotropy, 4, "GPU",
                     "Maximum hardware anisotropic filtering level (1..16) in Switch deko3d.")
    .range(1, 16)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_INT32(deko3d_max_tex_size, 0, "GPU",
                     "Optional mip-0 resolution cap for tiled mipmapped world textures "
                     "(0 = uncapped, e.g. 512 = cap 1024+/2048+ world textures to 512 while "
                     "keeping linear/1-mip UI, HUD, fonts, video, and 720p RTs full-res).")
    .range(0, 2048)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

extern "C" void fh1_switch_boot_log_line(const char* line);

namespace fh1::deko3d {

namespace {

using namespace rex::graphics;

enum class CpuDecodeKind : uint8_t {
  kNone = 0,
  kDepthUnorm24,
  kDepthFloat24,
  kCtx1ToRG8,
  kDxt3aToR8,
  kDxt3a1111ToRGBA8,
  kR11G11B10ToRGBA16,
  kR10G11B11ToRGBA16,
  kR5G5B6ToRGBA8,
  kRGB32FToRGBA32F,
};

struct FormatMapping {
  DkImageFormat dk_format = DkImageFormat_None;
  uint32_t block_w = 1;
  uint32_t block_h = 1;
  uint32_t guest_bpb = 4;
  uint32_t host_bpb = 4;  // per host block (same as guest_bpb unless CPU-decoded)
  uint32_t host_block_w = 1;
  uint32_t host_block_h = 1;
  uint32_t host_swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
  CpuDecodeKind decode = CpuDecodeKind::kNone;
};

FormatMapping MapXenosTextureFormat(xenos::TextureFormat fmt, bool is_signed) {
  switch (fmt) {
    case xenos::TextureFormat::k_8_8_8_8:
    case xenos::TextureFormat::k_8_8_8_8_A:
    case xenos::TextureFormat::k_8_8_8_8_AS_16_16_16_16:
    case xenos::TextureFormat::k_8_8_8_8_GAMMA_EDRAM:
      return {is_signed ? DkImageFormat_RGBA8_Snorm : DkImageFormat_RGBA8_Unorm,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_8:
    case xenos::TextureFormat::k_8_A:
      return {is_signed ? DkImageFormat_R8_Snorm : DkImageFormat_R8_Unorm,
              1, 1, 1, 1, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR};
    case xenos::TextureFormat::k_8_8:
      return {is_signed ? DkImageFormat_RG8_Snorm : DkImageFormat_RG8_Unorm,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG};
    case xenos::TextureFormat::k_5_6_5:
      // Verified via libdeko3d maxwell::formatTraits: RGB565_Unorm (hw_fmt 0x15,
      // swz RGB1) maps [4:0]=R, [10:5]=G, [15:11]=B, matching Xbox 360 k_5_6_5.
      return {DkImageFormat_RGB565_Unorm,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB};
    case xenos::TextureFormat::k_6_5_5:
      return {DkImageFormat_RGBA8_Unorm,
              1, 1, 2, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB,
              CpuDecodeKind::kR5G5B6ToRGBA8};
    case xenos::TextureFormat::k_1_5_5_5:
      // Verified via libdeko3d maxwell::formatTraits: RGB5A1_Unorm (hw_fmt 0x14,
      // swz RGBA) maps [4:0]=R, [9:5]=G, [14:10]=B, [15]=A, matching Xbox 360 k_1_5_5_5.
      return {DkImageFormat_RGB5A1_Unorm,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_4_4_4_4:
      return {DkImageFormat_RGBA4_Unorm,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_2_10_10_10:
    case xenos::TextureFormat::k_2_10_10_10_AS_16_16_16_16:
      return {DkImageFormat_RGB10A2_Unorm,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_10_11_11:
    case xenos::TextureFormat::k_10_11_11_AS_16_16_16_16:
      return {is_signed ? DkImageFormat_RGBA16_Snorm : DkImageFormat_RGBA16_Unorm,
              1, 1, 4, 8, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB,
              CpuDecodeKind::kR11G11B10ToRGBA16};
    case xenos::TextureFormat::k_11_11_10:
    case xenos::TextureFormat::k_11_11_10_AS_16_16_16_16:
      return {is_signed ? DkImageFormat_RGBA16_Snorm : DkImageFormat_RGBA16_Unorm,
              1, 1, 4, 8, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB,
              CpuDecodeKind::kR10G11B11ToRGBA16};
    case xenos::TextureFormat::k_16:
      return {is_signed ? DkImageFormat_R16_Snorm : DkImageFormat_R16_Unorm,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR};
    case xenos::TextureFormat::k_16_16:
      return {is_signed ? DkImageFormat_RG16_Snorm : DkImageFormat_RG16_Unorm,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG};
    case xenos::TextureFormat::k_16_16_16_16:
      return {is_signed ? DkImageFormat_RGBA16_Snorm : DkImageFormat_RGBA16_Unorm,
              1, 1, 8, 8, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_16_FLOAT:
    case xenos::TextureFormat::k_16_EXPAND:
      return {DkImageFormat_R16_Float,
              1, 1, 2, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR};
    case xenos::TextureFormat::k_16_16_FLOAT:
    case xenos::TextureFormat::k_16_16_EXPAND:
      return {DkImageFormat_RG16_Float,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG};
    case xenos::TextureFormat::k_16_16_16_16_FLOAT:
    case xenos::TextureFormat::k_16_16_16_16_EXPAND:
      return {DkImageFormat_RGBA16_Float,
              1, 1, 8, 8, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_32_FLOAT:
      return {DkImageFormat_R32_Float,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR};
    case xenos::TextureFormat::k_32_32_FLOAT:
      return {DkImageFormat_RG32_Float,
              1, 1, 8, 8, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG};
    case xenos::TextureFormat::k_32_32_32_FLOAT:
      return {DkImageFormat_RGBA32_Float,
              1, 1, 12, 16, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB,
              CpuDecodeKind::kRGB32FToRGBA32F};
    case xenos::TextureFormat::k_32_32_32_32_FLOAT:
      return {DkImageFormat_RGBA32_Float,
              1, 1, 16, 16, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_24_8:
      return {DkImageFormat_R32_Float,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR,
              CpuDecodeKind::kDepthUnorm24};
    case xenos::TextureFormat::k_24_8_FLOAT:
      return {DkImageFormat_R32_Float,
              1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR,
              CpuDecodeKind::kDepthFloat24};
    case xenos::TextureFormat::k_DXT1:
    case xenos::TextureFormat::k_DXT1_AS_16_16_16_16:
      return {DkImageFormat_RGBA_BC1,
              4, 4, 8, 8, 4, 4, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_DXT2_3:
    case xenos::TextureFormat::k_DXT2_3_AS_16_16_16_16:
      return {DkImageFormat_RGBA_BC2,
              4, 4, 16, 16, 4, 4, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_DXT4_5:
    case xenos::TextureFormat::k_DXT4_5_AS_16_16_16_16:
      return {DkImageFormat_RGBA_BC3,
              4, 4, 16, 16, 4, 4, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
    case xenos::TextureFormat::k_DXT5A:
      // Match vulkan/texture_cache.cpp:373-377: k_DXT5A & k_DXN are unsigned-only
      // formats on Xenos (signed/biased decoding is done in shader math, never
      // via BC4_Snorm / BC5_Snorm which inverts normal-map channels!).
      return {DkImageFormat_R_BC4_Unorm,
              4, 4, 8, 8, 4, 4, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR};
    case xenos::TextureFormat::k_DXN:
      return {DkImageFormat_RG_BC5_Unorm,
              4, 4, 16, 16, 4, 4, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG};
    case xenos::TextureFormat::k_CTX1:
      return {DkImageFormat_RG8_Unorm,
              4, 4, 8, 2, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG,
              CpuDecodeKind::kCtx1ToRG8};
    case xenos::TextureFormat::k_DXT3A:
      return {DkImageFormat_R8_Unorm,
              4, 4, 8, 1, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR,
              CpuDecodeKind::kDxt3aToR8};
    case xenos::TextureFormat::k_DXT3A_AS_1_1_1_1:
      return {DkImageFormat_RGBA8_Unorm,
              4, 4, 8, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA,
              CpuDecodeKind::kDxt3a1111ToRGBA8};
    default:
      return {DkImageFormat_None, 1, 1, 4, 4, 1, 1, xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA};
  }
}

constexpr uint32_t kSwzRgba = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
constexpr uint32_t kSwzBgra =
    (xenos::XE_GPU_TEXTURE_SWIZZLE_B << 0) |
    (xenos::XE_GPU_TEXTURE_SWIZZLE_G << 3) |
    (xenos::XE_GPU_TEXTURE_SWIZZLE_R << 6) |
    (xenos::XE_GPU_TEXTURE_SWIZZLE_A << 9);

inline DkImageSwizzle MapXenosSwizzleToDk(uint32_t s) {
  switch (s & 0x7u) {
    case xenos::XE_GPU_TEXTURE_SWIZZLE_R: return DkImageSwizzle_Red;
    case xenos::XE_GPU_TEXTURE_SWIZZLE_G: return DkImageSwizzle_Green;
    case xenos::XE_GPU_TEXTURE_SWIZZLE_B: return DkImageSwizzle_Blue;
    case xenos::XE_GPU_TEXTURE_SWIZZLE_A: return DkImageSwizzle_Alpha;
    case xenos::XE_GPU_TEXTURE_SWIZZLE_0: return DkImageSwizzle_Zero;
    case xenos::XE_GPU_TEXTURE_SWIZZLE_1: return DkImageSwizzle_One;
    default:                              return DkImageSwizzle_Zero;
  }
}

inline void ApplyPackedSwizzle(DkImageView& view, uint32_t swz12) {
  for (uint32_t i = 0; i < 4u; ++i) {
    view.swizzle[i] = MapXenosSwizzleToDk((swz12 >> (i * 3u)) & 0x7u);
  }
}

inline DkImageFormat ToSrgbFormat(DkImageFormat fmt) {
  switch (fmt) {
    case DkImageFormat_RGBA8_Unorm: return DkImageFormat_RGBA8_Unorm_sRGB;
    case DkImageFormat_RGBA_BC1:    return DkImageFormat_RGBA_BC1_sRGB;
    case DkImageFormat_RGBA_BC2:    return DkImageFormat_RGBA_BC2_sRGB;
    case DkImageFormat_RGBA_BC3:    return DkImageFormat_RGBA_BC3_sRGB;
    default:                        return DkImageFormat_None;
  }
}

inline uint32_t HostSwizzleForDkFormat(DkImageFormat fmt) {
  switch (fmt) {
    case DkImageFormat_R8_Unorm:
    case DkImageFormat_R8_Snorm:
    case DkImageFormat_R16_Float:
    case DkImageFormat_R16_Unorm:
    case DkImageFormat_R16_Snorm:
    case DkImageFormat_R32_Float:
    case DkImageFormat_R_BC4_Unorm:
      return xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR;
    case DkImageFormat_RG8_Unorm:
    case DkImageFormat_RG8_Snorm:
    case DkImageFormat_RG16_Float:
    case DkImageFormat_RG16_Unorm:
    case DkImageFormat_RG16_Snorm:
    case DkImageFormat_RG32_Float:
    case DkImageFormat_RG_BC5_Unorm:
      return xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG;
    default:
      return xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
  }
}

inline bool FetchHasRgbGammaOnly(const xenos::xe_gpu_texture_fetch_t& fetch) {
  return fetch.type == xenos::FetchConstantType::kTexture &&
         fetch.sign_x == xenos::TextureSign::kGamma &&
         fetch.sign_y == xenos::TextureSign::kGamma &&
         fetch.sign_z == xenos::TextureSign::kGamma &&
         fetch.sign_w != xenos::TextureSign::kGamma;
}

uint32_t ComposeGuestToHostSwizzle(uint32_t guest_swizzle, uint32_t host_format_swizzle) {
  uint32_t host_swizzle = 0;
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t g = (guest_swizzle >> (3u * i)) & 0x7u;
    uint32_t h;
    if (g >= xenos::XE_GPU_TEXTURE_SWIZZLE_0) {
      h = g & 0x5u;
    } else {
      h = (host_format_swizzle >> (3u * g)) & 0x7u;
    }
    host_swizzle |= (h << (3u * i));
  }
  return host_swizzle;
}

// Single-pass ARM64 NEON copy + endian swap from cached guest RAM straight to
// write-only CpuUncached upload ring memory (zero uncached reads!).
void CopyEndianSwapBuffer(uint8_t* __restrict dst, const uint8_t* __restrict src,
                          size_t size, xenos::Endian endian) {
  size_t i = 0;
  switch (endian) {
    case xenos::Endian::k8in16:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint8x16_t v = vld1q_u8(src + i);
        vst1q_u8(dst + i, vrev16q_u8(v));
      }
#endif
      for (; i + 1 < size; i += 2) {
        dst[i] = src[i + 1];
        dst[i + 1] = src[i];
      }
      if (i < size) dst[i] = src[i];
      break;
    case xenos::Endian::k8in32:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint8x16_t v = vld1q_u8(src + i);
        vst1q_u8(dst + i, vrev32q_u8(v));
      }
#endif
      for (; i + 3 < size; i += 4) {
        uint32_t w;
        std::memcpy(&w, src + i, 4);
        w = __builtin_bswap32(w);
        std::memcpy(dst + i, &w, 4);
      }
      for (; i < size; ++i) dst[i] = src[i];
      break;
    case xenos::Endian::k16in32:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint16x8_t v = vreinterpretq_u16_u8(vld1q_u8(src + i));
        vst1q_u8(dst + i, vreinterpretq_u8_u16(vrev32q_u16(v)));
      }
#endif
      for (; i + 3 < size; i += 4) {
        dst[i + 0] = src[i + 2];
        dst[i + 1] = src[i + 3];
        dst[i + 2] = src[i + 0];
        dst[i + 3] = src[i + 1];
      }
      for (; i < size; ++i) dst[i] = src[i];
      break;
    default:
      std::memcpy(dst, src, size);
      break;
  }
}

// ARM64 NEON-vectorized Xbox 360 endian byte-swap (16 bytes/cycle on Cortex-A57).
void EndianSwapBuffer(uint8_t* data, size_t size, xenos::Endian endian) {
  size_t i = 0;
  switch (endian) {
    case xenos::Endian::k8in16:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint8x16_t v = vld1q_u8(data + i);
        vst1q_u8(data + i, vrev16q_u8(v));
      }
#endif
      for (; i + 1 < size; i += 2) {
        std::swap(data[i], data[i + 1]);
      }
      break;
    case xenos::Endian::k8in32:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint8x16_t v = vld1q_u8(data + i);
        vst1q_u8(data + i, vrev32q_u8(v));
      }
#endif
      for (; i + 3 < size; i += 4) {
        uint32_t w;
        std::memcpy(&w, data + i, 4);
        w = __builtin_bswap32(w);
        std::memcpy(data + i, &w, 4);
      }
      break;
    case xenos::Endian::k16in32:
#if defined(__aarch64__) || defined(_M_ARM64)
      for (; i + 16 <= size; i += 16) {
        uint16x8_t v = vreinterpretq_u16_u8(vld1q_u8(data + i));
        vst1q_u8(data + i, vreinterpretq_u8_u16(vrev32q_u16(v)));
      }
#endif
      for (; i + 3 < size; i += 4) {
        std::swap(data[i], data[i + 2]);
        std::swap(data[i + 1], data[i + 3]);
      }
      break;
    default:
      break;
  }
}

// Compile-time block-size specialized 2D tiled-to-linear untiler (avoids
// per-block variable memcpy call overhead inside inner pixel loop).
template <uint32_t kBpb, uint32_t kBpbLog2>
void UntileSlice2D(const uint8_t* __restrict src, uint8_t* __restrict dst,
                   uint32_t g_bx, uint32_t g_by, uint32_t pitch_blocks,
                   uint32_t packed_x, uint32_t packed_y) {
  for (uint32_t by = 0; by < g_by; ++by) {
    uint8_t* row_dst = dst + by * g_bx * kBpb;
    const int32_t ty = static_cast<int32_t>(by + packed_y);
    for (uint32_t bx = 0; bx < g_bx; ++bx) {
      const int32_t off = texture_util::GetTiledOffset2D(
          static_cast<int32_t>(bx + packed_x), ty, pitch_blocks, kBpbLog2);
      std::memcpy(row_dst + bx * kBpb, src + static_cast<size_t>(off), kBpb);
    }
  }
}

void DispatchUntileSlice2D(const uint8_t* src, uint8_t* dst,
                           uint32_t g_bx, uint32_t g_by, uint32_t pitch_blocks,
                           uint32_t packed_x, uint32_t packed_y,
                           uint32_t bpb, uint32_t bpb_log2) {
  switch (bpb) {
    case 1:  UntileSlice2D<1, 0>(src, dst, g_bx, g_by, pitch_blocks, packed_x, packed_y); break;
    case 2:  UntileSlice2D<2, 1>(src, dst, g_bx, g_by, pitch_blocks, packed_x, packed_y); break;
    case 4:  UntileSlice2D<4, 2>(src, dst, g_bx, g_by, pitch_blocks, packed_x, packed_y); break;
    case 8:  UntileSlice2D<8, 3>(src, dst, g_bx, g_by, pitch_blocks, packed_x, packed_y); break;
    case 16: UntileSlice2D<16, 4>(src, dst, g_bx, g_by, pitch_blocks, packed_x, packed_y); break;
    default:
      for (uint32_t by = 0; by < g_by; ++by) {
        for (uint32_t bx = 0; bx < g_bx; ++bx) {
          const int32_t off = texture_util::GetTiledOffset2D(
              static_cast<int32_t>(bx + packed_x),
              static_cast<int32_t>(by + packed_y), pitch_blocks, bpb_log2);
          std::memcpy(dst + (by * g_bx + bx) * bpb, src + static_cast<size_t>(off), bpb);
        }
      }
      break;
  }
}

// Fast O(1) 5-band sampled content hash for dynamic guest textures (WMV/Bink
// video frames, HUD text atlases, streamed world/car textures reusing addresses).
// Hashes 5 x 1 KiB stripes across 0/25/50/75/100% of the surface (5 KiB total)
// via 4-way unrolled ARM64 hardware CRC32C + prefetch (~5x faster than XXH3).
inline uint64_t Crc32cStripe64(const uint8_t* data, uint32_t size, uint64_t seed) {
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
  uint32_t c0 = static_cast<uint32_t>(seed) ^ size;
  uint32_t c1 = static_cast<uint32_t>(seed >> 32) ^ 0x9E3779B9u;
  uint32_t c2 = c0 ^ 0x85EBCA6Bu;
  uint32_t c3 = c1 ^ 0xC2B2AE35u;
  uint32_t off = 0;
  for (; off + 32u <= size; off += 32u) {
    if (off + 128u < size) {
      __builtin_prefetch(data + off + 128u, 0, 0);
    }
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

uint64_t ComputeSampledHash(const uint8_t* data, uint32_t size) {
  if (!data || size == 0) return 0;
  if (size <= 5120u) {
    return Crc32cStripe64(data, size, size);
  }
  const uint8_t* p0 = data;
  const uint8_t* p1 = data + ((size / 4u) & ~15u);
  const uint8_t* p2 = data + ((size / 2u) & ~15u);
  const uint8_t* p3 = data + (((size * 3u) / 4u) & ~15u);
  const uint8_t* p4 = data + (size - 1024u);
  __builtin_prefetch(p1, 0, 0);
  __builtin_prefetch(p2, 0, 0);
  __builtin_prefetch(p3, 0, 0);
  __builtin_prefetch(p4, 0, 0);
  uint64_t h = Crc32cStripe64(p0, 1024u, size);
  h = Crc32cStripe64(p1, 1024u, h ^ 0x9E3779B97F4A7C15ULL);
  h = Crc32cStripe64(p2, 1024u, h ^ 0xBF58476D1CE4E5B9ULL);
  h = Crc32cStripe64(p3, 1024u, h ^ 0x94D049BB133111EBULL);
  h = Crc32cStripe64(p4, 1024u, h ^ 0xD6E8FEB86659FD93ULL);
  return h;
}

void DecodeCtx1Slice(const uint8_t* src_blocks, uint8_t* dst_rg8,
                     uint32_t width, uint32_t height, uint32_t blocks_x, uint32_t blocks_y) {
  for (uint32_t by = 0; by < blocks_y; ++by) {
    for (uint32_t bx = 0; bx < blocks_x; ++bx) {
      const uint8_t* blk = src_blocks + (by * blocks_x + bx) * 8u;
      // Match shiftglue-sdk/src/graphics/pipeline/texture/conversion.cpp:54:
      // Xenos CTX1 stores {g0, r0, g1, r1} after endian swap (R in higher bits).
      const uint8_t g0 = blk[0], r0 = blk[1], g1 = blk[2], r1 = blk[3];
      uint32_t idx_bits = 0;
      std::memcpy(&idx_bits, blk + 4, 4);
      uint8_t cr[4] = {
          r0, r1,
          static_cast<uint8_t>((2u * r0 + r1 + 1u) / 3u),
          static_cast<uint8_t>((r0 + 2u * r1 + 1u) / 3u),
      };
      uint8_t cg[4] = {
          g0, g1,
          static_cast<uint8_t>((2u * g0 + g1 + 1u) / 3u),
          static_cast<uint8_t>((g0 + 2u * g1 + 1u) / 3u),
      };
      for (uint32_t py = 0; py < 4; ++py) {
        const uint32_t y = by * 4 + py;
        if (y >= height) break;
        for (uint32_t px = 0; px < 4; ++px) {
          const uint32_t x = bx * 4 + px;
          const uint32_t code = (idx_bits >> ((py * 4 + px) * 2u)) & 3u;
          if (x < width) {
            uint8_t* out = dst_rg8 + (y * width + x) * 2u;
            out[0] = cr[code];
            out[1] = cg[code];
          }
        }
      }
    }
  }
}

void DecodeDxt3aSlice(const uint8_t* src_blocks, uint8_t* dst_r8,
                      uint32_t width, uint32_t height, uint32_t blocks_x, uint32_t blocks_y) {
  for (uint32_t by = 0; by < blocks_y; ++by) {
    for (uint32_t bx = 0; bx < blocks_x; ++bx) {
      const uint8_t* blk = src_blocks + (by * blocks_x + bx) * 8u;
      for (uint32_t py = 0; py < 4; ++py) {
        const uint32_t y = by * 4 + py;
        if (y >= height) break;
        uint16_t row_bits = 0;
        std::memcpy(&row_bits, blk + py * 2u, 2);
        for (uint32_t px = 0; px < 4; ++px) {
          const uint32_t x = bx * 4 + px;
          if (x < width) {
            const uint8_t a4 = static_cast<uint8_t>((row_bits >> (px * 4u)) & 0xFu);
            dst_r8[y * width + x] = static_cast<uint8_t>((a4 << 4) | a4);
          }
        }
      }
    }
  }
}

void DecodeDxt3a1111Slice(const uint8_t* src_blocks, uint8_t* dst_rgba8,
                          uint32_t width, uint32_t height, uint32_t blocks_x, uint32_t blocks_y) {
  for (uint32_t by = 0; by < blocks_y; ++by) {
    for (uint32_t bx = 0; bx < blocks_x; ++bx) {
      const uint8_t* blk = src_blocks + (by * blocks_x + bx) * 8u;
      for (uint32_t py = 0; py < 4; ++py) {
        const uint32_t y = by * 4 + py;
        if (y >= height) break;
        uint16_t row_bits = 0;
        std::memcpy(&row_bits, blk + py * 2u, 2);
        for (uint32_t px = 0; px < 4; ++px) {
          const uint32_t x = bx * 4 + px;
          if (x < width) {
            const uint32_t n = (row_bits >> (px * 4u)) & 0xFu;
            uint8_t* out = dst_rgba8 + (y * width + x) * 4u;
            out[0] = (n & 4u) ? 255u : 0u;  // R
            out[1] = (n & 2u) ? 255u : 0u;  // G
            out[2] = (n & 1u) ? 255u : 0u;  // B
            out[3] = (n & 8u) ? 255u : 0u;  // A
          }
        }
      }
    }
  }
}

void DecodePacked10_11_11(const uint32_t* src, uint16_t* dst_rgba16, uint32_t count,
                          bool r10_first, bool is_signed) {
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t w = src[i];
    if (!is_signed) {
      if (!r10_first) {
        // k_10_11_11: B10 G11 R11
        const uint32_t r = w & 0x7FFu;
        const uint32_t g = (w >> 11) & 0x7FFu;
        const uint32_t b = (w >> 22) & 0x3FFu;
        dst_rgba16[i * 4 + 0] = static_cast<uint16_t>((r << 5) | (r >> 6));
        dst_rgba16[i * 4 + 1] = static_cast<uint16_t>((g << 5) | (g >> 6));
        dst_rgba16[i * 4 + 2] = static_cast<uint16_t>((b << 6) | (b >> 4));
      } else {
        // k_11_11_10: B11 G11 R10
        const uint32_t r = w & 0x3FFu;
        const uint32_t g = (w >> 10) & 0x7FFu;
        const uint32_t b = (w >> 21) & 0x7FFu;
        dst_rgba16[i * 4 + 0] = static_cast<uint16_t>((r << 6) | (r >> 4));
        dst_rgba16[i * 4 + 1] = static_cast<uint16_t>((g << 5) | (g >> 6));
        dst_rgba16[i * 4 + 2] = static_cast<uint16_t>((b << 5) | (b >> 6));
      }
      dst_rgba16[i * 4 + 3] = 0xFFFFu;
    } else {
      auto sext11 = [](uint32_t v) -> int16_t {
        const int32_t s = static_cast<int32_t>(v << 21) >> 21;
        return static_cast<int16_t>(std::clamp<int32_t>((s * 32767) / 1023, -32767, 32767));
      };
      auto sext10 = [](uint32_t v) -> int16_t {
        const int32_t s = static_cast<int32_t>(v << 22) >> 22;
        return static_cast<int16_t>(std::clamp<int32_t>((s * 32767) / 511, -32767, 32767));
      };
      int16_t r, g, b;
      if (!r10_first) {
        r = sext11(w);
        g = sext11(w >> 11);
        b = sext10(w >> 22);
      } else {
        r = sext10(w);
        g = sext11(w >> 10);
        b = sext11(w >> 21);
      }
      dst_rgba16[i * 4 + 0] = static_cast<uint16_t>(r);
      dst_rgba16[i * 4 + 1] = static_cast<uint16_t>(g);
      dst_rgba16[i * 4 + 2] = static_cast<uint16_t>(b);
      dst_rgba16[i * 4 + 3] = static_cast<uint16_t>(32767);
    }
  }
}

void DecodeR5G5B6(const uint16_t* src, uint8_t* dst_rgba8, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) {
    const uint16_t p = src[i];
    const uint8_t r5 = static_cast<uint8_t>(p & 0x1Fu);
    const uint8_t g5 = static_cast<uint8_t>((p >> 5) & 0x1Fu);
    const uint8_t b6 = static_cast<uint8_t>((p >> 10) & 0x3Fu);
    dst_rgba8[i * 4 + 0] = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
    dst_rgba8[i * 4 + 1] = static_cast<uint8_t>((g5 << 3) | (g5 >> 2));
    dst_rgba8[i * 4 + 2] = static_cast<uint8_t>((b6 << 2) | (b6 >> 4));
    dst_rgba8[i * 4 + 3] = 255u;
  }
}

DkWrapMode MapWrapMode(xenos::ClampMode cm) {
  switch (cm) {
    case xenos::ClampMode::kRepeat:
      return DkWrapMode_Repeat;
    case xenos::ClampMode::kMirroredRepeat:
      return DkWrapMode_MirroredRepeat;
    case xenos::ClampMode::kClampToEdge:
    case xenos::ClampMode::kClampToHalfway:
      return DkWrapMode_ClampToEdge;
    case xenos::ClampMode::kMirrorClampToEdge:
    case xenos::ClampMode::kMirrorClampToHalfway:
      return DkWrapMode_MirrorClampToEdge;
    case xenos::ClampMode::kClampToBorder:
    case xenos::ClampMode::kMirrorClampToBorder:
      return DkWrapMode_ClampToBorder;
    default:
      return DkWrapMode_ClampToEdge;
  }
}

DkFilter MapFilter(xenos::TextureFilter f) {
  return (f == xenos::TextureFilter::kPoint) ? DkFilter_Nearest : DkFilter_Linear;
}

DkMipFilter MapMipFilter(xenos::TextureFilter f) {
  switch (f) {
    case xenos::TextureFilter::kPoint:
      return DkMipFilter_Nearest;
    case xenos::TextureFilter::kLinear:
      return DkMipFilter_Linear;
    default:
      return DkMipFilter_None;
  }
}

inline uint32_t AlignUpU32(uint32_t v, uint32_t a) {
  return (v + a - 1u) & ~(a - 1u);
}

}  // namespace

uint32_t Deko3dTextureCache::ComputeHostTextureSwizzle(
    const xenos::xe_gpu_texture_fetch_t& fetch) {
  const FormatMapping fm = MapXenosTextureFormat(fetch.format, false);
  return ComposeGuestToHostSwizzle(fetch.swizzle & 0xFFFu, fm.host_swizzle);
}

bool Deko3dTextureCache::ShouldClearGammaSign(
    const xenos::xe_gpu_texture_fetch_t& fetch) const {
  if (!FetchHasRgbGammaOnly(fetch)) return false;
  const FormatMapping fm = MapXenosTextureFormat(fetch.format, false);
  // Block-compressed formats (DXT1/3/5, DXN, CTX1 — ~99% of FH1 world/car sRGB
  // textures!) can never alias a GPU-resolved EDRAM RT: return in O(1) without
  // decoding subresources or probing resolved_surfaces_!
  if (fm.block_w > 1u || fm.block_h > 1u || resolved_surfaces_.empty()) {
    return ToSrgbFormat(fm.dk_format) != DkImageFormat_None;
  }
  uint32_t w_m1 = 0, h_m1 = 0, d_m1 = 0;
  uint32_t base_page = 0, mip_page = 0, mip_min = 0, mip_max = 0;
  texture_util::GetSubresourcesFromFetchConstant(
      fetch, &w_m1, &h_m1, &d_m1, &base_page, &mip_page, &mip_min, &mip_max);
  if (base_page == 0) return false;
  const uint32_t guest_addr = base_page << 12;
  const uint32_t req_w = w_m1 + 1u;
  const uint32_t req_h = h_m1 + 1u;
  if (fetch.dimension != xenos::DataDimension::k3D &&
      fetch.dimension != xenos::DataDimension::kCube) {
    auto it = resolved_surfaces_.find(guest_addr & ~0xFFFu);
    if (it != resolved_surfaces_.end()) {
      const ResolvedInfo& rinfo = it->second;
      const bool dims_compat =
          (rinfo.width + 32u >= req_w && req_w + 32u >= rinfo.width &&
           rinfo.height + 32u >= req_h && req_h + 32u >= rinfo.height);
      if (dims_compat) {
        return ToSrgbFormat(rinfo.dk_format) != DkImageFormat_None;
      }
    }
  } else if (fetch.dimension == xenos::DataDimension::kCube) {
    const auto guest_layout = texture_util::GetGuestTextureLayout(
        fetch.dimension, fetch.pitch, req_w, req_h, 6u,
        fetch.tiled != 0, fetch.format, fetch.packed_mips != 0, true, 0u);
    const uint32_t face_stride = guest_layout.base.array_slice_stride_bytes;
    if (face_stride != 0) {
      for (uint32_t f = 0; f < 6u; ++f) {
        auto it = resolved_surfaces_.find((guest_addr + f * face_stride) & ~0xFFFu);
        if (it != resolved_surfaces_.end() &&
            it->second.width == req_w && it->second.height == req_h) {
          return ToSrgbFormat(it->second.dk_format) != DkImageFormat_None;
        }
      }
    }
  }
  return ToSrgbFormat(fm.dk_format) != DkImageFormat_None;
}

uint32_t Deko3dTextureCache::FallbackImageIdForDimension(uint8_t dim) {
  if (dim == static_cast<uint8_t>(xenos::FetchOpDimension::kCube)) {
    return kFallbackCubeDescId;
  }
  if (dim == static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked)) {
    return kFallback3DDescId;
  }
  return kFallback2DArrayDescId;
}

Deko3dTextureCache::~Deko3dTextureCache() {
  Shutdown();
}

bool Deko3dTextureCache::Initialize(DkDevice device, Deko3dSlabPool* slab_pool,
                                    rex::memory::Memory* memory) {
  Shutdown();
  device_ = device;
  slab_pool_ = slab_pool;
  memory_ = memory;
  if (!device_ || !slab_pool_) return false;

  // Allocate image descriptor heap (8192 descriptors).
  const uint32_t img_desc_bytes =
      AlignUpU32(kMaxImageDescriptors * sizeof(DkImageDescriptor), DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker im;
  dkMemBlockMakerDefaults(&im, device_, img_desc_bytes);
  im.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  image_desc_mem_ = dkMemBlockCreate(&im);
  if (!image_desc_mem_) return false;
  image_descs_ = static_cast<DkImageDescriptor*>(dkMemBlockGetCpuAddr(image_desc_mem_));
  image_desc_gpu_ = dkMemBlockGetGpuAddr(image_desc_mem_);
  std::memset(image_descs_, 0, img_desc_bytes);

  // Allocate sampler descriptor heap.
  const uint32_t smp_desc_bytes =
      AlignUpU32(kMaxSamplerDescriptors * sizeof(DkSamplerDescriptor), DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker sm;
  dkMemBlockMakerDefaults(&sm, device_, smp_desc_bytes);
  sm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  sampler_desc_mem_ = dkMemBlockCreate(&sm);
  if (!sampler_desc_mem_) {
    Shutdown();
    return false;
  }
  sampler_descs_ = static_cast<DkSamplerDescriptor*>(dkMemBlockGetCpuAddr(sampler_desc_mem_));
  sampler_desc_gpu_ = dkMemBlockGetGpuAddr(sampler_desc_mem_);
  std::memset(sampler_descs_, 0, smp_desc_bytes);

  // Slot 0: default linear clamp sampler.
  {
    DkSampler smp;
    dkSamplerDefaults(&smp);
    smp.minFilter = DkFilter_Linear;
    smp.magFilter = DkFilter_Linear;
    smp.mipFilter = DkMipFilter_None;
    smp.wrapMode[0] = DkWrapMode_ClampToEdge;
    smp.wrapMode[1] = DkWrapMode_ClampToEdge;
    smp.wrapMode[2] = DkWrapMode_ClampToEdge;
    dkSamplerDescriptorInitialize(&sampler_descs_[0], &smp);
  }
  // Slot 1: default nearest clamp sampler (for 3D resolve texelFetch).
  {
    DkSampler smp;
    dkSamplerDefaults(&smp);
    smp.minFilter = DkFilter_Nearest;
    smp.magFilter = DkFilter_Nearest;
    smp.mipFilter = DkMipFilter_None;
    smp.wrapMode[0] = DkWrapMode_ClampToEdge;
    smp.wrapMode[1] = DkWrapMode_ClampToEdge;
    smp.wrapMode[2] = DkWrapMode_ClampToEdge;
    dkSamplerDescriptorInitialize(&sampler_descs_[1], &smp);
  }
  next_sampler_desc_ = 2;

  auto init_builtin_image = [&](DkImageType type, uint32_t depth, uint32_t desc_id,
                                DkImage& out_img, ImageSlabAlloc& out_alloc) -> bool {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = type;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = 1;
    lm.dimensions[1] = 1;
    lm.dimensions[2] = depth;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    out_alloc = slab_pool_->AllocImage(
        static_cast<uint32_t>(dkImageLayoutGetSize(&layout)),
        static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout)));
    if (!out_alloc.valid()) return false;
    dkImageInitialize(&out_img, &layout, out_alloc.mem_block, out_alloc.offset);
    DkImageView view;
    dkImageViewDefaults(&view, &out_img);
    view.type = type;
    dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
    return true;
  };

  if (!init_builtin_image(DkImageType_2DArray, 1, kFallback2DArrayDescId,
                          fallback_2d_image_, fallback_2d_alloc_) ||
      !init_builtin_image(DkImageType_Cubemap, 6, kFallbackCubeDescId,
                          fallback_cube_image_, fallback_cube_alloc_) ||
      !init_builtin_image(DkImageType_3D, 1, kFallback3DDescId,
                          fallback_3d_image_, fallback_3d_alloc_) ||
      !init_builtin_image(DkImageType_2DArray, 1, kLitShadowMaskDescId,
                          lit_shadow_image_, lit_shadow_alloc_)) {
    Shutdown();
    return false;
  }

  // Pass 28: Allocate 256x1 RGBA8_Unorm SwapBlit gamma LUT texture (OneGob so
  // h_blk <= 8 complies with Pass 27 libdeko3d 0.5.0 tileModeY=0 invariant!).
  {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = DkImageType_2D;
    lm.flags = DkImageFlags_CustomTileSize;
    lm.tileSize = DkTileSize_OneGob;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = 256;
    lm.dimensions[1] = 1;
    lm.dimensions[2] = 1;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    gamma_lut_alloc_ = slab_pool_->AllocImage(
        static_cast<uint32_t>(dkImageLayoutGetSize(&layout)),
        static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout)));
    if (!gamma_lut_alloc_.valid()) {
      Shutdown();
      return false;
    }
    dkImageInitialize(&gamma_lut_image_, &layout,
                      gamma_lut_alloc_.mem_block, gamma_lut_alloc_.offset);
    DkImageView view;
    dkImageViewDefaults(&view, &gamma_lut_image_);
    view.type = DkImageType_2D;
    dkImageDescriptorInitialize(&image_descs_[kGammaLutDescId], &view, false, false);
  }

  next_persistent_desc_ = kFirstPersistentDescId;
  next_tex_desc_ = kFirstTextureDescId;
  free_tex_descs_.clear();
  fallbacks_uploaded_ = false;
  shadow_mask_base_ = 0;
  shadow_mask_w_ = 0;
  shadow_mask_h_ = 0;
  shadow_mask_resolved_frame_ = 0;
  shadow_mask_other_resolved_frame_ = 0;
  {
    const std::string sv = rex::cvar::GetFlagByName("pinyon_shift_fh1_shadows");
    fh1_shadows_off_ = (sv == "false" || sv == "0");
  }
  frame_index_ = 1;
  resolved_gen_counter_ = 0;
  textures_uploaded_ = 0;
  dynamic_reuploads_ = 0;
  evictions_ = 0;
  cubemap_face_copies_ = 0;
  shadow_mask_lit_hits_ = 0;
  fast_cache_hits_ = 0;
  fast_cache_epoch_ = 1;
  static_fast_epoch_ = 1;
  upload_barriers_flushed_ = 0;
  hw_srgb_views_ = 0;
  alt_swizzle_views_ = 0;
  mip_clamped_textures_ = 0;
  pending_upload_barrier_full_ = false;
  pending_upload_inv_flags_ = 0;
  resolved_view_descs_.clear();
  exp_bias_count_ = 0;
  fast_cache_aniso_cap_ = std::clamp(REXCVAR_GET(deko3d_max_anisotropy), 1, 16);
  for (auto& s : fast_cache_) {
    s.ways[0].epoch = 0;
    s.ways[1].epoch = 0;
    s.next_victim = 0;
  }
  return true;
}

void Deko3dTextureCache::BeginFrame() {
  ++frame_index_;
  ++fast_cache_epoch_;
  pending_upload_barrier_full_ = false;
  pending_upload_inv_flags_ = 0;
  const int32_t cap = std::clamp(REXCVAR_GET(deko3d_max_anisotropy), 1, 16);
  if (cap != fast_cache_aniso_cap_) {
    fast_cache_aniso_cap_ = cap;
    ++static_fast_epoch_;
  }
  const std::string sv = rex::cvar::GetFlagByName("pinyon_shift_fh1_shadows");
  if (!sv.empty()) {
    const bool new_off = (sv == "false" || sv == "0");
    if (new_off != fh1_shadows_off_) {
      fh1_shadows_off_ = new_off;
      ++static_fast_epoch_;
    }
  }
}

void Deko3dTextureCache::FlushPendingUploadBarrier(DkCmdBuf cmdbuf) {
  if (!cmdbuf || (!pending_upload_barrier_full_ && pending_upload_inv_flags_ == 0u)) {
    return;
  }
  dkCmdBufBarrier(cmdbuf,
                  pending_upload_barrier_full_ ? DkBarrier_Full : DkBarrier_None,
                  pending_upload_inv_flags_);
  pending_upload_barrier_full_ = false;
  pending_upload_inv_flags_ = 0;
  ++upload_barriers_flushed_;
}

void Deko3dTextureCache::Shutdown() {
  for (auto& kv : textures_) {
    if (slab_pool_ && kv.second.alloc.valid()) {
      slab_pool_->FreeImage(kv.second.alloc);
    }
  }
  textures_.clear();
  for (auto& kv : resolved_cubemaps_) {
    if (slab_pool_ && kv.second.alloc.valid()) {
      slab_pool_->FreeImage(kv.second.alloc);
    }
  }
  resolved_cubemaps_.clear();
  resolved_surfaces_.clear();
  resolved_view_descs_.clear();
  exp_bias_count_ = 0;
  samplers_.clear();
  free_tex_descs_.clear();
  untile_scratch_.clear();
  pending_upload_barrier_full_ = false;
  pending_upload_inv_flags_ = 0;
  ++fast_cache_epoch_;
  ++static_fast_epoch_;

  if (slab_pool_) {
    if (fallback_2d_alloc_.valid()) slab_pool_->FreeImage(fallback_2d_alloc_);
    if (fallback_cube_alloc_.valid()) slab_pool_->FreeImage(fallback_cube_alloc_);
    if (fallback_3d_alloc_.valid()) slab_pool_->FreeImage(fallback_3d_alloc_);
    if (lit_shadow_alloc_.valid()) slab_pool_->FreeImage(lit_shadow_alloc_);
    if (gamma_lut_alloc_.valid()) slab_pool_->FreeImage(gamma_lut_alloc_);
  }
  fallback_2d_alloc_ = {};
  fallback_cube_alloc_ = {};
  fallback_3d_alloc_ = {};
  lit_shadow_alloc_ = {};
  gamma_lut_alloc_ = {};

  if (sampler_desc_mem_) {
    dkMemBlockDestroy(sampler_desc_mem_);
    sampler_desc_mem_ = nullptr;
    sampler_descs_ = nullptr;
  }
  if (image_desc_mem_) {
    dkMemBlockDestroy(image_desc_mem_);
    image_desc_mem_ = nullptr;
    image_descs_ = nullptr;
  }
  device_ = nullptr;
  slab_pool_ = nullptr;
  memory_ = nullptr;
}

void Deko3dTextureCache::BindDescriptorSets(DkCmdBuf cmdbuf) const {
  if (!cmdbuf || !image_desc_mem_ || !sampler_desc_mem_) return;
  dkCmdBufBindImageDescriptorSet(cmdbuf, image_desc_gpu_, kMaxImageDescriptors);
  dkCmdBufBindSamplerDescriptorSet(cmdbuf, sampler_desc_gpu_, kMaxSamplerDescriptors);
}

void Deko3dTextureCache::UploadGammaLut(DkCmdBuf cmdbuf, const uint8_t rgba256[256 * 4]) {
  if (!cmdbuf || !slab_pool_ || !gamma_lut_alloc_.valid() || !rgba256) return;
  UploadAlloc up = slab_pool_->AllocUpload(256u * 4u, 0x100u);
  if (!up.valid()) return;
  std::memcpy(up.cpu_ptr, rgba256, 256u * 4u);
  // Pass 30: Synchronize any in-flight 3D SwapBlit sampling gamma_lut_image_
  // BEFORE the asynchronous Copy Engine overwrites it!
  dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_L2Cache);
  DkImageView view{};
  dkImageViewDefaults(&view, &gamma_lut_image_);
  view.type = DkImageType_2D;
  DkCopyBuf src{up.gpu_addr, 0, 0};
  DkImageRect rect{0, 0, 0, 256, 1, 1};
  dkCmdBufCopyBufferToImage(cmdbuf, &src, &view, &rect, 0);
  dkCmdBufBarrier(cmdbuf, DkBarrier_Full,
                  DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache | DkInvalidateFlags_Descriptors);
}

void Deko3dTextureCache::EnsureFallbacksUploaded(DkCmdBuf cmdbuf) {
  if (fallbacks_uploaded_ || !cmdbuf || !slab_pool_) return;
  if (pre_copy_cb_) pre_copy_cb_(pre_copy_ctx_, cmdbuf);

  // 256 B staging holds 6 zero texels (24 B, matching Xbox 360 / D3D12 / Vulkan
  // null SRV semantics) + 1 lit shadow-mask texel (4 B).
  UploadAlloc up = slab_pool_->AllocUpload(256u, 0x100);
  if (!up.valid()) return;
  auto* words = static_cast<uint32_t*>(up.cpu_ptr);
  for (uint32_t i = 0; i < 6; ++i) words[i] = 0x00000000u;
  words[8] = 0x00FFFF00u;  // kLitMask (RGBA = 0, 1, 1, 0) for FH1 shadows-off

  auto copy_one = [&](const DkImage& img, DkImageType type, uint32_t depth, uint32_t byte_off) {
    DkImageView view;
    dkImageViewDefaults(&view, &img);
    view.type = type;
    DkCopyBuf src{up.gpu_addr + byte_off, 0, 0};
    DkImageRect rect{0, 0, 0, 1, 1, depth};
    dkCmdBufCopyBufferToImage(cmdbuf, &src, &view, &rect, 0);
  };
  copy_one(fallback_2d_image_, DkImageType_2DArray, 1, 0);
  copy_one(fallback_cube_image_, DkImageType_Cubemap, 6, 0);
  copy_one(fallback_3d_image_, DkImageType_3D, 1, 0);
  copy_one(lit_shadow_image_, DkImageType_2DArray, 1, 32);

  dkCmdBufBarrier(cmdbuf, DkBarrier_Full,
                  DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors);
  fallbacks_uploaded_ = true;
}

uint32_t Deko3dTextureCache::AllocPersistentDescriptor() {
  if (next_persistent_desc_ < kFirstTextureDescId) {
    return next_persistent_desc_++;
  }
  // Overflow fallback: borrow from texture descriptor range rather than aliasing slot 0..3.
  return AllocTextureDescriptor();
}

uint32_t Deko3dTextureCache::AllocTextureDescriptor() {
  if (!free_tex_descs_.empty()) {
    const uint32_t id = free_tex_descs_.back();
    free_tex_descs_.pop_back();
    return id;
  }
  if (next_tex_desc_ < kMaxImageDescriptors) {
    return next_tex_desc_++;
  }
  if (EvictLeastRecentlyUsed(32) && !free_tex_descs_.empty()) {
    const uint32_t id = free_tex_descs_.back();
    free_tex_descs_.pop_back();
    return id;
  }
  return UINT32_MAX;
}

bool Deko3dTextureCache::EvictLeastRecentlyUsed(uint32_t target_count) {
  if (textures_.empty()) return false;
  std::vector<std::pair<uint64_t, TextureKey>> candidates;
  candidates.reserve(textures_.size());
  for (const auto& kv : textures_) {
    // Pass 30: Never evict any texture referenced within the last 4 frames!
    if (kv.second.last_used_frame + 4 > frame_index_) continue;
    candidates.emplace_back(kv.second.last_used_frame, kv.first);
  }
  if (candidates.empty()) return false;
  const size_t n = std::min<size_t>(target_count, candidates.size());
  std::partial_sort(candidates.begin(), candidates.begin() + n, candidates.end(),
                    [](const auto& a, const auto& b) { return a.first < b.first; });
  for (size_t i = 0; i < n; ++i) {
    auto it = textures_.find(candidates[i].second);
    if (it == textures_.end()) continue;
    if (slab_pool_ && it->second.alloc.valid()) {
      // Pass 30: Defer image slab reclamation until in-flight GPU fences retire.
      slab_pool_->FreeImageDeferred(it->second.alloc);
    }
    if (it->second.descriptor_id >= kFirstTextureDescId &&
        it->second.descriptor_id < kMaxImageDescriptors) {
      free_tex_descs_.push_back(it->second.descriptor_id);
    }
    for (const auto& av : it->second.alt_views) {
      if (av.descriptor_id >= kFirstTextureDescId && av.descriptor_id < kMaxImageDescriptors) {
        free_tex_descs_.push_back(av.descriptor_id);
      }
    }
    textures_.erase(it);
    ++evictions_;
  }
  ++fast_cache_epoch_;
  ++static_fast_epoch_;
  return true;
}

uint32_t Deko3dTextureCache::RegisterCopySource2D(const DkImage& image, bool is_depth) {
  const uint32_t desc_id = AllocPersistentDescriptor();
  if (desc_id == UINT32_MAX) return UINT32_MAX;
  UpdateCopySource2D(desc_id, image, is_depth);
  return desc_id;
}

void Deko3dTextureCache::UpdateCopySource2D(uint32_t desc_id, const DkImage& image, bool is_depth) {
  if (desc_id >= kMaxImageDescriptors || !image_descs_) return;
  DkImageView view;
  dkImageViewDefaults(&view, &image);
  view.type = DkImageType_2D;
  if (is_depth) {
    view.dsSource = DkDsSource_Depth;
    view.swizzle[0] = DkImageSwizzle_Red;
    view.swizzle[1] = DkImageSwizzle_Red;
    view.swizzle[2] = DkImageSwizzle_Red;
    view.swizzle[3] = DkImageSwizzle_One;
  }
  dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
}

uint32_t Deko3dTextureCache::RegisterArrayView2D(const DkImage& image, bool swap_rb) {
  const uint32_t desc_id = AllocPersistentDescriptor();
  if (desc_id == UINT32_MAX || !image_descs_) return UINT32_MAX;
  DkImageView view;
  dkImageViewDefaults(&view, &image);
  view.type = DkImageType_2DArray;
  if (swap_rb) {
    view.swizzle[0] = DkImageSwizzle_Blue;
    view.swizzle[1] = DkImageSwizzle_Green;
    view.swizzle[2] = DkImageSwizzle_Red;
    view.swizzle[3] = DkImageSwizzle_Alpha;
  }
  dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
  return desc_id;
}

uint32_t Deko3dTextureCache::RegisterResolvedSurface(uint32_t guest_base_addr,
                                                     const DkImage& image,
                                                     uint32_t width,
                                                     uint32_t height,
                                                     DkImageFormat format,
                                                     uint32_t existing_array_desc_id,
                                                     bool swapped_rb,
                                                     int8_t exp_bias) {
  const uint32_t key = guest_base_addr & ~0xFFFu;
  uint32_t desc_id = existing_array_desc_id;
  if (desc_id == UINT32_MAX) {
    auto it = resolved_surfaces_.find(key);
    desc_id = (it != resolved_surfaces_.end()) ? it->second.descriptor_id
                                               : AllocPersistentDescriptor();
    if (desc_id == UINT32_MAX) return kFallback2DArrayDescId;
    DkImageView view;
    dkImageViewDefaults(&view, &image);
    view.type = DkImageType_2DArray;
    if (swapped_rb) {
      view.swizzle[0] = DkImageSwizzle_Blue;
      view.swizzle[1] = DkImageSwizzle_Green;
      view.swizzle[2] = DkImageSwizzle_Red;
      view.swizzle[3] = DkImageSwizzle_Alpha;
    }
    dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
  }
  const uint64_t gen = ++resolved_gen_counter_;
  auto prev_it = resolved_surfaces_.find(key);
  const bool resolved_layout_changed =
      (prev_it == resolved_surfaces_.end()) ||
      (prev_it->second.descriptor_id != desc_id) ||
      (prev_it->second.width != width) ||
      (prev_it->second.height != height) ||
      (prev_it->second.dk_format != format) ||
      (prev_it->second.swapped_rb != swapped_rb);
  resolved_surfaces_[key] =
      ResolvedInfo{desc_id, image, width, height, format, gen, swapped_rb, exp_bias};
  // Pass 27: If a non-shadow-mask RT resolves onto shadow_mask_base_ (e.g. a
  // menu/map/garage surface reusing the freed scene heap), suppress the
  // kLitShadowMaskDescId override while that surface is active!
  if (shadow_mask_base_ != 0 && key == shadow_mask_base_ &&
      shadow_mask_resolved_frame_ != frame_index_) {
    shadow_mask_other_resolved_frame_ = frame_index_;
  }
  // Maintain inline non-zero exp_bias table for O(1) IssueDraw lookup.
  uint32_t found = UINT32_MAX;
  for (uint32_t i = 0; i < exp_bias_count_; ++i) {
    if (exp_bias_entries_[i].first == key) {
      found = i;
      break;
    }
  }
  if (exp_bias != 0) {
    if (found != UINT32_MAX) {
      exp_bias_entries_[found].second = exp_bias;
    } else if (exp_bias_count_ < exp_bias_entries_.size()) {
      exp_bias_entries_[exp_bias_count_++] = {key, exp_bias};
    }
  } else if (found != UINT32_MAX) {
    exp_bias_entries_[found] = exp_bias_entries_[--exp_bias_count_];
  }
  ++fast_cache_epoch_;
  if (resolved_layout_changed) {
    ++static_fast_epoch_;
  }
  return desc_id;
}

uint32_t Deko3dTextureCache::GetOrCreatePersistentView(
    uint32_t base_desc_id, const DkImage& image, DkImageType view_type,
    DkImageFormat base_format, uint32_t swz12, bool want_srgb) {
  const DkImageFormat srgb_fmt = want_srgb ? ToSrgbFormat(base_format) : DkImageFormat_None;
  const bool use_srgb = (srgb_fmt != DkImageFormat_None);
  const uint64_t vkey =
      (uint64_t(base_desc_id) << 16) | (uint64_t(swz12 & 0xFFFu) << 1) | (use_srgb ? 1ULL : 0ULL);
  if (auto it = resolved_view_descs_.find(vkey); it != resolved_view_descs_.end()) {
    return it->second;
  }
  const uint32_t desc_id = AllocPersistentDescriptor();
  if (desc_id == UINT32_MAX || !image_descs_) return base_desc_id;
  DkImageView view;
  dkImageViewDefaults(&view, &image);
  view.type = view_type;
  if (use_srgb) {
    view.format = srgb_fmt;
    ++hw_srgb_views_;
  }
  ApplyPackedSwizzle(view, swz12);
  dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
  resolved_view_descs_.emplace(vkey, desc_id);
  ++alt_swizzle_views_;
  pending_upload_inv_flags_ |= DkInvalidateFlags_Descriptors;
  return desc_id;
}

uint32_t Deko3dTextureCache::GetOrCreateCachedTexView(
    CachedTexture& tex, uint32_t swz12, bool want_srgb) {
  const uint16_t s12 = static_cast<uint16_t>(swz12 & 0xFFFu);
  const DkImageFormat srgb_fmt = want_srgb ? ToSrgbFormat(tex.dk_format) : DkImageFormat_None;
  const uint8_t use_srgb = (srgb_fmt != DkImageFormat_None) ? 1u : 0u;
  if (tex.default_swizzle == s12 && tex.default_srgb == use_srgb) {
    return tex.descriptor_id;
  }
  for (const auto& av : tex.alt_views) {
    if (av.swizzle == s12 && av.srgb == use_srgb) {
      return av.descriptor_id;
    }
  }
  const uint32_t desc_id = AllocTextureDescriptor();
  if (desc_id == UINT32_MAX || !image_descs_) return tex.descriptor_id;
  DkImageView view;
  dkImageViewDefaults(&view, &tex.image);
  view.type = tex.view_type;
  if (use_srgb) {
    view.format = srgb_fmt;
    ++hw_srgb_views_;
  }
  ApplyPackedSwizzle(view, s12);
  dkImageDescriptorInitialize(&image_descs_[desc_id], &view, false, false);
  tex.alt_views.push_back(AltViewDesc{s12, use_srgb, desc_id});
  ++alt_swizzle_views_;
  pending_upload_inv_flags_ |= DkInvalidateFlags_Descriptors;
  return desc_id;
}

uint32_t Deko3dTextureCache::TryAssembleResolvedCubemap(
    DkCmdBuf cmdbuf, const xenos::xe_gpu_texture_fetch_t& fetch,
    uint32_t guest_addr, uint32_t w, uint32_t h,
    bool* out_swapped_rb, DkImageFormat* out_fmt, const DkImage** out_image) {
  if (out_swapped_rb) *out_swapped_rb = false;
  if (out_fmt) *out_fmt = DkImageFormat_None;
  if (out_image) *out_image = nullptr;
  if (!cmdbuf || !device_ || !slab_pool_ || resolved_surfaces_.empty()) {
    return UINT32_MAX;
  }
  const auto guest_layout = texture_util::GetGuestTextureLayout(
      fetch.dimension, fetch.pitch, w, h, 6u,
      fetch.tiled != 0, fetch.format, fetch.packed_mips != 0, true, 0u);
  const uint32_t face_stride = guest_layout.base.array_slice_stride_bytes;
  if (face_stride == 0) return UINT32_MAX;

  const ResolvedInfo* faces[6]{};
  uint32_t found_count = 0;
  DkImageFormat cube_fmt = DkImageFormat_None;
  bool cube_swapped_rb = false;
  for (uint32_t f = 0; f < 6u; ++f) {
    const uint32_t fkey = (guest_addr + f * face_stride) & ~0xFFFu;
    auto it = resolved_surfaces_.find(fkey);
    if (it != resolved_surfaces_.end() &&
        it->second.width == w && it->second.height == h) {
      faces[f] = &it->second;
      if (cube_fmt == DkImageFormat_None) {
        cube_fmt = it->second.dk_format;
        cube_swapped_rb = it->second.swapped_rb;
      }
      ++found_count;
    }
  }
  if (found_count == 0 || cube_fmt == DkImageFormat_None) {
    return UINT32_MAX;
  }

  const ResolvedCubemapKey ckey{guest_addr & ~0xFFFu, w, h, cube_fmt,
                                static_cast<uint8_t>(cube_swapped_rb ? 1 : 0)};
  auto cit = resolved_cubemaps_.find(ckey);
  bool newly_created = false;
  if (cit == resolved_cubemaps_.end()) {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    lm.type = DkImageType_Cubemap;
    lm.flags = DkImageFlags_Usage2DEngine;
    lm.format = cube_fmt;
    lm.dimensions[0] = w;
    lm.dimensions[1] = h;
    lm.dimensions[2] = 6u;
    lm.mipLevels = 1u;
    // Pass 27: Work around libdeko3d 0.5.0 dkImageLayoutInitialize bug for
    // non-3D block-linear images with mip-0 block height in [6..8] (m_tileModeY=1
    // in TIC/BlitCopyEngine vs shrunk tileModeY=0 in dkImageLayoutGetSize ->
    // 2x VRAM overrun into adjacent slab images!).
    if (h <= 8u) {
      lm.flags |= DkImageFlags_CustomTileSize;
      lm.tileSize = DkTileSize_OneGob;
    }

    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    ImageSlabAlloc alloc = slab_pool_->AllocImage(
        static_cast<uint32_t>(dkImageLayoutGetSize(&layout)),
        static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout)));
    if (!alloc.valid()) return UINT32_MAX;

    const uint32_t desc_id = AllocPersistentDescriptor();
    if (desc_id == UINT32_MAX) {
      slab_pool_->FreeImage(alloc);
      return UINT32_MAX;
    }
    ResolvedCubemap cm{};
    dkImageInitialize(&cm.image, &layout, alloc.mem_block, alloc.offset);
    cm.alloc = alloc;
    cm.descriptor_id = desc_id;
    DkImageView cv;
    dkImageViewDefaults(&cv, &cm.image);
    cv.type = DkImageType_Cubemap;
    if (cube_swapped_rb) {
      cv.swizzle[0] = DkImageSwizzle_Blue;
      cv.swizzle[1] = DkImageSwizzle_Green;
      cv.swizzle[2] = DkImageSwizzle_Red;
      cv.swizzle[3] = DkImageSwizzle_Alpha;
    }
    dkImageDescriptorInitialize(&image_descs_[desc_id], &cv, false, false);
    auto [ins, _] = resolved_cubemaps_.emplace(ckey, cm);
    cit = ins;
    newly_created = true;
  }

  ResolvedCubemap& cube = cit->second;
  bool any_copied = false;
  for (uint32_t f = 0; f < 6u; ++f) {
    if (!faces[f] || faces[f]->dk_format != cube_fmt) continue;
    if (cube.face_gen[f] == faces[f]->generation) continue;

    if (!any_copied) {
      if (pre_copy_cb_) pre_copy_cb_(pre_copy_ctx_, cmdbuf);
      // Flush prior 3D fragment resolves before the 2D copy engine reads them.
      dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image);
    }

    DkImageView src_v{};
    dkImageViewDefaults(&src_v, &faces[f]->image);
    src_v.type = DkImageType_2DArray;
    DkImageRect src_r{0, 0, 0, w, h, 1u};

    DkImageView dst_v{};
    dkImageViewDefaults(&dst_v, &cube.image);
    dst_v.type = DkImageType_Cubemap;
    DkImageRect dst_r{0, 0, f, w, h, 1u};

    dkCmdBufCopyImage(cmdbuf, &src_v, &src_r, &dst_v, &dst_r, 0);
    cube.face_gen[f] = faces[f]->generation;
    ++cubemap_face_copies_;
    any_copied = true;
  }
  if (any_copied || newly_created) {
    const uint32_t inv_flags =
        (any_copied ? DkInvalidateFlags_Image : 0u) |
        (newly_created ? DkInvalidateFlags_Descriptors : 0u);
    dkCmdBufBarrier(cmdbuf, any_copied ? DkBarrier_Full : DkBarrier_None, inv_flags);
  }
  if (out_swapped_rb) *out_swapped_rb = cube_swapped_rb;
  if (out_fmt) *out_fmt = cube_fmt;
  if (out_image) *out_image = &cube.image;
  return cube.descriptor_id;
}

void Deko3dTextureCache::NoteFh1ShadowMaskResolved(uint32_t guest_base_addr,
                                                    uint32_t width,
                                                    uint32_t height) {
  shadow_mask_base_ = guest_base_addr & ~0xFFFu;
  shadow_mask_w_ = width;
  shadow_mask_h_ = height;
  shadow_mask_resolved_frame_ = frame_index_;
  shadow_mask_other_resolved_frame_ = 0;
  ++fast_cache_epoch_;
}

bool Deko3dTextureCache::FindResolvedSurface(uint32_t guest_base_addr,
                                             uint32_t* out_image_id,
                                             uint32_t* out_width,
                                             uint32_t* out_height) const {
  const uint32_t key = guest_base_addr & ~0xFFFu;
  auto it = resolved_surfaces_.find(key);
  if (it == resolved_surfaces_.end()) return false;
  if (out_image_id) *out_image_id = it->second.descriptor_id;
  if (out_width) *out_width = it->second.width;
  if (out_height) *out_height = it->second.height;
  return true;
}

uint32_t Deko3dTextureCache::GetOrCreateSampler(
    const xenos::xe_gpu_texture_fetch_t& fetch, const DkpkSamplerBinding& binding,
    bool* out_created) {
  if (out_created) *out_created = false;
  auto mag_f = static_cast<xenos::TextureFilter>(binding.mag_filter);
  auto min_f = static_cast<xenos::TextureFilter>(binding.min_filter);
  auto mip_f = static_cast<xenos::TextureFilter>(binding.mip_filter);
  if (mag_f == xenos::TextureFilter::kUseFetchConst) mag_f = fetch.mag_filter;
  if (min_f == xenos::TextureFilter::kUseFetchConst) min_f = fetch.min_filter;
  if (mip_f == xenos::TextureFilter::kUseFetchConst) mip_f = fetch.mip_filter;

  uint32_t aniso_idx = binding.aniso_filter;
  if (aniso_idx == static_cast<uint32_t>(xenos::AnisoFilter::kUseFetchConst)) {
    aniso_idx = static_cast<uint32_t>(fetch.aniso_filter);
  }
  const uint32_t aniso_cap = static_cast<uint32_t>(std::clamp(fast_cache_aniso_cap_, 1, 16));
  // xenos::AnisoFilter: kDisabled=0, kMax_1_1=1, kMax_2_1=2, kMax_4_1=3, kMax_8_1=4, kMax_16_1=5.
  const uint32_t req_aniso =
      (aniso_idx >= 1u && aniso_idx <= 5u) ? (1u << (aniso_idx - 1u)) : 1u;
  const uint32_t eff_aniso = std::min<uint32_t>(req_aniso, aniso_cap);
  const float max_aniso = static_cast<float>(eff_aniso);

  const uint32_t mip_min = fetch.mip_min_level;
  const uint32_t mip_max = std::max(mip_min, static_cast<uint32_t>(fetch.mip_max_level));
  const uint32_t bc = static_cast<uint32_t>(fetch.border_color) & 3u;

  // SpirvShaderTranslator already reads fetch.lod_bias from kUboFetch word 4
  // and applies it inside shader code (spirv_translator_fetch.cpp:1457-1464);
  // keep hardware smp.lodBias = 0.0f to avoid double-biasing mip selection.
  const uint64_t key =
      (uint64_t(mag_f) << 0) | (uint64_t(min_f) << 4) | (uint64_t(mip_f) << 8) |
      (uint64_t(fetch.clamp_x) << 12) | (uint64_t(fetch.clamp_y) << 16) |
      (uint64_t(fetch.clamp_z) << 20) | (uint64_t(eff_aniso & 0x1Fu) << 24) |
      (uint64_t(mip_min & 0xFu) << 30) | (uint64_t(mip_max & 0xFu) << 34) |
      (uint64_t(bc) << 38);
  auto it = samplers_.find(key);
  if (it != samplers_.end()) return it->second;
  if (next_sampler_desc_ >= kMaxSamplerDescriptors) return 0;

  const uint32_t id = next_sampler_desc_++;
  DkSampler smp;
  dkSamplerDefaults(&smp);
  smp.magFilter = MapFilter(mag_f);
  smp.minFilter = MapFilter(min_f);
  smp.mipFilter = MapMipFilter(mip_f);
  smp.wrapMode[0] = MapWrapMode(fetch.clamp_x);
  smp.wrapMode[1] = MapWrapMode(fetch.clamp_y);
  smp.wrapMode[2] = MapWrapMode(fetch.clamp_z);
  smp.lodClampMin = static_cast<float>(mip_min);
  smp.lodClampMax = (mip_f == xenos::TextureFilter::kBaseMap) ? static_cast<float>(mip_min)
                                                               : static_cast<float>(mip_max);
  smp.lodBias = 0.0f;
  smp.maxAnisotropy = max_aniso;
  switch (fetch.border_color) {
    case xenos::BorderColor::k_ABGR_White:
      smp.borderColor[0].value_f = 1.0f;
      smp.borderColor[1].value_f = 1.0f;
      smp.borderColor[2].value_f = 1.0f;
      smp.borderColor[3].value_f = 1.0f;
      break;
    case xenos::BorderColor::k_ACBYCR_Black:
      smp.borderColor[0].value_f = 0.5f;
      smp.borderColor[1].value_f = 0.0f;
      smp.borderColor[2].value_f = 0.5f;
      smp.borderColor[3].value_f = 0.0f;
      break;
    case xenos::BorderColor::k_ACBCRY_Black:
      smp.borderColor[0].value_f = 0.0f;
      smp.borderColor[1].value_f = 0.5f;
      smp.borderColor[2].value_f = 0.5f;
      smp.borderColor[3].value_f = 0.0f;
      break;
    default:
      smp.borderColor[0].value_f = 0.0f;
      smp.borderColor[1].value_f = 0.0f;
      smp.borderColor[2].value_f = 0.0f;
      smp.borderColor[3].value_f = 0.0f;
      break;
  }
  dkSamplerDescriptorInitialize(&sampler_descs_[id], &smp);
  samplers_.emplace(key, id);
  if (out_created) *out_created = true;
  return id;
}

bool Deko3dTextureCache::UploadGuestTexture(
    DkCmdBuf cmdbuf, const xenos::xe_gpu_texture_fetch_t& fetch,
    const TextureKey& key, CachedTexture* inout_tex, bool reupload_in_place) {
  if ((!memory_ && !test_phys_base_) || !cmdbuf || !slab_pool_ || !inout_tex) return false;
  const auto fmt_enum = static_cast<xenos::TextureFormat>(key.format);
  const FormatMapping fm = MapXenosTextureFormat(fmt_enum, key.is_signed != 0);
  if (fm.dk_format == DkImageFormat_None) return false;

  const uint32_t base_w = std::max(1u, std::min(key.width, 4096u));
  const uint32_t base_h = std::max(1u, std::min(key.height, 4096u));
  const uint32_t base_d = std::max(1u, std::min(key.depth, 64u));
  const uint32_t mip_levels = std::max<uint32_t>(1u, std::min<uint32_t>(key.mip_count, 13u));

  const uint32_t base_addr = key.base_page << 12;
  const uint32_t mip_addr = key.mip_page << 12;
  const uint32_t bpb_log2 = rex::log2_floor(fm.guest_bpb);
  const uint32_t base_blocks_x = (base_w + fm.block_w - 1u) / fm.block_w;
  const uint32_t base_blocks_y = (base_h + fm.block_h - 1u) / fm.block_h;
  const uint32_t base_raw_bytes = base_blocks_x * base_blocks_y * fm.guest_bpb * base_d;
  if (base_raw_bytes == 0 || base_raw_bytes > (16u * 1024u * 1024u)) return false;

  const auto guest_layout = texture_util::GetGuestTextureLayout(
      fetch.dimension, fetch.pitch, base_w, base_h, base_d,
      fetch.tiled != 0, fmt_enum, fetch.packed_mips != 0, true, mip_levels - 1u);
  const uint32_t base_extent =
      std::max(base_raw_bytes, guest_layout.base.level_data_extent_bytes);
  if (base_extent == 0 || base_extent > (32u * 1024u * 1024u)) return false;

  const uint8_t* guest_base_src = nullptr;
  const uint8_t* guest_mip_src = nullptr;
  size_t base_avail_bytes = 0;
  size_t mips_avail_bytes = 0;
  if (memory_) {
    const uint32_t base_phys = base_addr & 0x1FFFFFFFu;
    if (base_phys + base_extent > 0x20000000u) return false;
    guest_base_src = memory_->TranslatePhysical(base_addr);
    base_avail_bytes = 0x20000000u - base_phys;
    if (mip_levels > 1 && key.mip_page != 0) {
      const uint32_t mip_phys = mip_addr & 0x1FFFFFFFu;
      if (mip_phys + guest_layout.mips_total_extent_bytes <= 0x20000000u) {
        guest_mip_src = memory_->TranslatePhysical(mip_addr);
        mips_avail_bytes = 0x20000000u - mip_phys;
      }
    }
  } else if (test_phys_base_) {
    if (base_addr + base_extent > test_phys_size_) return false;
    guest_base_src = test_phys_base_ + base_addr;
    base_avail_bytes = test_phys_size_ - base_addr;
    if (mip_levels > 1 && key.mip_page != 0 &&
        mip_addr + guest_layout.mips_total_extent_bytes <= test_phys_size_) {
      guest_mip_src = test_phys_base_ + mip_addr;
      mips_avail_bytes = test_phys_size_ - mip_addr;
    }
  }
  if (!guest_base_src) return false;
  const uint32_t actual_mips = (mip_levels > 1 && guest_mip_src) ? mip_levels : 1u;

  // Pass 24: Optional mip-0 cap strictly for verified mipmapped world textures
  // (disabled by default: max_tex_size=0). Guarded with mip_filter != kBaseMap,
  // mip_page != base_page, mip_min_level == 0, and full mip-pool bounds check
  // so HUD/UI atlases & unpopulated-mip textures never read uninitialized RAM!
  uint32_t base_mip_skip = 0u;
  if (reupload_in_place) {
    base_mip_skip = std::min<uint32_t>(inout_tex->base_mip_skip, actual_mips - 1u);
  } else {
    const int32_t max_tex_sz = REXCVAR_GET(deko3d_max_tex_size);
    const bool safe_mip_chain =
        key.tiled != 0 && actual_mips > 1u &&
        key.mip_page != 0 && key.mip_page != key.base_page &&
        fetch.mip_filter != xenos::TextureFilter::kBaseMap &&
        fetch.mip_min_level == 0u &&
        guest_mip_src != nullptr &&
        mips_avail_bytes >= guest_layout.mips_total_extent_bytes &&
        key.dimension != static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked);
    if (max_tex_sz > 0 && safe_mip_chain) {
      const uint32_t cap = static_cast<uint32_t>(std::clamp(max_tex_sz, 64, 4096));
      while ((base_mip_skip + 1u) < actual_mips &&
             std::max(base_w >> base_mip_skip, base_h >> base_mip_skip) > cap) {
        ++base_mip_skip;
      }
    }
  }
  const uint32_t dst_w = std::max(1u, base_w >> base_mip_skip);
  const uint32_t dst_h = std::max(1u, base_h >> base_mip_skip);
  const uint32_t dst_mips = actual_mips - base_mip_skip;

  // Allocate DkImage once (skip when re-uploading a modified dynamic texture in-place!).
  if (!reupload_in_place) {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, device_);
    if (key.dimension == static_cast<uint8_t>(xenos::FetchOpDimension::kCube)) {
      lm.type = DkImageType_Cubemap;
      lm.dimensions[2] = 6;
    } else if (key.dimension == static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked)) {
      lm.type = DkImageType_3D;
      lm.dimensions[2] = base_d;
    } else {
      lm.type = DkImageType_2DArray;
      lm.dimensions[2] = base_d;
    }
    lm.format = fm.dk_format;
    lm.dimensions[0] = dst_w;
    lm.dimensions[1] = dst_h;
    lm.mipLevels = dst_mips;
    // Pass 27: Work around libdeko3d 0.5.0 dkImageLayoutInitialize bug for
    // non-3D block-linear images with mip-0 block height in [6..8] (e.g.
    // 1024x32 BC4 HUDPill01 and 32x32 BC3 button icons: h_blk == 8 gets
    // m_tileModeY=1 in TIC/BlitCopyEngine while calcLevelOffset shrinks 1->0
    // for dkImageLayoutGetSize, zeroing odd GOBs and overrunning 2x into the
    // next image in slab_pool_!). Force DkTileSize_OneGob so all paths match.
    // Pass 31: Also force DkTileSize_OneGob (tileModeX=0, tileModeY=0,
    // tileModeZ=0 = 1 slice per block) for DkImageType_3D volumes so each Z
    // slice is an independent 512B-aligned 2D block-linear plane that can be
    // uploaded slice-by-slice via standard 2D CopyEngine (SET_DST_LAYER=0),
    // avoiding Ryujinx DMA CopyEngine ignoring SET_DST_LAYER on 3D uploads
    // while remaining 100% hardware-exact on physical Switch Tegra X1!
    const uint32_t dst_h_blk = (dst_h + fm.host_block_h - 1u) / fm.host_block_h;
    if (lm.type == DkImageType_3D || dst_h_blk <= 8u) {
      lm.flags |= DkImageFlags_CustomTileSize;
      lm.tileSize = DkTileSize_OneGob;
    }

    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    const uint32_t need_sz = static_cast<uint32_t>(dkImageLayoutGetSize(&layout));
    const uint32_t need_align = static_cast<uint32_t>(dkImageLayoutGetAlignment(&layout));
    ImageSlabAlloc alloc = slab_pool_->AllocImage(need_sz, need_align);
    if (!alloc.valid()) {
      // Reclaim oldest unused textures and retry allocation once.
      EvictLeastRecentlyUsed(48);
      alloc = slab_pool_->AllocImage(need_sz, need_align);
      if (!alloc.valid()) return false;
    }

    const uint32_t desc_id = AllocTextureDescriptor();
    if (desc_id == UINT32_MAX) {
      slab_pool_->FreeImage(alloc);
      return false;
    }

    dkImageInitialize(&inout_tex->image, &layout, alloc.mem_block, alloc.offset);
    inout_tex->alloc = alloc;
    inout_tex->view_type = lm.type;
    inout_tex->dk_format = fm.dk_format;
    inout_tex->width = dst_w;
    inout_tex->height = dst_h;
    inout_tex->base_mip_skip = static_cast<uint8_t>(base_mip_skip);
    inout_tex->base_byte_size = base_extent;
    inout_tex->descriptor_id = desc_id;
    if (base_mip_skip > 0u) {
      ++mip_clamped_textures_;
    }

    const uint32_t host_swz = ComposeGuestToHostSwizzle(fetch.swizzle & 0xFFFu, fm.host_swizzle);
    const bool want_srgb = (!key.is_signed) && FetchHasRgbGammaOnly(fetch);
    const DkImageFormat srgb_fmt = want_srgb ? ToSrgbFormat(fm.dk_format) : DkImageFormat_None;
    const bool use_srgb = (srgb_fmt != DkImageFormat_None);
    inout_tex->default_swizzle = static_cast<uint16_t>(host_swz & 0xFFFu);
    inout_tex->default_srgb = use_srgb ? 1u : 0u;

    DkImageView desc_view;
    dkImageViewDefaults(&desc_view, &inout_tex->image);
    desc_view.type = lm.type;
    if (use_srgb) {
      desc_view.format = srgb_fmt;
      ++hw_srgb_views_;
    }
    ApplyPackedSwizzle(desc_view, host_swz);
    dkImageDescriptorInitialize(&image_descs_[desc_id], &desc_view, false, false);
  }

  uint32_t bl_3d_mip_offset = 0u;
  for (uint32_t dst_level = 0; dst_level < dst_mips; ++dst_level) {
    const uint32_t level = dst_level + base_mip_skip;
    const uint32_t lw = std::max(1u, base_w >> level);
    const uint32_t lh = std::max(1u, base_h >> level);
    const uint32_t ld =
        (inout_tex->view_type == DkImageType_3D)
            ? std::max(1u, base_d >> level)
            : ((inout_tex->view_type == DkImageType_Cubemap) ? 6u : base_d);

    const uint32_t g_bx = (lw + fm.block_w - 1u) / fm.block_w;
    const uint32_t g_by = (lh + fm.block_h - 1u) / fm.block_h;
    const uint32_t g_row_bytes = g_bx * fm.guest_bpb;
    const uint32_t g_slice_bytes = g_row_bytes * g_by;
    const uint32_t g_total_bytes = g_slice_bytes * ld;

    const uint32_t h_bx = (lw + fm.host_block_w - 1u) / fm.host_block_w;
    const uint32_t h_by = (lh + fm.host_block_h - 1u) / fm.host_block_h;
    const uint32_t h_slice_bytes = h_bx * h_by * fm.host_bpb;
    const uint32_t h_total_bytes = h_slice_bytes * ld;
    if (h_total_bytes == 0 || h_total_bytes > (16u * 1024u * 1024u)) break;

    UploadAlloc up = slab_pool_->AllocUpload(h_total_bytes, 0x100);
    if (!up.valid()) {
      if (dst_level == 0) return false;
      break;
    }

    // NEVER run in-place EndianSwapBuffer or CPU decoders on CpuUncached
    // up.cpu_ptr (reading back CpuUncached DRAM stalls Cortex-A57 20-50x!).
    // Use cached untile_scratch_ whenever endian-swapping or CPU-decoding,
    // except contiguous linear non-decoded textures which swap directly in
    // one write-only NEON streaming pass into up.cpu_ptr!
    const bool direct_linear_swap =
        (!fetch.tiled && fm.decode == CpuDecodeKind::kNone);
    const bool need_cached_scratch =
        (fm.decode != CpuDecodeKind::kNone) ||
        (!direct_linear_swap && fetch.endianness != xenos::Endian::kNone);
    uint8_t* untile_dst = nullptr;
    if (need_cached_scratch) {
      if (untile_scratch_.size() < g_total_bytes) {
        untile_scratch_.resize(g_total_bytes);
      }
      untile_dst = untile_scratch_.data();
    } else {
      untile_dst = static_cast<uint8_t*>(up.cpu_ptr);
    }

    // Packed mip tails (level > packed_level) share layout.mips[packed_level]
    // and layout.mip_offsets_bytes[packed_level] (util.cpp:254-264 zeroes all
    // slots above packed_level!).
    const uint32_t stored_level =
        (guest_layout.packed_level != UINT32_MAX && level > guest_layout.packed_level)
            ? guest_layout.packed_level
            : level;
    const texture_util::TextureGuestLayout::Level& lv =
        (level == 0) ? guest_layout.base : guest_layout.mips[stored_level];
    const uint32_t mip_off = (level == 0) ? 0u : guest_layout.mip_offsets_bytes[stored_level];
    const uint8_t* level_src = (level == 0) ? guest_base_src : (guest_mip_src + mip_off);
    const size_t level_avail =
        (level == 0) ? base_avail_bytes
                     : ((mip_off < mips_avail_bytes) ? (mips_avail_bytes - mip_off) : 0u);

    uint32_t packed_x_blocks = 0, packed_y_blocks = 0, packed_z = 0;
    if (guest_layout.packed_level != UINT32_MAX && level >= guest_layout.packed_level) {
      texture_util::GetPackedMipOffset(base_w, base_h, base_d, fmt_enum, level,
                                       packed_x_blocks, packed_y_blocks, packed_z);
    }

    if (level == 0 && inout_tex->view_type == DkImageType_3D && trace_enabled_ &&
        trace_lines_emitted_ < 8u) {
      char tbuf[256];
      std::snprintf(tbuf, sizeof(tbuf),
                    "[deko3d-trace] tex3d addr=0x%08X %ux%ux%u fmt=%u tiled=%u swz=0x%03X mips=%u",
                    base_addr, base_w, base_h, base_d, static_cast<unsigned>(fmt_enum),
                    fetch.tiled ? 1u : 0u, static_cast<unsigned>(fetch.swizzle & 0xFFFu),
                    actual_mips);
      fh1_switch_boot_log_line(tbuf);
      ++trace_lines_emitted_;
    }

    bool already_endian_swapped = false;
    if (fetch.tiled) {
      const uint32_t pitch_blocks = std::max(g_bx + packed_x_blocks, lv.row_pitch_bytes / fm.guest_bpb);
      if (inout_tex->view_type == DkImageType_3D) {
        // Xbox 360 3D volume textures are tiled in 32x32x4-block tiles (color-grading LUTs!).
        const uint32_t height_blocks =
            std::max(g_by + packed_y_blocks, lv.z_slice_stride_block_rows);
        for (uint32_t z = 0; z < ld; ++z) {
          uint8_t* slice_dst = untile_dst + z * g_slice_bytes;
          for (uint32_t by = 0; by < g_by; ++by) {
            for (uint32_t bx = 0; bx < g_bx; ++bx) {
              const int32_t off = texture_util::GetTiledOffset3D(
                  static_cast<int32_t>(bx + packed_x_blocks),
                  static_cast<int32_t>(by + packed_y_blocks),
                  static_cast<int32_t>(z + packed_z),
                  pitch_blocks, height_blocks, bpb_log2);
              uint8_t* dst_blk = slice_dst + (by * g_bx + bx) * fm.guest_bpb;
              if (off >= 0 && static_cast<size_t>(off) + fm.guest_bpb <= level_avail) {
                std::memcpy(dst_blk, level_src + static_cast<size_t>(off), fm.guest_bpb);
              } else {
                std::memset(dst_blk, 0, fm.guest_bpb);
              }
            }
          }
        }
      } else {
        for (uint32_t z = 0; z < ld; ++z) {
          const size_t slice_off = static_cast<size_t>(z) * lv.array_slice_stride_bytes;
          uint8_t* slice_dst = untile_dst + z * g_slice_bytes;
          if (slice_off < level_avail) {
            DispatchUntileSlice2D(level_src + slice_off, slice_dst, g_bx, g_by, pitch_blocks,
                                  packed_x_blocks, packed_y_blocks, fm.guest_bpb, bpb_log2);
          } else {
            std::memset(slice_dst, 0, g_slice_bytes);
          }
        }
      }
    } else {
      const uint32_t src_row_pitch = std::max(g_row_bytes, lv.row_pitch_bytes);
      // CRITICAL (util.cpp:329-337): For linear 3D textures (color-grading LUTs!),
      // individual Z slices are spaced by row_pitch_bytes * z_slice_stride_block_rows
      // (NOT array_slice_stride_bytes, which multiplies by AlignUp(depth, 4) and is
      // 16x too large for a 16x16x16 LUT — causing every B > 0 lookup to sample
      // random guest RAM and explode into neon rainbow rings!).
      const uint32_t src_slice_stride =
          (inout_tex->view_type == DkImageType_3D)
              ? (src_row_pitch * std::max(g_by + packed_y_blocks, lv.z_slice_stride_block_rows))
              : lv.array_slice_stride_bytes;
      const uint32_t z_off = (inout_tex->view_type == DkImageType_3D) ? packed_z : 0u;
      for (uint32_t z = 0; z < ld; ++z) {
        const size_t slice_off =
            static_cast<size_t>(z + z_off) * src_slice_stride +
            static_cast<size_t>(packed_y_blocks) * src_row_pitch +
            static_cast<size_t>(packed_x_blocks) * fm.guest_bpb;
        uint8_t* slice_dst = untile_dst + z * g_slice_bytes;
        if (src_row_pitch == g_row_bytes && slice_off + g_slice_bytes <= level_avail) {
          if (direct_linear_swap) {
            CopyEndianSwapBuffer(slice_dst, level_src + slice_off, g_slice_bytes, fetch.endianness);
          } else {
            std::memcpy(slice_dst, level_src + slice_off, g_slice_bytes);
          }
        } else {
          for (uint32_t by = 0; by < g_by; ++by) {
            const size_t row_off = slice_off + static_cast<size_t>(by) * src_row_pitch;
            if (row_off + g_row_bytes <= level_avail) {
              if (direct_linear_swap) {
                CopyEndianSwapBuffer(slice_dst + by * g_row_bytes, level_src + row_off,
                                     g_row_bytes, fetch.endianness);
              } else {
                std::memcpy(slice_dst + by * g_row_bytes, level_src + row_off, g_row_bytes);
              }
            } else {
              std::memset(slice_dst + by * g_row_bytes, 0, g_row_bytes);
            }
          }
        }
      }
      if (direct_linear_swap) {
        already_endian_swapped = true;
      }
    }

    if (!already_endian_swapped && fetch.endianness != xenos::Endian::kNone) {
      EndianSwapBuffer(untile_dst, g_total_bytes, fetch.endianness);
    }
    if (fm.decode == CpuDecodeKind::kNone && need_cached_scratch) {
      // Single write-only burst from L1/L2 cached scratch -> CpuUncached ring!
      std::memcpy(up.cpu_ptr, untile_dst, g_total_bytes);
    }

    if (fm.decode == CpuDecodeKind::kDepthUnorm24 || fm.decode == CpuDecodeKind::kDepthFloat24) {
      const auto* src_u32 = reinterpret_cast<const uint32_t*>(untile_dst);
      auto* dst_f32 = static_cast<float*>(up.cpu_ptr);
      const uint32_t n = g_total_bytes / 4u;
      if (fm.decode == CpuDecodeKind::kDepthFloat24) {
        for (uint32_t i = 0; i < n; ++i) {
          dst_f32[i] = xenos::Float20e4To32((src_u32[i] >> 8) & 0xFFFFFFu);
        }
      } else {
        for (uint32_t i = 0; i < n; ++i) {
          dst_f32[i] = xenos::UNorm24To32((src_u32[i] >> 8) & 0xFFFFFFu);
        }
      }
    } else if (fm.decode == CpuDecodeKind::kCtx1ToRG8) {
      for (uint32_t z = 0; z < ld; ++z) {
        DecodeCtx1Slice(untile_dst + z * g_slice_bytes,
                        static_cast<uint8_t*>(up.cpu_ptr) + z * h_slice_bytes,
                        lw, lh, g_bx, g_by);
      }
    } else if (fm.decode == CpuDecodeKind::kDxt3aToR8) {
      for (uint32_t z = 0; z < ld; ++z) {
        DecodeDxt3aSlice(untile_dst + z * g_slice_bytes,
                         static_cast<uint8_t*>(up.cpu_ptr) + z * h_slice_bytes,
                         lw, lh, g_bx, g_by);
      }
    } else if (fm.decode == CpuDecodeKind::kDxt3a1111ToRGBA8) {
      for (uint32_t z = 0; z < ld; ++z) {
        DecodeDxt3a1111Slice(untile_dst + z * g_slice_bytes,
                             static_cast<uint8_t*>(up.cpu_ptr) + z * h_slice_bytes,
                             lw, lh, g_bx, g_by);
      }
    } else if (fm.decode == CpuDecodeKind::kR11G11B10ToRGBA16 ||
               fm.decode == CpuDecodeKind::kR10G11B11ToRGBA16) {
      DecodePacked10_11_11(reinterpret_cast<const uint32_t*>(untile_dst),
                           static_cast<uint16_t*>(up.cpu_ptr),
                           g_total_bytes / 4u,
                           fm.decode == CpuDecodeKind::kR10G11B11ToRGBA16,
                           key.is_signed != 0);
    } else if (fm.decode == CpuDecodeKind::kR5G5B6ToRGBA8) {
      DecodeR5G5B6(reinterpret_cast<const uint16_t*>(untile_dst),
                   static_cast<uint8_t*>(up.cpu_ptr),
                   g_total_bytes / 2u);
    } else if (fm.decode == CpuDecodeKind::kRGB32FToRGBA32F) {
      const auto* src_f = reinterpret_cast<const float*>(untile_dst);
      auto* dst_f = static_cast<float*>(up.cpu_ptr);
      const uint32_t n = g_total_bytes / 12u;
      for (uint32_t i = 0; i < n; ++i) {
        dst_f[i * 4 + 0] = src_f[i * 3 + 0];
        dst_f[i * 4 + 1] = src_f[i * 3 + 1];
        dst_f[i * 4 + 2] = src_f[i * 3 + 2];
        dst_f[i * 4 + 3] = 1.0f;
      }
    }

    if (pre_copy_cb_) pre_copy_cb_(pre_copy_ctx_, cmdbuf);
    // Pass 30: Synchronize any in-flight 3D sampling of this texture before
    // the Copy Engine overwrites it in place (prevents mid-frame corruption!).
    if (reupload_in_place && dst_level == 0) {
      dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    }

    bool copied_3d_slices = false;
    if (inout_tex->view_type == DkImageType_3D) {
      // With DkTileSize_OneGob (tileModeX=0, tileModeY=0, tileModeZ=0), each
      // Z slice is an independent 2D block-linear image of slice_bl_bytes.
      const uint32_t gobs_x = (h_bx * fm.host_bpb + 63u) >> 6;
      const uint32_t gobs_y = (h_by + 7u) >> 3;
      const uint32_t slice_bl_bytes = gobs_x * gobs_y * 512u;
      const uint32_t level_bl_bytes = slice_bl_bytes * ld;
      if (slice_bl_bytes > 0u &&
          bl_3d_mip_offset + level_bl_bytes <= inout_tex->alloc.size) {
        DkImageLayoutMaker slm;
        dkImageLayoutMakerDefaults(&slm, device_);
        slm.type = DkImageType_2D;
        slm.format = inout_tex->dk_format;
        slm.dimensions[0] = lw;
        slm.dimensions[1] = lh;
        slm.dimensions[2] = 1;
        slm.mipLevels = 1;
        slm.flags |= DkImageFlags_CustomTileSize;
        slm.tileSize = DkTileSize_OneGob;
        DkImageLayout slice_layout;
        dkImageLayoutInitialize(&slice_layout, &slm);
        if (dkImageLayoutGetSize(&slice_layout) == slice_bl_bytes) {
          for (uint32_t z = 0; z < ld; ++z) {
            DkImage slice_img;
            dkImageInitialize(&slice_img, &slice_layout,
                              inout_tex->alloc.mem_block,
                              inout_tex->alloc.offset + bl_3d_mip_offset + z * slice_bl_bytes);
            DkImageView slice_view;
            dkImageViewDefaults(&slice_view, &slice_img);
            DkCopyBuf slice_src{};
            slice_src.addr = up.gpu_addr + static_cast<uint64_t>(z) * h_slice_bytes;
            slice_src.rowLength = 0;
            slice_src.imageHeight = 0;
            DkImageRect slice_rect{0, 0, 0, lw, lh, 1};
            dkCmdBufCopyBufferToImage(cmdbuf, &slice_src, &slice_view, &slice_rect, 0);
          }
          bl_3d_mip_offset += level_bl_bytes;
          copied_3d_slices = true;
        }
      }
    }
    if (!copied_3d_slices) {
      DkImageView copy_view;
      dkImageViewDefaults(&copy_view, &inout_tex->image);
      copy_view.type = inout_tex->view_type;
      copy_view.mipLevelOffset = dst_level;
      copy_view.mipLevelCount = 1;

      DkCopyBuf copy_src{};
      copy_src.addr = up.gpu_addr;
      // In libdeko3d (dk_image.cpp:734/738), DkCopyBuf.rowLength and imageHeight
      // are in BYTES (not texels/rows); 0 computes exact tightly-packed strides.
      copy_src.rowLength = 0;
      copy_src.imageHeight = 0;
      DkImageRect copy_rect{0, 0, 0, lw, lh, ld};
      dkCmdBufCopyBufferToImage(cmdbuf, &copy_src, &copy_view, &copy_rect, 0);
    }
  }

  inout_tex->content_hash = ComputeSampledHash(guest_base_src, base_extent);
  inout_tex->last_checked_frame = frame_index_;
  inout_tex->last_used_frame = frame_index_;
  if (!reupload_in_place) {
    ++textures_uploaded_;
  }
  // Batch GPU upload barrier across all textures bound for the upcoming draw
  // (flushed once by FlushPendingUploadBarrier before draw/swap) instead of
  // issuing a Host1x DkBarrier_Full stall for every single uploaded texture!
  pending_upload_barrier_full_ = true;
  pending_upload_inv_flags_ |=
      DkInvalidateFlags_Image |
      (reupload_in_place ? 0u : DkInvalidateFlags_Descriptors);
  return true;
}

DkResHandle Deko3dTextureCache::RequestCombinedHandle(
    DkCmdBuf cmdbuf, const xenos::xe_gpu_texture_fetch_t& fetch,
    const DkpkSamplerBinding& binding) {
  EnsureFallbacksUploaded(cmdbuf);

  // O(1) 2-way set-associative L1 per-frame cache (~7 ns): skips
  // GetOrCreateSampler, GetSubresourcesFromFetchConstant, and 3 unordered_map
  // lookups while eliminating direct-mapped hash-collision thrashing!
  const uint32_t binding_packed =
      (uint32_t(binding.dimension) & 0xFu) |
      ((uint32_t(binding.is_signed) & 1u) << 4) |
      ((uint32_t(binding.mag_filter) & 0xFu) << 8) |
      ((uint32_t(binding.min_filter) & 0xFu) << 12) |
      ((uint32_t(binding.mip_filter) & 0xFu) << 16) |
      ((uint32_t(binding.aniso_filter) & 0xFu) << 20);
  const uint32_t fc_set_idx =
      ((fetch.dword_0 * 2654435761u) ^ (fetch.dword_1 * 40503u) ^
       (fetch.dword_4 * 1140071481u) ^ (binding_packed * 131u)) &
      (kFastCacheSets - 1u);
  FastTexCacheSet& fset = fast_cache_[fc_set_idx];
  auto is_entry_valid = [&](const FastTexCacheEntry& e) -> bool {
    return e.is_static
               ? (e.epoch == static_fast_epoch_ && frame_index_ < e.valid_until_frame)
               : (e.epoch == fast_cache_epoch_);
  };
  for (uint32_t w = 0; w < 2u; ++w) {
    const FastTexCacheEntry& fce = fset.ways[w];
    if (is_entry_valid(fce) &&
        fce.binding_packed == binding_packed &&
        fce.dwords[0] == fetch.dword_0 && fce.dwords[1] == fetch.dword_1 &&
        fce.dwords[2] == fetch.dword_2 && fce.dwords[3] == fetch.dword_3 &&
        fce.dwords[4] == fetch.dword_4 && fce.dwords[5] == fetch.dword_5) {
      fset.next_victim = static_cast<uint8_t>(w ^ 1u);
      ++fast_cache_hits_;
      return fce.handle;
    }
  }

  auto store_fast = [&](DkResHandle h, bool is_static_tex = false,
                        uint64_t valid_until = 0ULL) -> DkResHandle {
    uint32_t victim = fset.next_victim & 1u;
    if (!is_entry_valid(fset.ways[0])) {
      victim = 0u;
    } else if (!is_entry_valid(fset.ways[1])) {
      victim = 1u;
    }
    FastTexCacheEntry& dst = fset.ways[victim];
    dst.is_static = is_static_tex ? 1u : 0u;
    dst.epoch = is_static_tex ? static_fast_epoch_ : fast_cache_epoch_;
    dst.valid_until_frame = valid_until;
    dst.dwords[0] = fetch.dword_0;
    dst.dwords[1] = fetch.dword_1;
    dst.dwords[2] = fetch.dword_2;
    dst.dwords[3] = fetch.dword_3;
    dst.dwords[4] = fetch.dword_4;
    dst.dwords[5] = fetch.dword_5;
    dst.binding_packed = binding_packed;
    dst.handle = h;
    fset.next_victim = static_cast<uint8_t>(victim ^ 1u);
    return h;
  };

  bool new_sampler = false;
  const uint32_t smp_id = GetOrCreateSampler(fetch, binding, &new_sampler);
  if (new_sampler && cmdbuf) {
    pending_upload_inv_flags_ |= DkInvalidateFlags_Descriptors;
  }
  const uint32_t fallback_id = FallbackImageIdForDimension(binding.dimension);
  if (fetch.type != xenos::FetchConstantType::kTexture) {
    return store_fast(dkMakeTextureHandle(fallback_id, smp_id));
  }

  uint32_t w_m1 = 0, h_m1 = 0, d_m1 = 0;
  uint32_t base_page = 0, mip_page = 0, mip_min = 0, mip_max = 0;
  texture_util::GetSubresourcesFromFetchConstant(
      fetch, &w_m1, &h_m1, &d_m1, &base_page, &mip_page, &mip_min, &mip_max);

  const uint32_t guest_addr = base_page << 12;
  const bool is_2d_like =
      (binding.dimension != static_cast<uint8_t>(xenos::FetchOpDimension::kCube) &&
       binding.dimension != static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked));

  // Fast path: FH1 daytime shadows-off lit mask override.
  // Pass 27: Deko3dGraphicsSystem::fh1_shadow_mask keeps KeepShadowsOff from
  // std::fill-ing guest physical RAM at shadow_mask_base_ (which otherwise
  // clobbers World Map DXT1 tiles high-1-0/1-1.xds when FH1 frees the 3D scene
  // heap!). Gate the 1x1 lit mask strictly on exact shadow-mask format
  // (k_8_8_8_8), exact dimensions (shadow_mask_w_ x shadow_mask_h_), no recent
  // non-shadow-mask RT at this address, AND shadows-off (or guest kLitMask).
  if (is_2d_like && shadow_mask_base_ != 0 && guest_addr == shadow_mask_base_ &&
      shadow_mask_resolved_frame_ != frame_index_ &&
      (shadow_mask_other_resolved_frame_ == 0 ||
       shadow_mask_other_resolved_frame_ + 1ULL < frame_index_) &&
      fetch.format == xenos::TextureFormat::k_8_8_8_8 &&
      (w_m1 + 1u) == shadow_mask_w_ &&
      (h_m1 + 1u) >= shadow_mask_h_ &&
      (h_m1 + 1u) <= ((shadow_mask_h_ + 15u) & ~15u)) {
    bool use_lit_mask = fh1_shadows_off_;
    if (!use_lit_mask && memory_) {
      if (const auto* w = memory_->TranslatePhysical<const uint32_t*>(guest_addr)) {
        use_lit_mask = (*w == 0x00FFFF00u);
      }
    }
    if (use_lit_mask) {
      ++shadow_mask_lit_hits_;
      const uint32_t sm_swz = fetch.swizzle & 0xFFFu;
      const uint32_t sm_id =
          (sm_swz == kSwzRgba)
              ? kLitShadowMaskDescId
              : GetOrCreatePersistentView(kLitShadowMaskDescId, lit_shadow_image_,
                                          DkImageType_2DArray, DkImageFormat_RGBA8_Unorm,
                                          sm_swz, false);
      return store_fast(dkMakeTextureHandle(sm_id, smp_id));
    }
  }

  // Fast path: GPU-resolved EDRAM surface (2DArray views) OR GPU-resolved
  // dynamic 6-face cubemap (FH1 car reflection environment map!).
  // Never alias block-compressed guest textures (DXT*/CTX1/DXN) or wildly
  // different dimensions onto a stale resolved RT from an earlier menu/pass!
  const bool want_hw_srgb = (!binding.is_signed) && FetchHasRgbGammaOnly(fetch);
  if (is_2d_like) {
    auto rit = resolved_surfaces_.find(guest_addr & ~0xFFFu);
    if (rit != resolved_surfaces_.end()) {
      const ResolvedInfo& rinfo = rit->second;
      const FormatMapping rfm = MapXenosTextureFormat(fetch.format, binding.is_signed != 0);
      const uint32_t req_w = w_m1 + 1u;
      const uint32_t req_h = h_m1 + 1u;
      const bool dims_compat =
          (rinfo.width + 32u >= req_w && req_w + 32u >= rinfo.width &&
           rinfo.height + 32u >= req_h && req_h + 32u >= rinfo.height);
      if (rfm.block_w == 1u && rfm.block_h == 1u && dims_compat) {
        const uint32_t res_host_swz =
            rinfo.swapped_rb ? kSwzBgra : HostSwizzleForDkFormat(rinfo.dk_format);
        const uint32_t eff_swz = ComposeGuestToHostSwizzle(fetch.swizzle & 0xFFFu, res_host_swz);
        const uint32_t baked_swz = rinfo.swapped_rb ? kSwzBgra : kSwzRgba;
        const bool use_srgb = want_hw_srgb && (ToSrgbFormat(rinfo.dk_format) != DkImageFormat_None);
        const uint32_t desc_id =
            (!use_srgb && eff_swz == baked_swz)
                ? rinfo.descriptor_id
                : GetOrCreatePersistentView(rinfo.descriptor_id, rinfo.image,
                                            DkImageType_2DArray, rinfo.dk_format,
                                            eff_swz, use_srgb);
        return store_fast(dkMakeTextureHandle(desc_id, smp_id));
      }
    }
  }
  if (binding.dimension == static_cast<uint8_t>(xenos::FetchOpDimension::kCube) &&
      base_page != 0) {
    bool cube_swapped_rb = false;
    DkImageFormat cube_fmt = DkImageFormat_None;
    const DkImage* cube_img = nullptr;
    const uint32_t cube_desc =
        TryAssembleResolvedCubemap(cmdbuf, fetch, guest_addr, w_m1 + 1u, h_m1 + 1u,
                                   &cube_swapped_rb, &cube_fmt, &cube_img);
    if (cube_desc != UINT32_MAX) {
      const uint32_t res_host_swz =
          cube_swapped_rb ? kSwzBgra : HostSwizzleForDkFormat(cube_fmt);
      const uint32_t eff_swz = ComposeGuestToHostSwizzle(fetch.swizzle & 0xFFFu, res_host_swz);
      const uint32_t baked_swz = cube_swapped_rb ? kSwzBgra : kSwzRgba;
      const bool use_srgb = want_hw_srgb && (ToSrgbFormat(cube_fmt) != DkImageFormat_None);
      const uint32_t desc_id =
          (!use_srgb && eff_swz == baked_swz) || !cube_img
              ? cube_desc
              : GetOrCreatePersistentView(cube_desc, *cube_img, DkImageType_Cubemap,
                                          cube_fmt, eff_swz, use_srgb);
      return store_fast(dkMakeTextureHandle(desc_id, smp_id));
    }
  }

  if (base_page == 0) {
    return store_fast(dkMakeTextureHandle(fallback_id, smp_id));
  }

  // Guard 3D vs 2D/Stacked dual bindings emitted by SpirvShaderTranslator for
  // tfetch3D (data_is_3d branch): return dimension-matched fallback on the
  // inactive branch instead of mis-uploading a 2D array as 3D or vice-versa.
  const bool bind_is_3d =
      (binding.dimension == static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked));
  const bool fetch_is_3d = (fetch.dimension == xenos::DataDimension::k3D);
  if (bind_is_3d != fetch_is_3d) {
    return store_fast(dkMakeTextureHandle(fallback_id, smp_id));
  }

  const uint32_t w = w_m1 + 1u;
  const uint32_t h = h_m1 + 1u;
  const uint32_t d = d_m1 + 1u;
  uint32_t max_possible_mips = 1u;
  uint32_t dim_max = std::max(w, h);
  if (bind_is_3d) {
    dim_max = std::max(dim_max, d);
  }
  while (dim_max > 1u && max_possible_mips < 13u) {
    dim_max >>= 1;
    ++max_possible_mips;
  }
  const uint32_t mip_cnt =
      (mip_page != 0 && mip_max > 0) ? std::min<uint32_t>(mip_max + 1u, max_possible_mips) : 1u;

  TextureKey key{};
  key.base_page = base_page;
  key.mip_page = (mip_cnt > 1) ? mip_page : 0u;
  key.width = w;
  key.height = h;
  key.depth = d;
  key.pitch = fetch.tiled ? 0u : static_cast<uint16_t>(fetch.pitch);
  key.format = static_cast<uint8_t>(fetch.format);
  key.dimension = binding.dimension;
  key.tiled = fetch.tiled ? 1u : 0u;
  key.packed_mips = fetch.packed_mips ? 1u : 0u;
  key.endian = static_cast<uint8_t>(fetch.endianness);
  key.mip_count = static_cast<uint8_t>(mip_cnt);
  key.is_signed = binding.is_signed ? 1u : 0u;

  auto it = textures_.find(key);
  if (it != textures_.end()) {
    CachedTexture& cached = it->second;
    cached.last_used_frame = frame_index_;
    // Adaptive-decay dynamic content revalidation:
    // - Linear (non-tiled) textures (WMV/Bink YUV planes, CPU-updated HUD/UI),
    //   known-dynamic textures, and newly seen textures (<30 unchanged frames):
    //   checked every frame (~1 us for 5 KiB XXH3) to guarantee zero video/HUD flicker.
    // - Proven-static tiled world/car textures: checked once every 16..32 frames.
    if (memory_) {
      const uint64_t interval =
          (key.tiled == 0 || cached.is_dynamic || cached.unchanged_checks < 30u)
              ? 1ULL
              : ((cached.unchanged_checks < 60u) ? 16ULL : 32ULL);
      if (frame_index_ >= cached.last_checked_frame + interval) {
        cached.last_checked_frame = frame_index_;
        if (const uint8_t* ptr = memory_->TranslatePhysical(guest_addr)) {
          const uint64_t cur_hash = ComputeSampledHash(ptr, cached.base_byte_size);
          if (cur_hash != cached.content_hash) {
            cached.is_dynamic = true;
            cached.unchanged_checks = 0;
            UploadGuestTexture(cmdbuf, fetch, key, &cached, /*reupload_in_place=*/true);
            ++dynamic_reuploads_;
          } else if (cached.unchanged_checks < 65000u) {
            ++cached.unchanged_checks;
          }
        }
      }
    }
    const FormatMapping fm_hit = MapXenosTextureFormat(fetch.format, key.is_signed != 0);
    const uint32_t host_swz = ComposeGuestToHostSwizzle(fetch.swizzle & 0xFFFu, fm_hit.host_swizzle);
    const uint32_t view_id = GetOrCreateCachedTexView(cached, host_swz, want_hw_srgb);
    const bool cache_cross_frame =
        (key.tiled != 0 && !cached.is_dynamic && cached.unchanged_checks >= 30u);
    const uint64_t next_interval = (cached.unchanged_checks < 60u) ? 16ULL : 32ULL;
    const uint64_t valid_until =
        cache_cross_frame ? (cached.last_checked_frame + next_interval) : 0ULL;
    return store_fast(dkMakeTextureHandle(view_id, smp_id),
                      cache_cross_frame && (valid_until > frame_index_), valid_until);
  }

  CachedTexture tex{};
  if (!UploadGuestTexture(cmdbuf, fetch, key, &tex, /*reupload_in_place=*/false)) {
    return store_fast(dkMakeTextureHandle(fallback_id, smp_id));
  }
  const uint32_t img_id = tex.descriptor_id;
  textures_.emplace(key, tex);
  return store_fast(dkMakeTextureHandle(img_id, smp_id));
}

bool Deko3dTextureCache::InitCachedTexture3DSliceImage(uint32_t guest_base_addr, uint32_t z,
                                                       DkImage* out_img) const {
  if (!device_ || !out_img) return false;
  const uint32_t page = guest_base_addr >> 12;
  for (const auto& [k, t] : textures_) {
    if (k.base_page != page || t.view_type != DkImageType_3D || z >= k.depth || !t.alloc.valid()) {
      continue;
    }
    const FormatMapping fm =
        MapXenosTextureFormat(static_cast<xenos::TextureFormat>(k.format), k.is_signed != 0);
    const uint32_t h_bx = (t.width + fm.host_block_w - 1u) / fm.host_block_w;
    const uint32_t h_by = (t.height + fm.host_block_h - 1u) / fm.host_block_h;
    const uint32_t gobs_x = (h_bx * fm.host_bpb + 63u) >> 6;
    const uint32_t gobs_y = (h_by + 7u) >> 3;
    const uint32_t slice_bl_bytes = gobs_x * gobs_y * 512u;
    if (slice_bl_bytes == 0u ||
        static_cast<uint64_t>(z + 1u) * slice_bl_bytes > t.alloc.size) {
      return false;
    }
    DkImageLayoutMaker slm;
    dkImageLayoutMakerDefaults(&slm, device_);
    slm.type = DkImageType_2D;
    slm.format = t.dk_format;
    slm.dimensions[0] = t.width;
    slm.dimensions[1] = t.height;
    slm.dimensions[2] = 1;
    slm.mipLevels = 1;
    slm.flags |= DkImageFlags_CustomTileSize;
    slm.tileSize = DkTileSize_OneGob;
    DkImageLayout slice_layout;
    dkImageLayoutInitialize(&slice_layout, &slm);
    if (dkImageLayoutGetSize(&slice_layout) != slice_bl_bytes) {
      return false;
    }
    dkImageInitialize(out_img, &slice_layout, t.alloc.mem_block,
                      t.alloc.offset + z * slice_bl_bytes);
    return true;
  }
  return false;
}

}  // namespace fh1::deko3d
