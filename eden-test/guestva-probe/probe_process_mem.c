/* probe_process_mem.c -- FH1-Switch M2 v2 hardware/emulator capability probe.
 *
 * Supersedes the negative conclusions of guestva-probe v1 (main.c), which only
 * tested svcMapMemory (SVC 0x04) and POSIX signal(SIGSEGV):
 *   1. Tests whether svcMapProcessMemory (SVC 0x74) with envGetOwnProcessHandle()
 *      allows mapping ONE backing page into FIVE simultaneous Xbox 360 physical
 *      mirror views (+0x0, +0xA0000000, +0xC0000000, +0xE0000000, +0x100000000)
 *      inside a reserved 4.5 GiB virtual window (requires Title Takeover).
 *   2. Tests whether svcSetProcessMemoryPermission (SVC 0x73) supports marking
 *      mapped pages Perm_R for write-watch and restoring Perm_Rw on fault.
 *   3. Tests whether Horizon OS user-mode exception delivery
 *      (__libnx_exception_entry + svcReturnFromException) works for demand-paging
 *      fault-in and write-watch recovery.
 *   4. Tests NEON register (q0-q31) bit-for-bit integrity across a recoverable
 *      fault while the C exception handler intentionally clobbers SIMD regs.
 *
 * Output: sdmc:/probe_v2.log (flushed per line).
 */

#include <switch.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct __attribute__((aligned(16))) Fh1ExceptionFrame {
    uint32_t error_desc;
    uint32_t slot_id;
    uint64_t reserved;
    uint64_t x[29];
    uint64_t fp;
    uint64_t lr;
    uint64_t sp;
    uint64_t pc;
    uint64_t padding;
    uint8_t  q[32][16];
    uint32_t pstate;
    uint32_t afsr0;
    uint32_t afsr1;
    uint32_t esr;
    uint64_t far;
} Fh1ExceptionFrame;

_Static_assert(offsetof(Fh1ExceptionFrame, x)      == 0x010, "x offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, fp)     == 0x0F8, "fp offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, lr)     == 0x100, "lr offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, sp)     == 0x108, "sp offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, pc)     == 0x110, "pc offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, q)      == 0x120, "q offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, pstate) == 0x320, "pstate offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, esr)    == 0x32C, "esr offset mismatch");
_Static_assert(offsetof(Fh1ExceptionFrame, far)    == 0x330, "far offset mismatch");

static FILE* g_log = NULL;

