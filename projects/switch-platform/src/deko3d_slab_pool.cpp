// SPDX-License-Identifier: BSD-3-Clause
// deko3d_slab_pool.cpp -- Sub-allocating DkMemBlock slab pool for Switch deko3d.

#include "deko3d_slab_pool.h"

#include <algorithm>
#include <cstring>

namespace fh1::deko3d {

namespace {

constexpr uint32_t kMemBlockAlign = DK_MEMBLOCK_ALIGNMENT;  // 0x1000

inline uint32_t AlignUpU32(uint32_t v, uint32_t a) {
  if (a <= 1) return v;
  return (v + a - 1U) & ~(a - 1U);
}

}  // namespace

Deko3dSlabPool::~Deko3dSlabPool() {
  Shutdown();
}

bool Deko3dSlabPool::Initialize(DkDevice device, uint32_t image_slab_size,
                                uint32_t max_image_slabs, uint32_t upload_ring_size,
                                uint32_t code_heap_size) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return true;
  if (!device) return false;

  device_ = device;
  image_slab_size_ = AlignUpU32(std::max<uint32_t>(image_slab_size, 1024U * 1024U), kMemBlockAlign);
  max_image_slabs_ = std::max<uint32_t>(max_image_slabs, 1U);
  upload_size_ = AlignUpU32(std::max<uint32_t>(upload_ring_size, 256U * 1024U), kMemBlockAlign);
  code_size_ = AlignUpU32(std::max<uint32_t>(code_heap_size, 256U * 1024U), kMemBlockAlign);

  // 1. Upload ring (CPU-writable, GPU-readable)
  {
    DkMemBlockMaker maker;
    dkMemBlockMakerDefaults(&maker, device_, upload_size_);
    maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    upload_mem_ = dkMemBlockCreate(&maker);
    if (!upload_mem_) {
      return false;
    }
    upload_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(upload_mem_));
    upload_gpu_ = dkMemBlockGetGpuAddr(upload_mem_);
    upload_slice_begin_ = 0;
    upload_slice_end_ = upload_size_;
    upload_cursor_ = 0;
    upload_current_slot_ = 0;
  }

  // 2. Shader code heap (executable GPU code, keeps DK_SHADER_CODE_UNUSABLE_SIZE tail free)
  {
    DkMemBlockMaker maker;
    dkMemBlockMakerDefaults(&maker, device_, code_size_);
    maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    code_mem_ = dkMemBlockCreate(&maker);
    if (!code_mem_) {
      dkMemBlockDestroy(upload_mem_);
      upload_mem_ = nullptr;
      upload_cpu_ = nullptr;
      upload_gpu_ = 0;
      return false;
    }
    code_cpu_ = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(code_mem_));
    code_cursor_ = 0;
  }

  // 3. Pre-allocate 1 initial image slab (subsequent slabs grow lazily up to max_image_slabs_)
  if (!GrowImageSlabLocked()) {
    dkMemBlockDestroy(code_mem_);
    dkMemBlockDestroy(upload_mem_);
    code_mem_ = nullptr;
    upload_mem_ = nullptr;
    code_cpu_ = nullptr;
    upload_cpu_ = nullptr;
    upload_gpu_ = 0;
    return false;
  }

  initialized_ = true;
  return true;
}

void Deko3dSlabPool::Shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::lock_guard<std::mutex> ulock(upload_mutex_);
  if (!initialized_) return;

  for (auto& slab : image_slabs_) {
    if (slab.mem) {
      dkMemBlockDestroy(slab.mem);
      slab.mem = nullptr;
    }
  }
  image_slabs_.clear();
  image_live_bytes_ = 0;
  image_alloc_count_ = 0;
  image_reuse_count_ = 0;

  if (code_mem_) {
    dkMemBlockDestroy(code_mem_);
    code_mem_ = nullptr;
  }
  code_cpu_ = nullptr;
  code_cursor_ = 0;

  for (uint32_t s = 0; s < kMaxUploadSlices; ++s) {
    deferred_image_frees_[s].clear();
    FreeOverflowSlotLocked(s);
  }
  if (upload_mem_) {
    dkMemBlockDestroy(upload_mem_);
    upload_mem_ = nullptr;
  }
  upload_cpu_ = nullptr;
  upload_gpu_ = 0;
  upload_slice_begin_ = 0;
  upload_slice_end_ = 0;
  upload_cursor_ = 0;
  upload_current_slot_ = 0;
  upload_overflow_allocs_ = 0;

  device_ = nullptr;
  initialized_ = false;
}

