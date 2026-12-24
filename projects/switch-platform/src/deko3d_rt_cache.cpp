// SPDX-License-Identifier: BSD-3-Clause
// deko3d_rt_cache.cpp -- EDRAM render target allocation, slot-preserving
// redundant-bind-elided binding, O(1) zero-copy resolve swap, ZCULL-safe
// deferred clears, non-stalling <=4096-texel HDR auto-exposure readback, and
// FH1 screen shadow-mask detection for Nintendo Switch deko3d.

#include "deko3d_rt_cache.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

#include <rex/cvar.h>
#include <rex/graphics/fh1_edram_resolve.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/graphics/util/draw.h>
#include <rex/logging.h>
#include <rex/math.h>

extern "C" void fh1_switch_boot_log_line(const char* line);

REXCVAR_DEFINE_BOOL(deko3d_hdr_rg11b10, true, "GPU",
                    "Back k_2_10_10_10_FLOAT HDR RTs with RG11B10_Float (2x Tegra X1 HDR ROP fill rate).");

namespace fh1::deko3d {

namespace {

using namespace rex::graphics;

// Canonicalize Xenos color RT format to its underlying EDRAM storage format
// (matching Fh1SurfaceKey::Color in fh1_edram_surfaces.h:45-49):
//   - k_2_10_10_10_AS_10_10_10_10 (10)  -> k_2_10_10_10 (4)
//     (FH1 composites the 3D scene in k_2_10_10_10 and draws HUD directly on
//      top in k_2_10_10_10_AS_10_10_10_10 at the exact same EDRAM base!)
//   - k_2_10_10_10_FLOAT_AS_16_16_16_16 (15) -> k_2_10_10_10_FLOAT (5)
//   - k_8_8_8_8_GAMMA (7)               -> k_8_8_8_8 (0) (both RGBA8_Unorm)
inline xenos::ColorRenderTargetFormat CanonicalColorStorageFormat(
    xenos::ColorRenderTargetFormat fmt) {
  fmt = xenos::GetStorageColorFormat(fmt);
  if (fmt == xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA) {
    return xenos::ColorRenderTargetFormat::k_8_8_8_8;
  }
  return fmt;
}

inline uint32_t GuestResolveBytesPerPixel(xenos::ColorFormat fmt, bool is_depth) {
  if (is_depth) return 4u;
  switch (fmt) {
    case xenos::ColorFormat::k_8:
    case xenos::ColorFormat::k_8_A:
      return 1u;
    case xenos::ColorFormat::k_8_8:
    case xenos::ColorFormat::k_16:
    case xenos::ColorFormat::k_16_FLOAT:
    case xenos::ColorFormat::k_5_6_5:
    case xenos::ColorFormat::k_6_5_5:
    case xenos::ColorFormat::k_1_5_5_5:
    case xenos::ColorFormat::k_4_4_4_4:
      return 2u;
    case xenos::ColorFormat::k_16_16_16_16:
    case xenos::ColorFormat::k_16_16_16_16_FLOAT:
    case xenos::ColorFormat::k_32_32_FLOAT:
      return 8u;
    case xenos::ColorFormat::k_32_32_32_32_FLOAT:
      return 16u;
    default:
      // k_8_8_8_8, k_2_10_10_10, k_2_10_10_10_FLOAT, k_10_11_11, k_11_11_10,
      // k_16_16, k_16_16_FLOAT, k_32_FLOAT are all 4 Bpp in guest RAM!
      return 4u;
  }
}

struct alignas(16) ResolveCopyParams {
  int32_t src_offset_and_bounds[4];  // xy = src pixel offset, zw = src max (w-1, h-1)
  float   scale[4];                  // xyz = exp2(exp_bias) or x = depth scale, w < 0 => swap R<->B
};

inline uint32_t AlignUpU32(uint32_t v, uint32_t a) {
  return (v + a - 1u) & ~(a - 1u);
}

// Pass 23: Matches fh1_native_executor.cpp:2220 & 3663 (fh1_shared_depth_alias).
// On Xbox 360 Xenos, FH1 clears/initializes its 1280x720 1x MSAA kD24FS8 depth
// buffer at EDRAM tile 0 using a 640x360 4x MSAA surface (pitch_tiles == 16):
// the 2x2 samples per 4x pixel occupy the exact same EDRAM words as 1280x720 1x!
inline bool IsFh1SharedDepthAlias(const reg::RB_SURFACE_INFO& si,
                                  const reg::RB_DEPTH_INFO& di) {
  if (si.msaa_samples != xenos::MsaaSamples::k4X) return false;
  if (di.depth_base != 0u ||
      di.depth_format != xenos::DepthRenderTargetFormat::kD24FS8) {
    return false;
  }
  const uint32_t pitch_tiles =
      ((static_cast<uint32_t>(si.surface_pitch) << 1) + 79u) / 80u;
  return pitch_tiles == 16u;
}

DkImageFormat MapColorRtFormat(xenos::ColorRenderTargetFormat fmt) {
  switch (fmt) {
    case xenos::ColorRenderTargetFormat::k_8_8_8_8:
    case xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA:
      return DkImageFormat_RGBA8_Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_AS_10_10_10_10:
      return DkImageFormat_RGB10A2_Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT_AS_16_16_16_16:
      // Default to HwCompressed RGBA16_Float (preserves full 2-bit alpha & exact
      // 3D colors; RG11B10_Float lacks alpha and causes blue-channel tint in live 3D).
      return REXCVAR_GET(deko3d_hdr_rg11b10) ? DkImageFormat_RG11B10_Float
                                             : DkImageFormat_RGBA16_Float;
    case xenos::ColorRenderTargetFormat::k_16_16:
      return DkImageFormat_RG16_Float;
    case xenos::ColorRenderTargetFormat::k_16_16_16_16:
      return DkImageFormat_RGBA16_Float;
    case xenos::ColorRenderTargetFormat::k_16_16_FLOAT:
      return DkImageFormat_RG16_Float;
    case xenos::ColorRenderTargetFormat::k_16_16_16_16_FLOAT:
      return DkImageFormat_RGBA16_Float;
    case xenos::ColorRenderTargetFormat::k_32_FLOAT:
      return DkImageFormat_R32_Float;
    case xenos::ColorRenderTargetFormat::k_32_32_FLOAT:
      return DkImageFormat_RG32_Float;
    default:
      return DkImageFormat_RGBA8_Unorm;
  }
}

DkImageFormat MapResolveDestFormat(xenos::ColorFormat fmt,
                                   xenos::SurfaceNumberFormat num_fmt,
                                   bool is_depth) {
  if (is_depth) {
    return DkImageFormat_R32_Float;
  }
  switch (fmt) {
    case xenos::ColorFormat::k_8:
    case xenos::ColorFormat::k_8_A:
      return DkImageFormat_R8_Unorm;
    case xenos::ColorFormat::k_8_8:
      return DkImageFormat_RG8_Unorm;
    case xenos::ColorFormat::k_8_8_8_8:
    case xenos::ColorFormat::k_8_8_8_8_A:
    case xenos::ColorFormat::k_8_8_8_8_AS_16_16_16_16:
      return DkImageFormat_RGBA8_Unorm;
    case xenos::ColorFormat::k_2_10_10_10:
    case xenos::ColorFormat::k_2_10_10_10_AS_16_16_16_16:
      // Xbox 360 ColorFormat::k_2_10_10_10 (pack=1 in fh1_edram_resolve.cpp /
      // fh1_native_resolve_memory.cs.hlsl:286) ALWAYS encodes 10-bit UNORM
      // [0, 1] after copy_dest_exp_bias (never 7e3 float). Clamping via
      // RGB10A2_Unorm prevents out-of-range HDR values leaking into post-process.
      (void)num_fmt;
      return DkImageFormat_RGB10A2_Unorm;
    case xenos::ColorFormat::k_16:
    case xenos::ColorFormat::k_16_FLOAT:
      return DkImageFormat_R16_Float;
    case xenos::ColorFormat::k_16_16:
    case xenos::ColorFormat::k_16_16_FLOAT:
      return DkImageFormat_RG16_Float;
    case xenos::ColorFormat::k_16_16_16_16:
    case xenos::ColorFormat::k_16_16_16_16_FLOAT:
    case xenos::ColorFormat::k_10_11_11:
    case xenos::ColorFormat::k_11_11_10:
    case xenos::ColorFormat::k_10_11_11_AS_16_16_16_16:
    case xenos::ColorFormat::k_11_11_10_AS_16_16_16_16:
      return DkImageFormat_RGBA16_Float;
    case xenos::ColorFormat::k_32_FLOAT:
      return DkImageFormat_R32_Float;
    case xenos::ColorFormat::k_32_32_FLOAT:
      return DkImageFormat_RG32_Float;
    case xenos::ColorFormat::k_32_32_32_32_FLOAT:
      return DkImageFormat_RGBA32_Float;
    default:
      return DkImageFormat_RGBA8_Unorm;
  }
}

uint32_t FormatBytesPerPixel(DkImageFormat fmt) {
  switch (fmt) {
    case DkImageFormat_R8_Unorm:      return 1;
    case DkImageFormat_RG8_Unorm:
    case DkImageFormat_R16_Float:     return 2;
    case DkImageFormat_RGBA8_Unorm:
    case DkImageFormat_RGB10A2_Unorm:
    case DkImageFormat_RG11B10_Float:
    case DkImageFormat_RG16_Float:
    case DkImageFormat_R32_Float:     return 4;
    case DkImageFormat_RGBA16_Float:
    case DkImageFormat_RG32_Float:    return 8;
    case DkImageFormat_RGBA32_Float:  return 16;
    default:                          return 0;
  }
}

DkImageFormat MapDepthRtFormat(xenos::DepthRenderTargetFormat fmt) {
  if (fmt == xenos::DepthRenderTargetFormat::kD24FS8) {
    return DkImageFormat_ZF32_X24S8;
  }
  return DkImageFormat_Z24S8;
}

void DetermineSurfaceDimensions(const RegisterFile& regs, uint32_t* out_w, uint32_t* out_h) {
  const auto surface_info = regs.Get<reg::RB_SURFACE_INFO>();
  uint32_t w = surface_info.surface_pitch;
  if (w == 0) w = 1280;
  w = std::clamp(w, 16u, 2560u);

  const auto win_br = regs.Get<reg::PA_SC_WINDOW_SCISSOR_BR>();
  const auto win_tl = regs.Get<reg::PA_SC_WINDOW_SCISSOR_TL>();
  uint32_t h = 720;
  if (win_br.br_y > win_tl.tl_y && win_br.br_y <= 2560) {
    h = static_cast<uint32_t>(win_br.br_y - win_tl.tl_y);
  } else if (win_br.br_y > 0 && win_br.br_y <= 2560) {
    h = static_cast<uint32_t>(win_br.br_y);
  }
  h = std::clamp(h, 16u, 2048u);
  *out_w = w;
  *out_h = h;
}

void DecodeColorClear(xenos::ColorRenderTargetFormat fmt, uint32_t clear_hi,
                      uint32_t clear_lo, float rgba_out[4]) {
  const uint64_t cv = uint64_t(clear_hi) | (uint64_t(clear_lo) << 32);
  rgba_out[0] = rgba_out[1] = rgba_out[2] = rgba_out[3] = 0.0f;
  switch (fmt) {
    case xenos::ColorRenderTargetFormat::k_8_8_8_8:
    case xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA:
      for (uint32_t j = 0; j < 4; ++j) {
        rgba_out[j] = static_cast<float>((cv >> (j * 8u)) & 0xFFu) * (1.0f / 255.0f);
      }
      break;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_AS_10_10_10_10:
      for (uint32_t j = 0; j < 3; ++j) {
        rgba_out[j] = static_cast<float>((cv >> (j * 10u)) & 0x3FFu) * (1.0f / 1023.0f);
      }
      rgba_out[3] = static_cast<float>((cv >> 30u) & 0x3u) * (1.0f / 3.0f);
      break;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT_AS_16_16_16_16:
      for (uint32_t j = 0; j < 3; ++j) {
        rgba_out[j] = xenos::Float7e3To32(static_cast<uint32_t>((cv >> (j * 10u)) & 0x3FFu));
      }
      rgba_out[3] = static_cast<float>((cv >> 30u) & 0x3u) * (1.0f / 3.0f);
      break;
    case xenos::ColorRenderTargetFormat::k_16_16:
      for (uint32_t j = 0; j < 2; ++j) {
        const auto s = static_cast<int16_t>((cv >> (j * 16u)) & 0xFFFFu);
        rgba_out[j] = std::max(static_cast<float>(s) * (32.0f / 32767.0f), -32.0f);
      }
      break;
    case xenos::ColorRenderTargetFormat::k_16_16_FLOAT:
      for (uint32_t j = 0; j < 2; ++j) {
        rgba_out[j] = rex::xenos_half_to_float(static_cast<uint16_t>((cv >> (j * 16u)) & 0xFFFFu));
      }
      break;
    case xenos::ColorRenderTargetFormat::k_16_16_16_16:
      for (uint32_t j = 0; j < 4; ++j) {
        const auto s = static_cast<int16_t>((cv >> (j * 16u)) & 0xFFFFu);
        rgba_out[j] = std::max(static_cast<float>(s) * (32.0f / 32767.0f), -32.0f);
      }
      break;
    case xenos::ColorRenderTargetFormat::k_16_16_16_16_FLOAT:
      for (uint32_t j = 0; j < 4; ++j) {
        rgba_out[j] = rex::xenos_half_to_float(static_cast<uint16_t>((cv >> (j * 16u)) & 0xFFFFu));
      }
      break;
    case xenos::ColorRenderTargetFormat::k_32_FLOAT:
      std::memcpy(&rgba_out[0], &clear_hi, sizeof(float));
      break;
    case xenos::ColorRenderTargetFormat::k_32_32_FLOAT:
      std::memcpy(&rgba_out[0], &clear_hi, sizeof(float));
      std::memcpy(&rgba_out[1], &clear_lo, sizeof(float));
      break;
    default:
      for (uint32_t j = 0; j < 4; ++j) {
        rgba_out[j] = static_cast<float>((cv >> (j * 8u)) & 0xFFu) * (1.0f / 255.0f);
      }
      break;
  }
}

}  // namespace

Deko3dRtCache::~Deko3dRtCache() {
  Shutdown();
}

bool Deko3dRtCache::Initialize(DkDevice device, Deko3dSlabPool* slab_pool,
                               Deko3dTextureCache* texture_cache,
                               Deko3dShaderPack* shader_pack) {
  Shutdown();
  device_ = device;
  slab_pool_ = slab_pool;
  texture_cache_ = texture_cache;
  shader_pack_ = shader_pack;
  if (!device_ || !slab_pool_ || !texture_cache_ || !shader_pack_) return false;

  const uint32_t total_rb =
      AlignUpU32(kReadbackSliceBytes * kMaxReadbackFrames, DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker rbm;
  dkMemBlockMakerDefaults(&rbm, device_, total_rb);
  // CpuUncached | GpuUncached for 4 KiB 1x/frame luminance readback: Copy engine
  // writes straight to DRAM so CPU reads after dkFenceWait without a mid-frame
  // DkBarrier_Full L2 flush!
  rbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuUncached;
  readback_mem_ = dkMemBlockCreate(&rbm);
  if (readback_mem_) {
    readback_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(readback_mem_));
    readback_gpu_ = dkMemBlockGetGpuAddr(readback_mem_);
    std::memset(readback_cpu_, 0, total_rb);
  }
  readback_cursor_.fill(0);
  for (auto& v : pending_readbacks_) v.clear();
  for (auto& v : deferred_mem_frees_) v.clear();
  active_free_slot_ = 0;
  hw_compressed_rt_count_ = 0;

  rt_binds_emitted_ = 0;
  rt_binds_skipped_ = 0;
  zero_copy_resolves_ = 0;
  zero_copy_exp_bias_resolves_ = 0;
  band_resolves_stitched_ = 0;
  untile_resolves_skipped_ = 0;
  resolve_barriers_elided_ = 0;
  shared_depth_alias_hits_ = 0;
  deferred_clears_executed_ = 0;
  small_readbacks_queued_ = 0;
  small_readbacks_completed_ = 0;
  empty_resolves_skipped_ = 0;
  bloom_resolves_skipped_ = 0;
  bloom_targets_zeroed_ = 0;
  copy_state_binds_skipped_ = 0;
  copy_pipe_bound_ = false;
  copy_bound_ps_ = nullptr;
  pending_clear_count_ = 0;
  last_bind_shared_depth_alias_ = false;
  rt_dirty_since_barrier_ = true;
  draws_since_resolve_ = 0;
  shadow_mask_logged_ = false;
  return true;
}

void Deko3dRtCache::Shutdown() {
  if (slab_pool_) {
    for (auto& kv : color_rts_) {
      if (kv.second.alloc.valid()) slab_pool_->FreeImage(kv.second.alloc);
      if (kv.second.dedicated_mem) dkMemBlockDestroy(kv.second.dedicated_mem);
    }
    for (auto& kv : depth_rts_) {
      if (kv.second.alloc.valid()) slab_pool_->FreeImage(kv.second.alloc);
      if (kv.second.dedicated_mem) dkMemBlockDestroy(kv.second.dedicated_mem);
    }
    for (auto& kv : resolved_targets_) {
      if (kv.second.alloc.valid()) slab_pool_->FreeImage(kv.second.alloc);
      if (kv.second.dedicated_mem) dkMemBlockDestroy(kv.second.dedicated_mem);
    }
  }
  for (auto& v : deferred_mem_frees_) {
    for (DkMemBlock b : v) {
      if (b) dkMemBlockDestroy(b);
    }
    v.clear();
  }
  hw_compressed_rt_count_ = 0;
  color_rts_.clear();
  depth_rts_.clear();
  resolved_targets_.clear();
  for (auto& v : pending_readbacks_) v.clear();
  if (readback_mem_) {
    dkMemBlockDestroy(readback_mem_);
    readback_mem_ = nullptr;
    readback_cpu_ = nullptr;
    readback_gpu_ = 0;
  }
  last_color_rts_.fill(nullptr);
  last_depth_rt_ = nullptr;
  pending_clear_count_ = 0;
  tiled_cache_active_ = false;
  last_rcp_gpu_ = 0;
  last_rcp_sz_ = 0;
  InvalidateBoundTargets();
  device_ = nullptr;
  slab_pool_ = nullptr;
  texture_cache_ = nullptr;
  shader_pack_ = nullptr;
}

void Deko3dRtCache::DrainCompletedReadbacks(uint32_t frame_slot,
                                            rex::memory::Memory* memory,
                                            uint8_t* test_phys_base,
                                            uint32_t test_phys_size) {
  const uint32_t slot = frame_slot % kMaxReadbackFrames;
  active_free_slot_ = slot;
  auto& mem_frees = deferred_mem_frees_[slot];
  for (DkMemBlock b : mem_frees) {
    if (b) dkMemBlockDestroy(b);
  }
  mem_frees.clear();
  auto& list = pending_readbacks_[slot];
  if (readback_cpu_ && !list.empty()) {
    for (const auto& rb : list) {
      if (rb.bpp != 4u || rb.width == 0 || rb.height == 0) continue;
      // Scatter 32_FLOAT texels in exact Xbox 360 2D-tiled layout (matching
      // fh1_native_resolve_memory.cs.hlsl:239) so FH1's CPU auto-exposure
      // (32x32 luminance at lr 830A4880) reads exact luminance values!
      const uint32_t pitch_aligned = AlignUpU32(std::max(rb.width, rb.pitch), 32u);
      const uint32_t height_aligned = AlignUpU32(rb.height, 32u);
      const uint32_t max_tiled_bytes = pitch_aligned * height_aligned * 4u;
      uint8_t* dst = nullptr;
      uint32_t dst_limit = 0;
      if (memory) {
        const uint32_t phys_off = rb.dest_base & 0x1FFFFFFFu;
        if (phys_off + max_tiled_bytes <= 0x20000000u) {
          dst = memory->TranslatePhysical(rb.dest_base);
          dst_limit = max_tiled_bytes;
        }
      } else if (test_phys_base && rb.dest_base + max_tiled_bytes <= test_phys_size) {
        dst = test_phys_base + rb.dest_base;
        dst_limit = max_tiled_bytes;
      }
      if (dst) {
        const auto* src_u32 =
            reinterpret_cast<const uint32_t*>(readback_cpu_ + rb.staging_offset);
        for (uint32_t y = 0; y < rb.height; ++y) {
          for (uint32_t x = 0; x < rb.width; ++x) {
            const uint32_t tiled_off = static_cast<uint32_t>(
                texture_util::GetTiledOffset2D(static_cast<int32_t>(x), static_cast<int32_t>(y),
                                               pitch_aligned, 2u));
            if (tiled_off + 4u <= dst_limit) {
              const uint32_t w = xenos::GpuSwap(src_u32[y * rb.width + x], rb.endian);
              std::memcpy(dst + tiled_off, &w, 4u);
            }
          }
        }
        ++small_readbacks_completed_;
      }
    }
    list.clear();
  }
  readback_cursor_[slot] = 0;
}

bool Deko3dRtCache::AllocRtImageMemory(DkImageLayoutMaker& lm, bool allow_hw_comp,
                                        DkImageLayout& out_layout, ImageSlabAlloc& out_slab,
                                        DkMemBlock& out_dedicated, bool& out_compressed) {
  out_slab = {};
  out_dedicated = nullptr;
  out_compressed = false;
  // Pass 27: Work around libdeko3d 0.5.0 dkImageLayoutInitialize bug for
  // non-3D block-linear images with height in [6..8] (all RTs are uncompressed
  // block_h == 1): force DkTileSize_OneGob so layout size matches Copy/TIC.
  if (lm.type != DkImageType_3D && !(lm.flags & DkImageFlags_PitchLinear) &&
      lm.dimensions[1] <= 8u) {
    lm.flags |= DkImageFlags_CustomTileSize;
    lm.tileSize = DkTileSize_OneGob;
  }
  // Pass 21: Allocate major RTs (>= 128 KiB color/resolved or >= 64x64 depth) in
  // dedicated 64 KiB big-page-aligned DkMemBlocks with DkImageFlags_HwCompression!
  // Isolated memblocks guarantee zero nvAddressSpaceModify PTE kind collisions
  // with uncompressed slab textures while enabling Tegra X1 ROP delta compression
  // + hardware Z-compression/ZCULL (cutting 720p LPDDR4 RT bandwidth 30-50%!).
  if (allow_hw_comp) {
    DkImageLayoutMaker cm = lm;
    cm.flags |= DkImageFlags_HwCompression;
    DkImageLayout clayout;
    dkImageLayoutInitialize(&clayout, &cm);
    const uint32_t csz =
        AlignUpU32(static_cast<uint32_t>(dkImageLayoutGetSize(&clayout)), 0x10000u);
    DkMemBlockMaker mm;
    dkMemBlockMakerDefaults(&mm, device_, csz);
    mm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    DkMemBlock mem = dkMemBlockCreate(&mm);
    if (mem) {
      out_layout = clayout;
      out_dedicated = mem;
      out_compressed = true;
      ++hw_compressed_rt_count_;
      return true;
    }
  }
  dkImageLayoutInitialize(&out_layout, &lm);
  out_slab = slab_pool_->AllocImage(
      static_cast<uint32_t>(dkImageLayoutGetSize(&out_layout)),
      static_cast<uint32_t>(dkImageLayoutGetAlignment(&out_layout)));
  return out_slab.valid();
}

void Deko3dRtCache::FreeRtMemoryDeferred(const RtSurface& surf) {
  if (surf.alloc.valid()) {
    slab_pool_->FreeImageDeferred(surf.alloc);
  }
  if (surf.dedicated_mem) {
    deferred_mem_frees_[active_free_slot_ % kMaxReadbackFrames].push_back(surf.dedicated_mem);
  }
}

Deko3dRtCache::RtSurface* Deko3dRtCache::GetOrCreateColorRt(
    uint32_t edram_base, uint32_t width, uint32_t min_height,
    xenos::ColorRenderTargetFormat fmt) {
  const xenos::ColorRenderTargetFormat canon_fmt = CanonicalColorStorageFormat(fmt);
  RtKey key{edram_base, width, static_cast<uint8_t>(canon_fmt), 0};
  auto it = color_rts_.find(key);
  if (it != color_rts_.end() && it->second.height >= min_height) {
    return &it->second;
  }

  // Allocate as 1-layer 2DArray (identical layout to resolved_targets_) so
  // full-screen resolves can execute O(1) zero-copy DkImage handle swaps!
  const DkImageFormat dk_fmt = MapColorRtFormat(canon_fmt);
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, device_);
  lm.type = DkImageType_2DArray;
  lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
  lm.format = dk_fmt;
  lm.dimensions[0] = width;
  lm.dimensions[1] = min_height;
  lm.dimensions[2] = 1;
  lm.mipLevels = 1;