static void L(const char* fmt, ...) {
    if (!g_log) {
        g_log = fopen("sdmc:/probe_v2.log", "w");
        if (!g_log) return;
    }
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static Handle own_proc_handle(void) {
    Handle h = envGetOwnProcessHandle();
    return h ? h : CUR_PROCESS_HANDLE;
}

/* Shared state between test cases and fh1_exception_handler */
enum FaultMode {
    FAULT_MODE_NONE        = 0,
    FAULT_MODE_DEMAND_MAP  = 1,
    FAULT_MODE_WRITE_WATCH = 2,
};

static volatile int       g_fault_mode    = FAULT_MODE_NONE;
static volatile uintptr_t g_expected_page = 0;
static void*              g_backing_page  = NULL;
static volatile uint32_t  g_fault_count   = 0;
static volatile uint64_t  g_last_far      = 0;
static volatile uint32_t  g_last_esr      = 0;
static volatile Result    g_last_svc_rc   = 0;

/* Deliberately overwrite all 32 NEON registers inside C handler context so that
 * if exception_entry_neon.s fails to restore q0..q31, the test catches it! */
static __attribute__((noinline)) void clobber_all_neon_regs(void) {
    __asm__ volatile(
        "movi v0.16b,  #0xDD\n" "movi v1.16b,  #0xDD\n"
        "movi v2.16b,  #0xDD\n" "movi v3.16b,  #0xDD\n"
        "movi v4.16b,  #0xDD\n" "movi v5.16b,  #0xDD\n"
        "movi v6.16b,  #0xDD\n" "movi v7.16b,  #0xDD\n"
        "movi v8.16b,  #0xDD\n" "movi v9.16b,  #0xDD\n"
        "movi v10.16b, #0xDD\n" "movi v11.16b, #0xDD\n"
        "movi v12.16b, #0xDD\n" "movi v13.16b, #0xDD\n"
        "movi v14.16b, #0xDD\n" "movi v15.16b, #0xDD\n"
        "movi v16.16b, #0xDD\n" "movi v17.16b, #0xDD\n"
        "movi v18.16b, #0xDD\n" "movi v19.16b, #0xDD\n"
        "movi v20.16b, #0xDD\n" "movi v21.16b, #0xDD\n"
        "movi v22.16b, #0xDD\n" "movi v23.16b, #0xDD\n"
        "movi v24.16b, #0xDD\n" "movi v25.16b, #0xDD\n"
        "movi v26.16b, #0xDD\n" "movi v27.16b, #0xDD\n"
        "movi v28.16b, #0xDD\n" "movi v29.16b, #0xDD\n"
        "movi v30.16b, #0xDD\n" "movi v31.16b, #0xDD\n"
        ::: "v0","v1","v2","v3","v4","v5","v6","v7",
            "v8","v9","v10","v11","v12","v13","v14","v15",
            "v16","v17","v18","v19","v20","v21","v22","v23",
            "v24","v25","v26","v27","v28","v29","v30","v31"
    );
}

int fh1_exception_handler(void* raw_frame) {
    Fh1ExceptionFrame* f = (Fh1ExceptionFrame*)raw_frame;
    uintptr_t fault_page = (uintptr_t)(f->far & ~(uint64_t)0xFFFULL);
    g_last_far = f->far;
    g_last_esr = f->esr;

    if (g_fault_mode == FAULT_MODE_NONE || fault_page != g_expected_page) {
        return 0; /* unhandled -> abort */
    }

    clobber_all_neon_regs();

    Result rc = 0;
    if (g_fault_mode == FAULT_MODE_DEMAND_MAP) {
        rc = svcMapProcessMemory((void*)fault_page, own_proc_handle(),
                                 (u64)(uintptr_t)g_backing_page, 0x1000);
    } else if (g_fault_mode == FAULT_MODE_WRITE_WATCH) {
        rc = svcSetProcessMemoryPermission(own_proc_handle(),
                                           (u64)fault_page, 0x1000, Perm_Rw);
    }

    g_last_svc_rc = rc;
    g_fault_count++;
    return R_SUCCEEDED(rc) ? 1 : 0;
}

/* Load deterministic distinct patterns into q0..q31, trigger one load/store to
 * `target`, then snapshot q0..q31 into `after` for bit-exact verification. */
static __attribute__((noinline)) uint8_t touch_while_holding_neon(
    volatile uint8_t* target, bool is_write, uint8_t write_val,
    const uint8_t before[32][16], uint8_t after[32][16])
{
    uint8_t read_val = 0;
    __asm__ volatile(
        "ldp q0,  q1,  [%[b], #0x000]\n"
        "ldp q2,  q3,  [%[b], #0x020]\n"
        "ldp q4,  q5,  [%[b], #0x040]\n"
        "ldp q6,  q7,  [%[b], #0x060]\n"
        "ldp q8,  q9,  [%[b], #0x080]\n"
        "ldp q10, q11, [%[b], #0x0A0]\n"
        "ldp q12, q13, [%[b], #0x0C0]\n"
        "ldp q14, q15, [%[b], #0x0E0]\n"
        "ldp q16, q17, [%[b], #0x100]\n"
        "ldp q18, q19, [%[b], #0x120]\n"
        "ldp q20, q21, [%[b], #0x140]\n"
        "ldp q22, q23, [%[b], #0x160]\n"
        "ldp q24, q25, [%[b], #0x180]\n"
        "ldp q26, q27, [%[b], #0x1A0]\n"
        "ldp q28, q29, [%[b], #0x1C0]\n"
        "ldp q30, q31, [%[b], #0x1E0]\n"
        "cbnz %w[wr], 1f\n"
        "ldrb %w[rv], [%[ptr]]\n"
        "b 2f\n"
        "1:\n"
        "strb %w[wv], [%[ptr]]\n"
        "ldrb %w[rv], [%[ptr]]\n"
        "2:\n"
        "stp q0,  q1,  [%[a], #0x000]\n"
        "stp q2,  q3,  [%[a], #0x020]\n"
        "stp q4,  q5,  [%[a], #0x040]\n"
        "stp q6,  q7,  [%[a], #0x060]\n"
        "stp q8,  q9,  [%[a], #0x080]\n"
        "stp q10, q11, [%[a], #0x0A0]\n"
        "stp q12, q13, [%[a], #0x0C0]\n"
        "stp q14, q15, [%[a], #0x0E0]\n"
        "stp q16, q17, [%[a], #0x100]\n"
        "stp q18, q19, [%[a], #0x120]\n"
        "stp q20, q21, [%[a], #0x140]\n"
        "stp q22, q23, [%[a], #0x160]\n"
        "stp q24, q25, [%[a], #0x180]\n"
        "stp q26, q27, [%[a], #0x1A0]\n"
        "stp q28, q29, [%[a], #0x1C0]\n"
        "stp q30, q31, [%[a], #0x1E0]\n"
        : [rv] "=&r"(read_val)
        : [b] "r"(before), [a] "r"(after), [ptr] "r"(target),
          [wr] "r"((uint32_t)is_write), [wv] "r"((uint32_t)write_val)
        : "memory",
          "v0","v1","v2","v3","v4","v5","v6","v7",
          "v8","v9","v10","v11","v12","v13","v14","v15",
          "v16","v17","v18","v19","v20","v21","v22","v23",
          "v24","v25","v26","v27","v28","v29","v30","v31"
    );
    return read_val;
}

static int count_corrupted_neon(const uint8_t before[32][16], const uint8_t after[32][16]) {
    int bad = 0;
    for (int i = 0; i < 32; ++i) {
        if (memcmp(before[i], after[i], 16) != 0) {
            L("    NEON MISMATCH q%d: exp=%02X%02X.. got=%02X%02X..",
              i, before[i][0], before[i][1], after[i][0], after[i][1]);
            bad++;
        }
    }
    return bad;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    L("=== guestva-probe v2 (SVC 0x74 ProcessMemory + NEON-safe Exception) ===");

    /* 0. Environment & Title Takeover check */
    AppletType atype = appletGetAppletType();
    u64 alias_base = 0, alias_size = 0, aslr_base = 0, aslr_size = 0, total_mem = 0;
    svcGetInfo(&alias_base, InfoType_AliasRegionAddress, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&alias_size, InfoType_AliasRegionSize,    CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&aslr_base,  InfoType_AslrRegionAddress,  CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&aslr_size,  InfoType_AslrRegionSize,     CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&total_mem,  InfoType_TotalMemorySize,    CUR_PROCESS_HANDLE, 0);

    L("AppletType = %d (%s)", (int)atype,
      atype == AppletType_Application ? "Application / Title Takeover" : "NON-Application (Applet)");
    L("OwnProcessHandle = 0x%08X (env=0x%08X)", (unsigned)own_proc_handle(),
      (unsigned)envGetOwnProcessHandle());
    L("AliasRegion = 0x%016llX + 0x%llX (%llu MiB)",
      (unsigned long long)alias_base, (unsigned long long)alias_size,
      (unsigned long long)(alias_size >> 20));
    L("AslrRegion  = 0x%016llX + 0x%llX (%llu MiB)",
      (unsigned long long)aslr_base, (unsigned long long)aslr_size,
      (unsigned long long)(aslr_size >> 20));
    L("TotalMem    = %llu MiB", (unsigned long long)(total_mem >> 20));
    L("");

    /* 1. Reserve a 4.5 GiB virtual window inside ASLR space (2 MiB aligned,
     * matching fh1nx.nro 0x69834c) for 5 guest views */
    const size_t kWindowSize = 0x120000000ULL; /* 4.5 GiB */
    virtmemLock();
    void* win_base = virtmemFindAslr(kWindowSize, 0x200000);
    if (!win_base) {
        win_base = virtmemFindCodeMemory(kWindowSize, 0x200000);
    }
    VirtmemReservation* resv = NULL;
    if (win_base) {
        resv = virtmemAddReservation(win_base, kWindowSize);
    }
    virtmemUnlock();

    L("[Test 1] Reserve 4.5 GiB guest window: base=%p resv=%p -> %s",
      win_base, (void*)resv, (win_base && resv) ? "PASS" : "FAIL");
    if (!win_base || !resv) {
        L("  Cannot reserve 4.5 GiB window (Title Takeover / forwarder NSP required).");
        fclose(g_log);
        return 1;
    }

    /* 2. Test SVC 0x74 (svcMapProcessMemory) 5-view simultaneous aliasing */
    L("");
    L("[Test 2] svcMapProcessMemory (SVC 0x74) 5-view simultaneous aliasing");
    const uint64_t kMirrorOffsets[5] = {
        0x000000000ULL, /* virtual physical view 0 */
        0x0A0000000ULL, /* physical 0xA0000000 */
        0x0C0000000ULL, /* physical 0xC0000000 */
        0x0E0000000ULL, /* physical 0xE0000000 */
        0x100000000ULL, /* physical_membase (4 GiB) */
    };
    const size_t kAliasSize = 0x10000; /* 64 KiB */
    void* backing = aligned_alloc(0x1000, kAliasSize);
    if (!backing) {
        L("  FAIL: aligned_alloc(64 KiB) returned NULL");
        goto cleanup_resv;
    }
    memset(backing, 0x11, kAliasSize);

    bool alias_ok = true;
    int mapped_views = 0;
    for (int i = 0; i < 5; ++i) {
        void* dst = (uint8_t*)win_base + kMirrorOffsets[i] + 0x10000;
        Result rc = svcMapProcessMemory(dst, own_proc_handle(),
                                        (u64)(uintptr_t)backing, kAliasSize);
        L("  view[%d] dst=%p <- backing=%p rc=0x%08X", i, dst, backing, (unsigned)rc);
        if (R_FAILED(rc)) {
            alias_ok = false;
            break;
        }
        mapped_views++;
    }

    if (alias_ok) {
        volatile uint8_t* v0 = (volatile uint8_t*)win_base + kMirrorOffsets[0] + 0x10000;
        volatile uint8_t* v1 = (volatile uint8_t*)win_base + kMirrorOffsets[1] + 0x10000;
        volatile uint8_t* v2 = (volatile uint8_t*)win_base + kMirrorOffsets[2] + 0x10000;
        volatile uint8_t* v3 = (volatile uint8_t*)win_base + kMirrorOffsets[3] + 0x10000;
        volatile uint8_t* v4 = (volatile uint8_t*)win_base + kMirrorOffsets[4] + 0x10000;

        *v0 = 0xA5;
        uint8_t rA[5] = { *v0, *v1, *v2, *v3, *v4 };
        *v4 = 0x5A;
        uint8_t rB[5] = { *v0, *v1, *v2, *v3, *v4 };

        L("  write v0=0xA5 -> readbacks: %02X %02X %02X %02X %02X",
          rA[0], rA[1], rA[2], rA[3], rA[4]);
        L("  write v4=0x5A -> readbacks: %02X %02X %02X %02X %02X",
          rB[0], rB[1], rB[2], rB[3], rB[4]);

        for (int i = 0; i < 5; ++i) {
            if (rA[i] != 0xA5 || rB[i] != 0x5A) alias_ok = false;
        }
    }
    L("  => Test 2 (5-view aliasing): %s", alias_ok ? "PASS" : "FAIL");

    /* 3. Test SVC 0x73 (svcSetProcessMemoryPermission) + write-watch fault + NEON */
    uint8_t neon_before[32][16];
    uint8_t neon_after[32][16];
    for (int r = 0; r < 32; ++r) {
        for (int b = 0; b < 16; ++b) {
            neon_before[r][b] = (uint8_t)((r * 17 + b * 13 + 0x21) & 0xFF);
        }
    }

    if (alias_ok) {
        L("");
        L("[Test 3] svcSetProcessMemoryPermission (SVC 0x73) + Write-Watch + NEON");
        uintptr_t watch_page = (uintptr_t)win_base + kMirrorOffsets[0] + 0x10000;
        Result prc = svcSetProcessMemoryPermission(own_proc_handle(),
                                                   (u64)watch_page, 0x1000, Perm_R);
        L("  svcSetProcessMemoryPermission(Perm_R) rc=0x%08X", (unsigned)prc);
        if (R_SUCCEEDED(prc)) {
            g_fault_count = 0;
            g_last_far = 0;
            g_last_svc_rc = 0;
            g_expected_page = watch_page;
            g_fault_mode = FAULT_MODE_WRITE_WATCH;

            memset(neon_after, 0, sizeof(neon_after));
            uint8_t rb = touch_while_holding_neon((volatile uint8_t*)watch_page,
                                                  true, 0x7E, neon_before, neon_after);
            g_fault_mode = FAULT_MODE_NONE;

            int neon_bad = count_corrupted_neon(neon_before, neon_after);
            L("  faults=%u far=0x%016llX esr=0x%08X svc_rc=0x%08X readback=0x%02X neon_bad=%d",
              (unsigned)g_fault_count, (unsigned long long)g_last_far,
              (unsigned)g_last_esr, (unsigned)g_last_svc_rc, (unsigned)rb, neon_bad);
            L("  => Test 3 (Write-Watch + NEON): %s",
              (g_fault_count == 1 && rb == 0x7E && neon_bad == 0) ? "PASS" : "FAIL");
        } else {
            L("  => Test 3: SVC 0x73 unsupported (fallback to unmap/remap mode needed)");
        }
    }

    /* Unmap Test 2 views cleanly */
    for (int i = 0; i < mapped_views; ++i) {
        void* dst = (uint8_t*)win_base + kMirrorOffsets[i] + 0x10000;
        Result urc = svcUnmapProcessMemory(dst, own_proc_handle(),
                                           (u64)(uintptr_t)backing, kAliasSize);
        if (R_FAILED(urc)) {
            L("  WARN: svcUnmapProcessMemory view[%d] rc=0x%08X", i, (unsigned)urc);
        }
    }
    free(backing);

    /* 4. Test Demand-Paging Fault-In + NEON preservation on unmapped guest page */
    L("");
    L("[Test 4] Demand-Paging Fault-In (SVC 0x74 inside __libnx_exception_entry) + NEON");
    void* dp_backing = aligned_alloc(0x1000, 0x1000);
    if (dp_backing) {
        memset(dp_backing, 0xC3, 0x1000);
        uintptr_t dp_page = (uintptr_t)win_base + 0x200000;
        g_backing_page  = dp_backing;
        g_expected_page = dp_page;
        g_fault_count   = 0;
        g_last_far      = 0;
        g_last_svc_rc   = 0;
        g_fault_mode    = FAULT_MODE_DEMAND_MAP;

        memset(neon_after, 0, sizeof(neon_after));
        uint8_t rb = touch_while_holding_neon((volatile uint8_t*)dp_page,
                                              false, 0, neon_before, neon_after);
        g_fault_mode = FAULT_MODE_NONE;

        int neon_bad = count_corrupted_neon(neon_before, neon_after);
        L("  faults=%u far=0x%016llX esr=0x%08X svc_rc=0x%08X readback=0x%02X neon_bad=%d",
          (unsigned)g_fault_count, (unsigned long long)g_last_far,
          (unsigned)g_last_esr, (unsigned)g_last_svc_rc, (unsigned)rb, neon_bad);
        L("  => Test 4 (Demand-Paging + NEON): %s",
          (g_fault_count == 1 && rb == 0xC3 && neon_bad == 0) ? "PASS" : "FAIL");

        svcUnmapProcessMemory((void*)dp_page, own_proc_handle(),
                              (u64)(uintptr_t)dp_backing, 0x1000);
        free(dp_backing);
    } else {
        L("  FAIL: aligned_alloc(4 KiB) returned NULL");
    }

cleanup_resv:
    virtmemLock();
    virtmemRemoveReservation(resv);
    virtmemUnlock();

    L("");
    L("DONE");
    fclose(g_log);
    return 0;
}
