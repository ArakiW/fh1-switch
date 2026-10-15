// sliding_window.cpp - Linux host fake of the Switch sliding membase.
#include "sliding_window.hpp"

#include <cstring>

namespace fh1::membase {

void SlidingWindow::RotateTo(uint32_t new_base_ppn) {
    ++rotate_count_;

    // 1. Drain ONLY the dirty pages from the old window to the host
    //    cache. v1 drained every page (correct, but wasteful); v2
    //    uses the dirty bitmap to skip clean pages, which is closer
    //    to the Switch target behaviour.
    size_t flushed = 0;
    for (size_t i = 0; i < window_pages_; ++i) {
        if (!dirty_.IsDirty(i)) continue;
        uint32_t ppn = base_ppn_ + static_cast<uint32_t>(i);
        cache_.Insert(ppn, window_.data() + i * kPageBytes);
        ++evicted_pages_;
        ++flushed;
    }
    dirty_.Clear();
    if (flushed > 0) ++dirty_flushes_;

    // 2. Refill the window from the host cache, or zero.
    std::memset(window_.data(), 0, window_.size());
    for (size_t i = 0; i < window_pages_; ++i) {
        uint32_t ppn = new_base_ppn + static_cast<uint32_t>(i);
        if (uint8_t* cached = cache_.Lookup(ppn)) {
            std::memcpy(window_.data() + i * kPageBytes, cached, kPageBytes);
            ++refilled_from_cache_;
        } else {
            ++refilled_zero_;
        }
    }

    // 3. Update base.
    base_ppn_ = new_base_ppn;
}

}  // namespace fh1::membase