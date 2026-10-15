// host_page_cache.hpp - Switch guest physical page staging
// Reference: docs/research/MEMBASE_SLIDING_WINDOW.md §4.2
//
// The 256 MiB sliding window that maps into the Switch process is far
// smaller than the Xbox 360 guest's 4 GiB address space. The
// HostPageCache keeps evicted pages in main memory so the next rotation
// back to them is fast.
//
// Implementation: open-addressed linear hash table over a fixed-size
// slot array. Each slot is 4 KiB of guest physical memory + a tag.
// Eviction is LRU by a global generation counter; the lowest-generation
// non-pinned slot is the eviction victim.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace fh1::membase {

constexpr size_t kPageBytes = 4 * 1024;

// A single open-addressed slot. The tag is the page number; an empty
// slot has kEmptyTag. The data lives inline so this is one allocation,
// not two.
struct HostPageSlot {
    static constexpr uint32_t kEmptyTag = 0xFFFFFFFFu;

    uint32_t  tag       = kEmptyTag;   // guest physical page number
    uint32_t  generation = 0;          // LRU generation, higher = newer
    uint8_t   bytes[kPageBytes] = {};

    bool IsEmpty() const { return tag == kEmptyTag; }
    void Clear()          { tag = kEmptyTag; generation = 0; }
};

// Page cache with a fixed budget. Pages exceeding the budget are
// evicted in LRU order on Insert. Lookup never evicts; the caller can
// pin by reading the returned pointer to bump the generation.
class HostPageCache {
public:
    explicit HostPageCache(size_t slot_count) : slots_(slot_count) {}

    // Number of slots; includes empty slots.
    size_t Capacity() const { return slots_.size(); }
    size_t LiveCount() const;

    // Read-only access. If present, bumps the LRU generation.
    // Returns nullptr on miss.
    uint8_t* Lookup(uint32_t guest_ppn);

    // Insert or replace. If the page is already present, its contents
    // are overwritten and its LRU is bumped. If the cache is full, the
    // oldest non-pinned slot is evicted first.
    void Insert(uint32_t guest_ppn, const uint8_t bytes[kPageBytes]);

    // Erase a page (no LRU bump).
    void Erase(uint32_t guest_ppn);

    // Diagnostic.
    size_t ProbeCount() const { return probe_count_.load(std::memory_order_relaxed); }
    size_t HitCount()   const { return hit_count_.load(std::memory_order_relaxed); }
    size_t MissCount()  const { return miss_count_.load(std::memory_order_relaxed); }
    size_t EvictCount() const { return evict_count_.load(std::memory_order_relaxed); }

private:
    // 64-bit linear hash: bucket = (ppn * 0x9E3779B97F4A7C15ull) >> shift
    // shift chosen so the table size (a power of two) covers slot_count.
    size_t BucketFor(uint32_t guest_ppn) const;
    HostPageSlot& SlotAt(size_t bucket) { return slots_[bucket]; }

    std::vector<HostPageSlot> slots_;
    // atomic counters so a future v2 thread-safety can read them
    // lock-free; v2 only needs read/write atomicity of uint32_t/size_t
    // to avoid torn reads. v2a: NO mutex — M2 is single-threaded by
    // contract (M2-C will need real locking, but on Switch Horizon
    // OS where mutex_init may itself be restricted inside containers
    // we keep the host unit test simple and self-contained).
    std::atomic<uint32_t> cursor_generation_{1};
    std::atomic<size_t>   probe_count_{0};
    std::atomic<size_t>   hit_count_{0};
    std::atomic<size_t>   miss_count_{0};
    std::atomic<size_t>   evict_count_{0};
};

}  // namespace fh1::membase