  // Pass 30: Keep final LDR presentation surfaces (RGB10A2_Unorm: EDRAM b=0
  // raw=2 and guest frontbuffers 0x1BDB1000 / 0x1C149000) uncompressed so
  // Maxwell ROP/CTag/L2/TEX coherency hazards across zero-copy swap + split
  // SwapBlit can NEVER flash pure white on physical Tegra X1 hardware. Heavy
  // RGBA16F HDR scene RTs and D24S8/D24FS8 depth RTs retain full HwCompression.
  const bool allow_comp_fmt = (dk_fmt != DkImageFormat_RGB10A2_Unorm);
  const bool want_comp =
      allow_comp_fmt &&
      (uint64_t(width) * min_height * std::max(1u, FormatBytesPerPixel(dk_fmt))) >= (128ULL * 1024ULL);
  DkImageLayout layout{};
  ImageSlabAlloc alloc{};
  DkMemBlock ded_mem{};
  bool is_comp = false;
  if (!AllocRtImageMemory(lm, want_comp, layout, alloc, ded_mem, is_comp)) {
    return (it != color_rts_.end()) ? &it->second : nullptr;
  }
  DkMemBlock mem_blk = ded_mem ? ded_mem : alloc.mem_block;
  const uint32_t mem_off = ded_mem ? 0u : alloc.offset;

  if (it != color_rts_.end()) {
    FreeRtMemoryDeferred(it->second);
    dkImageInitialize(&it->second.image, &layout, mem_blk, mem_off);
    it->second.alloc = alloc;
    it->second.dedicated_mem = ded_mem;
    it->second.hw_compressed = is_comp;
    it->second.height = min_height;
    it->second.copy_src_desc_id = texture_cache_->RegisterCopySource2D(it->second.image, false);
    it->second.array_desc_id = texture_cache_->RegisterArrayView2D(it->second.image, false);
    it->second.array_desc_id_bgra = texture_cache_->RegisterArrayView2D(it->second.image, true);
    it->second.desc_dirty = true;
    InvalidateBoundTargets();
    return &it->second;
  }

  RtSurface surf{};
  dkImageInitialize(&surf.image, &layout, mem_blk, mem_off);
  surf.alloc = alloc;
  surf.dedicated_mem = ded_mem;
  surf.hw_compressed = is_comp;
  surf.edram_base = edram_base;
  surf.width = width;
  surf.height = min_height;
  surf.dk_format = dk_fmt;
  surf.xenos_format = static_cast<uint8_t>(canon_fmt);
  surf.is_depth = false;
  surf.desc_dirty = true;
  surf.copy_src_desc_id = texture_cache_->RegisterCopySource2D(surf.image, false);
  surf.array_desc_id = texture_cache_->RegisterArrayView2D(surf.image, false);
  surf.array_desc_id_bgra = texture_cache_->RegisterArrayView2D(surf.image, true);
  auto [ins, _] = color_rts_.emplace(key, surf);
  return &ins->second;
}

