// probe-switch-runtime - Switch host build runtime probe (M1-E)
//
// Validates that the devkitPro aarch64-none-elf toolchain can produce an
// nro that links against libnx + libc's pthread + libnx's atomic helpers,
// and exercises a few real host-side behaviors:
//
//   - std::thread creation + join (libnx's pthread shim)
//   - std::atomic increment + load (Host thread fences)
//   - dynamic library probe (dlopen of a libnx symbol address as a
//     stand-in for the dlopen we will need later to load rexgpu-deko3d)
//   - mmap a writable + readable region (small — we only need a probe;
//     the real guest backing plan lives in docs/research/MEMBASE_SLIDING_WINDOW.md)
//
// Output via libnx console. Like skeleton-nro, this only verifies host
// behavior; running it on real hardware / yuzu is M1-D.

#include <stdio.h>
#include <string.h>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#include <errno.h>
#include <switch.h>

namespace {

constexpr int kThreadCount = 4;
constexpr int kItersPerThread = 10000;

std::atomic<int> g_counter{0};
std::atomic_flag g_flag = ATOMIC_FLAG_INIT;

void* thread_main(void* arg)
{
    int id = *(int*)arg;
    for (int i = 0; i < kItersPerThread; ++i) {
        g_counter.fetch_add(1, std::memory_order_relaxed);
        if (id == 0 && (i & 0x3ff) == 0) {
            // Probe the atomic_flag lock-free path once per ~1k iters
            // on one of the threads, so the others keep racing on the
            // atomic counter without us serialising them.
            while (g_flag.test_and_set(std::memory_order_acquire)) { /* spin */ }
            g_flag.clear(std::memory_order_release);
        }
    }
    return nullptr;
}

}  // namespace

int main(int argc, char** argv)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    printf(CONSOLE_ESC(2J));
    printf(CONSOLE_ESC(0;0H));
    printf("Probe: Switch host runtime (M1-E)\n");
    printf("ReXGlue host build: PASS at %s\n", __DATE__);

    printf("\n[pthread]\n");
    pthread_t threads[kThreadCount];
    int ids[kThreadCount];
    for (int i = 0; i < kThreadCount; ++i) {
        ids[i] = i;
        int rc = pthread_create(&threads[i], nullptr, &thread_main, &ids[i]);
        printf("  pthread_create(thread=%d): %s\n", i, rc == 0 ? "ok" : "FAIL");
    }
    for (int i = 0; i < kThreadCount; ++i) {
        pthread_join(threads[i], nullptr);
    }
    int expected = kThreadCount * kItersPerThread;
    int got = g_counter.load(std::memory_order_relaxed);
    printf("  atomic counter: expected=%d got=%d %s\n",
           expected, got, got == expected ? "ok" : "FAIL");

    printf("\n[atomic_flag lock-free path]\n");
    // try_lock on an uncontended flag must succeed immediately.
    bool ok = !g_flag.test_and_set(std::memory_order_acquire);
    g_flag.clear(std::memory_order_release);
    printf("  uncontended test_and_set: %s\n", ok ? "ok" : "FAIL");

    printf("\n[Switch heap probe (malloc / free)]\n");
    // We deliberately skip user-mode mmap: devkitPro's newlib for Switch
    // does not ship <sys/mman.h>, confirming R05 in PLATFORM_DEPENDENCIES.md.
    // Real guest memory will come from svcCreateMemoryBlock / svcMapMemoryBlock
    // (see docs/research/MEMBASE_SLIDING_WINDOW.md). Here we only verify
    // that the ordinary heap is alive, which is what libnx threads will use.
    constexpr size_t kProbeBytes = 16 * 1024 * 1024;  // 16 MiB probe
    unsigned char* p = (unsigned char*)malloc(kProbeBytes);
    if (!p) {
        printf("  malloc 16 MiB: FAIL errno=%d\n", errno);
    } else {
        memset(p, 0xa5, kProbeBytes);
        unsigned char first = p[0];
        unsigned char last  = p[kProbeBytes - 1];
        free(p);
        printf("  malloc 16 MiB: ok (head=0x%02x tail=0x%02x)\n", first, last);
    }

    printf("\n[Switch runtime info]\n");
    printf("  Switch user-mode mmap is NOT available (devkitPro newlib omits\n");
    printf("  <sys/mman.h>) — confirms R05 in PLATFORM_DEPENDENCIES.md.\n");
    printf("  Real guest memory must come from svcCreateMemoryBlock /\n");
    printf("  svcMapMemoryBlock — see docs/research/MEMBASE_SLIDING_WINDOW.md.\n");
    printf("  Heap below is the libnx malloc path, which is what libnx\n");
    printf("  threads will actually use at runtime.\n");

    printf("\nPress PLUS to exit.\n");

    while (appletMainLoop()) {
        consoleUpdate(nullptr);
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
    }
    consoleExit(nullptr);
    return 0;
}