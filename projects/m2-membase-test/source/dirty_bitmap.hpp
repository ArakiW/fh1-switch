// dirty_bitmap.hpp - per-page dirty tracking for the sliding window
//
// M2 v1 always treated the whole window as dirty, which is correct
// but wastes cycles for workloads that touch only a few pages. v2
// keeps a per-page bitmap and only flushes dirty pages to the host
// cache on rotation.
//
// Threading: a single dirty_ flag is read/written from one thread
// (the same thread that calls MarkDirty and RotateTo). For the
// Switch Switch host, this matches Horizon's fault handler model
// where the fault runs in the guest thread. Concurrent marking
// would need atomic bits; not needed for v2.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fh1::membase {

class DirtyBitmap {
public:
    explicit DirtyBitmap(size_t page_count) : bits_(page_count, false) {}

    size_t PageCount() const { return bits_.size(); }

    // Mark a single page as dirty. Out-of-range indices are ignored.
    void MarkDirty(size_t page_offset) {
        if (page_offset < bits_.size()) bits_[page_offset] = true;
    }

    // Bulk-mark a range [first, first+len).
    void MarkRange(size_t first, size_t len) {
        size_t end = first + len;
        if (end > bits_.size()) end = bits_.size();
        for (size_t i = first; i < end; ++i) bits_[i] = true;
    }

    // Read-only access.
    bool IsDirty(size_t page_offset) const {
        return page_offset < bits_.size() && bits_[page_offset];
    }

    // Clear all dirty bits (called by SlidingWindow::RotateTo after the
    // dirty pages have been flushed to the host cache).
    void Clear() { std::fill(bits_.begin(), bits_.end(), false); }

    // Iterators for the consumer (SlidingWindow::RotateTo).
    auto begin() const { return bits_.begin(); }
    auto end()   const { return bits_.end(); }

    // Diagnostic.
    size_t DirtyCount() const {
        size_t n = 0;
        for (bool b : bits_) if (b) ++n;
        return n;
    }

private:
    std::vector<bool> bits_;
};

}  // namespace fh1::membase