void Deko3dSlabPool::FreeOverflowSlotLocked(uint32_t slot) {
  const uint32_t idx = slot % kMaxUploadSlices;
  for (auto& ov : overflow_uploads_[idx]) {
    if (ov.mem) {
      dkMemBlockDestroy(ov.mem);
      ov.mem = nullptr;
    }
  }
  overflow_uploads_[idx].clear();
}

void Deko3dSlabPool::DrainDeferredImagesSlotLocked(uint32_t slot) {
  const uint32_t idx = slot % kMaxUploadSlices;
  for (const auto& alloc : deferred_image_frees_[idx]) {
    FreeImageLocked(alloc);
  }
  deferred_image_frees_[idx].clear();
}

bool Deko3dSlabPool::GrowImageSlabLocked() {
  if (image_slabs_.size() >= max_image_slabs_) {
    return false;
  }
  DkMemBlockMaker maker;
  dkMemBlockMakerDefaults(&maker, device_, image_slab_size_);
  maker.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
  DkMemBlock mem = dkMemBlockCreate(&maker);
  if (!mem) {
    return false;
  }
  ImageSlab slab;
  slab.mem = mem;
  slab.size = image_slab_size_;
  slab.bump = 0;
  image_slabs_.push_back(std::move(slab));
  return true;
}

ImageSlabAlloc Deko3dSlabPool::AllocImage(uint32_t size, uint32_t alignment) {
  ImageSlabAlloc out{};
  if (size == 0) return out;
  const uint32_t align = std::max<uint32_t>(alignment, 0x100U);

  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return out;

  // 1. Try best-fit reuse from existing slab free lists.
  for (uint32_t si = 0; si < image_slabs_.size(); ++si) {
    auto& slab = image_slabs_[si];
    for (size_t fi = 0; fi < slab.free_list.size(); ++fi) {
      const auto fb = slab.free_list[fi];
      const uint32_t aligned_off = AlignUpU32(fb.offset, align);
      const uint32_t pad = aligned_off - fb.offset;
      if (pad <= fb.size && (fb.size - pad) >= size) {
        const uint32_t rem_tail = (fb.offset + fb.size) - (aligned_off + size);
        slab.free_list.erase(slab.free_list.begin() + static_cast<ptrdiff_t>(fi));
        if (pad >= 0x200U) {
          slab.free_list.push_back(FreeBlock{fb.offset, pad});
        }
        if (rem_tail >= 0x200U) {
          slab.free_list.push_back(FreeBlock{aligned_off + size, rem_tail});
        }
        out.mem_block = slab.mem;
        out.slab_index = si;
        out.offset = aligned_off;
        out.size = size;
        image_live_bytes_ += size;
        ++image_alloc_count_;
        ++image_reuse_count_;
        return out;
      }
    }
  }

  // 2. Bump-allocate from an existing slab with room.
  for (uint32_t si = 0; si < image_slabs_.size(); ++si) {
    auto& slab = image_slabs_[si];
    const uint32_t aligned_off = AlignUpU32(slab.bump, align);
    if (aligned_off <= slab.size && size <= (slab.size - aligned_off)) {
      slab.bump = aligned_off + size;
      out.mem_block = slab.mem;
      out.slab_index = si;
      out.offset = aligned_off;
      out.size = size;
      image_live_bytes_ += size;
      ++image_alloc_count_;
      return out;
    }
  }

  // 3. Grow a new slab (only if request fits inside slab size).
  if (size <= image_slab_size_ && GrowImageSlabLocked()) {
    const uint32_t si = static_cast<uint32_t>(image_slabs_.size() - 1);
    auto& slab = image_slabs_[si];
    slab.bump = size;
    out.mem_block = slab.mem;
    out.slab_index = si;
    out.offset = 0;
    out.size = size;
    image_live_bytes_ += size;
    ++image_alloc_count_;
    return out;
  }

  return out;
}

