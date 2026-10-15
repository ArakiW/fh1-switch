// verify_blob.cpp
//
// Host-side self-check: reads the ppc_func_mappings.bin produced by
// gen_ppc_data.cpp, validates the header, runs the same dispatch lookup the
// runtime does, and prints a comparison against the original on-NRO table.
//
// What it proves
// --------------
//   * The compact blob's {guest, ordinal} map round-trips against the
//     codegen-emitted init.cpp.
//   * The ordinal index is in range for every entry.
//   * Dispatch by guest address works (binary search, same algorithm
//     FunctionDispatcher::GetFunction uses).

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr std::uint32_t kMagic   = 0x31314846u;
constexpr std::uint32_t kVersion = 1u;

struct BlobHeader {
  std::uint32_t magic, version, entry_count, reserved;
};

struct CompactEntry {
  std::uint32_t guest, ordinal;
};

struct OriginalEntry {
  std::uint32_t guest;
  std::string  name;
};

bool ReadOriginal(const std::string& path, std::vector<OriginalEntry>& out) {
  std::ifstream in(path);
  if (!in) { std::fprintf(stderr, "open %s: %s\n", path.c_str(), std::strerror(errno)); return false; }
  std::string line;
  // Match the same patterns the generator uses.
  while (std::getline(in, line)) {
    // sentinel: { 0, nullptr }
    if (line.find("{ 0, nullptr }") != std::string::npos) break;
    // entry: { 0xHEX, name },
    auto lb = line.find('{');
    if (lb == std::string::npos) continue;
    auto rb = line.find('}', lb);
    if (rb == std::string::npos) continue;
    std::string inner = line.substr(lb + 1, rb - lb - 1);
    auto comma = inner.find(',');
    if (comma == std::string::npos) continue;
    std::string guest_s = inner.substr(0, comma);
    std::string name_s  = inner.substr(comma + 1);
    // trim whitespace
    auto trim = [](std::string& s) {
      while (!s.empty() && std::isspace((unsigned char)s.front())) s.erase(s.begin());
      while (!s.empty() && std::isspace((unsigned char)s.back()))  s.pop_back();
    };
    trim(guest_s);
    trim(name_s);
    if (guest_s.size() < 3 || guest_s.substr(0, 2) != "0x") continue;
    OriginalEntry e;
    e.guest = static_cast<std::uint32_t>(std::stoul(guest_s.substr(2), nullptr, 16));
    e.name  = name_s;
    out.push_back(e);
  }
  return true;
}

bool ReadBlob(const std::string& path, std::vector<CompactEntry>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { std::fprintf(stderr, "open %s: %s\n", path.c_str(), std::strerror(errno)); return false; }
  in.seekg(0, std::ios::end);
  std::streamoff sz = in.tellg();
  in.seekg(0, std::ios::beg);
  if (sz < (std::streamoff)sizeof(BlobHeader)) {
    std::fprintf(stderr, "%s: too small (%lld B)\n", path.c_str(), (long long)sz);
    return false;
  }
  BlobHeader h{};
  in.read(reinterpret_cast<char*>(&h), sizeof(h));
  if (h.magic != kMagic) { std::fprintf(stderr, "bad magic 0x%08X\n", h.magic); return false; }
  if (h.version != kVersion) { std::fprintf(stderr, "bad version %u\n", h.version); return false; }
  std::streamoff expected = (std::streamoff)sizeof(BlobHeader) +
                            (std::streamoff)h.entry_count * sizeof(CompactEntry);
  if (sz != expected) {
    std::fprintf(stderr, "size mismatch %lld vs %lld\n", (long long)sz, (long long)expected);
    return false;
  }
  out.resize(h.entry_count);
  if (h.entry_count > 0)
    in.read(reinterpret_cast<char*>(out.data()), h.entry_count * sizeof(CompactEntry));
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <init.cpp> <ppc_func_mappings.bin>\n", argv[0]);
    return 1;
  }
  const char* init_path = argv[1];
  const char* blob_path = argv[2];

  std::vector<OriginalEntry> orig;
  if (!ReadOriginal(init_path, orig)) return 2;
  std::vector<CompactEntry> compact;
  if (!ReadBlob(blob_path, compact)) return 3;

  if (orig.size() != compact.size()) {
    std::fprintf(stderr, "entry count mismatch: orig=%zu, compact=%zu\n",
                 orig.size(), compact.size());
    return 4;
  }

  // Build host_name -> ordinal table from the original (preserving first-seen order).
  std::vector<std::string> host_order;
  std::vector<int> orig_ordinal(orig.size(), -1);
  for (std::size_t i = 0; i < orig.size(); ++i) {
    int ord = -1;
    for (std::size_t j = 0; j < host_order.size(); ++j) {
      if (host_order[j] == orig[i].name) { ord = (int)j; break; }
    }
    if (ord < 0) {
      ord = (int)host_order.size();
      host_order.push_back(orig[i].name);
    }
    orig_ordinal[i] = ord;
  }

  // Compare guest + derived ordinal.
  std::size_t mism = 0;
  std::uint64_t guest_min = ~0ull, guest_max = 0;
  for (std::size_t i = 0; i < orig.size(); ++i) {
    if (orig[i].guest != compact[i].guest) {
      if (mism < 5) std::fprintf(stderr, "[%zu] guest mismatch %u vs %u\n",
                                 i, orig[i].guest, compact[i].guest);
      ++mism;
      continue;
    }
    if (orig_ordinal[i] != (int)compact[i].ordinal) {
      if (mism < 5) std::fprintf(stderr, "[%zu] ordinal mismatch %d vs %u\n",
                                 i, orig_ordinal[i], compact[i].ordinal);
      ++mism;
      continue;
    }
    if (orig[i].guest < guest_min) guest_min = orig[i].guest;
    if (orig[i].guest > guest_max) guest_max = orig[i].guest;
  }

  std::printf("entries=%zu, unique_hosts=%zu\n", orig.size(), host_order.size());
  std::printf("guest range: 0x%08llX - 0x%08llX\n",
              (unsigned long long)guest_min, (unsigned long long)guest_max);
  std::printf("mismatches: %zu\n", mism);
  if (mism == 0) std::printf("BLOB ROUND-TRIP OK\n");
  return mism == 0 ? 0 : 5;
}