Deko3dRtCache::RtSurface* Deko3dRtCache::GetOrCreateDepthRt(
    uint32_t edram_base, uint32_t width, uint32_t min_height,
    xenos::DepthRenderTargetFormat fmt) {
  RtKey key{edram_base, width, static_cast<uint8_t>(fmt), 1};
  auto it = depth_rts_.find(key);
  if (it != depth_rts_.end() && it->second.height >= min_height) {
    return &it->second;
  }

  const DkImageFormat dk_fmt = MapDepthRtFormat(fmt);
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, device_);
  lm.type = DkImageType_2D;
  lm.flags = DkImageFlags_UsageRender;
  lm.format = dk_fmt;
  lm.dimensions[0] = width;
  lm.dimensions[1] = min_height;
  lm.mipLevels = 1;

  const bool want_comp = (width >= 64u && min_height >= 64u);
  DkImageLayout layout{};
  ImageSlabAlloc alloc{};
  DkMemBlock ded_mem{};
  bool is_comp = false;
  if (!AllocRtImageMemory(lm, want_comp, layout, alloc, ded_mem, is_comp)) {
    return (it != depth_rts_.end()) ? &it->second : nullptr;
  }
  DkMemBlock mem_blk = ded_mem ? ded_mem : alloc.mem_block;
  const uint32_t mem_off = ded_mem ? 0u : alloc.offset;

  if (it != depth_rts_.end()) {
    FreeRtMemoryDeferred(it->second);
    dkImageInitialize(&it->second.image, &layout, mem_blk, mem_off);
    it->second.alloc = alloc;
    it->second.dedicated_mem = ded_mem;
    it->second.hw_compressed = is_comp;
    it->second.height = min_height;
    it->second.copy_src_desc_id = texture_cache_->RegisterCopySource2D(it->second.image, true);
    it->second.desc_dirty = true;
    InvalidateBoundTargets();
    return &it->second;
  }

  RtSurface surf{};
  dkImageInitialize(&surf.image, &layout, mem_blk, mem_off);
  surf.alloc = alloc;
  surf.dedicated_mem = ded_mem;
  surf.hw_compressed = is_comp;
  surf.edram_base = edram_base;
  surf.width = width;
  surf.height = min_height;
  surf.dk_format = dk_fmt;
  surf.xenos_format = static_cast<uint8_t>(fmt);
  surf.is_depth = true;
  surf.desc_dirty = true;
  surf.copy_src_desc_id = texture_cache_->RegisterCopySource2D(surf.image, true);
  auto [ins, _] = depth_rts_.emplace(key, surf);
  return &ins->second;
}

bool Deko3dRtCache::GrowResolvedSurface(DkCmdBuf cmdbuf, RtSurface& surf,
                                        uint32_t new_height, bool preserve_existing) {
  if (new_height <= surf.height) return true;
  new_height = std::min(new_height, 2048u);

  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, device_);
  lm.type = DkImageType_2DArray;
  lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
  lm.format = surf.dk_format;
  lm.dimensions[0] = surf.width;
  lm.dimensions[1] = new_height;
  lm.dimensions[2] = 1;
  lm.mipLevels = 1;

  const bool allow_comp_fmt = (surf.dk_format != DkImageFormat_RGB10A2_Unorm);
  const bool want_comp =
      allow_comp_fmt &&
      (uint64_t(surf.width) * new_height * std::max(1u, FormatBytesPerPixel(surf.dk_format))) >=
      (128ULL * 1024ULL);
  DkImageLayout layout{};
  ImageSlabAlloc alloc{};
  DkMemBlock ded_mem{};
  bool is_comp = false;
  if (!AllocRtImageMemory(lm, want_comp, layout, alloc, ded_mem, is_comp)) {
    return false;
  }
  DkMemBlock mem_blk = ded_mem ? ded_mem : alloc.mem_block;
  const uint32_t mem_off = ded_mem ? 0u : alloc.offset;

  DkImage new_img{};
  dkImageInitialize(&new_img, &layout, mem_blk, mem_off);
  if (preserve_existing && cmdbuf && surf.height > 0 && surf.width > 0) {
    FlushTiledCache(cmdbuf, true);
    DkImageView src_v{}, dst_v{};
    dkImageViewDefaults(&src_v, &surf.image);
    src_v.type = DkImageType_2D;
    src_v.layerOffset = 0;
    src_v.layerCount = 1;
    dkImageViewDefaults(&dst_v, &new_img);
    dst_v.type = DkImageType_2D;
    dst_v.layerOffset = 0;
    dst_v.layerCount = 1;
    DkImageRect copy_r{0, 0, 0, surf.width, surf.height, 1};
    dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image);
    dkCmdBufCopyImage(cmdbuf, &src_v, &copy_r, &dst_v, &copy_r, 0);
    dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image);
  }
  FreeRtMemoryDeferred(surf);
  surf.image = new_img;
  surf.alloc = alloc;
  surf.dedicated_mem = ded_mem;
  surf.hw_compressed = is_comp;
  surf.height = new_height;
  surf.copy_src_desc_id = texture_cache_->RegisterCopySource2D(surf.image, false);
  surf.array_desc_id = texture_cache_->RegisterArrayView2D(surf.image, false);
  surf.array_desc_id_bgra = texture_cache_->RegisterArrayView2D(surf.image, true);
  surf.desc_dirty = true;
  InvalidateBoundTargets();
  return true;
}

Deko3dRtCache::RtSurface* Deko3dRtCache::FindParentResolvedTarget(
    DkCmdBuf cmdbuf, uint32_t dest_base, uint32_t band_w, uint32_t band_h,
    uint32_t dest_pitch_w, DkImageFormat dk_format, uint32_t guest_bpp,
    uint32_t untile_band, uint32_t min_full_height,
    uint32_t* out_parent_base, uint32_t* out_dst_y) {
  const uint32_t bpp = guest_bpp ? guest_bpp : FormatBytesPerPixel(dk_format);
  if (bpp == 0) return nullptr;
  const uint32_t pitch_aligned = AlignUpU32(std::max(band_w, dest_pitch_w), 32u);
  const uint32_t macro_row_bytes = pitch_aligned * bpp * 32u;
  if (macro_row_bytes == 0) return nullptr;

  RtSurface* best = nullptr;
  uint32_t best_base = 0;
  uint32_t best_y = 0;
  for (auto& [k, surf] : resolved_targets_) {
    if (k.format != dk_format || k.guest_base > dest_base) continue;
    // Predicated tiling bands always share the exact active width of their
    // parent target (prevents a 960px/256px target from falsely stitching into
    // a stale 1280px/640px surface from an earlier pass or menu!). When
    // untile_band == 0, only wide sub-frame horizontal strips (<512 px tall)
    // can stitch into a parent target.
    if (surf.width != band_w) continue;
    if (untile_band == 0 && (band_w < 640u || band_h >= 512u)) continue;
    const uint32_t off = dest_base - k.guest_base;
    if (off == 0) {
      if (untile_band > 0 && untile_band + band_h <= 2048u) {
        best = &surf;
        best_base = k.guest_base;
        best_y = untile_band;
        break;
      }
      continue;
    }
    if ((off % macro_row_bytes) != 0) continue;
    const uint32_t row_off = (off / macro_row_bytes) * 32u;
    if (row_off == 0) continue;
    const uint32_t max_stitch_h = std::max<uint32_t>(min_full_height, 1080u);
    if (row_off + band_h > max_stitch_h) continue;
    // Case A: band lies strictly inside the parent's already-allocated height.
    const bool fits_existing = (row_off + band_h <= surf.height);
    // Case B: parent was created with Tile 0's band height (e.g. 256) and must
    // grow to hold Tile 1/2 — ONLY when predicated tiling is proven active
    // (untile_band > 0 matching row_off) or it's a contiguous wide sub-frame
    // strip (never square cubemap faces or adjacent full-screen swapbuffers!).
    const bool can_grow_tiling_band =
        (untile_band > 0 && row_off == untile_band) ||
        (untile_band == 0 && band_w >= 640u && band_h < 512u &&
         surf.height < std::max<uint32_t>(min_full_height, 720u) &&
         row_off == surf.height);
    if (fits_existing || can_grow_tiling_band) {
      // Prefer the closest preceding parent surface (or exact untile_band match).
      if (!best || (untile_band > 0 && row_off == untile_band) || k.guest_base > best_base) {
        best = &surf;
        best_base = k.guest_base;
        best_y = row_off;
      }
    }
  }
  if (best) {
    uint32_t need_h = std::max(best_y + band_h, min_full_height);
    if (min_full_height > 0 && need_h > min_full_height &&
        need_h <= AlignUpU32(min_full_height, 16u)) {
      need_h = min_full_height;
    }
    if (best->height < need_h) {
      if (!GrowResolvedSurface(cmdbuf, *best, need_h, /*preserve_existing=*/true)) {
        return nullptr;
      }
    }
    if (out_parent_base) *out_parent_base = best_base;
    if (out_dst_y) *out_dst_y = best_y;
  }
  return best;
}

Deko3dRtCache::RtSurface* Deko3dRtCache::GetOrCreateResolvedTarget(
    DkCmdBuf cmdbuf, uint32_t guest_base, uint32_t width, uint32_t min_height,
    DkImageFormat dk_format, bool preserve_on_grow) {
  ResolvedKey key{guest_base & ~0xFFFu, width, dk_format};
  auto it = resolved_targets_.find(key);
  if (it != resolved_targets_.end()) {
    if (it->second.height < min_height) {
      GrowResolvedSurface(cmdbuf, it->second, min_height, preserve_on_grow);
    }
    return &it->second;
  }

  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, device_);
  lm.type = DkImageType_2DArray;
  lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
  lm.format = dk_format;
  lm.dimensions[0] = width;
  lm.dimensions[1] = min_height;
  lm.dimensions[2] = 1;
  lm.mipLevels = 1;

  const bool allow_comp_fmt = (dk_format != DkImageFormat_RGB10A2_Unorm);
  const bool want_comp =
      allow_comp_fmt &&
      (uint64_t(width) * min_height * std::max(1u, FormatBytesPerPixel(dk_format))) >=
      (128ULL * 1024ULL);
  DkImageLayout layout{};
  ImageSlabAlloc alloc{};
  DkMemBlock ded_mem{};
  bool is_comp = false;
  if (!AllocRtImageMemory(lm, want_comp, layout, alloc, ded_mem, is_comp)) {
    return nullptr;
  }
  DkMemBlock mem_blk = ded_mem ? ded_mem : alloc.mem_block;
  const uint32_t mem_off = ded_mem ? 0u : alloc.offset;

  RtSurface surf{};
  dkImageInitialize(&surf.image, &layout, mem_blk, mem_off);
  surf.alloc = alloc;
  surf.dedicated_mem = ded_mem;
  surf.hw_compressed = is_comp;
  surf.width = width;
  surf.height = min_height;
  surf.dk_format = dk_format;
  surf.desc_dirty = true;
  surf.copy_src_desc_id = texture_cache_->RegisterCopySource2D(surf.image, false);
  surf.array_desc_id = texture_cache_->RegisterArrayView2D(surf.image, false);
  surf.array_desc_id_bgra = texture_cache_->RegisterArrayView2D(surf.image, true);
  auto [ins, _] = resolved_targets_.emplace(key, surf);
  return &ins->second;
}

void Deko3dRtCache::FlushTiledCache(DkCmdBuf cmdbuf, bool disable) {
  if (!tiled_cache_active_ || !cmdbuf) return;
  dkCmdBufTiledCacheOp(cmdbuf, DkTiledCacheOp_Flush);
  ++tiled_cache_flushes_;
  if (disable) {
    dkCmdBufTiledCacheOp(cmdbuf, DkTiledCacheOp_Disable);
    tiled_cache_active_ = false;
  }
}