void Deko3dSlabPool::FreeImage(const ImageSlabAlloc& alloc) {
  if (!alloc.valid()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  FreeImageLocked(alloc);
}

void Deko3dSlabPool::FreeImageDeferred(const ImageSlabAlloc& alloc) {
  if (!alloc.valid()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  std::lock_guard<std::mutex> ulock(upload_mutex_);
  if (!initialized_) return;
  deferred_image_frees_[upload_current_slot_ % kMaxUploadSlices].push_back(alloc);
}

void Deko3dSlabPool::FreeImageLocked(const ImageSlabAlloc& alloc) {
  if (!alloc.valid() || !initialized_ || alloc.slab_index >= image_slabs_.size()) return;
  auto& slab = image_slabs_[alloc.slab_index];
  slab.free_list.push_back(FreeBlock{alloc.offset, alloc.size});
  // Coalesce adjacent free spans to prevent fragmentation over long races.
  std::sort(slab.free_list.begin(), slab.free_list.end(),
            [](const FreeBlock& a, const FreeBlock& b) { return a.offset < b.offset; });
  std::vector<FreeBlock> merged;
  merged.reserve(slab.free_list.size());
  for (const auto& fb : slab.free_list) {
    if (!merged.empty() && merged.back().offset + merged.back().size == fb.offset) {
      merged.back().size += fb.size;
    } else {
      merged.push_back(fb);
    }
  }
  slab.free_list.swap(merged);
  if (image_live_bytes_ >= alloc.size) {
    image_live_bytes_ -= alloc.size;
  } else {
    image_live_bytes_ = 0;
  }
}

UploadAlloc Deko3dSlabPool::AllocUpload(uint32_t size, uint32_t alignment) {
  UploadAlloc out{};
  if (size == 0) return out;
  const uint32_t align = std::max<uint32_t>(alignment, 0x10U);
  std::lock_guard<std::mutex> ulock(upload_mutex_);
  if (!upload_cpu_) return out;

  const uint32_t begin = upload_slice_begin_;
  const uint32_t end = (upload_slice_end_ > begin) ? upload_slice_end_ : upload_size_;

  // 1. Fast path: sub-allocate linearly inside this frame's upload ring slice.
  //    NEVER wrap back to `begin` within the same frame (wrapping would silently
  //    corrupt earlier staging buffers / UBOs still referenced by the unsubmitted
  //    command buffer on heavy texture-streaming frames!).
  const uint32_t off = AlignUpU32(upload_cursor_, align);
  if (off >= begin && off <= end && size <= (end - off)) {
    upload_cursor_ = off + size;
    out.cpu_ptr = upload_cpu_ + off;
    out.gpu_addr = upload_gpu_ + off;
    out.offset = off;
    out.size = size;
    return out;
  }

  // 2. Overflow path: sub-allocate from an existing transient overflow block
  //    bound to `upload_current_slot_` (reclaimed after the frame fence waits).
  auto& slot_ov = overflow_uploads_[upload_current_slot_ % kMaxUploadSlices];
  if (!slot_ov.empty()) {
    auto& back = slot_ov.back();
    const uint32_t ov_off = AlignUpU32(back.cursor, align);
    if (ov_off <= back.size && size <= (back.size - ov_off)) {
      back.cursor = ov_off + size;
      out.cpu_ptr = back.cpu + ov_off;
      out.gpu_addr = back.gpu + ov_off;
      out.offset = ov_off;
      out.size = size;
      return out;
    }
  }

  // 3. Allocate a fresh transient overflow DkMemBlock for this frame slot.
  constexpr uint32_t kMinOverflowBlock = 4U * 1024U * 1024U;  // 4 MiB chunks
  const uint32_t req_block =
      AlignUpU32(std::max<uint32_t>(size, kMinOverflowBlock), kMemBlockAlign);
  DkMemBlockMaker maker;
  dkMemBlockMakerDefaults(&maker, device_, req_block);
  maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  DkMemBlock mem = dkMemBlockCreate(&maker);
  if (!mem) {
    return out;
  }
  OverflowUpload ov{};
  ov.mem = mem;
  ov.cpu = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(mem));
  ov.gpu = dkMemBlockGetGpuAddr(mem);
  ov.size = req_block;
  ov.cursor = size;
  slot_ov.push_back(ov);
  ++upload_overflow_allocs_;

  out.cpu_ptr = ov.cpu;
  out.gpu_addr = ov.gpu;
  out.offset = 0;
  out.size = size;
  return out;
}

void Deko3dSlabPool::ResetUploadRing() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::lock_guard<std::mutex> ulock(upload_mutex_);
  for (uint32_t s = 0; s < kMaxUploadSlices; ++s) {
    FreeOverflowSlotLocked(s);
    DrainDeferredImagesSlotLocked(s);
  }
  upload_slice_begin_ = 0;
  upload_slice_end_ = upload_size_;
  upload_cursor_ = 0;
  upload_current_slot_ = 0;
}

