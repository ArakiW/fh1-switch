// sliding_window.hpp - Linux host fake of the Switch sliding membase
// Reference: docs/research/MEMBASE_SLIDING_WINDOW.md §4
//
// On Switch, the window is backed by svcCreateMemoryBlock +
// svcMapMemoryBlock. On Linux host we have plain malloc / memcpy, so
// the SlidingWindow here is a faithful behaviour model that can be unit
// tested without an actual Switch. The contract that matters for the
// host_page_cache + recompiled guest interaction is:
//
//   - the window always exposes a contiguous host buffer of exactly
//     kWindowBytes
//   - the buffer is logically mapped to guest physical pages
//     [base_ppn, base_ppn + kWindowPages)
//   - Map(ppn) returns a pointer into that buffer if ppn is inside the
//     window, else nullptr
//   - Rotate(new_base_ppn) copies dirty pages to host cache, swaps the
//     window, and refills the new window from host cache (or zero)
//   - guest writes through Map() are observed by ReadPage() / WritePage()

#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "dirty_bitmap.hpp"
#include "host_page_cache.hpp"

namespace fh1::membase {

// Window size in pages. 256 MiB / 4 KiB = 65536. We use a small
// default (32 pages) so the test runs quickly; the real Switch build
// would use 65536.
constexpr size_t kDefaultWindowPages = 32;

class SlidingWindow {
public:
    explicit SlidingWindow(size_t window_pages = kDefaultWindowPages,
                           size_t cache_slots = 128)
        : window_pages_(window_pages),
          window_(window_pages * kPageBytes),
          cache_(cache_slots),
          dirty_(window_pages) {}

    size_t WindowPages() const { return window_pages_; }
    size_t WindowBytes() const { return window_.size(); }
    uint32_t BasePpn() const { return base_ppn_; }

    // Map a guest physical page number into the window. Returns
    // nullptr if the page is not currently mapped.
    // v2: also marks the page dirty in the bitmap (real guest
    // writes go through this pointer; v1 always treated the whole
    // window as dirty and got the same end result).
    uint8_t* Map(uint32_t guest_ppn) {
        if (guest_ppn < base_ppn_) return nullptr;
        uint32_t off = guest_ppn - base_ppn_;
        if (off >= window_pages_) return nullptr;
        dirty_.MarkDirty(off);
        return window_.data() + static_cast<size_t>(off) * kPageBytes;
    }

    // Mark a specific page dirty without mapping it (useful for tests
    // and for batch pre-fetches of cached pages).
    void MarkPageDirty(uint32_t guest_ppn) {
        if (guest_ppn < base_ppn_) return;
        uint32_t off = guest_ppn - base_ppn_;
        dirty_.MarkDirty(off);
    }

    // Copy a guest page into the window. Returns the window pointer on
    // success, nullptr on miss.
    uint8_t* LoadFromGuest(uint32_t guest_ppn, const uint8_t src[kPageBytes]) {
        uint8_t* dst = Map(guest_ppn);
        if (!dst) return nullptr;
        std::memcpy(dst, src, kPageBytes);
        return dst;
    }

    // Diagnostic access to the dirty bitmap.
    const DirtyBitmap& Dirty() const { return dirty_; }
    DirtyBitmap& Dirty() { return dirty_; }

    // Read a guest page from the window. Returns true on hit, false on
    // miss (page is not currently mapped).
    bool ReadPage(uint32_t guest_ppn, uint8_t dst[kPageBytes]) const {
        if (guest_ppn < base_ppn_) return false;
        uint32_t off = guest_ppn - base_ppn_;
        if (off >= window_pages_) return false;
        std::memcpy(dst, window_.data() + static_cast<size_t>(off) * kPageBytes, kPageBytes);
        return true;
    }

    // Rotate to a new base. All dirty pages in the old window are
    // copied to the host cache. The new window is refilled from the
    // cache (or zero for a cold page).
    void RotateTo(uint32_t new_base_ppn);

    // Counters
    size_t EvictedPages() const { return evicted_pages_; }
    size_t RefilledFromCache() const { return refilled_from_cache_; }
    size_t RefilledZero() const { return refilled_zero_; }
    size_t RotateCount() const { return rotate_count_; }
    size_t DirtyFlushes() const { return dirty_flushes_; }
    HostPageCache& Cache() { return cache_; }
    const HostPageCache& Cache() const { return cache_; }

private:
    size_t window_pages_;
    std::vector<uint8_t> window_;
    uint32_t base_ppn_ = 0;
    HostPageCache cache_;
    DirtyBitmap dirty_;

    // Counters
    size_t evicted_pages_       = 0;
    size_t refilled_from_cache_ = 0;
    size_t refilled_zero_       = 0;
    size_t rotate_count_        = 0;
    size_t dirty_flushes_       = 0;
};

}  // namespace fh1::membase