uint32_t Deko3dRtCache::BindRenderTargets(DkCmdBuf cmdbuf,
                                          const RegisterFile& regs,
                                          uint32_t normalized_color_mask,
                                          uint32_t* out_width,
                                          uint32_t* out_height,
                                          bool* out_cleared_any,
                                          uint32_t min_rt_height,
                                          bool need_depth,
                                          uint64_t render_state_epoch,
                                          bool* out_shared_depth_alias,
                                          bool allow_shared_depth_alias,
                                          const DkScissor* elide_rt0_cover_rect) {
  if (out_cleared_any) *out_cleared_any = false;
  if (out_shared_depth_alias) *out_shared_depth_alias = false;
  // O(1) fast path: when render state registers, mask, min height, and depth
  // usage are unchanged and no pending deferred clear exists, skip all
  // unordered_map lookups and dimension queries!
  if (rt_binding_valid_ && render_state_epoch != 0 && pending_clear_count_ == 0 &&
      last_bind_epoch_ == render_state_epoch &&
      last_bind_color_mask_ == normalized_color_mask &&
      last_bind_min_rt_h_ == min_rt_height &&
      last_bind_need_depth_ == need_depth &&
      last_bind_allow_sda_ == allow_shared_depth_alias) {
    if (tiled_cache_enabled_ && !tiled_cache_active_ &&
        bound_w_ >= 640u && bound_h_ >= 360u) {
      dkCmdBufTiledCacheOp(cmdbuf, DkTiledCacheOp_Enable);
      tiled_cache_active_ = true;
      ++tiled_cache_enables_;
    }
    if (out_width) *out_width = bound_w_;
    if (out_height) *out_height = bound_h_;
    if (out_shared_depth_alias) *out_shared_depth_alias = last_bind_shared_depth_alias_;
    ++rt_binds_skipped_;
    return bound_color_slots_;
  }

  uint32_t width = 1280, height = 720;
  DetermineSurfaceDimensions(regs, &width, &height);
  if (min_rt_height > height) {
    height = std::min(min_rt_height, 2048u);
  }

  const auto rb_modecontrol = regs.Get<reg::RB_MODECONTROL>();
  const auto surface_info = regs.Get<reg::RB_SURFACE_INFO>();
  const bool color_enabled =
      rb_modecontrol.edram_mode == xenos::EdramMode::kColorDepth;
  const bool depth_enabled =
      need_depth &&
      (rb_modecontrol.edram_mode == xenos::EdramMode::kColorDepth ||
       rb_modecontrol.edram_mode == xenos::EdramMode::kDepthOnly);

  static constexpr Register kColorInfoRegs[4] = {
      XE_GPU_REG_RB_COLOR_INFO,
      XE_GPU_REG_RB_COLOR1_INFO,
      XE_GPU_REG_RB_COLOR2_INFO,
      XE_GPU_REG_RB_COLOR3_INFO,
  };

  std::array<RtSurface*, 4> desired_colors{};
  uint32_t max_color_slots = 0;
  bool any_pending_clear = false;
  if (color_enabled) {
    for (uint32_t i = 0; i < 4; ++i) {
      const uint32_t mask = (normalized_color_mask >> (i * 4u)) & 0xFu;
      if (i > 0 && mask == 0) continue;
      if (i == 0 && normalized_color_mask == 0) continue;
      const auto info = regs.Get<reg::RB_COLOR_INFO>(kColorInfoRegs[i]);
      RtSurface* rt = GetOrCreateColorRt(info.color_base, width, height, info.color_format);
      if (!rt) continue;
      desired_colors[i] = rt;
      max_color_slots = i + 1u;
      if (rt->pending_clear) any_pending_clear = true;
    }
  }

  RtSurface* desired_depth = nullptr;
  bool shared_depth_alias = false;
  if (depth_enabled) {
    const auto depth_info = regs.Get<reg::RB_DEPTH_INFO>();
    uint32_t dw = width;
    uint32_t dh = height;
    if (max_color_slots == 0 && allow_shared_depth_alias &&
        IsFh1SharedDepthAlias(surface_info, depth_info)) {
      shared_depth_alias = true;
      dw = std::min(width * 2u, 2560u);
      dh = std::min(height * 2u, 2048u);
      width = dw;
      height = dh;
      ++shared_depth_alias_hits_;
    }
    desired_depth = GetOrCreateDepthRt(depth_info.depth_base, dw, dh,
                                       depth_info.depth_format);
    if (desired_depth && desired_depth->pending_clear) any_pending_clear = true;
  }
  if (out_width) *out_width = width;
  if (out_height) *out_height = height;
  if (out_shared_depth_alias) *out_shared_depth_alias = shared_depth_alias;

  last_color_rts_ = desired_colors;
  last_depth_rt_ = desired_depth;

  const bool same_targets =
      rt_binding_valid_ &&
      max_color_slots == bound_color_slots_ &&
      desired_colors == bound_color_rts_ &&
      desired_depth == bound_depth_rt_;

  if (!same_targets) {
    // Pass 28: Flush & disable Maxwell Tiled Caching before switching RTs so
    // all binned tiles cleanly commit to L2/DRAM before new RT state takes effect!
    FlushTiledCache(cmdbuf, true);
    DkImageView color_views[4]{};
    const DkImageView* color_ptrs[4]{};
    for (uint32_t i = 0; i < max_color_slots; ++i) {
      if (desired_colors[i]) {
        dkImageViewDefaults(&color_views[i], &desired_colors[i]->image);
        color_views[i].type = DkImageType_2D;
        color_views[i].layerOffset = 0;
        color_views[i].layerCount = 1;
        color_ptrs[i] = &color_views[i];
      }
    }
    DkImageView depth_view{};
    const DkImageView* depth_ptr = nullptr;
    if (desired_depth) {
      dkImageViewDefaults(&depth_view, &desired_depth->image);
      depth_ptr = &depth_view;
    }

    dkCmdBufBindRenderTargets(cmdbuf, color_ptrs, max_color_slots, depth_ptr);
    bound_color_rts_ = desired_colors;
    bound_depth_rt_ = desired_depth;
    bound_color_slots_ = max_color_slots;
    rt_binding_valid_ = true;
    ++rt_binds_emitted_;
    if (trace_enabled_ && trace_lines_emitted_ < trace_max_lines_) {
      const auto c0 = regs.Get<reg::RB_COLOR_INFO>(kColorInfoRegs[0]);
      const auto di = regs.Get<reg::RB_DEPTH_INFO>();
      char tbuf[288];
      std::snprintf(tbuf, sizeof(tbuf),
                    "[deko3d-trace] rt.bind slots=%u c0=(b=%u raw=%u->%u %ux%u) d=(en=%d b=%u fmt=%u %ux%u) "
                    "msaa=%u sda=%d mask=0x%x clr=%d",
                    max_color_slots,
                    desired_colors[0] ? desired_colors[0]->edram_base : 0u,
                    static_cast<unsigned>(c0.color_format),
                    desired_colors[0] ? static_cast<unsigned>(desired_colors[0]->xenos_format) : 0u,
                    desired_colors[0] ? desired_colors[0]->width : 0u,
                    desired_colors[0] ? desired_colors[0]->height : 0u,
                    desired_depth ? 1 : 0,
                    desired_depth ? desired_depth->edram_base : 0u,
                    desired_depth ? static_cast<unsigned>(di.depth_format) : 0u,
                    desired_depth ? desired_depth->width : 0u,
                    desired_depth ? desired_depth->height : 0u,
                    static_cast<unsigned>(surface_info.msaa_samples),
                    shared_depth_alias ? 1 : 0,
                    normalized_color_mask, any_pending_clear ? 1 : 0);
      fh1_switch_boot_log_line(tbuf);
      ++trace_lines_emitted_;
    }
  } else {
    ++rt_binds_skipped_;
  }

  // Execute ZCULL-safe deferred clears immediately on the bound render targets!
  // Pass 28: When a provably full-covering opaque post-process pass overwrites
  // 100% of RT0's pending_clear_scissor, elide ClearColorFloat and emit
  // dkCmdBufDiscardColor(0) instead (zero DRAM clear writes!).
  bool elided_rt0_clear = false;
  if (any_pending_clear) {
    bool emitted_any_clear = false;
    for (uint32_t i = 0; i < max_color_slots; ++i) {
      RtSurface* rt = desired_colors[i];
      if (rt && rt->pending_clear) {
        bool elide_this = false;
        // Pass 30: Only elide ClearColorFloat -> dkCmdBufDiscardColor(0) when
        // Maxwell Tiled Caching is actually enabled on an uncompressed RT!
        // Emitting Maxwell method 0x3DE (TILED_CACHE_DISCARD_COLOR) when
        // TiledCache is disabled (`tc=0`) or on HwCompression RTs risks stale
        // compressed CTag tiles on physical Tegra X1 hardware.
        if (i == 0 && elide_rt0_cover_rect != nullptr &&
            tiled_cache_enabled_ && !rt->hw_compressed &&
            width >= 640u && height >= 360u) {
          const DkScissor& cs = rt->pending_clear_scissor;
          const DkScissor& cov = *elide_rt0_cover_rect;
          elide_this =
              (cov.x <= cs.x && cov.y <= cs.y &&
               cov.x + cov.width >= cs.x + cs.width &&
               cov.y + cov.height >= cs.y + cs.height);
        }
        if (elide_this) {
          elided_rt0_clear = true;
          ++deferred_clears_elided_;
        } else {
          FlushTiledCache(cmdbuf, true);
          dkCmdBufSetScissors(cmdbuf, 0, &rt->pending_clear_scissor, 1);
          dkCmdBufClearColorFloat(cmdbuf, i, DkColorMask_RGBA,
                                  rt->pending_clear_rgba[0], rt->pending_clear_rgba[1],
                                  rt->pending_clear_rgba[2], rt->pending_clear_rgba[3]);
          ++deferred_clears_executed_;
          emitted_any_clear = true;
        }
        rt->pending_clear = false;
        if (pending_clear_count_ > 0) --pending_clear_count_;
      }
    }
    if (desired_depth && desired_depth->pending_clear) {
      FlushTiledCache(cmdbuf, true);
      dkCmdBufSetScissors(cmdbuf, 0, &desired_depth->pending_clear_scissor, 1);
      dkCmdBufClearDepthStencil(cmdbuf, true, desired_depth->pending_clear_depth,
                                0xFF, desired_depth->pending_clear_stencil);
      desired_depth->pending_clear = false;
      if (pending_clear_count_ > 0) --pending_clear_count_;
      ++deferred_clears_executed_;
      emitted_any_clear = true;
    }
    if (emitted_any_clear) {
      rt_dirty_since_barrier_ = true;
      if (out_cleared_any) *out_cleared_any = true;
    }
  }

  // Pass 28: Enable Tegra X1 Maxwell Hardware Tiled Caching (128x64 tiles fit
  // 128 KiB inside Maxwell's 512 KiB L2!) on >=640x360 multi-draw 3D & UI passes.
  if (tiled_cache_enabled_ && !tiled_cache_active_ &&
      width >= 640u && height >= 360u) {
    dkCmdBufTiledCacheOp(cmdbuf, DkTiledCacheOp_Enable);
    tiled_cache_active_ = true;
    ++tiled_cache_enables_;
  }
  if (elided_rt0_clear && tiled_cache_active_) {
    dkCmdBufDiscardColor(cmdbuf, 0);
  }

  last_bind_epoch_ = render_state_epoch;
  last_bind_color_mask_ = normalized_color_mask;
  last_bind_min_rt_h_ = min_rt_height;
  last_bind_need_depth_ = need_depth;
  last_bind_allow_sda_ = allow_shared_depth_alias;
  last_bind_shared_depth_alias_ = shared_depth_alias;
  bound_w_ = width;
  bound_h_ = height;
  return max_color_slots;
}

bool Deko3dRtCache::ExecuteDepthOnlyRectClears(DkCmdBuf cmdbuf,
                                               const RegisterFile& regs,
                                               const std::vector<DepthClearRect>& rects,
                                               float host_depth,
                                               uint8_t stencil_mask,
                                               uint8_t stencil_ref) {
  if (!cmdbuf || rects.empty()) return false;

  const auto surface_info = regs.Get<reg::RB_SURFACE_INFO>();
  const auto depth_info = regs.Get<reg::RB_DEPTH_INFO>();
  uint32_t base_w = 1280, base_h = 720;
  DetermineSurfaceDimensions(regs, &base_w, &base_h);

  const uint32_t pitch_tiles_4x =
      ((static_cast<uint32_t>(surface_info.surface_pitch) << 1) + 79u) / 80u;
  const bool is_tile720_4x_d24s8 =
      surface_info.msaa_samples == xenos::MsaaSamples::k4X &&
      depth_info.depth_base == 720u &&
      depth_info.depth_format == xenos::DepthRenderTargetFormat::kD24S8;
  const bool is_sda_0_4x = IsFh1SharedDepthAlias(surface_info, depth_info);
  const uint32_t scale = (is_tile720_4x_d24s8 || is_sda_0_4x) ? 2u : 1u;

  uint32_t target_w = std::min(base_w * scale, 2560u);
  uint32_t max_y = std::min(base_h * scale, 2048u);
  for (const auto& r : rects) {
    max_y = std::max(max_y, std::min((r.y + r.h) * scale, 2048u));
  }
  if (is_tile720_4x_d24s8 && pitch_tiles_4x == 13u) {
    target_w = 1040u;  // Shadow-map atlas (pitch 13 tiles = 1040 px 1x)
    max_y = std::max(max_y, 1024u);
  } else if (is_sda_0_4x) {
    target_w = 1280u;
    max_y = std::max(max_y, 720u);
  }

  RtSurface* drt = GetOrCreateDepthRt(depth_info.depth_base, target_w, max_y,
                                      depth_info.depth_format);
  if (!drt) return false;

  // Bind depth-only RT so dkCmdBufClearDepthStencil clears the authoritative
  // depth surface directly (0.004 ms HW clear, zero 4x->1x EDRAM round-trip!).
  FlushTiledCache(cmdbuf, true);
  DkImageView dview{};
  dkImageViewDefaults(&dview, &drt->image);
  dkCmdBufBindRenderTargets(cmdbuf, nullptr, 0, &dview);

  // Flush any prior pending deferred clear first if this clear only writes a
  // sub-rectangle or preserves stencil bits, so exterior pixels/stencil stay exact.
  if (drt->pending_clear) {
    bool full_override = (stencil_mask == 0xFFu);
    if (full_override) {
      bool covers_all = false;
      for (const auto& r : rects) {
        if (r.x == 0 && r.y == 0 && r.w * scale >= drt->width && r.h * scale >= drt->height) {
          covers_all = true;
          break;
        }
      }
      full_override = covers_all;
    }
    if (!full_override) {
      dkCmdBufSetScissors(cmdbuf, 0, &drt->pending_clear_scissor, 1);
      dkCmdBufClearDepthStencil(cmdbuf, true, drt->pending_clear_depth,
                                0xFF, drt->pending_clear_stencil);
      ++deferred_clears_executed_;
    }
    drt->pending_clear = false;
    if (pending_clear_count_ > 0) --pending_clear_count_;
  }

  for (const auto& r : rects) {
    const uint32_t sx = std::min(r.x * scale, drt->width);
    const uint32_t sy = std::min(r.y * scale, drt->height);
    const uint32_t sw = std::min(r.w * scale, drt->width - sx);
    const uint32_t sh = std::min(r.h * scale, drt->height - sy);
    if (sw == 0 || sh == 0) continue;
    DkScissor sc{sx, sy, sw, sh};
    dkCmdBufSetScissors(cmdbuf, 0, &sc, 1);
    dkCmdBufClearDepthStencil(cmdbuf, true, host_depth, stencil_mask, stencil_ref);
  }

  // Pass 24 (rendering.toml:1092 "night and race depth clear reused as color"):
  // In night/race frames FH1 clears a 640x1024 4x D24S8 area at EDRAM tile 720
  // (pitch 16 tiles) to depth=1.0 & stencil=0xFF (EDRAM bits 0xFFFFFFFF), then
  // immediately binds tile 720 as an 8_8_8_8 1280x720 color target for the
  // screen-space shadow mask / bloom input! Carry the exact EDRAM word over to
  // the 1280x720 8_8_8_8 color surface at tile 720 so it starts as RGBA(1,1,1,1)
  // instead of stale/zero channels (fixing dusk/night cyan road & neon green hills!).
  if (is_tile720_4x_d24s8 && pitch_tiles_4x == 16u && stencil_mask == 0xFFu) {
    const uint32_t d24 = static_cast<uint32_t>(
        std::clamp(std::lround(static_cast<double>(host_depth) * 16777215.0), 0L, 16777215L));
    const uint32_t edram_word = (d24 << 8) | static_cast<uint32_t>(stencil_ref);
    float rgba[4]{};
    DecodeColorClear(xenos::ColorRenderTargetFormat::k_8_8_8_8, edram_word, 0u, rgba);
    RtSurface* crt = GetOrCreateColorRt(720u, 1280u, 720u,
                                        xenos::ColorRenderTargetFormat::k_8_8_8_8);
    if (crt) {
      DkImageView cview{};
      dkImageViewDefaults(&cview, &crt->image);
      cview.type = DkImageType_2D;
      cview.layerOffset = 0;
      cview.layerCount = 1;
      const DkImageView* cptr = &cview;
      dkCmdBufBindRenderTargets(cmdbuf, &cptr, 1, nullptr);
      if (crt->pending_clear) {
        crt->pending_clear = false;
        if (pending_clear_count_ > 0) --pending_clear_count_;
      }
      for (const auto& r : rects) {
        const uint32_t sx = std::min(r.x * scale, crt->width);
        const uint32_t sy = std::min(r.y * scale, crt->height);
        const uint32_t sw = std::min(r.w * scale, crt->width - sx);
        const uint32_t sh = std::min(r.h * scale, crt->height - sy);
        if (sw == 0 || sh == 0) continue;
        DkScissor sc{sx, sy, sw, sh};
        dkCmdBufSetScissors(cmdbuf, 0, &sc, 1);
        dkCmdBufClearColorFloat(cmdbuf, 0, DkColorMask_RGBA,
                                rgba[0], rgba[1], rgba[2], rgba[3]);
      }
      ++tile720_color_alias_clears_;
    }
  }

  InvalidateBoundTargets();
  last_depth_rt_ = drt;
  rt_dirty_since_barrier_ = true;
  ++depth_rect_clears_executed_;
  if (trace_enabled_ && trace_lines_emitted_ < trace_max_lines_) {
    char tbuf[256];
    std::snprintf(tbuf, sizeof(tbuf),
                  "[deko3d-trace] depth_rect_clear b=%u fmt=%u msaa=%u p4x=%u sc=%u "
                  "dst=%ux%u rects=%zu r0=(%u,%u %ux%u) z=%.3f st=0x%02x/0x%02x c720=%llu",
                  depth_info.depth_base, static_cast<unsigned>(depth_info.depth_format),
                  static_cast<unsigned>(surface_info.msaa_samples), pitch_tiles_4x, scale,
                  drt->width, drt->height, rects.size(),
                  rects[0].x * scale, rects[0].y * scale, rects[0].w * scale, rects[0].h * scale,
                  host_depth, static_cast<unsigned>(stencil_ref),
                  static_cast<unsigned>(stencil_mask),
                  static_cast<unsigned long long>(tile720_color_alias_clears_));
    fh1_switch_boot_log_line(tbuf);
    ++trace_lines_emitted_;
  }
  return true;
}

