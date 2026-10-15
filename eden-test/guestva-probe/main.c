/* guestva-probe -- can a Switch title reserve UNCOMMITTED guest address space at
 * an arbitrary virtual address, and does it get a catchable fault there?
 *
 * These are the two things the demand-paging plan for the 4.5 GiB guest arena
 * depends on, and neither is documented anywhere.  Both are cheap to measure
 * and fatal to the plan if the answer is no, so measure them before building
 * anything.
 *
 * Why a standalone NRO and not a checkpoint inside fh1-switch: the real NRO is
 * 77 MB of AArch64-compiled guest code, so any fault inside it is
 * indistinguishable from a port bug.  This program touches nothing but the
 * addresses under test, so every fault is ours by construction.
 *
 * Results go to sdmc:/probe.log, flushed per line.  Slow logging is irrelevant
 * at this size.
 *
 * Portability notes, all learned the hard way against devkitPro's newlib:
 *   - no <ucontext.h> exists for aarch64 here
 *   - newlib's siginfo_t is the waitpid flavour and carries no si_addr, so the
 *     handler uses g_target (set by the test before the store) instead
 *   - sigaction() is not reliably available; signal() is
 *   - this is C, not C++: no std:: prefixes
 */

#include <switch.h>

#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE* g_log = NULL;

static void L(const char*fmt, ...) {
  if (g_log == NULL) {
    g_log = fopen("sdmc:/probe.log", "w");
    if (g_log == NULL) return;
  }
  va_list ap;
  va_start(ap, fmt);
  vfprintf(g_log, fmt, ap);
  va_end(ap);
  fputc('\n', g_log);
  fflush(g_log);
}

static volatile unsigned g_faults = 0;
static uintptr_t g_target = 0;   /* address the test is about to touch */
static uintptr_t g_backed = 0;   /* pages this handler managed to back */
static const char *g_stage = "(none)";

/* Back the page the test was aiming at with a real page, then return so the
 * faulting instruction retries.  If the retry succeeds, demand paging works. */
static void segv_handler(int sig) {
  g_faults++;
  const uintptr_t page = g_target & ~(uintptr_t)0xFFF;
  void *src = aligned_alloc(0x1000, 0x1000);
  if (src != NULL) memset(src, 0xAB, 0x1000);
  if (src == NULL) {
    L("    handler(sig=%d): no host page available (stage=%s)", sig, g_stage);
    exit(70);
  }
  const Result r = svcMapMemory((void *)page, src, 0x1000);
  if (R_SUCCEEDED(r)) {
    g_backed++;
    L("    handler(sig=%d): fault while %s -> svcMapMemory(%p, src, 0x1000) OK,"
      " returning to retry",
      sig, g_stage, (void *)page);
  } else {
    L("    handler(sig=%d): fault while %s -> svcMapMemory(%p) FAILED rc=%d;"
      " cannot back this page",
      sig, g_stage, (void *)page, r);
    exit(71);
  }
}

struct Probe {
  const char *name;
  uintptr_t addr;
};


/* The runtime wants its 4.5 GiB arena based at or above 4 GiB, so the
 * interesting range starts there.  0x1MiB is included as a control: it is
 * inside the title heap, so it should already be mapped. */
static const struct Probe kProbes[] = {
    {"guest+0x00100000  1MiB",  0x0000000000100000ull},
    {"guest+0x100000000  4GiB", 0x0000000100000000ull},
    {"guest+0x120000000  4.5G", 0x0000000120000000ull},
    {"guest+0x200000000  8GiB", 0x0000000200000000ull},
    {"guest+0x400000000 16GiB", 0x0000000400000000ull},
    {"guest+0x1000000000 64G", 0x0000001000000000ull},
    {"guest+0x4000000000  1T",  0x0000004000000000ull},
};

