// main.cpp - M2-A/B unit tests for HostPageCache + SlidingWindow.
//
// Self-contained test driver. No external test framework. Each test
// reports PASS / FAIL and increments a global counter; main() returns
// 0 only if every test passed.

#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#include "host_page_cache.hpp"
#include "sliding_window.hpp"

using namespace fh1::membase;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond) do {                                                  \
    if (cond) { ++g_passed; std::printf("  [PASS] %s\n", #cond); }      \
    else      { ++g_failed; std::printf("  [FAIL] %s (line %d)\n",        \
                                    #cond, __LINE__); }                  \
} while (0)

#define FILL(buf, ch) std::memset((buf), (ch), kPageBytes)

static void Test_HostPageCache_BasicInsertLookup() {
    std::printf("[HostPageCache] basic insert + lookup\n");
    HostPageCache c(8);
    CHECK(c.LiveCount() == 0);

    uint8_t in[kPageBytes];
    FILL(in, 0xa5);
    c.Insert(42, in);

    CHECK(c.LiveCount() == 1);
    uint8_t* out = c.Lookup(42);
    CHECK(out != nullptr);
    if (out) {
        CHECK(out[0] == 0xa5 && out[1023] == 0xa5);
    }
    CHECK(c.Lookup(43) == nullptr);
    CHECK(c.HitCount() == 1);
    CHECK(c.MissCount() == 1);
}

static void Test_HostPageCache_Overwrite() {
    std::printf("[HostPageCache] overwrite same key\n");
    HostPageCache c(8);
    uint8_t in[kPageBytes];
    FILL(in, 0x11);
    c.Insert(7, in);
    FILL(in, 0x22);
    c.Insert(7, in);
    uint8_t* out = c.Lookup(7);
    CHECK(out != nullptr);
    if (out) CHECK(out[0] == 0x22);
    CHECK(c.LiveCount() == 1);
}

static void Test_HostPageCache_Eviction() {
    std::printf("[HostPageCache] LRU eviction when full\n");
    // Cache of 4 slots; insert 5 pages. The first should be evicted.
    HostPageCache c(4);
    uint8_t in[kPageBytes];
    for (uint32_t ppn = 100; ppn < 105; ++ppn) {
        FILL(in, (uint8_t)ppn);
        c.Insert(ppn, in);
    }
    CHECK(c.LiveCount() == 4);
    // ppn=100 was the oldest; should now be evicted.
    CHECK(c.Lookup(100) == nullptr);
    CHECK(c.Lookup(101) != nullptr);
    CHECK(c.EvictCount() >= 1);
}

static void Test_HostPageCache_Erase() {
    std::printf("[HostPageCache] erase a page\n");
    HostPageCache c(4);
    uint8_t in[kPageBytes];
    c.Insert(10, in);
    c.Insert(20, in);
    CHECK(c.LiveCount() == 2);
    c.Erase(10);
    CHECK(c.LiveCount() == 1);
    CHECK(c.Lookup(10) == nullptr);
    CHECK(c.Lookup(20) != nullptr);
}

static void Test_SlidingWindow_MapAndRead() {
    std::printf("[SlidingWindow] Map + ReadPage inside window\n");
    SlidingWindow w(/*window_pages=*/8, /*cache_slots=*/16);
    // Initially base_ppn=0; pages 0..7 are mapped, 8 is not.
    CHECK(w.Map(0) != nullptr);
    CHECK(w.Map(7) != nullptr);
    CHECK(w.Map(8) == nullptr);
    CHECK(w.Map(1000) == nullptr);

    uint8_t in[kPageBytes];
    FILL(in, 0xcd);
    w.LoadFromGuest(3, in);
    uint8_t out[kPageBytes];
    CHECK(w.ReadPage(3, out));
    CHECK(out[100] == 0xcd);
}

static void Test_SlidingWindow_RotatePreservesDirty() {
    std::printf("[SlidingWindow] RotateTo preserves pages via cache (v1: all-dirty)\n");
    // Use a 4-page window and a 16-slot cache (plenty of room).
    SlidingWindow w(/*window_pages=*/4, /*cache_slots=*/16);

    uint8_t in[kPageBytes];
    FILL(in, 0x77);
    w.LoadFromGuest(0, in);  // base_ppn is 0, so ppn 0 is in the window.
    // Write through Map() to simulate guest writes (v1: we always treat
    // the page as dirty on rotation; see comment in RotateTo).
    uint8_t* p = w.Map(0);
    CHECK(p != nullptr);
    p[200] = 0xff;
    p[300] = 0xee;

    // Rotate window so ppn=0 is no longer mapped.
    w.RotateTo(100);

    CHECK(w.Map(0) == nullptr);
    CHECK(w.Map(100) != nullptr);

    // Cache should still have ppn=0 with the data we wrote.
    uint8_t* cached = w.Cache().Lookup(0);
    CHECK(cached != nullptr);
    if (cached) {
        CHECK(cached[200] == 0xff);
        CHECK(cached[300] == 0xee);
    }

    // Rotate back; page should be restored.
    w.RotateTo(0);
    uint8_t out[kPageBytes];
    CHECK(w.ReadPage(0, out));
    CHECK(out[200] == 0xff);
    CHECK(out[300] == 0xee);
    CHECK(w.RefilledFromCache() >= 1);
    CHECK(w.RotateCount() == 2);
}

static void Test_SlidingWindow_FirstRotateZeros() {
    std::printf("[SlidingWindow] first RotateTo zeros unmapped pages\n");
    SlidingWindow w(/*window_pages=*/4, /*cache_slots=*/8);
    // No prior inserts; rotate to ppn=100.
    w.RotateTo(100);
    CHECK(w.BasePpn() == 100);
    uint8_t out[kPageBytes];
    CHECK(w.ReadPage(100, out));
    bool all_zero = true;
    for (auto b : out) if (b != 0) { all_zero = false; break; }
    CHECK(all_zero);
    CHECK(w.RefilledZero() == 4);
}

static void Test_SlidingWindow_DirtyBitmapOnlyFlushesDirty() {
    std::printf("[SlidingWindow] dirty bitmap flushes only dirty pages (v2)\n");
    // 8-page window, 32-slot cache. Write to ONE page only.
    SlidingWindow w(/*window_pages=*/8, /*cache_slots=*/32);
    uint8_t buf[kPageBytes];
    FILL(buf, 0xaa);
    w.LoadFromGuest(0, buf);    // writes via Map -> marks page 0 dirty
    CHECK(w.Dirty().IsDirty(0));
    for (size_t i = 1; i < 8; ++i) {
        CHECK(!w.Dirty().IsDirty(i));  // other pages clean
    }
    CHECK(w.Dirty().DirtyCount() == 1);

    // Rotate. Only ppn 0 should be flushed to the cache.
    w.RotateTo(100);
    CHECK(w.DirtyFlushes() == 1);
    CHECK(w.EvictedPages() == 1);   // v1 would be 8; v2 is 1.
    CHECK(w.Dirty().DirtyCount() == 0);

    // ppn 0 is in the cache. Refill window contains ppn 0..7 at base 100;
    // none of those are in the cache, so all 8 pages are zeroed.
    uint8_t out[kPageBytes];
    FILL(out, 0x55);
    CHECK(!w.ReadPage(0, out));    // base_ppn now 100, ppn 0 not in window
    CHECK(w.RefilledZero() == 8);  // all 8 pages re-zeroed
}

static void Test_SlidingWindow_DirtyBitmap_CleanRotate() {
    std::printf("[SlidingWindow] clean rotate drains 0 pages\n");
    SlidingWindow w(/*window_pages=*/4, /*cache_slots=*/8);
    // Don't mark anything dirty.
    w.RotateTo(100);
    CHECK(w.DirtyFlushes() == 0);
    CHECK(w.EvictedPages() == 0);
    CHECK(w.Dirty().DirtyCount() == 0);
}

int main() {
    std::printf("M2 unit tests: HostPageCache + SlidingWindow\n");
    std::printf("==============================================\n");

    Test_HostPageCache_BasicInsertLookup();
    Test_HostPageCache_Overwrite();
    Test_HostPageCache_Eviction();
    Test_HostPageCache_Erase();

    Test_SlidingWindow_MapAndRead();
    Test_SlidingWindow_RotatePreservesDirty();
    Test_SlidingWindow_FirstRotateZeros();
    Test_SlidingWindow_DirtyBitmapOnlyFlushesDirty();
    Test_SlidingWindow_DirtyBitmap_CleanRotate();

    std::printf("==============================================\n");
    std::printf("PASSED: %d  FAILED: %d\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}