bool Deko3dRtCache::PerformCopyResolve(DkCmdBuf cmdbuf, const RegisterFile& regs,
                                       const rex::memory::Memory* memory,
                                       uint32_t frame_slot,
                                       uint32_t fh1_scene_width,
                                       uint32_t fh1_scene_height,
                                       uint32_t* out_shadow_mask_base,
                                       uint32_t* out_shadow_mask_len,
                                       bool* out_mutated_pipeline,
                                       bool allow_small_readback_without_memory,
                                       bool untile_tiling,
                                       int32_t tiling_pass,
                                       bool direct_ubo,
                                       bool untile_select_all,
                                       uint64_t frame_number,
                                       bool skip_dead_bloom,
                                       bool* out_bloom_skipped,
                                       bool* out_did_auto_exposure_rb,
                                       bool* out_empty_resolve,
                                       bool skip_dead_velocity,
                                       bool* out_velocity_skipped) {
  if (out_shadow_mask_base) *out_shadow_mask_base = 0;
  if (out_shadow_mask_len) *out_shadow_mask_len = 0;
  if (out_mutated_pipeline) *out_mutated_pipeline = false;
  if (out_bloom_skipped) *out_bloom_skipped = false;
  if (out_did_auto_exposure_rb) *out_did_auto_exposure_rb = false;
  if (out_empty_resolve) *out_empty_resolve = false;
  if (out_velocity_skipped) *out_velocity_skipped = false;
  if (!cmdbuf || !texture_cache_ || !shader_pack_) return false;

  const auto copy_ctrl = regs.Get<reg::RB_COPY_CONTROL>();
  auto copy_dest_info = regs.Get<reg::RB_COPY_DEST_INFO>();
  const auto dest_pitch = regs.Get<reg::RB_COPY_DEST_PITCH>();
  const auto surface_info = regs.Get<reg::RB_SURFACE_INFO>();
  const auto window_offset = regs.Get<reg::PA_SC_WINDOW_OFFSET>();
  const uint32_t untile_band =
      untile_tiling ? static_cast<uint32_t>(std::max<int32_t>(0, -int32_t(window_offset.window_y_offset)))
                    : 0u;
  const uint32_t full_untile_h = fh1_scene_height ? fh1_scene_height : 720u;

  uint32_t dest_base = regs[XE_GPU_REG_RB_COPY_DEST_BASE] & ~0xFFFu;
  uint32_t width = 1280, height = 720;
  int32_t src_off_x = 0, src_off_y = 0;
  bool is_depth = (copy_ctrl.copy_src_select >= xenos::kMaxColorRenderTargets);
  bool clear_color = (!is_depth && copy_ctrl.color_clear_enable != 0);
  bool clear_depth = (copy_ctrl.depth_clear_enable != 0);
  uint32_t clear_color_hi = regs[XE_GPU_REG_RB_COLOR_CLEAR];
  uint32_t clear_color_lo = regs[XE_GPU_REG_RB_COLOR_CLEAR_LO];
  uint32_t clear_depth_val = regs[XE_GPU_REG_RB_DEPTH_CLEAR];

  draw_util::ResolveInfo rinfo{};
  bool have_rinfo = false;
  bool have_exact_rect = false;
  if (memory) {
    // Copy mode is rasterized like any other draw (draw.cpp:975-981,
    // fh1_native_executor.cpp:3400-3404). In FH1 predicated tiling, each tile
    // submits resolve draws for all 3 bands; the 2 out-of-tile bands clip to an
    // empty rectangle and MUST return immediately with NO copy, NO clear, and NO
    // EDRAM RT growth! Falling through with a fallback 1280x720 rect bloats the
    // EDRAM RT to 1280x1232 and wipes Tiles 1 & 2 to pure black before resolve.
    int32_t rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0;
    if (!Fh1ResolveRectangle(regs, *memory, rx0, ry0, rx1, ry1) || rx1 <= rx0 || ry1 <= ry0) {
      ++empty_resolves_skipped_;
      if (out_empty_resolve) *out_empty_resolve = true;
      return true;
    }
    have_exact_rect = true;
    src_off_x = rx0;
    src_off_y = ry0;
    width = std::clamp<uint32_t>(static_cast<uint32_t>(rx1 - rx0), 1u, 2560u);
    height = std::clamp<uint32_t>(static_cast<uint32_t>(ry1 - ry0), 1u, 2048u);
    have_rinfo = draw_util::GetResolveInfo(regs, *memory, 1, 1, false, false, rinfo);
    if (have_rinfo && (rinfo.coordinate_info.width_div_8 == 0 || rinfo.height_div_8 == 0)) {
      ++empty_resolves_skipped_;
      if (out_empty_resolve) *out_empty_resolve = true;
      return true;
    }
  }
  if (have_rinfo) {
    if (!have_exact_rect && rinfo.coordinate_info.width_div_8 > 0 && rinfo.height_div_8 > 0) {
      width = std::clamp<uint32_t>(rinfo.coordinate_info.width_div_8 * 8u, 8u, 2560u);
      height = std::clamp<uint32_t>(rinfo.height_div_8 * 8u, 8u, 2048u);
      src_off_x = static_cast<int32_t>(rinfo.coordinate_info.edram_offset_x_div_8 * 8u);
      src_off_y = static_cast<int32_t>(rinfo.coordinate_info.edram_offset_y_div_8 * 8u);
    }
    copy_dest_info = rinfo.copy_dest_info;
    is_depth = rinfo.IsCopyingDepth();
    clear_color = rinfo.IsClearingColor();
    clear_depth = rinfo.IsClearingDepth();
    clear_color_hi = rinfo.rb_color_clear;
    clear_color_lo = rinfo.rb_color_clear_lo;
    clear_depth_val = rinfo.rb_depth_clear;
  } else if (!have_exact_rect) {
    DetermineSurfaceDimensions(regs, &width, &height);
    if (dest_pitch.copy_dest_pitch > 0 && dest_pitch.copy_dest_pitch <= 2560) {
      width = std::min(width, static_cast<uint32_t>(dest_pitch.copy_dest_pitch));
    }
    if (dest_pitch.copy_dest_height > 0 && dest_pitch.copy_dest_height <= 2048) {
      height = std::min(height, static_cast<uint32_t>(dest_pitch.copy_dest_height));
    }
  }

  static constexpr Register kColorInfoRegs[4] = {
      XE_GPU_REG_RB_COLOR_INFO,
      XE_GPU_REG_RB_COLOR1_INFO,
      XE_GPU_REG_RB_COLOR2_INFO,
      XE_GPU_REG_RB_COLOR3_INFO,
  };

  // Pass 23: Single-Pass Untiled Full-Screen Resolve!
  // When FH1 predicated untiling renders ALL 720 rows in Tile 0 (untile_select_all),
  // Tile 0's resolve expands to full screen height (1280x720) in ONE pass and
  // Tile 1 & Tile 2 band resolves (which have already been written to the parent
  // target and cleared on Tile 0) skip in O(1) — eliminating 4 redundant full-width
  // 3D resolve passes, 4 RT switches, and 8 pipeline barriers every single frame!
  const uint32_t guest_bpp_early =
      GuestResolveBytesPerPixel(copy_dest_info.copy_dest_format, is_depth);
  const DkImageFormat dst_fmt_early = MapResolveDestFormat(
      copy_dest_info.copy_dest_format, copy_dest_info.copy_dest_number, is_depth);
  if (untile_tiling && untile_select_all && tiling_pass > 0 && untile_band > 0 &&
      width >= 640u && src_off_x == 0 && src_off_y == 0 && dest_base != 0) {
    const uint32_t pitch_w_chk =
        (dest_pitch.copy_dest_pitch > 0 && dest_pitch.copy_dest_pitch <= 2560u)
            ? static_cast<uint32_t>(dest_pitch.copy_dest_pitch)
            : width;
    const uint32_t pitch_al = AlignUpU32(std::max(width, pitch_w_chk), 32u);
    const uint32_t macro_bytes = pitch_al * guest_bpp_early * 32u;
    if (macro_bytes > 0 && (untile_band % 32u) == 0) {
      const uint32_t expect_off = (untile_band / 32u) * macro_bytes;
      if (dest_base >= expect_off) {
        const uint32_t p_base = (dest_base - expect_off) & ~0xFFFu;
        auto pit = resolved_targets_.find(ResolvedKey{p_base, width, dst_fmt_early});
        if (pit == resolved_targets_.end() && pitch_w_chk != width) {
          pit = resolved_targets_.find(ResolvedKey{p_base, pitch_w_chk, dst_fmt_early});
        }
        // Pass 24/35: Skip Tile 1/2 band resolves ONLY when Tile 0 actually
        // expanded and resolved all rows covering `untile_band + height` on
        // THIS frame! Align `last_full_untile_height` up to 8 px (Xenos resolve
        // granularity: e.g. 540->544 for 384+160, 630->632 for 448+184) so
        // sub-720p Tile 2 bands skip cleanly instead of clobbering the bottom!
        if (pit != resolved_targets_.end() &&
            frame_number != 0 &&
            pit->second.last_full_untile_frame == frame_number &&
            AlignUpU32(pit->second.last_full_untile_height, 8u) >= untile_band + height) {
          ++untile_resolves_skipped_;
          return true;
        }
      }
    }
  }

  reg::RB_COLOR_INFO src_color_info{};
  if (!is_depth) {
    src_color_info = regs.Get<reg::RB_COLOR_INFO>(kColorInfoRegs[copy_ctrl.copy_src_select]);
  }

  // Detect FH1's screen shadow-mask resolve (EDRAM tile 720, pitch 16, k_8_8_8_8)
  // BEFORE clamping Xenos 8/16-px resolve-height padding (e.g. 544->540,
  // 632/640->630), and register the true active scene height so shadows-off
  // lit-mask & shadow-cascade skip fire cleanly at 540p, 630p, AND 720p!
  const uint32_t exp_scene_w = fh1_scene_width ? fh1_scene_width : 1280u;
  const uint32_t exp_scene_h_min = fh1_scene_height ? fh1_scene_height : 720u;
  const uint32_t exp_scene_h_max =
      fh1_scene_height ? AlignUpU32(fh1_scene_height, 16u) : 720u;
  const uint32_t pitch_tiles = (surface_info.surface_pitch + 79u) / 80u;
  if (!is_depth && dest_base != 0 &&
      surface_info.msaa_samples == xenos::MsaaSamples::k1X &&
      (pitch_tiles == 16u || surface_info.surface_pitch == exp_scene_w) &&
      src_color_info.color_base == 720u &&
      CanonicalColorStorageFormat(src_color_info.color_format) ==
          xenos::ColorRenderTargetFormat::k_8_8_8_8 &&
      src_off_x == 0 && src_off_y == 0 &&
      width == exp_scene_w &&
      height >= exp_scene_h_min && height <= exp_scene_h_max &&
      !clear_color) {
    const uint32_t mask_bytes = width * height * 4u;
    const uint32_t sm_fetch_h = fh1_scene_height ? fh1_scene_height : height;
    texture_cache_->NoteFh1ShadowMaskResolved(dest_base, width, sm_fetch_h);
    if (out_shadow_mask_base) *out_shadow_mask_base = dest_base;
    if (out_shadow_mask_len) *out_shadow_mask_len = mask_bytes;
    if (!shadow_mask_logged_) {
      shadow_mask_logged_ = true;
      char smbuf[128];
      std::snprintf(smbuf, sizeof(smbuf),
                    "[deko3d-trace] shadow_mask.detected base=0x%08X len=%u (%ux%u fetch=%ux%u)",
                    dest_base, mask_bytes, width, height, width, sm_fetch_h);
      fh1_switch_boot_log_line(smbuf);
    }
  }

  // Pass 35: Clamp Xenos 8/16-px resolve-rect height padding on sub-720p full-
  // scene resolves (960x544 -> 960x540, 1120x632/640 -> 1120x630) so:
  //   1) Normalized UV [0..1] sampling matches FETCH.size_2d with zero Y stretch,
  //   2) EDRAM src_rt (960x540 / 1120x630) matches dst_surf 1:1 -> O(1) ZC swap!
  // Native 1280x720 Bink movies and MapRender (width==1280 != fh1_scene_width)
  // are completely untouched.
  if (fh1_scene_width != 0 && fh1_scene_height != 0 &&
      untile_band == 0 && src_off_x == 0 && src_off_y == 0 &&
      width == fh1_scene_width &&
      height > fh1_scene_height &&
      height <= AlignUpU32(fh1_scene_height, 16u)) {
    height = fh1_scene_height;
  }

  // Always match EDRAM surfaces using surface_info.surface_pitch (same key as
  // BindRenderTargets) and CanonicalColorStorageFormat so sub-rect resolves and
  // format-aliased passes (k_2_10_10_10 <-> k_2_10_10_10_AS_10_10_10_10,
  // k_8_8_8_8 <-> k_8_8_8_8_GAMMA) hit the exact rendered EDRAM surface!
  const uint32_t edram_surf_w = std::clamp<uint32_t>(
      surface_info.surface_pitch ? static_cast<uint32_t>(surface_info.surface_pitch) : width,
      16u, 2560u);
  uint32_t edram_min_h = std::max(
      static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) + height,
      static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) + untile_band + height);

  RtSurface* src_rt = nullptr;
  if (is_depth) {
    const auto depth_info = regs.Get<reg::RB_DEPTH_INFO>();
    if (last_depth_rt_ &&
        last_depth_rt_->edram_base == depth_info.depth_base &&
        last_depth_rt_->xenos_format == static_cast<uint8_t>(depth_info.depth_format) &&
        last_depth_rt_->width == edram_surf_w) {
      src_rt = last_depth_rt_;
    } else {
      src_rt = GetOrCreateDepthRt(depth_info.depth_base, edram_surf_w, edram_min_h,
                                  depth_info.depth_format);
    }
  } else {
    const uint32_t src_sel = copy_ctrl.copy_src_select;
    const uint8_t canon_fmt =
        static_cast<uint8_t>(CanonicalColorStorageFormat(src_color_info.color_format));
    RtSurface* cand = last_color_rts_[src_sel];
    if (cand &&
        cand->edram_base == src_color_info.color_base &&
        cand->xenos_format == canon_fmt &&
        cand->width == edram_surf_w) {
      src_rt = cand;
    } else {
      src_rt = GetOrCreateColorRt(src_color_info.color_base, edram_surf_w, edram_min_h,
                                  src_color_info.color_format);
    }
  }

  // Pass 29: Dead Bloom Pyramid Elision (when disable_bloom=true and armed
  // immediately after the 32x32 k_32_FLOAT CPU auto-exposure readback!).
  // All 13 FH1 bloom passes write <=320x192 k_2_10_10_10_FLOAT -> k_2_10_10_10
  // with eb=-2 while disable_bloom zeros bloom_scale to 0.0. On the first hit
  // for each bloom target we clear dst_surf to (0,0,0,0) once and register it
  // in texture_cache_; every subsequent frame emits ZERO GPU commands, ZERO RT
  // binds, and ZERO barriers (saving ~1.5-2.0 ms GPU + CPU recording!).
  const int32_t eb = static_cast<int32_t>(copy_dest_info.copy_dest_exp_bias);
  const bool do_copy_early = (dest_base != 0) && (!have_rinfo || rinfo.copy_dest_extent_length > 0);
  if (skip_dead_bloom && !is_depth && do_copy_early &&
      eb == -2 && width <= 320u && height <= 192u &&
      src_color_info.color_base == 0u &&
      CanonicalColorStorageFormat(src_color_info.color_format) ==
          xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT &&
      copy_dest_info.copy_dest_format == xenos::ColorFormat::k_2_10_10_10) {
    const uint32_t b_dst_x = static_cast<uint32_t>(std::max<int32_t>(0, src_off_x));
    const uint32_t b_dst_y = static_cast<uint32_t>(std::max<int32_t>(0, src_off_y));
    const uint32_t b_full_w = b_dst_x + width;
    const uint32_t b_full_h = b_dst_y + height;
    RtSurface* b_dst =
        GetOrCreateResolvedTarget(cmdbuf, dest_base, b_full_w, b_full_h, dst_fmt_early, false);
    if (b_dst) {
      if (!b_dst->bloom_zeroed) {
        FlushTiledCache(cmdbuf, true);
        DkImageView zv{};
        dkImageViewDefaults(&zv, &b_dst->image);
        zv.type = DkImageType_2D;
        zv.layerOffset = 0;
        zv.layerCount = 1;
        const DkImageView* zptr = &zv;
        dkCmdBufBindRenderTargets(cmdbuf, &zptr, 1, nullptr);
        DkScissor zsc{0, 0, b_dst->width, b_dst->height};
        dkCmdBufSetScissors(cmdbuf, 0, &zsc, 1);
        dkCmdBufClearColorFloat(cmdbuf, 0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 0.0f);
        const uint32_t zinv =
            DkInvalidateFlags_Image |
            (b_dst->desc_dirty ? DkInvalidateFlags_Descriptors : 0u);
        b_dst->desc_dirty = false;
        dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, zinv);
        rt_dirty_since_barrier_ = false;
        b_dst->bloom_zeroed = true;
        ++bloom_targets_zeroed_;
        InvalidateBoundTargets();
        if (out_mutated_pipeline) *out_mutated_pipeline = true;
      }
      uint32_t cur_id = UINT32_MAX, cur_w = 0, cur_h = 0;
      const bool already_reg =
          texture_cache_->FindResolvedSurface(dest_base, &cur_id, &cur_w, &cur_h) &&
          cur_id == b_dst->array_desc_id &&
          cur_w == b_dst->width && cur_h == b_dst->height;
      if (!already_reg) {
        texture_cache_->RegisterResolvedSurface(
            dest_base, b_dst->image, b_dst->width, b_dst->height,
            b_dst->dk_format, b_dst->array_desc_id, /*swapped_rb=*/false, /*exp_bias=*/0);
      }
    }
    if (clear_color && src_rt && !src_rt->is_depth) {
      DecodeColorClear(static_cast<xenos::ColorRenderTargetFormat>(src_rt->xenos_format),
                       clear_color_hi, clear_color_lo, src_rt->pending_clear_rgba);
      const uint32_t cx = std::min(static_cast<uint32_t>(std::max<int32_t>(0, src_off_x)),
                                   src_rt->width);
      const uint32_t cy = std::min(
          static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) + untile_band,
          src_rt->height);
      const DkScissor add_sc{
          cx, cy, std::min(width, src_rt->width - cx),
          std::min(height, src_rt->height - cy)};
      if (!src_rt->pending_clear) {
        src_rt->pending_clear_scissor = add_sc;
        src_rt->pending_clear = true;
        ++pending_clear_count_;
      } else {
        auto& cur = src_rt->pending_clear_scissor;
        const uint32_t x0 = std::min(cur.x, add_sc.x);
        const uint32_t y0 = std::min(cur.y, add_sc.y);
        const uint32_t x1 = std::max(cur.x + cur.width, add_sc.x + add_sc.width);
        const uint32_t y1 = std::max(cur.y + cur.height, add_sc.y + add_sc.height);
        cur = DkScissor{x0, y0, x1 - x0, y1 - y0};
      }
      last_bind_epoch_ = 0;
    }
    draws_since_resolve_ = 0;
    ++bloom_resolves_skipped_;
    if (out_bloom_skipped) *out_bloom_skipped = true;
    return true;
  }

  // Pass 31/35: Dead Motion-Blur Velocity Resolve Elision (when disable_motion_blur=true
  // and IssueDraw skipped FH1's half-res velocity producer 0xE68FE55ECD482EC5 or
  // dilator 0xECE830AC0333767F resolving to 0x1CA95000 k_8_8_8_8 eb=0 — 640x360
  // at 720p, 576x320 at 630p, 480x288 at 540p).
  if (skip_dead_velocity && !is_depth && do_copy_early &&
      eb == 0 && width <= 640u && height <= 360u &&
      src_color_info.color_base == 0u &&
      CanonicalColorStorageFormat(src_color_info.color_format) ==
          xenos::ColorRenderTargetFormat::k_8_8_8_8 &&
      copy_dest_info.copy_dest_format == xenos::ColorFormat::k_8_8_8_8) {
    const uint32_t v_dst_x = static_cast<uint32_t>(std::max<int32_t>(0, src_off_x));
    const uint32_t v_dst_y = static_cast<uint32_t>(std::max<int32_t>(0, src_off_y));
    const uint32_t v_full_w = v_dst_x + width;
    const uint32_t v_full_h = v_dst_y + height;
    RtSurface* v_dst =
        GetOrCreateResolvedTarget(cmdbuf, dest_base, v_full_w, v_full_h, dst_fmt_early, false);
    if (v_dst) {
      if (!v_dst->vel_zeroed) {
        FlushTiledCache(cmdbuf, true);
        DkImageView zv{};
        dkImageViewDefaults(&zv, &v_dst->image);
        zv.type = DkImageType_2D;
        zv.layerOffset = 0;
        zv.layerCount = 1;
        const DkImageView* zptr = &zv;
        dkCmdBufBindRenderTargets(cmdbuf, &zptr, 1, nullptr);
        DkScissor zsc{0, 0, v_dst->width, v_dst->height};
        dkCmdBufSetScissors(cmdbuf, 0, &zsc, 1);
        dkCmdBufClearColorFloat(cmdbuf, 0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 0.0f);
        const uint32_t zinv =
            DkInvalidateFlags_Image |
            (v_dst->desc_dirty ? DkInvalidateFlags_Descriptors : 0u);
        v_dst->desc_dirty = false;
        dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, zinv);
        rt_dirty_since_barrier_ = false;
        v_dst->vel_zeroed = true;
        InvalidateBoundTargets();
        if (out_mutated_pipeline) *out_mutated_pipeline = true;
      }
      uint32_t cur_id = UINT32_MAX, cur_w = 0, cur_h = 0;
      const bool already_reg =
          texture_cache_->FindResolvedSurface(dest_base, &cur_id, &cur_w, &cur_h) &&
          cur_id == v_dst->array_desc_id &&
          cur_w == v_dst->width && cur_h == v_dst->height;
      if (!already_reg) {
        texture_cache_->RegisterResolvedSurface(
            dest_base, v_dst->image, v_dst->width, v_dst->height,
            v_dst->dk_format, v_dst->array_desc_id, /*swapped_rb=*/false, /*exp_bias=*/0);
      }
    }
    if (clear_color && src_rt && !src_rt->is_depth) {
      DecodeColorClear(static_cast<xenos::ColorRenderTargetFormat>(src_rt->xenos_format),
                       clear_color_hi, clear_color_lo, src_rt->pending_clear_rgba);
      const uint32_t cx = std::min(static_cast<uint32_t>(std::max<int32_t>(0, src_off_x)),
                                   src_rt->width);
      const uint32_t cy = std::min(
          static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) + untile_band,
          src_rt->height);
      const DkScissor add_sc{
          cx, cy, std::min(width, src_rt->width - cx),
          std::min(height, src_rt->height - cy)};
      if (!src_rt->pending_clear) {
        src_rt->pending_clear_scissor = add_sc;
        src_rt->pending_clear = true;
        ++pending_clear_count_;
      } else {
        auto& cur = src_rt->pending_clear_scissor;
        const uint32_t x0 = std::min(cur.x, add_sc.x);
        const uint32_t y0 = std::min(cur.y, add_sc.y);
        const uint32_t x1 = std::max(cur.x + cur.width, add_sc.x + add_sc.width);
        const uint32_t y1 = std::max(cur.y + cur.height, add_sc.y + add_sc.height);
        cur = DkScissor{x0, y0, x1 - x0, y1 - y0};
      }
      last_bind_epoch_ = 0;
    }
    draws_since_resolve_ = 0;
    ++velocity_resolves_skipped_;
    if (out_velocity_skipped) *out_velocity_skipped = true;
    return true;
  }

  // Expand Tile 0 resolve to full untiled screen height (e.g. 1280x256 -> 1280x720)
  // so all rows resolve & schedule their full deferred clear in a single pass!
  bool tile0_expanded_full = false;
  if (untile_tiling && untile_select_all && tiling_pass == 0 && untile_band == 0 &&
      width >= 640u && height < full_untile_h && src_off_x == 0 && src_off_y == 0 &&
      src_rt && src_rt->height >= full_untile_h) {
    height = std::min(full_untile_h, src_rt->height);
    edram_min_h = std::max(edram_min_h, height);
    tile0_expanded_full = true;
  }

  // If `src_rt` has a deferred clear whose rectangle overlaps the region being
  // resolved (e.g. a 0-draw/culled pass or clear-only resolve), flush the clear
  // first so we NEVER copy or zero-copy-swap stale pixels from an earlier frame!
  // Disjoint band clears (predicated tiling Tile 0 -> Tile 1 -> Tile 2) are
  // preserved untouched so they still merge into one ZCULL-safe clear.
  if (src_rt && src_rt->pending_clear) {
    const int32_t rx0 = std::max<int32_t>(0, src_off_x);
    const int32_t ry0 = std::max<int32_t>(0, src_off_y + static_cast<int32_t>(untile_band));
    const int32_t rx1 = rx0 + static_cast<int32_t>(width);
    const int32_t ry1 = ry0 + static_cast<int32_t>(height);
    const int32_t cx0 = static_cast<int32_t>(src_rt->pending_clear_scissor.x);
    const int32_t cy0 = static_cast<int32_t>(src_rt->pending_clear_scissor.y);
    const int32_t cx1 = cx0 + static_cast<int32_t>(src_rt->pending_clear_scissor.width);
    const int32_t cy1 = cy0 + static_cast<int32_t>(src_rt->pending_clear_scissor.height);
    const bool overlaps = (rx0 < cx1 && rx1 > cx0 && ry0 < cy1 && ry1 > cy0);
    if (overlaps) {
      FlushTiledCache(cmdbuf, true);
      DkImageView clr_view{};
      dkImageViewDefaults(&clr_view, &src_rt->image);
      if (src_rt->is_depth) {
        dkCmdBufBindRenderTargets(cmdbuf, nullptr, 0, &clr_view);
        dkCmdBufSetScissors(cmdbuf, 0, &src_rt->pending_clear_scissor, 1);
        dkCmdBufClearDepthStencil(cmdbuf, true, src_rt->pending_clear_depth,
                                  0xFF, src_rt->pending_clear_stencil);
      } else {
        clr_view.type = DkImageType_2D;
        clr_view.layerOffset = 0;
        clr_view.layerCount = 1;
        const DkImageView* ptr = &clr_view;
        dkCmdBufBindRenderTargets(cmdbuf, &ptr, 1, nullptr);
        dkCmdBufSetScissors(cmdbuf, 0, &src_rt->pending_clear_scissor, 1);
        dkCmdBufClearColorFloat(cmdbuf, 0, DkColorMask_RGBA,
                                src_rt->pending_clear_rgba[0],
                                src_rt->pending_clear_rgba[1],
                                src_rt->pending_clear_rgba[2],
                                src_rt->pending_clear_rgba[3]);
      }
      // DkBarrier_Primitives emits 3D WaitForIdle (0x044) + TEX cache invalidate
      // (0x4A2) with zero Host1x GPFIFO stall (unlike DkBarrier_Fragments which
      // omits both WFI and TEX invalidate in libdeko3d 0.5.0!).
      dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, DkInvalidateFlags_Image);
      rt_dirty_since_barrier_ = false;
      src_rt->pending_clear = false;
      if (pending_clear_count_ > 0) --pending_clear_count_;
      ++deferred_clears_executed_;
      InvalidateBoundTargets();
      if (out_mutated_pipeline) *out_mutated_pipeline = true;
    }
  }

  RtSurface* dst_surf = nullptr;
  DkImageFormat dst_fmt = MapResolveDestFormat(
      copy_dest_info.copy_dest_format, copy_dest_info.copy_dest_number, is_depth);
  const uint32_t guest_bpp = GuestResolveBytesPerPixel(copy_dest_info.copy_dest_format, is_depth);
  uint32_t dst_x = 0;
  uint32_t dst_y = 0;
  uint32_t dest_pitch_w = width;
  uint32_t parent_base = dest_base;
  bool stitched_into_parent = false;
  const bool do_copy = (dest_base != 0) && (!have_rinfo || rinfo.copy_dest_extent_length > 0);
  if (src_rt && do_copy) {
    const uint32_t pitch_w = (dest_pitch.copy_dest_pitch > 0 && dest_pitch.copy_dest_pitch <= 2560u)
                                 ? static_cast<uint32_t>(dest_pitch.copy_dest_pitch)
                                 : width;
    dest_pitch_w = pitch_w;
    // Check if this resolve writes a horizontal band (Tile 1/2) into an already
    // allocated parent resolved texture (Xbox 360 predicated tiling!). Note:
    // guest RAM band byte offsets ALWAYS use `pitch_w` (copy_dest_pitch, e.g.
    // 1280 even at 960x540/1120x630!), whereas the host DkImage dimensions use
    // the exact active resolved size (`dst_x + width`, `dst_y + height`) so
    // normalized shader UVs [0..1] and FETCH.size_2d match 1:1 with zero black
    // margins or UV squishing!
    const uint32_t min_tile_h = (untile_tiling && width >= 640u) ? full_untile_h : 0u;
    dst_surf = FindParentResolvedTarget(cmdbuf, dest_base, width, height, pitch_w, dst_fmt,
                                        guest_bpp, untile_band, min_tile_h, &parent_base, &dst_y);
    if (dst_surf) {
      stitched_into_parent = true;
      dst_x = static_cast<uint32_t>(std::max<int32_t>(0, src_off_x));
      dst_y += static_cast<uint32_t>(std::max<int32_t>(0, src_off_y));
    } else {
      dst_x = static_cast<uint32_t>(std::max<int32_t>(0, src_off_x));
      dst_y = static_cast<uint32_t>(std::max<int32_t>(0, src_off_y));
      uint32_t full_w = dst_x + width;
      uint32_t full_h = dst_y + height;
      // Preserve FH1's 4-quadrant 1024x1024 depth shadow-cascade atlas
      // (0x1D6C5000: four 512x512 quadrants at (0,0),(512,0),(0,512),(512,512)
      // sharing copy_dest_pitch=1024) as ONE unified 1024x1024 R32F surface!
      if (is_depth && pitch_w == 1024u && width == 512u && height == 512u) {
        full_w = 1024u;
        full_h = 1024u;
      }
      if (untile_tiling && tiling_pass == 0 && width >= 640u && height < full_untile_h) {
        full_h = std::max(full_h, full_untile_h);
      }
      const bool partial_write = (dst_x > 0 || dst_y > 0 || width < full_w || height < full_h);
      dst_surf = GetOrCreateResolvedTarget(cmdbuf, dest_base, full_w, full_h, dst_fmt,
                                           partial_write);
      parent_base = dest_base;
    }
  }

  const bool copy_swap_rb = (!is_depth && copy_dest_info.copy_dest_swap != 0);
  // Strictly match fh1_native_executor.cpp:3612-3616: ONLY read back <=4 KiB
  // k_32_FLOAT resolves (FH1's 32x32 CPU auto-exposure luminance surface at
  // lr 830A4880). Reading back other formats with mismatched host Bpp (e.g.
  // 8-Bpp RGBA16F over 4-Bpp guest buffers) corrupts adjacent guest RAM and
  // stalls 12+ resolves per frame!
  const bool cpu_auto_exposure_readback =
      (!is_depth && !stitched_into_parent && do_copy &&
       copy_dest_info.copy_dest_format == xenos::ColorFormat::k_32_FLOAT &&
       width * height * 4u <= 4096u);
  // Pass 27: Strictly require eb == 0 for O(1) zero-copy resolve swap!
  // Xbox 360 copy_dest_exp_bias scales RGB ONLY (leaving alpha untouched),
  // whereas folding eb != 0 into kUboFetch exp_adjust scales RGBA together and
  // can leak across frames into tonemap/auto-exposure passes (white flash).
  // Routing eb != 0 through the 3D-engine resolve copy shader applies exact
  // RGB-only ldexp(1, eb) scaling while keeping all eb == 0 resolves O(1) ZC!
  const bool exp_bias_zero_copy_ok = (eb == 0);
  const bool can_zero_copy_swap =
      (!is_depth && !stitched_into_parent && do_copy && src_rt && dst_surf &&
       !cpu_auto_exposure_readback &&
       clear_color && untile_band == 0 && dst_x == 0 && dst_y == 0 &&
       src_off_x == 0 && src_off_y == 0 &&
       width == src_rt->width && height == src_rt->height &&
       width == dst_surf->width && height == dst_surf->height &&
       dst_fmt == src_rt->dk_format && src_rt->hw_compressed == dst_surf->hw_compressed &&
       exp_bias_zero_copy_ok);

  if (trace_enabled_ && trace_lines_emitted_ < trace_max_lines_) {
    float dbg_rgba[4]{};
    if (clear_color && src_rt && !src_rt->is_depth) {
      DecodeColorClear(static_cast<xenos::ColorRenderTargetFormat>(src_rt->xenos_format),
                       clear_color_hi, clear_color_lo, dbg_rgba);
    }
    const auto di_dbg = regs.Get<reg::RB_DEPTH_INFO>();
    const uint32_t d24_dbg = (clear_depth_val >> 8) & 0xFFFFFFu;
    const float dbg_d =
        (di_dbg.depth_format == xenos::DepthRenderTargetFormat::kD24FS8)
            ? (xenos::Float20e4To32(d24_dbg) * 0.5f)
            : xenos::UNorm24To32(d24_dbg);
    char tbuf[400];
    std::snprintf(tbuf, sizeof(tbuf),
                  "[deko3d-trace] resolve d=%d src=(b=%u f=%u raw=%u %ux%u) dst=0x%08X(p=0x%08X f=%u num=%u eb=%d %ux%u) "
                  "rect=(%d,%d %ux%u)->(%u,%u) ub=%u tp=%d msaa=%u drw=%u swp=%d zc=%d st=%d clr=%d/%d "
                  "rgba=(%.2f,%.2f,%.2f,%.2f) cd=%.3f/0x%02x rb=%d",
                  is_depth ? 1 : 0,
                  src_rt ? src_rt->edram_base : 0u,
                  src_rt ? static_cast<unsigned>(src_rt->xenos_format) : 0u,
                  is_depth ? 0u : static_cast<unsigned>(src_color_info.color_format),
                  src_rt ? src_rt->width : 0u, src_rt ? src_rt->height : 0u,
                  dest_base, parent_base,
                  static_cast<unsigned>(copy_dest_info.copy_dest_format),
                  static_cast<unsigned>(copy_dest_info.copy_dest_number),
                  static_cast<int>(copy_dest_info.copy_dest_exp_bias),
                  dst_surf ? dst_surf->width : 0u, dst_surf ? dst_surf->height : 0u,
                  src_off_x, src_off_y, width, height, dst_x, dst_y,
                  untile_band, tiling_pass,
                  static_cast<unsigned>(surface_info.msaa_samples),
                  draws_since_resolve_,
                  copy_swap_rb ? 1 : 0,
                  can_zero_copy_swap ? 1 : 0, stitched_into_parent ? 1 : 0,
                  clear_color ? 1 : 0, clear_depth ? 1 : 0,
                  dbg_rgba[0], dbg_rgba[1], dbg_rgba[2], dbg_rgba[3],
                  dbg_d, static_cast<unsigned>(clear_depth_val & 0xFFu),
                  cpu_auto_exposure_readback ? 1 : 0);
    fh1_switch_boot_log_line(tbuf);
    ++trace_lines_emitted_;
  }
  draws_since_resolve_ = 0;

  if (can_zero_copy_swap) {
    FlushTiledCache(cmdbuf, true);
    // O(1) Zero-Copy Resolve Image Swap: swaps underlying DkImage handles AND
    // their immutable persistent descriptors between src_rt (which is being
    // cleared) and dst_surf — ZERO pixels copied and ZERO CPU-side descriptor
    // mutation while prior frames or earlier passes are in flight!
    // When copy_dest_swap is set (Xbox 360 BGRA resolve), register the immutable
    // BGRA-swizzled TIC descriptor so subsequent BGRA shader/swap fetches cancel
    // R<->B back to true RGB with zero extra GPU copy!
    std::swap(src_rt->image, dst_surf->image);
    std::swap(src_rt->alloc, dst_surf->alloc);
    std::swap(src_rt->dedicated_mem, dst_surf->dedicated_mem);
    std::swap(src_rt->hw_compressed, dst_surf->hw_compressed);
    std::swap(src_rt->copy_src_desc_id, dst_surf->copy_src_desc_id);
    std::swap(src_rt->array_desc_id, dst_surf->array_desc_id);
    std::swap(src_rt->array_desc_id_bgra, dst_surf->array_desc_id_bgra);
    std::swap(src_rt->desc_dirty, dst_surf->desc_dirty);
    src_rt->bloom_zeroed = false;
    dst_surf->bloom_zeroed = false;
    src_rt->vel_zeroed = false;
    dst_surf->vel_zeroed = false;
    // 3D WFI (0x044) + TEX cache invalidate (0x4A2) with zero Host1x GPFIFO
    // stall and no tiled-cache flush (libdeko3d 0.5.0's DkBarrier_Fragments
    // omits both WFI and TEX invalidate, causing stale right-half tiles!).
    const uint32_t zc_inv =
        DkInvalidateFlags_Image |
        ((dst_surf->desc_dirty || src_rt->desc_dirty) ? DkInvalidateFlags_Descriptors : 0u);
    const bool need_zc_bar = rt_dirty_since_barrier_ || dst_surf->desc_dirty || src_rt->desc_dirty;
    dst_surf->desc_dirty = false;
    src_rt->desc_dirty = false;
    if (need_zc_bar) {
      dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, zc_inv);
      rt_dirty_since_barrier_ = false;
    } else {
      ++resolve_barriers_elided_;
    }
    const uint32_t reg_desc =
        (copy_swap_rb && dst_surf->array_desc_id_bgra != UINT32_MAX)
            ? dst_surf->array_desc_id_bgra
            : dst_surf->array_desc_id;
    texture_cache_->RegisterResolvedSurface(
        parent_base, dst_surf->image, dst_surf->width, dst_surf->height,
        dst_surf->dk_format, reg_desc, copy_swap_rb, static_cast<int8_t>(eb));
    InvalidateBoundTargets();
    ++zero_copy_resolves_;
    if (eb != 0) ++zero_copy_exp_bias_resolves_;
  } else {
    FlushTiledCache(cmdbuf, true);
    // 3D-Engine GPU Resolve Copy: handles cross-format conversion, hardware
    // compression, depth-to-R32F resolve, sub-rect & multi-band tiling stitching, and exp_bias.
    const DkShader* copy_vs = shader_pack_->swap_vs();
    const DkShader* copy_ps =
        is_depth ? shader_pack_->resolve_copy_depth_ps() : shader_pack_->resolve_copy_color_ps();
    if (src_rt && dst_surf && copy_vs && copy_ps &&
        src_rt->copy_src_desc_id != UINT32_MAX) {
      DkImageView dst_view{};
      dkImageViewDefaults(&dst_view, &dst_surf->image);
      dst_view.type = DkImageType_2D;
      dst_view.layerOffset = 0;
      dst_view.layerCount = 1;
      const DkImageView* dst_ptr = &dst_view;

      const bool need_pre_bar = rt_dirty_since_barrier_ || src_rt->desc_dirty;
      const uint32_t pre_inv =
          DkInvalidateFlags_Image |
          (src_rt->desc_dirty ? DkInvalidateFlags_Descriptors : 0u);
      src_rt->desc_dirty = false;
      if (need_pre_bar) {
        dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, pre_inv);
        rt_dirty_since_barrier_ = false;
      } else {
        ++resolve_barriers_elided_;
      }
      dkCmdBufBindRenderTargets(cmdbuf, &dst_ptr, 1, nullptr);

      DkViewport vp{static_cast<float>(dst_x), static_cast<float>(dst_y),
                    static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
      DkScissor sc{dst_x, dst_y, width, height};
      dkCmdBufSetViewports(cmdbuf, 0, &vp, 1);
      dkCmdBufSetScissors(cmdbuf, 0, &sc, 1);

      // Pass 33: Static fixed 3D resolve-copy pipeline state + consecutive copy dedupe.
      struct FixedCopyStates {
        DkRasterizerState rs{};
        DkColorState cs{};
        DkColorWriteState cws{};
        DkBlendState bs{};
        DkDepthStencilState dss{};
        FixedCopyStates() {
          dkRasterizerStateDefaults(&rs);
          rs.cullMode = DkFace_None;
          dkColorStateDefaults(&cs);
          dkColorWriteStateDefaults(&cws);
          dkBlendStateDefaults(&bs);
          dkDepthStencilStateDefaults(&dss);
          dss.depthTestEnable = false;
          dss.depthWriteEnable = false;
        }
      };
      static const FixedCopyStates kCopyStates;

      if (!copy_pipe_bound_) {
        dkCmdBufBindRasterizerState(cmdbuf, &kCopyStates.rs);
        dkCmdBufBindColorState(cmdbuf, &kCopyStates.cs);
        dkCmdBufBindColorWriteState(cmdbuf, &kCopyStates.cws);
        dkCmdBufBindBlendStates(cmdbuf, 0, &kCopyStates.bs, 1);
        dkCmdBufBindDepthStencilState(cmdbuf, &kCopyStates.dss);
      } else {
        ++copy_state_binds_skipped_;
      }

      if (!copy_pipe_bound_ || copy_bound_ps_ != copy_ps) {
        const DkShader* shs[2] = {copy_vs, copy_ps};
        dkCmdBufBindShaders(cmdbuf,
                            DkStageFlag_Vertex | DkStageFlag_Geometry | DkStageFlag_Fragment,
                            shs, 2);
      }

      // In fragment shader: coord = ivec2(gl_FragCoord.xy) + src_offset_and_bounds.xy.
      // Because gl_FragCoord spans [dst_x..dst_x+w, dst_y..dst_y+h), subtracting
      // (dst_x, dst_y) and adding (src_off_x, src_off_y + untile_band) maps
      // directly to the exact source rows in src_rt!
      ResolveCopyParams rcp{};
      rcp.src_offset_and_bounds[0] = src_off_x - static_cast<int32_t>(dst_x);
      rcp.src_offset_and_bounds[1] = src_off_y + static_cast<int32_t>(untile_band) -
                                     static_cast<int32_t>(dst_y);
      rcp.src_offset_and_bounds[2] = static_cast<int32_t>(std::max(1u, src_rt->width) - 1u);
      rcp.src_offset_and_bounds[3] = static_cast<int32_t>(std::max(1u, src_rt->height) - 1u);
      if (is_depth) {
        // Because GetHostViewportInfo uses full_float24_in_0_to_1 = true,
        // kD24FS8 values are stored in [0..1) representing [0..2); multiply by
        // 2.0 on resolve so shaders reading resolved depth see true Xbox 360
        // depth values (matching vulkan/render_target_cache.cpp).
        const bool is_float24 =
            (static_cast<xenos::DepthRenderTargetFormat>(src_rt->xenos_format) ==
             xenos::DepthRenderTargetFormat::kD24FS8);
        rcp.scale[0] = is_float24 ? 2.0f : 1.0f;
        rcp.scale[1] = 1.0f;
        rcp.scale[2] = 1.0f;
        rcp.scale[3] = 1.0f;
      } else {
        const float exp_scale = std::ldexp(1.0f, copy_dest_info.copy_dest_exp_bias);
        rcp.scale[0] = exp_scale;
        rcp.scale[1] = exp_scale;
        rcp.scale[2] = exp_scale;
        rcp.scale[3] = copy_swap_rb ? -1.0f : 1.0f;
      }
      const uint32_t rcp_sz = AlignUpU32(sizeof(rcp), DK_UNIFORM_BUF_ALIGNMENT);
      if (last_rcp_gpu_ != 0 && last_rcp_sz_ == rcp_sz &&
          std::memcmp(&rcp, last_rcp_raw_, sizeof(rcp)) == 0) {
        dkCmdBufBindUniformBuffer(cmdbuf, DkStage_Fragment, 0, last_rcp_gpu_, rcp_sz);
        ++rcp_ubo_reused_;
      } else {
        UploadAlloc ubo = slab_pool_->AllocUpload(rcp_sz, DK_UNIFORM_BUF_ALIGNMENT);
        if (ubo.valid()) {
          // Pass 32: Always push the 32 B ResolveCopyParams inline via Maxwell 0x8e4
          // (already deduplicated by last_rcp_gpu_, only 1-3x/frame) so resolve
          // color_scale / exp_bias can NEVER read stale SMM IMC Constant Cache lines!
          (void)direct_ubo;
          dkCmdBufPushConstants(cmdbuf, ubo.gpu_addr, rcp_sz, 0, sizeof(rcp), &rcp);
          dkCmdBufBindUniformBuffer(cmdbuf, DkStage_Fragment, 0, ubo.gpu_addr, rcp_sz);
          last_rcp_gpu_ = ubo.gpu_addr;
          last_rcp_sz_ = rcp_sz;
          std::memcpy(last_rcp_raw_, &rcp, sizeof(rcp));
        }
      }

      const DkResHandle src_h = texture_cache_->MakeNearestHandle(src_rt->copy_src_desc_id);
      dkCmdBufBindTextures(cmdbuf, DkStage_Fragment, 0, &src_h, 1);
      dkCmdBufDraw(cmdbuf, DkPrimitive_Triangles, 3, 1, 0, 0);
      const uint32_t post_inv =
          DkInvalidateFlags_Image |
          (dst_surf->desc_dirty ? DkInvalidateFlags_Descriptors : 0u);
      dst_surf->desc_dirty = false;
      dkCmdBufBarrier(cmdbuf, DkBarrier_Primitives, post_inv);
      rt_dirty_since_barrier_ = false;

      if (stitched_into_parent) {
        ++band_resolves_stitched_;
      }
      texture_cache_->RegisterResolvedSurface(
          parent_base, dst_surf->image, dst_surf->width, dst_surf->height,
          dst_surf->dk_format, dst_surf->array_desc_id, /*swapped_rb=*/false,
          /*exp_bias=*/0);
      dst_surf->bloom_zeroed = false;
      dst_surf->vel_zeroed = false;
      InvalidateBoundTargets();
      // Preserve consecutive 3D resolve-copy pipeline state until the next draw,
      // clear, swap, or zero-copy resolve invalidates it.
      copy_pipe_bound_ = true;
      copy_bound_ps_ = copy_ps;
      if (out_mutated_pipeline) *out_mutated_pipeline = true;
    }
  }

  // Record whether Tile 0 completed a full-screen untiled resolve on this frame
  // so Tile 1/2 skip ONLY when this exact target was fully written this frame.
  if (dst_surf && tiling_pass == 0 && untile_band == 0) {
    if (tile0_expanded_full && frame_number != 0) {
      dst_surf->last_full_untile_frame = frame_number;
      dst_surf->last_full_untile_height = height;
    } else {
      dst_surf->last_full_untile_frame = 0;
      dst_surf->last_full_untile_height = 0;
    }
  }

  // Non-stalling GPU->CPU staging readback strictly for <=4 KiB k_32_FLOAT
  // resolved targets (FH1's 32x32 CPU auto-exposure luminance surface) drained
  // into exact Xbox 360 2D-tiled guest RAM on fence completion!
  if (cpu_auto_exposure_readback && dst_surf && readback_cpu_ &&
      (memory != nullptr || allow_small_readback_without_memory)) {
    if (out_did_auto_exposure_rb) *out_did_auto_exposure_rb = true;
    const uint32_t bpp = FormatBytesPerPixel(dst_surf->dk_format);
    const uint32_t bytes = width * height * bpp;
    const uint32_t slot = frame_slot % kMaxReadbackFrames;
    const uint32_t aligned = AlignUpU32(readback_cursor_[slot], 0x100u);
    if (bpp == 4u && bytes > 0 && bytes <= 4096u && aligned + bytes <= kReadbackSliceBytes) {
      const uint32_t staging_off = slot * kReadbackSliceBytes + aligned;
      DkImageView rb_view{};
      dkImageViewDefaults(&rb_view, &dst_surf->image);
      rb_view.type = DkImageType_2D;
      rb_view.layerOffset = 0;
      rb_view.layerCount = 1;
      DkImageRect rect{dst_x, dst_y, 0, width, height, 1};
      DkCopyBuf copy_dst{readback_gpu_ + staging_off, 0, 0};
      // Cross-engine 3D -> Copy engine transition (only 1x/frame for 32x32 exposure!).
      // Pass 27: Restore post-copy DkBarrier_Full + L2Cache invalidate so the 3D
      // engine never overwrites dst_surf (0x1FCA6000) before the Copy engine
      // finishes draining the 32x32 auto-exposure luminance readback!
      dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image);
      dkCmdBufCopyImageToBuffer(cmdbuf, &rb_view, &rect, &copy_dst, 0);
      dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_L2Cache);
      readback_cursor_[slot] = aligned + bytes;
      pending_readbacks_[slot].push_back(PendingReadback{
          dest_base, width, height, dest_pitch_w, bpp, staging_off,
          static_cast<xenos::Endian>(copy_dest_info.copy_dest_endian)});
      ++small_readbacks_queued_;
    }
  }

  // Record ZCULL-safe deferred clears on src_rt / drt (unioning clear rects
  // across predicated tiling bands so Tile 0..2 merge into one full-screen clear
  // without clobbering untiled Tile 1/2 pixels before they resolve!).
  auto merge_clear_scissor = [](DkScissor& cur, const DkScissor& add, bool had_pending) {
    if (!had_pending) {
      cur = add;
      return;
    }
    const uint32_t x0 = std::min(cur.x, add.x);
    const uint32_t y0 = std::min(cur.y, add.y);
    const uint32_t x1 = std::max(cur.x + cur.width, add.x + add.width);
    const uint32_t y1 = std::max(cur.y + cur.height, add.y + add.height);
    cur = DkScissor{x0, y0, x1 - x0, y1 - y0};
  };
  if (clear_color && src_rt && !src_rt->is_depth) {
    DecodeColorClear(static_cast<xenos::ColorRenderTargetFormat>(src_rt->xenos_format),
                     clear_color_hi, clear_color_lo, src_rt->pending_clear_rgba);
    const uint32_t cx = std::min(static_cast<uint32_t>(std::max<int32_t>(0, src_off_x)),
                                 src_rt->width);
    const uint32_t cy = std::min(
        static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) + untile_band,
        src_rt->height);
    const DkScissor band_sc{
        cx, cy, std::min(width, src_rt->width - cx),
        std::min(height, src_rt->height - cy)};
    const bool had_pending = src_rt->pending_clear;
    merge_clear_scissor(src_rt->pending_clear_scissor, band_sc, had_pending);
    src_rt->pending_clear = true;
    if (!had_pending) ++pending_clear_count_;
    last_bind_epoch_ = 0;
  }
  if (clear_depth) {
    const auto depth_info = regs.Get<reg::RB_DEPTH_INFO>();
    const bool sda_clear = IsFh1SharedDepthAlias(surface_info, depth_info);
    const uint32_t clr_surf_w = sda_clear ? std::min(edram_surf_w * 2u, 2560u) : edram_surf_w;
    const uint32_t clr_min_h = sda_clear ? std::min(edram_min_h * 2u, 2048u) : edram_min_h;
    if (sda_clear) ++shared_depth_alias_hits_;
    RtSurface* drt =
        (last_depth_rt_ &&
         last_depth_rt_->edram_base == depth_info.depth_base &&
         last_depth_rt_->xenos_format == static_cast<uint8_t>(depth_info.depth_format) &&
         last_depth_rt_->width == clr_surf_w)
            ? last_depth_rt_
            : GetOrCreateDepthRt(depth_info.depth_base, clr_surf_w, clr_min_h,
                                 depth_info.depth_format);
    if (drt) {
      const uint32_t d24 = (clear_depth_val >> 8) & 0xFFFFFFu;
      // Match GetHostViewportInfo(full_float24_in_0_to_1 = true): float24
      // [0..2) is stored scaled by 0.5 in [0..1) depth buffer!
      const float depth_val =
          (static_cast<xenos::DepthRenderTargetFormat>(drt->xenos_format) ==
           xenos::DepthRenderTargetFormat::kD24FS8)
              ? (xenos::Float20e4To32(d24) * 0.5f)
              : xenos::UNorm24To32(d24);
      drt->pending_clear_depth = std::clamp(depth_val, 0.0f, 1.0f);
      drt->pending_clear_stencil = static_cast<uint8_t>(clear_depth_val & 0xFFu);
      const uint32_t scale = sda_clear ? 2u : 1u;
      const uint32_t cx = std::min(static_cast<uint32_t>(std::max<int32_t>(0, src_off_x)) * scale,
                                   drt->width);
      const uint32_t cy = std::min(
          static_cast<uint32_t>(std::max<int32_t>(0, src_off_y)) * scale + untile_band,
          drt->height);
      const DkScissor band_sc{
          cx, cy, std::min(width * scale, drt->width - cx),
          std::min(height * scale, drt->height - cy)};
      const bool had_pending = drt->pending_clear;
      merge_clear_scissor(drt->pending_clear_scissor, band_sc, had_pending);
      drt->pending_clear = true;
      if (!had_pending) ++pending_clear_count_;
      last_bind_epoch_ = 0;
    }
  }
  return true;
}

}  // namespace fh1::deko3d