int main(int argc, char **argv) {
  (void)argc;
  (void)argv;

  g_log = fopen("sdmc:/probe.log", "w");
  if (g_log == NULL) return 2;

  L("=== guestva-probe ===");

  /* 1. Real contiguous ceiling for this title, measured by stepping down. */
  {
    static const size_t kLadder[] = {0x120001000ull, 0x100001000ull, 0x80001000ull,
                                     0x40001000ull,   0x20001000ull,  0x10001000ull};
    for (size_t i = 0; i < sizeof(kLadder) / sizeof(kLadder[0]); ++i) {
      void *p = aligned_alloc(0x1000, kLadder[i]);
      L("  ladder 0x%010zx -> %s", kLadder[i], p ? "OK" : "FAIL");
      if (p != NULL) {
        L("  => max contiguous = 0x%zx (%zu MiB)", kLadder[i], kLadder[i] / (1024 * 1024));
        break;
      }
    }
  }

  /* 2. Can the title catch a fault at all? */
  if (signal(SIGSEGV, segv_handler) == SIG_ERR) {
    L("signal(SIGSEGV) FAILED -- the title cannot observe faults");
    fclose(g_log);
    return 3;
  }
  L("signal(SIGSEGV) installed");
  L("");

  /* 3. For each candidate: fault, let the handler back the page, read back.
   *    A success means demand paging is possible at that address. */
  for (size_t i = 0; i < sizeof(kProbes) / sizeof(kProbes[0]); ++i) {
    const unsigned before = g_faults;
    volatile unsigned char *p = (volatile unsigned char *)kProbes[i].addr;
    L("probe %s @ %p", kProbes[i].name, (void *)kProbes[i].addr);

    /* svcMapMemory directly, with no fault involved.  If this works the
     * address is placeable, and the question becomes only how to learn that a
     * page is needed -- which SIGSEGV would have answered, but see below. */
    {
      void *src = aligned_alloc(0x1000, 0x1000);
      if (src != NULL) memset(src, 0x5C, 0x1000);
      const Result mr =
          src ? svcMapMemory((void *)kProbes[i].addr, src, 0x1000) /*invalid*/ : -1;
      L("    svcMapMemory(0x1000 @ %p) -> rc=%d", (void *)kProbes[i].addr, mr);
    }

    /* Poison the target so a silent drop is distinguishable from a real write. */
    g_target = kProbes[i].addr;
    g_stage = "poisoning the page with 0x11";
    for (unsigned k = 0; k < 0x1000; k += 0x100) p[k] = 0x11;

    g_stage = "storing 0x5A to the probe address";
    *p = 0x5A; /* the store under test */
    g_stage = "(after the store)";

    const unsigned char readback = *p;
    L("    faults=%u  readback=0x%02X  (0x5A kept == real memory;"
      " 0x11 == write silently dropped; 0x00 == never written)",
      g_faults - before, (unsigned)readback);
    L("");
  }

  L("total faults delivered: %u", g_faults);
  L("pages backed by svcMapMemory: %u", (unsigned)g_backed);
  L("");

  /* 4. Aliasing.  This is the one property the segmented-on-demand design cannot
   *    do without: rexglue's views 3 and 4 share 256 MiB, and views 2/5/6/7/8
   *    share 512 MiB, because on a real Xbox 360 the guest physical arena is
   *    visible at several virtual addresses.  If svcMapMemory can only give each
   *    guest address its own private page, guest physical memory is broken and
   *    the whole plan collapses.
   *
   *    So: map ONE host page at two guest addresses, write through the first,
   *    read through the second. */
  L("=== aliasing test: can one host buffer back two guest addresses? ===");
  L("rexglue needs this: guest physical memory is 1:1 with windows at 0x0,");
  L("0xA0000000, 0xC0000000, 0xE0000000 and 0x100000000, all the same 512 MiB.");
  L("");
  {
    const uintptr_t x1 = 0x0000001000000000ull; /* 256 GiB      */
    const uintptr_t x2 = 0x0000001000010000ull; /* 256 GiB+64K  */
    const uintptr_t x3 = 0x0000001000020000ull; /* 256 GiB+128K */
    void *s1 = aligned_alloc(0x1000, 0x1000);
    void *s2 = aligned_alloc(0x1000, 0x1000);
    void *s3 = aligned_alloc(0x1000, 0x1000);
    if (s1) memset(s1, 0x11, 0x1000);
    if (s2) memset(s2, 0x22, 0x1000);
    if (s3) memset(s3, 0x33, 0x1000);

    L("  1) s1 -> %p        rc=%d", (void *)x1, svcMapMemory((void *)x1, s1, 0x1000));
    L("  2) s1 -> %p  (SAME source again)", (void *)x2,
      svcMapMemory((void *)x2, s1, 0x1000));
    L("  3) s2 -> %p  (fresh source, address from step 2)", (void *)x2,
      svcMapMemory((void *)x2, s2, 0x1000));
    L("  4) s1+0x100 -> %p (same buffer, sub-page offset)", (void *)x3,
      svcMapMemory((void *)x3, (char *)s1 + 0x100, 0x1000));
    L("");
    L("  read back: x1 = 0x%02X (s1)   x2 = 0x%02X (s2)",
      (unsigned)*(volatile unsigned char *)x1, (unsigned)*(volatile unsigned char *)x2);
    L("");
    L("  verdict: if step 2 failed but step 3 succeeded, svcMapMemory allows");
    L("  exactly ONE mapping per host buffer, and rexglue's aliasing physical");
    L("  arena cannot be reproduced with it.");
  }

  L("");
  L("=== CLEAN aliasing test: virgin addresses, virgin buffer ===");
  L("Everything above reused addresses an earlier part of this program had");
  L("already mapped, which is what made the first two alias tests unreadable.");
  L("");
  L("  Address range note: a first attempt of this block used 2 TiB and the");
  L("  process died with 0xC0000005 before printing step 1 -- svcMapMemory past");
  L("  the placeable range faults hard instead of returning an error. The 32 GiB");
  L("  region below is inside the range already verified working (1 MiB..1 TiB).");
  {
    const uintptr_t A = 0x0000000800000000ull; /* 32 GiB      */
    const uintptr_t B = 0x0000000800010000ull; /* 32 GiB+64K  */
    const uintptr_t C = 0x0000000800020000ull; /* 32 GiB+128K */
    void *s = aligned_alloc(0x1000, 0x1000);
    void *s2 = aligned_alloc(0x1000, 0x1000);
    if (s) memset(s, 0x11, 0x1000);
    if (s2) memset(s2, 0x22, 0x1000);

    L("  step 1  s  -> A rc=%d   (first mapping of s; must succeed)", svcMapMemory((void *)A, s, 0x1000));
    L("  step 2  s  -> B rc=%d   (SECOND mapping of the SAME buffer)", svcMapMemory((void *)B, s, 0x1000));
    L("  step 3  s2 -> B rc=%d   (control: is B actually free?)", svcMapMemory((void *)B, s2, 0x1000));
    L("  step 4  s  -> C rc=%d   (third mapping of s, virgin address)", svcMapMemory((void *)C, s, 0x1000));
    L("");
    L("  read back: A=0x%02X  B=0x%02X  C=0x%02X   (s filled 0x11, s2 filled 0x22)",
      (unsigned)*(volatile unsigned char *)A, (unsigned)*(volatile unsigned char *)B,
      (unsigned)*(volatile unsigned char *)C);
    L("");
    L("  INTERPRET: step 2 fails + step 3 succeeds  => restriction is on the");
    L("  SOURCE: one host buffer, at most one mapping.  Then rexglue's aliasing");
    L("  physical arena (one 512 MiB visible at 5 guest addresses) is NOT");
    L("  reproducible with svcMapMemory.");
  }

  L("DONE");
  fclose(g_log);
  return 0;
}

