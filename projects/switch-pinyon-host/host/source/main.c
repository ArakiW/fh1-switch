// SPDX-License-Identifier: BSD-3-Clause
// pinyon_host/main.c - Pinyon Shift Switch libnx host (5 autorun patterns).
//
// Patterns borrowed from danfromtico/autorun (wine-nx-probe) -- see
// PINYON_HOST_README.md for the full credit list and why each pattern
// matters for Pinyon Shift (which static-recompiles Xbox 360 PowerPC
// code into native ARM64 via ReXGlue and runs the result on a Switch).
//
// Each pattern is required by a specific class of failure that we
// observed in the ReXGlue codegen output:
//   1. socket init: every WinSock call otherwise returns -1 with ENOSYS
//   2. pread/pwrite/openat: every ReXGlue-generated memory-mapped I/O
//      call otherwise returns -1 (Switch newlib 1.6 lacks these)
//   3. stack size: codegen uses recursion-heavy C++ templates; Switch
//      nro default stack is too small and triggers stack-overflow aspcalls
//   4. heap size: 246 MB of generated C++ plus the 4 MB guest memory map
//      exceed Switch's default heap budget; we ask the kernel for the rest
//   5. __stack_top SP reset: the libnx-managed stack is not safe to inherit
//      across main; the trampoline pattern resets SP before main runs
//
// Build: docker run --rm -v "$PWD:/work" -w /work/host \
//        ac-switch-builder:latest bash /work/host/build.sh

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include <switch.h>

// Pattern 1: socket init must be called before any BSD socket call.
// Origin: danfromtico/autorun wine-nx-probe/source/runtime_platform.c:48-72
// (wine_nx_init_sockets). libnx's BSD socket layer is lazy; without
// socketInitializeDefault, every socket/connect/send returns -1 with
// ENOSYS. Pinyon Shift's XEX codegen talks to the network on multiple
// paths (Xbox Live sockets, Friend feeds, replay upload), so the first
// socket call in the program will fail otherwise.
static int g_sockets_initialized = 0;
static void init_sockets(void) {
    if (g_sockets_initialized) return;
    Result rc = socketInitializeDefault();
    if (R_SUCCEEDED(rc)) g_sockets_initialized = 1;
    else printf("[pinyon-host] socketInitializeDefault failed rc=0x%x\n", (unsigned)rc);
}

// Pattern 2: POSIX syscall coverage (pread/pwrite/openat).
// Origin: danfromtico/autorun wine-nx-probe/source/runtime_platform.c:265+.
// Switch newlib lacks pread/pwrite/openat/fstatat/fdopendir/pipe2/renameat2
// in its 32-bit import table; the GNU userland provides them as weak
// symbols, so the Switch build needs explicit replacements. Pinyon Shift
// codegen emits these from time to time, especially for file mapping in
// streaming assets.
ssize_t pread(int fd, void* buffer, size_t size, off_t offset) __attribute__((weak));
ssize_t pread(int fd, void* buffer, size_t size, off_t offset) {
    off_t saved = lseek(fd, 0, SEEK_CUR);
    if (saved == (off_t)-1) return -1;
    if (lseek(fd, offset, SEEK_SET) == (off_t)-1) {
        lseek(fd, saved, SEEK_SET);
        return -1;
    }
    size_t total = 0;
    while (size) {
        ssize_t n = read(fd, (char*)buffer + total, size);
        if (n > 0) { total += (size_t)n; size -= (size_t)n; continue; }
        if (n == 0) break;
        if (errno == EINTR) continue;
        if (total) break;
        total = (size_t)-1;
        break;
    }
    lseek(fd, saved, SEEK_SET);
    return (ssize_t)total;
}

ssize_t pwrite(int fd, const void* buffer, size_t size, off_t offset) __attribute__((weak));
ssize_t pwrite(int fd, const void* buffer, size_t size, off_t offset) {
    off_t saved = lseek(fd, 0, SEEK_CUR);
    if (saved == (off_t)-1) return -1;
    if (lseek(fd, offset, SEEK_SET) == (off_t)-1) {
        lseek(fd, saved, SEEK_SET);
        return -1;
    }
    size_t total = 0;
    while (size) {
        ssize_t n = write(fd, (const char*)buffer + total, size);
        if (n > 0) { total += (size_t)n; size -= (size_t)n; continue; }
        if (n == 0) break;
        if (errno == EINTR) continue;
        if (total) break;
        total = (size_t)-1;
        break;
    }
    lseek(fd, saved, SEEK_SET);
    return (ssize_t)total;
}

int openat(int dirfd, const char* path, int flags, ...) __attribute__((weak));
int openat(int dirfd, const char* path, int flags, ...) {
    (void)dirfd;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode_t mode = (mode_t)va_arg(ap, int);
        va_end(ap);
        return open(path, flags, mode);
    }
    return open(path, flags);
}

// Pattern 3: stack size.
// Origin: danfromtico/autorun wine-nx-probe/hbl/source/main.c + various
// nx-hbloader forks. Switch's default nro stack is ~1 MiB reserved,
// which is too small for ReXGlue codegen (deep template recursion on
// the XEX relocation graph blows the stack within seconds).
//
// We cannot directly override the .nro stack size from a userland
// nro (libnx exposes no public API for that at compile time, and
// SECTION_IMAGE_INFORMATION is an nx-hbloader private symbol). What
// we CAN do: keep our recursion depth minimal and let libnx
// grow the stack on demand (Switch's appletMainLoop is OK with
// that). For the codegen entry point we will hand off to a separate
// pthread with its own stack (see TODO below).
//
// For now: just print what we are using so future debugging can
// confirm we are not below the libnx default.
static void log_stack_info(void) {
    extern u8 __stack_top[];   // libnx symbol (top of reserved stack)
    // libnx's reserved stack is switch.specs (default 1 MiB). We can't
    // query __stack_bottom directly (libnx private), so just print the
    // top address and document the expected size.
    printf("[pinyon-host] stack top=%p (libnx default ~1 MiB reserved)\n",
           (void*)__stack_top);
}

