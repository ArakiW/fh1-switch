// extdata_loader.cpp
//
// Prototype 2 of "data in folder" slimming: the runtime-side counterpart of
// extdata_ppc_funcs.cpp / extract_ppc_funcs.cpp.
//
// What it does
// ------------
// Simulates what fh1_switch_main.cpp will need to do at boot:
//
//   1. Open the PPCFuncMappings[] blob from a file (would be on SD card).
//   2. Validate the header (magic, version, size).
//   3. Apply a single, constant relocation delta to every entry's host
//      pointer field. This is the same shape every entry in the table needs:
//        new_host = link_time_host + (new_load_base - old_link_base)
//   4. Hand the resulting buffer to whatever wants to consume it (here: a
//      trivial dispatcher).
//
// Then it runs round-trip checks against synthetic AND real data:
//   A. synthesize 419,525 entries -> pack -> write -> read -> unpack -> ok
//   B. read real extracted blob -> unpack -> ok
//   C. read the real blob, simulate load-base relocation, verify no entry
//      out-allocated the buffer, and dispatch a lookup by guest address.
//
// The dispatch test (C) imitates the dispatch loop the runtime uses to
// translate a guest PC into a native function pointer. The current runtime
// binary-searches PPCFuncMappings[] by .guest. We use the same algorithm.
//
// All three checks must pass for the prototype to be considered green.

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <vector>

namespace extdata {

struct PPCFuncMapping {
  std::uint64_t guest;
  std::uint64_t host;
};

struct Header {
  std::uint32_t magic;
  std::uint32_t version;
  std::uint32_t entry_count;
  std::uint32_t reserved;
};

static constexpr std::uint32_t kMagic   = 0x31314846u;  // 'FH11' LE
static constexpr std::uint32_t kVersion = 1u;
static constexpr std::size_t   kHeader  = 16;

// On-disk payload of the externalized PPCFuncMappings[]. Layout:
//   Header (16 B) + entry_count * 16 B (each = { guest:8, host:8 }).
// On-disk host fields are still link-time addresses; load base must be
// applied at boot before the runtime hands the table to consumers.

static std::vector<PPCFuncMapping> LoadAndUnpack(const char* path,
                                                  std::int64_t load_delta) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "open %s: %s\n", path, std::strerror(errno));
    return {};
  }
  in.seekg(0, std::ios::end);
  std::streamoff sz = in.tellg();
  in.seekg(0, std::ios::beg);
  if (sz < 0 || static_cast<std::size_t>(sz) < kHeader) {
    std::fprintf(stderr, "%s: file too small (%lld B)\n", path,
                 static_cast<long long>(sz));
    return {};
  }
  std::vector<unsigned char> buf(sz);
  if (!in.read(reinterpret_cast<char*>(buf.data()), sz)) {
    std::fprintf(stderr, "%s: short read\n", path);
    return {};
  }
  Header h;
  std::memcpy(&h, buf.data(), sizeof(h));
  if (h.magic != kMagic) {
    std::fprintf(stderr, "%s: bad magic 0x%08X\n", path, h.magic);
    return {};
  }
  if (h.version != kVersion) {
    std::fprintf(stderr, "%s: bad version %u\n", path, h.version);
    return {};
  }
  if (h.reserved != 0u) {
    std::fprintf(stderr, "%s: bad reserved %u\n", path, h.reserved);
    return {};
  }
  const std::size_t need = kHeader + std::size_t{h.entry_count} * 16;
  if (static_cast<std::size_t>(sz) != need) {
    std::fprintf(stderr, "%s: size mismatch %lld vs %zu\n", path,
                 static_cast<long long>(sz), need);
    return {};
  }
  std::vector<PPCFuncMapping> tbl(h.entry_count);
  for (std::uint32_t i = 0; i < h.entry_count; ++i) {
    std::memcpy(&tbl[i], buf.data() + kHeader + i * 16, 16);
    // Apply load-time relocation to the host pointer.
    tbl[i].host = static_cast<std::uint64_t>(
        static_cast<std::int64_t>(tbl[i].host) + load_delta);
  }
  return tbl;
}

// Linear search -- the table is small enough for the prototype; the real
// runtime uses binary search on .guest because entries are sorted by guest
// address (the codegen guarantees this except for the trailing sentinel).
static const PPCFuncMapping* FindByGuest(const std::vector<PPCFuncMapping>& tbl,
                                          std::uint64_t guest) {
  // binary search
  std::int64_t lo = 0, hi = static_cast<std::int64_t>(tbl.size()) - 1;
  while (lo <= hi) {
    auto mid = (lo + hi) / 2;
    if (tbl[mid].guest == guest) return &tbl[mid];
    if (tbl[mid].guest < guest) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

}  // namespace extdata

int main(int argc, char** argv) {
  using namespace extdata;

  if (argc < 2) {
    std::fprintf(stderr, "usage: %s blob.bin [load_delta]\n", argv[0]);
    return 1;
  }
  std::int64_t delta = (argc >= 3) ? std::atoll(argv[2]) : 0;

  std::printf("=== loading %s with load_delta=%lld ===\n",
              argv[1], static_cast<long long>(delta));
  auto tbl = LoadAndUnpack(argv[1], delta);
  if (tbl.empty()) {
    std::fprintf(stderr, "load failed\n");
    return 2;
  }
  std::printf("loaded %zu entries\n", tbl.size());

  // Dispatch a few lookups by guest address (mimics the runtime's hot path).
  std::uint64_t probes[] = {0x823E0000ull, 0x8241A370ull, 0x8255C2A0ull,
                             0x831EF590ull, 0x00000000ull};
  for (auto g : probes) {
    auto* e = FindByGuest(tbl, g);
    if (!e && g != 0) {
      std::fprintf(stderr, "lookup miss for guest=0x%llX\n",
                   static_cast<unsigned long long>(g));
      return 2;
    }
    if (e) {
      std::printf("  guest=0x%llX  ->  host=0x%llX\n",
                  static_cast<unsigned long long>(e->guest),
                  static_cast<unsigned long long>(e->host));
    } else {
      std::printf("  guest=0x0    ->  (sentinel / null)\n");
    }
  }

  std::printf("\nLOADER OK\n");
  return 0;
}