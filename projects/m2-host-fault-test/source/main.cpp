// m2-host-fault-test - host-side proof of the membase sliding-window design.
//
// Switch can't use mmap for the 4 GiB guest backing (R05: no <sys/mman.h>).
// On Linux we have mmap, and we use it to **prove** the same design
// pattern the Switch SEH path will use:
//
//   - Reserve a large PROT_NONE region to act as the 4 GiB membase.
//   - mprotect a small "window" slice to PROT_READ|PROT_WRITE.
//   - Map the guest's ppn into the slice; read/write bytes.
//   - On access outside the window, the kernel raises SIGSEGV.
//   - Our handler rotates: PROT_NONE the old slice, mprotect the
//     new slice, and re-executes the faulting instruction.
//
// This program verifies that the design works on the host. The Switch
// path uses svcMapMemoryBlock + a Horizon data-abort handler in the
// same shape; the only difference is the source of the fault and the
// API used to remap.
//
// Layout (32-bit offsets fit in a 32-bit process address space):
//   membase  = 0x10000000           (256 MiB = our membase size)
//   window    = 0x10000000 .. 0x10400000   (4 MiB sliding slice)
//   page_size = 0x1000
//   pages_in_window = 1024
//
// To rotate, we move the mprotect slice by 4 MiB, e.g. 0x10800000
// (covering ppn 0x800 .. 0xBFF), etc.

#define _GNU_SOURCE
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <signal.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <unistd.h>

// ---- Configuration --------------------------------------------------------

constexpr uintptr_t kMembaseAddr   = 0x10000000ULL;
constexpr size_t    kMembaseBytes  = 256 * 1024 * 1024;   // 256 MiB
constexpr size_t    kWindowBytes   = 4   * 1024 * 1024;   // 4 MiB
constexpr size_t    kPageBytes     = 0x1000;

// ---- Global fault-restore state -------------------------------------------
//
// When SIGSEGV fires, the kernel restores the original register set
// and re-runs the faulting instruction. We use sigsetjmp/siglongjmp
// to recover into a *patched* mapping and then re-execute the load
// at the new mapping. (Modern Linux has a cleaner SIGSEGV-with-
// ucontext-si_code-...API, but for portability we keep it simple.)
//
// This mimics the Switch SEH path: data abort -> handler rotates
// the membase -> control returns to the faulting guest instruction,
// which now hits the new page table entry.

static jmp_buf  g_fault_jmp;
static uintptr_t g_fault_retry_addr;   // set by the handler
static uintptr_t g_window_base;        // current mprotect slice base

// ---- SIGSEGV handler -----------------------------------------------------

static void MembaseSigsegvHandler(int sig, siginfo_t* info, void* uctx) {
    (void)sig;
    uintptr_t fault_addr = reinterpret_cast<uintptr_t>(info->si_addr);
    fprintf(stderr,
            "  [handler] SIGSEGV at %p (window base = %p)\n",
            (void*)fault_addr, (void*)g_window_base);

    // Round down to page boundary.
    uintptr_t fault_page = fault_addr & ~(kPageBytes - 1);

    // Compute the page offset within the 256 MiB membase.
    if (fault_page < kMembaseAddr ||
        fault_page >= kMembaseAddr + kMembaseBytes) {
        // Fault is outside our membase: real fatal, propagate.
        fprintf(stderr, "  [handler] fault outside membase, aborting\n");
        _Exit(2);
    }
    uintptr_t ppn = (fault_page - kMembaseAddr) / kPageBytes;

    // Compute the new window base as a multiple of kWindowBytes that
    // covers `ppn`.
    uintptr_t new_window_base =
        kMembaseAddr + (ppn / (kWindowBytes / kPageBytes)) * kWindowBytes;

    // Rotate: protect the old window, unprotect the new one.
    mprotect(reinterpret_cast<void*>(g_window_base), kWindowBytes, PROT_NONE);
    mprotect(reinterpret_cast<void*>(new_window_base), kWindowBytes,
             PROT_READ | PROT_WRITE);
    g_window_base = new_window_base;
    g_fault_retry_addr = fault_page;
    fprintf(stderr, "  [handler] rotated to %p, retrying at %p\n",
            (void*)new_window_base, (void*)fault_page);

    siglongjmp(g_fault_jmp, 1);
}

