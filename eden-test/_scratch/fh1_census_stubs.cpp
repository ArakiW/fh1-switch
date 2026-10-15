// fh1_census_stubs.cpp -- minimal link-time shim for the three census symbols.
//
// WHY THIS FILE EXISTS
// --------------------
// projects/nro-slimming/src/fh1_switch_main_extdata.cpp was destroyed (ENOSPC
// truncated it to 0 bytes during an edit). Only 1,017 of its 1,821 lines were
// recoverable. That file defined exactly three symbols that the recompiled
// guest TUs reference:
//
//   fh1_pc_sample(char const*, unsigned char*)
//   fh1_walk_probe(unsigned int, unsigned int, unsigned int,
//                  unsigned int, unsigned int, unsigned char*)
//   fh1_watch::Count(unsigned int)
//
// The 233 recompiled TUs are compiled with -DFH1_CALL_CENSUS=1, so
// pinyon_shift_pch.h expands FH1_PC_SAMPLE / FH1_WALK_PROBE / fh1_watch::Count
// into real calls. Linking those TUs without a definition fails with 83,327
// undefined references -- that was measured, not assumed.
//
// The prebuilt out/fh1-slim-extdata/fh1_switch_main.o (2026-09-30) supplies
// main(), but it predates the census work and therefore does not define them.
// So: prebuilt object for main(), this file for the three symbols.
//
// WHAT THIS STUB DOES NOT DO
// --------------------------
// It records NOTHING. There is no ring, no counter, no report. A build using
// it produces an NRO with the census instrumentation inert, which means
// fh1_call_census.log / the PC-SAMPLE block will be absent from the next run.
//
// That is acceptable for one specific measurement and ONLY that one: the count
// of unmapped guest accesses reported by the EMULATOR in eden_log.txt. That
// number is produced by Eden, not by this file, so a fix for the 0x30026000
// gap can be validated with a build that uses these stubs. Any conclusion
// about function-entry sampling, indirect-dispatch ratios or heartbeat reports
// requires the real file back.
//
// THIS IS A SHIM, NOT A RECOVERY. It does not restore a single line of the
// original. The recoverable fragments live in eden-test/_scratch/PARTIAL_*.txt
// and are explicitly marked as not compilable.
#include <cstdint>

// Referenced once per guest function entry, from the DEFINE_REX_FUNC forwarder.
void fh1_pc_sample(const char* fn, std::uint8_t* base) {
  (void)fn;
  (void)base;
}

// Referenced from the instrumented release walk in pinyon_shift_recomp.109.cpp.
void fh1_walk_probe(std::uint32_t count, std::uint32_t begin, std::uint32_t end,
                    std::uint32_t owner_a, std::uint32_t owner_b, std::uint8_t* base) {
  (void)count;
  (void)begin;
  (void)end;
  (void)owner_a;
  (void)owner_b;
  (void)base;
}

// Referenced from REX_CALL_INDIRECT_FUNC for every indirect call. The original was
// [[gnu::noinline]] on purpose: staying one real symbol is what lets `nm` prove
// the guest was compiled against the edited header. Keep that property here so
// the same verification still works once the real definition returns.
namespace fh1_watch {
__attribute__((noinline)) void Count(std::uint32_t target) { (void)target; }
}  // namespace fh1_watch
