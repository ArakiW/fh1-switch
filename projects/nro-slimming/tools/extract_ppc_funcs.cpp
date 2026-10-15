// extract_ppc_funcs.cpp
//
// Step 2 of "data in folder" slimming: build-time extractor.
//
// Reads the PPCFuncMappings[] array directly out of the AArch64 relocatable
// pinyon_shift_init.o produced by ReXGlue codegen, and writes it to disk in
// the format defined by extdata_ppc_funcs.cpp.
//
// How it gets the array:
//   - the section symbol "PPCFuncMappings" is defined as D (data) inside
//     pinyon_shift_init.o (verified: D 0 666c50 in the real build);
//   - that symbol lives in the .data.rel.* section (because each entry
//     needs R_AARCH64_RELATIVE applied to its host pointer at load time);
//   - the section bytes, read with aarch64-none-elf-objcopy -O binary, give
//     us the raw on-disk representation the runtime would see *before*
//     relocation: host_function_ptr values are still the link-time addresses
//     of every sub_* implementation in the .text section.
//
// We then re-frame those bytes as our externalized layout (kHeader + N*16).
// The relocations are NOT applied here -- that is the runtime's job, since
// the load base of the eventual NRO is unknown at this point.
//
// Build-time tool. No runtime code. Has to be run on the host with the
// AArch64 binutils on PATH (the container provides them).

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <elf.h>     // <elf.h> here is devkitPro's libnx aarch64 elf.h via
                      // -isystem $DEVKITPRO/libnx/include -- same header the
                      // rest of the build uses, so the structures line up.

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

static constexpr std::uint32_t kMagic   = 0x31314846u;
static constexpr std::uint32_t kVersion = 1u;
static constexpr std::size_t   kHeader  = 16;

}  // namespace extdata

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s pinyon_shift_init.o out.bin\n", argv[0]);
    return 1;
  }
  const char* obj_path = argv[1];
  const char* out_path = argv[2];

  // Open the .o file as raw bytes -- we will hand-decode the ELF instead of
  // pulling in libelf, because the file is one small file and the slice we
  // need (the section contents for the symbol PPCFuncMappings) is just two
  // ints and an offset.
  FILE* fp = std::fopen(obj_path, "rb");
  if (!fp) {
    std::perror(obj_path);
    return 1;
  }
  std::fseek(fp, 0, SEEK_END);
  long fsize = std::ftell(fp);
  std::fseek(fp, 0, SEEK_SET);
  std::vector<unsigned char> raw(fsize);
  if (std::fread(raw.data(), 1, fsize, fp) != static_cast<std::size_t>(fsize)) {
    std::perror("fread");
    std::fclose(fp);
    return 1;
  }
  std::fclose(fp);

  if (fsize < static_cast<long>(sizeof(Elf64_Ehdr))) {
    std::fprintf(stderr, "file too small to be an ELF\n");
    return 1;
  }
  const Elf64_Ehdr& ehdr = *reinterpret_cast<const Elf64_Ehdr*>(raw.data());
  if (std::memcmp(ehdr.e_ident, ELFMAG, SELFMAG) != 0 ||
      ehdr.e_machine != EM_AARCH64) {
    std::fprintf(stderr, "not an AArch64 ELF\n");
    return 1;
  }

  // Walk the section header string table and the section headers to find the
  // .data section index, then walk the symbol table to find PPCFuncMappings.
  const Elf64_Shdr* shdrs =
      reinterpret_cast<const Elf64_Shdr*>(raw.data() + ehdr.e_shoff);
  const Elf64_Shdr* shstr = &shdrs[ehdr.e_shstrndx];
  const char* shstr_data = reinterpret_cast<const char*>(
      raw.data() + shstr->sh_offset);

  // Find .symtab and .strtab.
  const Elf64_Shdr* symtab = nullptr;
  const Elf64_Shdr* strtab = nullptr;
  for (Elf64_Half i = 0; i < ehdr.e_shnum; ++i) {
    const char* name = shstr_data + shdrs[i].sh_name;
    if (std::strcmp(name, ".symtab") == 0) symtab = &shdrs[i];
    else if (std::strcmp(name, ".strtab") == 0) strtab = &shdrs[i];
  }
  if (!symtab || !strtab) {
    std::fprintf(stderr, "missing .symtab / .strtab\n");
    return 1;
  }
  const Elf64_Sym* syms = reinterpret_cast<const Elf64_Sym*>(
      raw.data() + symtab->sh_offset);
  const char* str_data = reinterpret_cast<const char*>(
      raw.data() + strtab->sh_offset);
  const std::size_t nsym = symtab->sh_size / sizeof(Elf64_Sym);

  // Find PPCFuncMappings symbol.
  const Elf64_Sym* target = nullptr;
  for (std::size_t i = 0; i < nsym; ++i) {
    const char* name = str_data + syms[i].st_name;
    if (std::strcmp(name, "PPCFuncMappings") == 0) {
      target = &syms[i];
      break;
    }
  }
  if (!target) {
    std::fprintf(stderr, "PPCFuncMappings symbol not found in %s\n", obj_path);
    return 1;
  }
  if (target->st_shndx >= ehdr.e_shnum) {
    std::fprintf(stderr, "PPCFuncMappings has bogus section index %u\n",
                 static_cast<unsigned>(target->st_shndx));
    return 1;
  }
  const Elf64_Shdr& data_sh = shdrs[target->st_shndx];

  std::printf("PPCFuncMappings: shndx=%u offset=0x%llx size=0x%llx (%llu B)\n",
              static_cast<unsigned>(target->st_shndx),
              static_cast<unsigned long long>(target->st_value),
              static_cast<unsigned long long>(target->st_size),
              static_cast<unsigned long long>(target->st_size));
  std::printf("section        : offset=0x%llx size=0x%llx type=0x%x\n",
              static_cast<unsigned long long>(data_sh.sh_offset),
              static_cast<unsigned long long>(data_sh.sh_size),
              static_cast<unsigned>(data_sh.sh_type));

  if (target->st_size % 16 != 0) {
    std::fprintf(stderr, "size is not a multiple of 16 -- struct mismatch?\n");
    return 1;
  }
  std::uint32_t count = static_cast<std::uint32_t>(target->st_size / 16);

  // Compose the output: kHeader + entries
  extdata::Header h{extdata::kMagic, extdata::kVersion, count, 0u};
  FILE* out = std::fopen(out_path, "wb");
  if (!out) {
    std::perror(out_path);
    return 1;
  }
  if (std::fwrite(&h, sizeof(h), 1, out) != 1) {
    std::perror("fwrite header");
    std::fclose(out);
    return 1;
  }
  const unsigned char* entries =
      raw.data() + data_sh.sh_offset + (target->st_value - data_sh.sh_addr);
  if (std::fwrite(entries, 16, count, out) != count) {
    std::perror("fwrite entries");
    std::fclose(out);
    return 1;
  }
  std::fclose(out);

  std::printf("wrote %s : %u B header + %u B entries = %u B total\n",
              out_path, static_cast<unsigned>(sizeof(h)),
              count * 16u, static_cast<unsigned>(sizeof(h)) + count * 16u);
  std::printf("size saved vs in-place: 100%% of this section is now off-NRO\n");
  return 0;
}