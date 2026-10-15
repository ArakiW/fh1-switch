// hello.c - minimal Xbox 360 homebrew XEX for codegen validation
//
// M1-B best-effort: cross-compile to PowerPC, wrap in XEX-2, run
// through ReXGlue codegen. Validates the host's codegen path
// end-to-end without a real FH1 dump.
//
// Self-contained: no libc, no stdio. Just a single xboxkrnl-style
// import + a return. Lets us cross-compile with -nostdlib without
// needing a PowerPC sysroot.

typedef unsigned int uint32_t;

// xboxkrnl-style import. ReXGlue resolves this against its host
// kernel-side emulation layer (see src/kernel/...). For our
// synthetic cross-compile we provide a local stub so the link
// succeeds; the ReXGlue host binary will resolve the real one
// at codegen time.
__attribute__((weak)) void HalReturnToFirmware(uint32_t code) {
    (void)code;
    for (;;) { /* spin -- we just need the call to compile */ }
}

// Volatile so the compiler doesn't optimize the call away.
static volatile uint32_t s_exit_code = 0;

void fh1_codegen_probe_main(void) {
    HalReturnToFirmware(s_exit_code);
}

// Direct entry-point. No CRT init, no TLS, no SEH table.
__attribute__((section(".text.00000000"), noreturn))
void _start(void) {
    fh1_codegen_probe_main();
    for (;;) { /* unreachable */ }
}