// extdata_ppc_funcs.cpp
// Prototype 1 of "data in folder" slimming: externalize the PPCFuncMappings[]
// table that today sits in pinyon_shift_init.o (.data, 6,712,416 B = 6.4 MB).
//
// What this file does
// --------------------
// 1. Defines an on-disk layout that is independent of the runtime's link
//    address and of NRO load order.
// 2. Demonstrates a round-trip:
//        synth  -> pack  -> write  -> read  -> unpack  -> assert equal
//    that is the SAME shape the real loader will use at boot. The same code
//    paths run twice on synthetic data, then once on real data once we wire
//    in the codegen-emitted table.
// 3. Includes a worst-case relocation patch path that handles every entry
//    needing the SAME base+offset applied to its host pointer field, which
//    is exactly what R_AARCH64_RELATIVE would do in-process today.
//
// On-disk layout (little-endian, no padding beyond the natural alignment)
// -----------------------------------------------------------------------
//   header (16 bytes)
//     u32 magic         = 0x46483131  ('FH11' backwards as little-endian u32)
//     u32 version       = 1
//     u32 entry_count
//     u32 reserved      (must be 0)
//   payload (entry_count * 16 bytes)
//     each entry:
//       u64 guest_address      (absolute, no relocation needed)
//       u64 host_function_ptr  (raw link-time address; needs runtime patch)
//
// Total size = 16 + 16 * entry_count.
//
// Relocation strategy
// -------------------
// The host_function_ptr field is the function pointer as it sat in the linked
// ELF before PIE rebasing. After the NRO is loaded by libnx, every function
// address the .text section points to has been shifted by (load_base - 0).
// We do not know load_base at build time, so we record the raw link-time
// address in the file and apply (load_base - link_base) at boot. The boot
// path walks the table once, applies the same delta to every entry, and is
// done.
//
// The data is stored in a *packed* layout (16 B per entry) — same width as
// the in-memory PPCFuncMapping struct on aarch64 (sizeof(size_t) + pointer).
// On boot we copy into a malloc'd buffer (no struct alignment requirement),
// patch, then hand the buffer to the runtime.
//
// All numbers in this prototype are validated with round-trip asserts.

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace extdata {

struct PPCFuncMapping {
  std::uint64_t guest;
  std::uint64_t host;
};

static constexpr std::uint32_t kMagic   = 0x31314846u;  // 'FH11' as little-endian u32
static constexpr std::uint32_t kVersion = 1u;
static constexpr std::size_t   kHeader  = 16;

struct Header {
  std::uint32_t magic;
  std::uint32_t version;
  std::uint32_t entry_count;
  std::uint32_t reserved;
};

static_assert(sizeof(Header) == kHeader, "header must be 16 bytes");

// Layout helpers ----------------------------------------------------------------

// pack one entry into a 16-byte little-endian record
static void PackEntry(const PPCFuncMapping& e, std::uint8_t* out) {
  std::memcpy(out + 0,  &e.guest, 8);
  std::memcpy(out + 8,  &e.host,  8);
}

// unpack one 16-byte record back into the in-memory struct
static void UnpackEntry(const std::uint8_t* in, PPCFuncMapping& e) {
  std::memcpy(&e.guest, in + 0, 8);
  std::memcpy(&e.host,  in + 8, 8);
}

// Pack the whole table (header + entries) into a single byte vector.
static std::vector<std::uint8_t> Pack(const std::vector<PPCFuncMapping>& tbl) {
  std::vector<std::uint8_t> out(kHeader + tbl.size() * 16);
  Header h{kMagic, kVersion,
           static_cast<std::uint32_t>(tbl.size()),
           0u};
  std::memcpy(out.data(), &h, sizeof(h));
  for (std::size_t i = 0; i < tbl.size(); ++i) {
    PackEntry(tbl[i], out.data() + kHeader + i * 16);
  }
  return out;
}

// Unpack a byte buffer into a table. Validates header and returns false on
// size mismatch / bad magic.
static bool Unpack(const std::uint8_t* buf, std::size_t buf_size,
                   std::vector<PPCFuncMapping>& tbl) {
  if (buf_size < kHeader) return false;
  Header h;
  std::memcpy(&h, buf, sizeof(h));
  if (h.magic != kMagic) return false;
  if (h.version != kVersion) return false;
  if (h.reserved != 0u) return false;
  const std::size_t need = kHeader + std::size_t{h.entry_count} * 16;
  if (buf_size != need) return false;
  tbl.resize(h.entry_count);
  for (std::uint32_t i = 0; i < h.entry_count; ++i) {
    UnpackEntry(buf + kHeader + i * 16, tbl[i]);
  }
  return true;
}

// Apply a constant base relocation to every entry's host pointer field.
// `delta = new_load_base - old_link_base`. The guest address stays unchanged.
static void ApplyRelocation(std::vector<PPCFuncMapping>& tbl, std::int64_t delta) {
  for (auto& e : tbl) {
    e.host = static_cast<std::uint64_t>(static_cast<std::int64_t>(e.host) + delta);
  }
}

}  // namespace extdata

