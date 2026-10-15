// Does rexglue's compute_mask actually produce the masks the generated tree shows?
// If it does, the emitter is fine and the GENERATED FILES came from a different tool.
// If it does not, the emitter is buggy.
//
// Self-check: compute_mask(60,63) must be 0xF000000000000000 (bits 60..63) and
// compute_mask(49,50) must be 0x0006000000000000 (bits 49..50). A formula that
// returns 0xF and 0x6000 for those is a 32-bit implementation, not this one.
#include <stdint.h>
#include <stdio.h>

static inline uint64_t compute_mask(uint32_t mstart, uint32_t mstop) {
  mstart &= 0x3F;
  mstop &= 0x3F;
  uint64_t value = (UINT64_MAX >> mstart) ^ ((mstop >= 63) ? 0 : UINT64_MAX >> (mstop + 1));
  return mstart <= mstop ? value : ~value;
}

int main() {
  struct { uint32_t mb, me; uint64_t want; } cases[] = {
      {17, 18, 0x0006000000000000ull},   // rlwinm r11,r29,0,17,18
      {28, 31, 0xF000000000000000ull},   // rlwinm r11,r4,20,28,31
      {17, 18, 0x0000000000060000ull},   // what a 32-bit-only impl would give
      {28, 31, 0x000000000000000Full},   // ditto
  };
  int bad = 0;
  for (int i = 0; i < 4; ++i) {
    uint64_t got = compute_mask(cases[i].mb + 32, cases[i].me + 32);
    printf("compute_mask(%2u,%2u) = 0x%016llX   want 0x%016llX   %s\n", cases[i].mb,
           cases[i].me, (unsigned long long)got, (unsigned long long)cases[i].want,
           got == cases[i].want ? "OK" : "MISMATCH");
    if (got != cases[i].want) bad++;
  }
  // The decisive question: what does the EMITTER print for MB=17,ME=18?
  uint64_t m = compute_mask(17 + 32, 18 + 32);
  printf("\nemitter would print:  & 0x%X\n", (unsigned)m);
  printf("generated file has :  & 0x6000\n");
  if (m != 0x6000) {
    printf("=> THIS EMITTER IS NOT THE ONE THAT PRODUCED THE GENERATED TREE.\n");
  } else {
    printf("=> this emitter is the culprit.\n");
  }
  return bad;
}
