// SPDX-License-Identifier: BSD-3-Clause
// deko3d_slab_pool.h -- Sub-allocating DkMemBlock slab pool for Switch deko3d.
//
// Avoids per-texture nvMapCreate (~1.9 ms/call on Horizon OS) by allocating
// large GPU-cached image slabs (16 MiB default) and sub-allocating aligned
// DkImage backing ranges with free-list recycling, plus dedicated upload ring
// and shader code heap with DK_SHADER_CODE_UNUSABLE_SIZE tail guard.

#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include <deko3d.h>

namespace fh1::deko3d {

struct ImageSlabAlloc {
  DkMemBlock mem_block{};
  uint32_t slab_index = UINT32_MAX;
  uint32_t offset = 0;
  uint32_t size = 0;
  bool valid() const { return slab_index != UINT32_MAX && size > 0; }
};

struct UploadAlloc {
  void* cpu_ptr = nullptr;
  DkGpuAddr gpu_addr = 0;
  uint32_t offset = 0;
  uint32_t size = 0;
  bool valid() const { return cpu_ptr != nullptr && size > 0; }
};

struct CodeAlloc {
  DkMemBlock mem_block{};
  uint32_t offset = 0;
  uint32_t size = 0;
  bool valid() const { return size > 0; }
};

struct SlabPoolStats {
  uint32_t image_slabs = 0;
  uint64_t image_capacity_bytes = 0;
  uint64_t image_live_bytes = 0;
  uint32_t image_alloc_count = 0;
  uint32_t image_reuse_count = 0;
  uint32_t deferred_image_frees = 0;
  uint64_t upload_ring_size = 0;
  uint32_t upload_overflow_blocks = 0;
  uint64_t upload_overflow_allocs = 0;
  uint64_t code_heap_size = 0;
  uint64_t code_used_bytes = 0;
};

class Deko3dSlabPool {
 public:
  // Sized for Switch 3.2 GiB RAM (headroom for 5,000+ Maxwell shaders & 384 MiB
  // lazily grown image slabs + double-buffered 32 MiB upload ring = 2x16 MiB
  // slices with non-wrapping overflow blocks for heavy texture-streaming spikes).
  static constexpr uint32_t kDefaultImageSlabSize  = 16U * 1024U * 1024U;  // 16 MiB
  static constexpr uint32_t kDefaultMaxImageSlabs  = 24U;                  // up to 384 MiB
  static constexpr uint32_t kDefaultUploadRingSize = 32U * 1024U * 1024U;  // 32 MiB (2x16 MiB)
  static constexpr uint32_t kDefaultCodeHeapSize   = 32U * 1024U * 1024U;  // 32 MiB
  static constexpr uint32_t kMaxUploadSlices       = 4U;

  Deko3dSlabPool() = default;
  ~Deko3dSlabPool();

  Deko3dSlabPool(const Deko3dSlabPool&) = delete;
  Deko3dSlabPool& operator=(const Deko3dSlabPool&) = delete;

  bool Initialize(DkDevice device,
                  uint32_t image_slab_size = kDefaultImageSlabSize,
                  uint32_t max_image_slabs = kDefaultMaxImageSlabs,
                  uint32_t upload_ring_size = kDefaultUploadRingSize,
                  uint32_t code_heap_size = kDefaultCodeHeapSize);
  void Shutdown();

  // Sub-allocate GPU image storage (alignment must be power of two, >= 0x100).
  ImageSlabAlloc AllocImage(uint32_t size, uint32_t alignment);
  void FreeImage(const ImageSlabAlloc& alloc);
  // Queue GPU image storage to be freed only after the current frame slot's
  // GPU fence completes (SetUploadFrameSlice), eliminating GPU use-after-free.
  void FreeImageDeferred(const ImageSlabAlloc& alloc);

  // Allocate transient CPU-visible / GPU-readable staging slice in upload ring.
  UploadAlloc AllocUpload(uint32_t size, uint32_t alignment = 0x100);
  void ResetUploadRing();
  // Restricts transient upload allocations to slice [slot] of [num_slots] so
  // double-buffered frames never overwrite in-flight GPU UBOs/IBs.
  void SetUploadFrameSlice(uint32_t slot, uint32_t num_slots);

  // Allocate & copy shader machine code into DK_SHADER_CODE_ALIGNMENT-aligned
  // code heap, preserving trailing DK_SHADER_CODE_UNUSABLE_SIZE (0x400) bytes.
  CodeAlloc UploadShaderCode(const void* data, uint32_t size);
  DkMemBlock code_mem_block() const { return code_mem_; }

  SlabPoolStats GetStats() const;

 private:
  struct FreeBlock {
    uint32_t offset = 0;
    uint32_t size = 0;
  };
  struct ImageSlab {
    DkMemBlock mem{};
    uint32_t size = 0;
    uint32_t bump = 0;
    std::vector<FreeBlock> free_list;
  };

  struct OverflowUpload {
    DkMemBlock mem{};
    uint8_t* cpu = nullptr;
    DkGpuAddr gpu = 0;
    uint32_t size = 0;
    uint32_t cursor = 0;
  };

  bool GrowImageSlabLocked();
  void FreeImageLocked(const ImageSlabAlloc& alloc);
  void FreeOverflowSlotLocked(uint32_t slot);
  void DrainDeferredImagesSlotLocked(uint32_t slot);

  mutable std::mutex mutex_;
  mutable std::mutex upload_mutex_;
  DkDevice device_{};
  bool initialized_ = false;

  uint32_t image_slab_size_ = kDefaultImageSlabSize;
  uint32_t max_image_slabs_ = kDefaultMaxImageSlabs;
  std::vector<ImageSlab> image_slabs_;
  uint64_t image_live_bytes_ = 0;
  uint32_t image_alloc_count_ = 0;
  uint32_t image_reuse_count_ = 0;

  DkMemBlock upload_mem_{};
  uint8_t* upload_cpu_ = nullptr;
  DkGpuAddr upload_gpu_ = 0;
  uint32_t upload_size_ = 0;
  uint32_t upload_slice_begin_ = 0;
  uint32_t upload_slice_end_ = 0;
  uint32_t upload_cursor_ = 0;
  uint32_t upload_current_slot_ = 0;
  uint64_t upload_overflow_allocs_ = 0;
  std::vector<OverflowUpload> overflow_uploads_[kMaxUploadSlices];
  std::vector<ImageSlabAlloc> deferred_image_frees_[kMaxUploadSlices];

  DkMemBlock code_mem_{};
  uint8_t* code_cpu_ = nullptr;
  uint32_t code_size_ = 0;
  uint32_t code_cursor_ = 0;
};

}  // namespace fh1::deko3d