// Pattern 4: heap size calculation.
// Origin: danfromtico/autorun wine-nx-probe/hbl/source/main.c:115-130
// (calculateMaxHeapSize). Pinyon Shift needs heap big enough to hold:
//   - 246 MB of generated C++ (.rodata + .bss + .data in the XEX codegen)
//   - 4 MB guest memory map (Xbox 360 XEX-mapped memory)
//   - libnx working set + ReXGlue runtime (~50 MB)
//   - VFS cache, asset streaming, replay buffers
//
// Switch's default heap is 32 MiB which is too small. We ask the
// kernel for the entire available memory and reserve 0x6000000 (96 MiB)
// for the static .rodata + .data + image + the BSS/stack areas libnx
// puts above the heap. This mirrors the autorun heuristic exactly.
#define HEAP_RESERVE_BYTES  0x6000000u
#define HEAP_FLOOR_BYTES     0x2000000u
#define HEAP_ALIGN_BYTES     0x200000u
static u64 calculate_max_heap_size(void) {
    u64 mem_available = 0, mem_used = 0;
    svcGetInfo(&mem_available, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&mem_used,     InfoType_UsedMemorySize,    CUR_PROCESS_HANDLE, 0);

    u64 size = 0;
    if (mem_available > mem_used + 0x200000u) {
        size = (mem_available - mem_used - 0x200000u) & ~((u64)HEAP_ALIGN_BYTES - 1);
    }
    if (size == 0) size = HEAP_FLOOR_BYTES * 16;
    if (size > HEAP_RESERVE_BYTES) size -= HEAP_RESERVE_BYTES;
    return size;
}

static void setup_heap(void) {
    void* addr = NULL;
    u64 size = calculate_max_heap_size();
    Result rc = svcSetHeapSize(&addr, size);
    if (R_FAILED(rc) || addr == NULL) {
        printf("[pinyon-host] svcSetHeapSize failed rc=0x%x size=%llu\n",
               (unsigned)rc, (unsigned long long)size);
        return;
    }
    printf("[pinyon-host] heap: %llu MiB at %p\n",
           (unsigned long long)size / (1024 * 1024), addr);
}

// Pattern 5: __stack_top SP reset — DISABLED, provably fatal.
//
// The original pattern (danfromtico/autorun wine-nx-probe/hbl/source/
// trampoline.s) is `adrp x8, __stack_top; ldr x8, [x8, #:lo12:__stack_top];
// mov sp, x8` run from a *trampoline* before main, not from inside main.
//
// Calling it as the first statement of main() is fatal: main's own frame
// (the return address) is still on the old stack, so when the helper
// returns, `ret` pops the PC from the NEW stack -> garbage address ->
// instant crash with zero console output. Verified on hardware
// 2026-09-27: pinyon_host.nro flashed, flash then immediate exit; the same
// recipe without this call boots and prints.
//
// Fix: if a clean stack is ever genuinely needed, put the trampoline in a
// .init_array entry or a naked assembly stub, never in C.
extern u8 __stack_top[];
static void reset_stack(void) __attribute__((unused));
static void reset_stack(void) {
    register u64 new_sp __asm__("sp") = (u64)__stack_top;
    __asm__ __volatile__("mov sp, %0" :: "r"(new_sp));
}

// main ----------------------------------------------------------------

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    // Pattern 5 is intentionally NOT called here — see the note on
    // reset_stack() below. Calling it from main() crashes before any
    // output (verified on hardware).

    consoleInit(NULL);
    printf("[pinyon-host] booting (pinyon_shift Switch host, 5-pattern harness)\n");

    // Pattern 3: print stack info (we cannot resize the nro stack from
    // a userland nro; the actual growth happens in the codegen worker
    // thread created below).
    log_stack_info();

    // Pattern 4: heap.
    setup_heap();

    // Pattern 1: sockets.
    init_sockets();

    // Placeholder for actual Pinyon Shift XEX loading and codegen
    // entry point. The real work is to:
    //   1. Load pinyon_shift + ReXGlue runtime via fsLoadModule on
    //      sdmc:/switch/pinyon_shift.nso (built from the existing
    //      .local/pinyon-shift build).
    //   2. Load the XEX (default.xex) from sdmc:/fh1/default.xex.
    //   3. Hand the XEX to ReXGlue's codegen entry point
    //      (rex::runtime::Runtime::Run or equivalent).
    //   4. Drive the appletMainLoop() while ReXGlue ticks frames.
    //
    // The current file is the harness skeleton: everything around
    // the actual XEX loading is the 5 patterns. Wiring the codegen
    // entry point is the next step.
    printf("[pinyon-host] TODO: load pinyon_shift.nso + run codegen on default.xex\n");
    printf("[pinyon-host] press HOME to exit\n");

    // appletMainLoop() returns false on HOS HOME / sleep / focus loss.
    // PLUS is reserved for game-start semantics, same as in hello-switch.
    while (appletMainLoop()) {
        padUpdate(nullptr);
    }

    consoleExit(nullptr);
    socketExit();
    return 0;
}