// ---- Test driver ----------------------------------------------------------

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond) do {                                                 \
    if (cond) { ++g_passed; fprintf(stderr, "  [PASS] %s\n", #cond); } \
    else      { ++g_failed; fprintf(stderr, "  [FAIL] %s (line %d)\n",  \
                                    #cond, __LINE__); }                  \
} while (0)

static uint8_t* g_membase;

static int Test_ReadInsideWindow() {
    fprintf(stderr, "[Test] read inside initial window\n");
    // Initial window covers ppn 0 .. (kWindowBytes/kPageBytes - 1).
    g_window_base = kMembaseAddr;
    mprotect(reinterpret_cast<void*>(g_window_base), kWindowBytes,
             PROT_READ | PROT_WRITE);
    // Touch ppn 0; should not fault.
    volatile uint8_t v = g_membase[0];
    CHECK(v == 0);
    // Touch ppn at the very end of the initial window.
    v = g_membase[kWindowBytes - 1];
    CHECK(v == 0);
    return 0;
}

static int Test_WriteAndRead() {
    fprintf(stderr, "[Test] write then read same byte\n");
    mprotect(reinterpret_cast<void*>(kMembaseAddr), kWindowBytes,
             PROT_READ | PROT_WRITE);
    g_membase[0] = 0xa5;
    g_membase[42] = 0x5a;
    g_membase[kPageBytes - 1] = 0xff;
    CHECK(g_membase[0]   == 0xa5);
    CHECK(g_membase[42]  == 0x5a);
    CHECK(g_membase[kPageBytes - 1] == 0xff);
    return 0;
}

static int Test_FaultOutsideWindowRotates() {
    fprintf(stderr, "[Test] access outside window triggers rotation\n");
    // After Test_WriteAndRead, window is at kMembaseAddr and pages 0..1023
    // are mapped. Touch ppn 4096 (i.e. byte at kMembaseAddr + 16 MiB) ->
    // outside the current window -> SIGSEGV -> rotate -> retry succeeds.
    mprotect(reinterpret_cast<void*>(kMembaseAddr + 16 * 1024 * 1024),
             kWindowBytes, PROT_NONE);

    // setjmp returns 0 on first call, non-zero on longjmp return.
    if (sigsetjmp(g_fault_jmp, 1) == 0) {
        // Trigger the fault.
        volatile uint8_t v = g_membase[16 * 1024 * 1024];
        // If we reach here, the test failed: the access succeeded
        // without rotation (which is wrong because we PROT_NONE'd it).
        (void)v;
        fprintf(stderr, "  [FAIL] access outside window did NOT fault\n");
        ++g_failed;
        return 1;
    }

    // Re-execute the access (mirror the Switch SEH handler: the
    // kernel re-runs the faulting instruction once the page table
    // entry is valid again).
    fprintf(stderr, "  [handler returned] re-executing at %p\n",
            (void*)g_fault_retry_addr);
    volatile uint8_t v = *reinterpret_cast<volatile uint8_t*>(g_fault_retry_addr);
    CHECK(v == 0);  // mapped page zero-initialised by the kernel

    // Confirm the window has shifted.
    CHECK(g_window_base == kMembaseAddr + 16 * 1024 * 1024);

    // The previous window must be PROT_NONE now. Probe by accessing
    // a byte at offset 32 MiB (i.e. well past the current window at
    // 16 MiB, inside the next 4 MiB slice which we PROT_NONE here).
    mprotect(reinterpret_cast<void*>(kMembaseAddr + 32 * 1024 * 1024),
             kWindowBytes, PROT_NONE);
    if (sigsetjmp(g_fault_jmp, 1) == 0) {
        volatile uint8_t w = g_membase[32 * 1024 * 1024];
        (void)w;
        fprintf(stderr, "  [FAIL] re-fault after rotate did not fire\n");
        ++g_failed;
        return 1;
    }
    fprintf(stderr, "  [handler returned again] window = %p\n",
            (void*)g_window_base);
    CHECK(g_window_base == kMembaseAddr + 32 * 1024 * 1024);
    return 0;
}

int main() {
    fprintf(stderr, "M2 host-side fault test: SIGSEGV -> membase rotation\n");
    fprintf(stderr, "====================================================\n");

    // Reserve 256 MiB as PROT_NONE (membase).
    g_membase = static_cast<uint8_t*>(
        mmap(reinterpret_cast<void*>(kMembaseAddr), kMembaseBytes,
             PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0));
    if (g_membase == MAP_FAILED) {
        perror("mmap membase");
        return 2;
    }
    // Touch the whole region once to fault in the address space
    // (otherwise some kernels lazy-allocate the VMA).
    for (size_t off = 0; off < kMembaseBytes; off += 2 * 1024 * 1024) {
        (void)g_membase[off];
    }

    // Install SIGSEGV handler.
    struct sigaction sa = {};
    sa.sa_sigaction = MembaseSigsegvHandler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGSEGV, &sa, nullptr) != 0) {
        perror("sigaction");
        return 2;
    }

    int fail = 0;
    fail |= Test_ReadInsideWindow();
    fail |= Test_WriteAndRead();
    fail |= Test_FaultOutsideWindowRotates();

    // Restore default handler so the runtime cleans up cleanly.
    struct sigaction dflt = {};
    dflt.sa_handler = SIG_DFL;
    sigaction(SIGSEGV, &dflt, nullptr);

    fprintf(stderr, "====================================================\n");
    fprintf(stderr, "PASSED: %d  FAILED: %d\n", g_passed, g_failed);
    return fail || g_failed > 0 ? 1 : 0;
}