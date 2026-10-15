// host_page_cache.cpp - see header.
#include "host_page_cache.hpp"

#include <algorithm>
#include <cassert>

namespace fh1::membase {

size_t HostPageCache::BucketFor(uint32_t guest_ppn) const {
    // Force the slot count to a power of two by rounding up. The caller
    // is free to pass any slot_count; we work with what we have.
    size_t cap = slots_.size();
    if (cap == 0) return 0;
    // Next power of two >= cap
    size_t pow2 = 1;
    while (pow2 < cap) pow2 <<= 1;
    uint64_t h = static_cast<uint64_t>(guest_ppn) * 0x9E3779B97F4A7C15ull;
    return static_cast<size_t>(h & (pow2 - 1));
}

size_t HostPageCache::LiveCount() const {
    size_t n = 0;
    for (const auto& s : slots_) if (!s.IsEmpty()) ++n;
    return n;
}

uint8_t* HostPageCache::Lookup(uint32_t guest_ppn) {
    ++probe_count_;
    size_t b = BucketFor(guest_ppn);
    for (size_t probe = 0; probe < slots_.size(); ++probe) {
        HostPageSlot& s = slots_[b];
        if (s.IsEmpty()) { ++miss_count_; return nullptr; }
        if (s.tag == guest_ppn) {
            ++hit_count_;
            s.generation = cursor_generation_.fetch_add(1, std::memory_order_relaxed);
            return s.bytes;
        }
        b = (b + 1) % slots_.size();
    }
    ++miss_count_;
    return nullptr;
}

void HostPageCache::Insert(uint32_t guest_ppn, const uint8_t bytes[kPageBytes]) {
    size_t b = BucketFor(guest_ppn);
    HostPageSlot* tombstone = nullptr;
    for (size_t probe = 0; probe < slots_.size(); ++probe) {
        HostPageSlot& s = slots_[b];
        if (s.IsEmpty()) {
            if (tombstone) { b = tombstone - &slots_[0]; }
            s.tag        = guest_ppn;
            s.generation = cursor_generation_.fetch_add(1, std::memory_order_relaxed);
            std::memcpy(s.bytes, bytes, kPageBytes);
            return;
        }
        if (s.tag == guest_ppn) {
            std::memcpy(s.bytes, bytes, kPageBytes);
            s.generation = cursor_generation_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        b = (b + 1) % slots_.size();
    }

    // Table is full of foreign keys. Evict the LRU slot.
    size_t victim = 0;
    uint32_t min_gen = slots_[0].generation;
    for (size_t i = 1; i < slots_.size(); ++i) {
        if (slots_[i].generation < min_gen) {
            min_gen = slots_[i].generation;
            victim = i;
        }
    }
    ++evict_count_;
    slots_[victim].Clear();
    // Re-insert at the same victim's bucket. This will walk the table
    // once more; for a cache larger than the typical window this is
    // fine, and our slot_count is expected to be ~10x the working set
    // so re-insertion succeeds without cascading evictions.
    HostPageSlot& s = slots_[victim];
    s.tag        = guest_ppn;
    s.generation = cursor_generation_.fetch_add(1, std::memory_order_relaxed);
    std::memcpy(s.bytes, bytes, kPageBytes);
}

void HostPageCache::Erase(uint32_t guest_ppn) {
    size_t b = BucketFor(guest_ppn);
    for (size_t probe = 0; probe < slots_.size(); ++probe) {
        HostPageSlot& s = slots_[b];
        if (s.IsEmpty()) return;
        if (s.tag == guest_ppn) { s.Clear(); return; }
        b = (b + 1) % slots_.size();
    }
}

}  // namespace fh1::membase