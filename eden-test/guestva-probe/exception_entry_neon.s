// SPDX-License-Identifier: BSD-3-Clause
// exception_entry_neon.s -- Horizon OS user-mode exception trampoline with
// full NEON (q0-q31) + GPR (x0-x30) preservation across recoverable faults.
//
// Why this exists (FH1-Switch M2):
//   1. Horizon OS delivers memory aborts (demand paging, MMIO traps, write
//      watches) to __libnx_exception_entry, NOT POSIX signal(SIGSEGV).
//   2. libnx's default __libnx_exception_entry saves q0-q31 only for crash
//      dumps and does NOT restore q0-q31 before svcReturnFromException(0).
//      Because any C/C++ handler uses SIMD registers, resuming a faulting
//      guest thread corrupts recompiled PPC VMX/FP state.
//   3. Reference audit (docs/research/FH1-NX-REFERENCE-AUDIT.md §1.1) proved
//      the two-phase resume pattern:
//        Phase 1 (fault): save kernel frame + x9-x29 + q0-q31 into a slot,
//                         redirect PC -> stage2_c_trampoline, SP -> slot stack,
//                         svcReturnFromException(0).
//        Phase 2 (C):     fh1_exception_handler(Fh1ExceptionFrame* f) runs on
//                         a 64 KiB stack (safe for mutexes & SVCs).
//                         Returns non-zero to resume, or 0 to abort.
//        Phase 3 (resume): restore x9-x29 from frame, hold frame ptr in x8,
//                         execute `udf #0x5245`. Phase 1 recognizes PC ==
//                         resume_udf, copies x0-x8/lr/sp/pc/pstate back into
//                         Horizon's kernel frame, restores q0-q31 directly
//                         into hardware registers, releases the slot, and
//                         calls svcReturnFromException(0).
//
// Struct layout of Fh1ExceptionFrame (size 0x340, stride 0x400 per slot):
//   +0x000: u32 error_desc
//   +0x004: u32 slot_id
//   +0x008: u32 fpcr
//   +0x00C: u32 fpsr
//   +0x010: u64 x[29]   (x0..x28, 0xE8 bytes -> +0x0F8)
//   +0x0F8: u64 fp      (x29)
//   +0x100: u64 lr      (x30)
//   +0x108: u64 sp
//   +0x110: u64 pc
//   +0x118: u64 padding
//   +0x120: u128 q[32]  (q0..q31, 0x200 bytes -> +0x320)
//   +0x320: u32 pstate
//   +0x324: u32 afsr0
//   +0x328: u32 afsr1
//   +0x32C: u32 esr
//   +0x330: u64 far

.section .bss
.align 4
g_exc_slot_locks:
    .space 8 * 4                  // 8 atomic u32 locks
.align 10
g_exc_frames:
    .space 8 * 1024               // 8 x 1 KiB Fh1ExceptionFrame slots
.align 12
g_exc_stacks:
    .space 8 * 65536              // 8 x 64 KiB handler stacks

.section .text.exception_entry, "ax", %progbits

// External C handler: int fh1_exception_handler(void* frame);
// Returns 1 if fault was handled and thread should resume; 0 otherwise.
.extern fh1_exception_handler

