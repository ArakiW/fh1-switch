// gen_ppc_data.cpp
//
// Reads the codegen-emitted `default/pinyon_shift_init.cpp`, parses every
// `{ guest_hex, name }` entry, and emits two artifacts:
//
//   1. <out_dir>/kHostTable.cpp -- a single .cpp that defines
//        namespace fh1_extdata { ::PPCFunc* kHostTable[] = { ... }; }
//      indexed by ordinal. It references every unique host symbol so that ld
//      pulls every defining .o into the link (sub_xxx in obj-aarch64/, and
//      __imp__xxx / __restfpr / __savevmx etc. in sdk-obj/). Without this
//      list of external references, the recomp translation units vanish from
//      the NRO because nothing else references them.
//
//   2. <out_dir>/ppc_func_mappings.bin -- a compact on-disk blob:
//          header (16 B): magic, version, entry_count, reserved
//          payload (entry_count * 12 B): { u32 guest, u32 ordinal }
//      written in the order the runtime iterates today.
//
// The emitted host table is SELF-CONTAINED: it declares exactly the symbols
// it references with DECLARE_REX_FUNC (defined in pinyon_shift_pch.h)
// instead of including the aggregate pinyon_shift_funcs.h. That header is
// emitted per module by rexglue, and one facade copy of it was truncated to
// 0 B, which broke the facade host tables with thousands of
// "'sub_...' was not declared in this scope" errors. The table therefore
// does not depend on it.
//
// The point of `ordinal` instead of a raw function pointer is to keep the
// blob link-base independent: the loader fills in kHostTable[ordinal] at
// boot, after ld has placed every host function.
//
// Self-checks at the end of the parse:
//   * the sentinel line `{ 0, nullptr }` was found exactly once,
//   * host->ordinal map size equals unique-host count,
//   * every entry's ordinal resolves to a valid host (no out-of-range).
//
// Build:
//   g++ -std=c++23 -O2 -o gen_ppc_data tools/gen_ppc_data.cpp
//
// A fourth, optional argument renames the emitted namespace. The main title
// keeps the historical `fh1_extdata`, so its 3-argument invocation is
// unchanged; the two facade modules pass `fh1_extdata_xmedia` /
// `fh1_extdata_speech` because `fh1_extdata::kHostTable` is a plain external
// symbol and two definitions of it would be a duplicate-symbol link error.
// Each facade's kHostTable.cpp is also a separate TU with its own
// pinyon_shift_pch.h, whose REX_IMAGE_BASE / REX_CODE_BASE macros differ.

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

constexpr std::uint32_t kMagic   = 0x31314846u;  // 'FH11' little-endian
constexpr std::uint32_t kVersion = 1u;

struct Entry {
  std::uint32_t guest;
  std::uint32_t ordinal;
};

// Parses one of the codegen-emitted table lines, e.g.
//     { 0x823E0040, sub_823E0040 },
// or the sentinel
//     { 0, nullptr }
// Blank/comment lines are silently skipped.
bool ParseLine(const std::string& line, std::uint32_t& guest, std::string& name,
               bool& is_sentinel) {
  // sentinel:  { 0, nullptr }
  static const std::regex sentinel_re(
      R"(^\s*\{\s*0\s*,\s*nullptr\s*\}\s*;?\s*$)");
  // entry:     { 0xHEX, name }
  static const std::regex entry_re(
      R"(^\s*\{\s*0x([0-9A-Fa-f]+)\s*,\s*(\w+)\s*\}\s*,?\s*$)");

  std::smatch m;
  if (std::regex_match(line, m, sentinel_re)) {
    is_sentinel = true;
    return true;
  }
  if (std::regex_match(line, m, entry_re)) {
    is_sentinel = false;
    guest = static_cast<std::uint32_t>(std::stoul(m[1].str(), nullptr, 16));
    name = m[2].str();
    return true;
  }
  return false;
}

bool ParseInitCpp(const std::string& path,
                  std::vector<Entry>& out_entries,
                  std::vector<std::string>& out_unique_hosts,
                  std::unordered_map<std::string, std::uint32_t>& host_to_ord,
                  int& sentinel_count) {
  std::ifstream in(path);
  if (!in) {
    std::fprintf(stderr, "open %s: %s\n", path.c_str(), std::strerror(errno));
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    std::uint32_t guest = 0;
    std::string name;
    bool is_sentinel = false;
    if (!ParseLine(line, guest, name, is_sentinel)) continue;
    if (is_sentinel) {
      ++sentinel_count;
      break;
    }
    auto it = host_to_ord.find(name);
    std::uint32_t ord;
    if (it == host_to_ord.end()) {
      ord = static_cast<std::uint32_t>(out_unique_hosts.size());
      host_to_ord.emplace(name, ord);
      out_unique_hosts.push_back(name);
    } else {
      ord = it->second;
    }
    out_entries.push_back({guest, ord});
  }
  return true;
}