void Deko3dSlabPool::SetUploadFrameSlice(uint32_t slot, uint32_t num_slots) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::lock_guard<std::mutex> ulock(upload_mutex_);
  if (num_slots <= 1 || upload_size_ == 0) {
    FreeOverflowSlotLocked(0);
    DrainDeferredImagesSlotLocked(0);
    upload_slice_begin_ = 0;
    upload_slice_end_ = upload_size_;
    upload_cursor_ = 0;
    upload_current_slot_ = 0;
    return;
  }
  const uint32_t s = slot % num_slots;
  // Fence for `slot` has completed before SetUploadFrameSlice is called, so it
  // is 100% safe to destroy transient overflow uploads & deferred image frees.
  FreeOverflowSlotLocked(s);
  DrainDeferredImagesSlotLocked(s);
  upload_current_slot_ = s % kMaxUploadSlices;
  const uint32_t per_slice = (upload_size_ / num_slots) & ~(kMemBlockAlign - 1U);
  upload_slice_begin_ = s * per_slice;
  upload_slice_end_ = (s + 1 == num_slots) ? upload_size_ : (upload_slice_begin_ + per_slice);
  upload_cursor_ = upload_slice_begin_;
}

CodeAlloc Deko3dSlabPool::UploadShaderCode(const void* data, uint32_t size) {
  CodeAlloc out{};
  if (!data || size == 0) return out;
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_ || !code_cpu_) return out;

  const uint32_t usable =
      (code_size_ > DK_SHADER_CODE_UNUSABLE_SIZE) ? (code_size_ - DK_SHADER_CODE_UNUSABLE_SIZE) : 0;
  const uint32_t aligned_off = AlignUpU32(code_cursor_, DK_SHADER_CODE_ALIGNMENT);
  const uint32_t aligned_sz = AlignUpU32(size, DK_SHADER_CODE_ALIGNMENT);
  if (aligned_off > usable || aligned_sz > (usable - aligned_off)) {
    return out;
  }
  std::memcpy(code_cpu_ + aligned_off, data, size);
  code_cursor_ = aligned_off + aligned_sz;
  out.mem_block = code_mem_;
  out.offset = aligned_off;
  out.size = size;
  return out;
}

SlabPoolStats Deko3dSlabPool::GetStats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  SlabPoolStats s{};
  s.image_slabs = static_cast<uint32_t>(image_slabs_.size());
  s.image_capacity_bytes = static_cast<uint64_t>(image_slabs_.size()) * image_slab_size_;
  s.image_live_bytes = image_live_bytes_;
  s.image_alloc_count = image_alloc_count_;
  s.image_reuse_count = image_reuse_count_;
  uint32_t def_img = 0;
  for (uint32_t i = 0; i < kMaxUploadSlices; ++i) {
    def_img += static_cast<uint32_t>(deferred_image_frees_[i].size());
  }
  s.deferred_image_frees = def_img;
  s.upload_ring_size = upload_size_;
  {
    std::lock_guard<std::mutex> ulock(upload_mutex_);
    uint32_t ov_count = 0;
    for (uint32_t i = 0; i < kMaxUploadSlices; ++i) {
      ov_count += static_cast<uint32_t>(overflow_uploads_[i].size());
    }
    s.upload_overflow_blocks = ov_count;
    s.upload_overflow_allocs = upload_overflow_allocs_;
  }
  s.code_heap_size = code_size_;
  s.code_used_bytes = code_cursor_;
  return s;
}

}  // namespace fh1::deko3d