.global __libnx_exception_entry
.global fh1_neon_exception_trampoline_anchor
.type __libnx_exception_entry, %function
.type fh1_neon_exception_trampoline_anchor, %function
__libnx_exception_entry:
fh1_neon_exception_trampoline_anchor:
    // Entry from Horizon OS kernel:
    //   x0 = exception type (error_desc)
    //   x1 = Horizon ExceptionContext* (x0..x8 @ +0x00..+0x40, lr @ +0x48,
    //        sp @ +0x50, pc @ +0x58, pstate @ +0x60, afsr0/1/esr @ +0x64..+0x6C,
    //        far @ +0x70).
    //   x9..x29 and q0..q31 still hold the faulting thread's live values!
    cbz     x1, .Lexc_unhandled

    // Check if this is Phase 3 resume (`udf #0x5245` at .Lresume_udf).
    ldr     x2, [x1, #0x58]
    adrp    x3, .Lresume_udf
    add     x3, x3, :lo12:.Lresume_udf
    cmp     x2, x3
    b.eq    .Lphase3_resume

    // Phase 1: Acquire a free frame slot (0..7) without touching x9..x29 or q0..q31.
    adrp    x6, g_exc_slot_locks
    add     x6, x6, :lo12:g_exc_slot_locks
    mov     w7, wzr
.Lacquire_slot:
    add     x5, x6, x7, lsl #2
    ldaxr   w4, [x5]
    cbnz    w4, .Lnext_slot
    mov     w3, #1
    stlxr   w4, w3, [x5]
    cbz     w4, .Lgot_slot
    b       .Lacquire_slot
.Lnext_slot:
    clrex
    add     w7, w7, #1
    cmp     w7, #8
    b.lo    .Lacquire_slot
    mov     w7, wzr
    b       .Lacquire_slot

.Lgot_slot:
    // x2 = &g_exc_frames[slot_id]
    adrp    x2, g_exc_frames
    add     x2, x2, :lo12:g_exc_frames
    add     x2, x2, x7, lsl #10
    mov     x5, x2                // save frame base in x5

    // Header: error_desc (+0x00), slot_id (+0x04), fpcr (+0x08), fpsr (+0x0C)
    str     w0, [x2], #4
    str     w7, [x2], #4
    mrs     x3, fpcr
    str     w3, [x2], #4
    mrs     x3, fpsr
    str     w3, [x2], #4

    // Copy x0..x8 from kernel ctx (x1+0x00..0x40) into frame+0x10..0x50,
    // and replace kernel ctx x0 with frame pointer x5 so Stage 2 receives it.
    ldp     x3, x4, [x1]
    str     x5, [x1]              // Stage 2 arg0 (x0) = frame*
    stp     x3, x4, [x2], #16     // frame.x0, frame.x1
    ldp     x3, x4, [x1, #0x10]
    stp     x3, x4, [x2], #16     // frame.x2, frame.x3
    ldp     x3, x4, [x1, #0x20]
    stp     x3, x4, [x2], #16     // frame.x4, frame.x5
    ldp     x3, x4, [x1, #0x30]
    stp     x3, x4, [x2], #16     // frame.x6, frame.x7
    ldr     x3, [x1, #0x40]
    str     x3, [x2], #8          // frame.x8

    // Save live x9..x29 directly into frame+0x58..0xF8
    str     x9,  [x2], #8
    stp     x10, x11, [x2], #16
    stp     x12, x13, [x2], #16
    stp     x14, x15, [x2], #16
    stp     x16, x17, [x2], #16
    stp     x18, x19, [x2], #16
    stp     x20, x21, [x2], #16
    stp     x22, x23, [x2], #16
    stp     x24, x25, [x2], #16
    stp     x26, x27, [x2], #16
    stp     x28, x29, [x2], #16

    // Copy lr (+0x48), sp (+0x50), pc (+0x58), redirect sp & pc to Stage 2
    ldr     x3, [x1, #0x48]
    str     x3, [x2], #8          // frame.lr (+0x100)

    adrp    x4, g_exc_stacks
    add     x4, x4, :lo12:g_exc_stacks
    add     x6, x7, #1
    add     x4, x4, x6, lsl #16   // top of 64 KiB stack for this slot
    ldr     x3, [x1, #0x50]
    str     x4, [x1, #0x50]       // kernel_ctx.sp = slot_stack_top
    str     x3, [x2], #8          // frame.sp (+0x108)

    adrp    x4, .Lstage2_trampoline
    add     x4, x4, :lo12:.Lstage2_trampoline
    ldr     x3, [x1, #0x58]
    str     x4, [x1, #0x58]       // kernel_ctx.pc = .Lstage2_trampoline
    str     x3, [x2], #8          // frame.pc (+0x110)

    str     xzr, [x2], #8         // frame.padding (+0x118)

    // Save ALL 32 NEON registers q0..q31 into frame+0x120..0x31F
    stp     q0,  q1,  [x2], #32
    stp     q2,  q3,  [x2], #32
    stp     q4,  q5,  [x2], #32
    stp     q6,  q7,  [x2], #32
    stp     q8,  q9,  [x2], #32
    stp     q10, q11, [x2], #32
    stp     q12, q13, [x2], #32
    stp     q14, q15, [x2], #32
    stp     q16, q17, [x2], #32
    stp     q18, q19, [x2], #32
    stp     q20, q21, [x2], #32
    stp     q22, q23, [x2], #32
    stp     q24, q25, [x2], #32
    stp     q26, q27, [x2], #32
    stp     q28, q29, [x2], #32
    stp     q30, q31, [x2], #32

    // Copy pstate, afsr0, afsr1, esr (4 x u32) and far (u64)
    ldr     w3, [x1, #0x60]
    str     w3, [x2], #4
    ldr     w3, [x1, #0x64]
    str     w3, [x2], #4
    ldr     w3, [x1, #0x68]
    str     w3, [x2], #4
    ldr     w3, [x1, #0x6C]
    str     w3, [x2], #4
    ldr     x3, [x1, #0x70]
    str     x3, [x2], #8

    mov     w0, wzr
    svc     #0x28                 // svcReturnFromException(0) -> enters .Lstage2_trampoline
    b       .

// Phase 2: runs on the 64 KiB slot stack with x0 = Fh1ExceptionFrame*
.Lstage2_trampoline:
    mov     x19, x0               // preserve frame* across C call
    bl      fh1_exception_handler
    cbz     w0, .Lstage2_abort

    // Handled! Restore x9..x29 from frame, place frame* in x8, trap back to Phase 3.
    mov     x8, x19
    ldr     x9,  [x8, #0x58]
    ldp     x10, x11, [x8, #0x60]
    ldp     x12, x13, [x8, #0x70]
    ldp     x14, x15, [x8, #0x80]
    ldp     x16, x17, [x8, #0x90]
    ldp     x18, x19, [x8, #0xA0]
    ldp     x20, x21, [x8, #0xB0]
    ldp     x22, x23, [x8, #0xC0]
    ldp     x24, x25, [x8, #0xD0]
    ldp     x26, x27, [x8, #0xE0]
    ldp     x28, x29, [x8, #0xF0]
.Lresume_udf:
    .inst   0x00005245            // udf #0x5245 ("RE": Resume Exception)
    b       .

.Lstage2_abort:
    mov     w0, wzr
    mov     x1, xzr
    mov     x2, xzr
    svc     #0x26                 // svcBreak(0, 0, 0)
    b       .

// Phase 3: restore kernel frame (x0..x8, lr, sp, pc, pstate) + hardware q0..q31,
// release the slot, and resume the faulting instruction (or updated PC).
.Lphase3_resume:
    ldr     x2, [x1, #0x40]       // x2 = saved frame* (from x8 at .Lresume_udf)

    // Copy potentially modified x0..x8 back into kernel_ctx
    ldp     x3, x4, [x2, #0x10]
    stp     x3, x4, [x1, #0x00]
    ldp     x3, x4, [x2, #0x20]
    stp     x3, x4, [x1, #0x10]
    ldp     x3, x4, [x2, #0x30]
    stp     x3, x4, [x1, #0x20]
    ldp     x3, x4, [x2, #0x40]
    stp     x3, x4, [x1, #0x30]
    ldr     x3, [x2, #0x50]
    str     x3, [x1, #0x40]

    // Copy lr, sp, pc, pstate back into kernel_ctx
    ldp     x3, x4, [x2, #0x100]
    stp     x3, x4, [x1, #0x48]   // lr, sp
    ldr     x3, [x2, #0x110]
    str     x3, [x1, #0x58]       // pc
    ldr     w3, [x2, #0x320]
    str     w3, [x1, #0x60]       // pstate

    // Restore ALL 32 NEON registers q0..q31 directly into live hardware regs!
    add     x3, x2, #0x120
    ldp     q0,  q1,  [x3, #0x000]
    ldp     q2,  q3,  [x3, #0x020]
    ldp     q4,  q5,  [x3, #0x040]
    ldp     q6,  q7,  [x3, #0x060]
    ldp     q8,  q9,  [x3, #0x080]
    ldp     q10, q11, [x3, #0x0A0]
    ldp     q12, q13, [x3, #0x0C0]
    ldp     q14, q15, [x3, #0x0E0]
    ldp     q16, q17, [x3, #0x100]
    ldp     q18, q19, [x3, #0x120]
    ldp     q20, q21, [x3, #0x140]
    ldp     q22, q23, [x3, #0x160]
    ldp     q24, q25, [x3, #0x180]
    ldp     q26, q27, [x3, #0x1A0]
    ldp     q28, q29, [x3, #0x1C0]
    ldp     q30, q31, [x3, #0x1E0]

    // Restore live FPCR / FPSR from frame (+0x08, +0x0C)
    ldr     w3, [x2, #0x08]
    msr     fpcr, x3
    ldr     w3, [x2, #0x0C]
    msr     fpsr, x3

    // Release slot lock AFTER all reads from [x2] are complete!
    ldr     w3, [x2, #0x04]
    and     w3, w3, #7
    adrp    x4, g_exc_slot_locks
    add     x4, x4, :lo12:g_exc_slot_locks
    add     x4, x4, x3, lsl #2
    stlr    wzr, [x4]

    mov     w0, wzr
    svc     #0x28                 // svcReturnFromException(0) -> resumes faulting thread!
    b       .

.Lexc_unhandled:
    mov     w0, #0xF801           // ResultNotHandled -> hand off to OS/debugger
    svc     #0x28
    b       .
.size __libnx_exception_entry, . - __libnx_exception_entry