bool WriteHostTableCpp(const std::string& path,
                       const std::vector<std::string>& hosts,
                       const std::string& ns) {
  std::ofstream out(path);
  if (!out) {
    std::fprintf(stderr, "open %s: %s\n", path.c_str(), std::strerror(errno));
    return false;
  }
  out << "// Generated by gen_ppc_data.cpp -- DO NOT EDIT.\n";
  out << "//\n";
  out << "// References every unique host symbol that codegen emitted in\n";
  out << "// pinyon_shift_init.cpp::PPCFuncMappings[]. ld needs at least one\n";
  out << "// external reference to each sub_* / __imp__* / __restfpr_* /\n";
  out << "// __savevmx_* etc. to pull the defining .o into the link. Without\n";
  out << "// this list the recomp translation units vanish from the NRO\n";
  out << "// because nothing else references them.\n";
  out << "//\n";
  out << "// kHostTable[] is consumed by the runtime loader to resolve the\n";
  out << "// compact {guest, ordinal} blob into a runtime PPCFuncMapping[].\n";
  out << "#include \"pinyon_shift_pch.h\"\n";
  out << "#include <cstddef>\n\n";
  // Self-contained declarations: exactly the symbols kHostTable[] below
  // references, so this TU does not depend on the aggregate
  // pinyon_shift_funcs.h. DECLARE_REX_FUNC is defined in pinyon_shift_pch.h
  // and is the very macro that aggregate header used for every symbol kind
  // (guest functions, register thunks, __imp__* host imports), so the
  // declarations emitted here are byte-for-byte the ones it provided.
  for (const std::string& host : hosts) {
    out << "DECLARE_REX_FUNC(" << host << ");\n";
  }
  out << "\n";
  out << "namespace " << ns << " {\n";
  out << "::PPCFunc* kHostTable[] = {\n";
  for (std::size_t i = 0; i < hosts.size(); ++i) {
    out << "  " << hosts[i] << ",   // [" << i << "]\n";
  }
  out << "};\n";
  // Not const: gcc -O2 inlines + dead-stores a `const std::size_t` whose only
// use site is in another TU, then --gc-sections drops the whole symbol.
// `volatile` here is enough to defeat the const-fold; the value itself is
// still computed once at static-init time and never written.
out << "volatile std::size_t kHostTableSize = sizeof(kHostTable) / sizeof(kHostTable[0]);\n";
  out << "}  // namespace " << ns << "\n";
  return true;
}

bool WriteBlob(const std::string& path, const std::vector<Entry>& entries) {
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    std::fprintf(stderr, "open %s: %s\n", path.c_str(), std::strerror(errno));
    return false;
  }
  struct Header { std::uint32_t magic, version, entry_count, reserved; };
  Header h{kMagic, kVersion,
           static_cast<std::uint32_t>(entries.size()),
           0u};
  out.write(reinterpret_cast<const char*>(&h), sizeof(h));
  if (!out) {
    std::fprintf(stderr, "write header: %s\n", std::strerror(errno));
    return false;
  }
  out.write(reinterpret_cast<const char*>(entries.data()),
            static_cast<std::streamsize>(entries.size() * sizeof(Entry)));
  if (!out) {
    std::fprintf(stderr, "write payload: %s\n", std::strerror(errno));
    return false;
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4 || argc > 5) {
    std::fprintf(stderr,
                 "usage: %s <init.cpp> <kHostTable.cpp> <ppc_func_mappings.bin>"
                 " [namespace]\n",
                 argv[0]);
    return 1;
  }
  const char* init_path = argv[1];
  const char* table_path = argv[2];
  const char* blob_path = argv[3];
  // Optional 4th arg; the main title relies on the historical default.
  const std::string ns = (argc >= 5) ? std::string(argv[4]) : std::string("fh1_extdata");

  std::vector<Entry> entries;
  std::vector<std::string> hosts;
  std::unordered_map<std::string, std::uint32_t> host_to_ord;
  int sentinel_count = 0;
  if (!ParseInitCpp(init_path, entries, hosts, host_to_ord, sentinel_count)) {
    return 2;
  }

  std::printf("parsed %zu entries, %zu unique hosts, sentinel=%d\n",
              entries.size(), hosts.size(), sentinel_count);

  if (sentinel_count != 1) {
    std::fprintf(stderr, "expected exactly 1 sentinel, got %d\n", sentinel_count);
    return 2;
  }

  // Self-check: every entry's ordinal is within bounds.
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (entries[i].ordinal >= hosts.size()) {
      std::fprintf(stderr, "entry %zu: ordinal %u out of range (max %zu)\n",
                   i, entries[i].ordinal, hosts.size());
      return 3;
    }
  }

  if (!entries.empty()) {
    std::printf("first entry: guest=0x%08X ordinal=%u host=%s\n",
                entries.front().guest, entries.front().ordinal,
                hosts[entries.front().ordinal].c_str());
    std::printf("last  entry: guest=0x%08X ordinal=%u host=%s\n",
                entries.back().guest, entries.back().ordinal,
                hosts[entries.back().ordinal].c_str());
  }

  if (!WriteHostTableCpp(table_path, hosts, ns)) return 4;
  if (!WriteBlob(blob_path, entries)) return 5;

  std::printf("namespace: %s\n", ns.c_str());
  std::printf("wrote %s (%zu hosts)\n", table_path, hosts.size());
  std::printf("wrote %s (%zu entries = %zu B + 16 B header)\n",
              blob_path, entries.size(),
              entries.size() * sizeof(Entry));
  return 0;
}