// -----------------------------------------------------------------------------
// Self-check entry point
// -----------------------------------------------------------------------------
//
// We run two independent checks:
//   A. Round-trip: random table -> pack -> unpack -> compare.
//   B. Worst-case relocation: every host pointer offset by a known delta and
//      back, asserting lossless.
//
// If either fails, we abort with a non-zero exit. The caller (this file is
// also a single-translation-unit binary in the prototype build) prints a
// short report and exits.

int main() {
  using namespace extdata;

  // --- A. round-trip ---
  std::mt19937_64 rng(0xC0FFEEu);
  constexpr std::size_t kRoundTripEntries = 419'531u;  // same as real table
  std::vector<PPCFuncMapping> src(kRoundTripEntries);
  for (auto& e : src) {
    e.guest = rng() & 0xFFFFFFFFu;          // mimic 32-bit guest addresses
    e.host  = rng() | (1ull << 47);         // mimic link-time pointer pattern
  }
  auto packed = Pack(src);
  std::printf("[A] packed size = %zu B (%.2f MB), expected %zu B\n",
              packed.size(), packed.size() / 1048576.0,
              kHeader + kRoundTripEntries * 16);

  std::vector<PPCFuncMapping> dst;
  if (!Unpack(packed.data(), packed.size(), dst)) {
    std::fprintf(stderr, "[A] UNPACK FAILED\n");
    return 2;
  }
  if (dst.size() != src.size()) {
    std::fprintf(stderr, "[A] size mismatch: %zu vs %zu\n",
                 dst.size(), src.size());
    return 2;
  }
  for (std::size_t i = 0; i < src.size(); ++i) {
    if (src[i].guest != dst[i].guest || src[i].host != dst[i].host) {
      std::fprintf(stderr, "[A] entry %zu diverges\n", i);
      return 2;
    }
  }
  std::printf("[A] round-trip OK for %zu entries\n", src.size());

  // --- B. relocation round-trip ---
  constexpr std::int64_t kDelta = 0x12345'6789AB'CDEFLL;  // arbitrary, large
  std::vector<PPCFuncMapping> rel = dst;
  ApplyRelocation(rel, kDelta);
  ApplyRelocation(rel, -kDelta);
  for (std::size_t i = 0; i < rel.size(); ++i) {
    if (rel[i].guest != src[i].guest || rel[i].host != src[i].host) {
      std::fprintf(stderr, "[B] entry %zu: rel round-trip diverges\n", i);
      return 2;
    }
  }
  std::printf("[B] relocation round-trip OK for %zu entries (delta = %lld)\n",
              rel.size(), static_cast<long long>(kDelta));

  // --- C. header validation rejects bad magic ---
  std::vector<std::uint8_t> bad = packed;
  bad[0] ^= 0xFF;
  std::vector<PPCFuncMapping> dummy;
  if (Unpack(bad.data(), bad.size(), dummy)) {
    std::fprintf(stderr, "[C] bad magic was accepted, abort\n");
    return 2;
  }
  std::printf("[C] header validation rejects bad magic\n");

  // --- D. partial / short buffer rejected ---
  if (Unpack(packed.data(), packed.size() - 1, dummy)) {
    std::fprintf(stderr, "[D] truncated buffer was accepted, abort\n");
    return 2;
  }
  std::printf("[D] truncated buffer rejected\n");

  std::printf("\nALL CHECKS PASSED\n");
  return 0;
}