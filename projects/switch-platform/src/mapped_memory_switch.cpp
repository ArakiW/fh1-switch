// SPDX-License-Identifier: BSD-3-Clause
// mapped_memory_switch.cpp -- Horizon OS rex::memory::MappedMemory implementation.
//
// Horizon OS does not expose POSIX file-backed mmap(). Instead we load bounded
// files into heap memory on Open() and write back on Flush()/Close() for
// kReadWrite mappings, while refusing oversized files (such as raw 8.7 GiB
// Xbox 360 ISOs) so callers fall back to streaming FileHandle I/O cleanly.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include <sys/stat.h>
#include <unistd.h>

#include <rex/logging.h>
#include <rex/memory/mapped_memory.h>
#include <rex/platform.h>

namespace fh1::switch_platform {
std::string ResolveRomfs2Fallback(const std::string& p);
}

namespace rex::memory {

namespace {

// Safety cap matching fh1nx.nro's memory-map guard: prevent accidental whole-ISO
// allocation into Switch's 3.2 GiB RAM.
constexpr size_t kSwitchMaxMappedFileBytes = 64ULL * 1024ULL * 1024ULL;

class SwitchMappedMemory final : public MappedMemory {
 public:
  SwitchMappedMemory(void* buffer, size_t size, std::filesystem::path path,
                     Mode mode, size_t file_offset)
      : MappedMemory(buffer, size),
        path_(std::move(path)),
        mode_(mode),
        file_offset_(file_offset) {}

  ~SwitchMappedMemory() override { Close(0); }

  void Flush() override {
    if (!data_ || mode_ != Mode::kReadWrite || path_.empty()) {
      return;
    }
    FILE* f = std::fopen(path_.c_str(), "r+b");
    if (!f) return;
    if (fseeko(f, static_cast<off_t>(file_offset_), SEEK_SET) == 0) {
      std::fwrite(data_, 1, size_, f);
      std::fflush(f);
    }
    std::fclose(f);
  }

  void Close(uint64_t truncate_size) override {
    if (data_) {
      if (mode_ == Mode::kReadWrite) {
        Flush();
      }
      std::free(data_);
      data_ = nullptr;
      size_ = 0;
    }
    if (truncate_size && !path_.empty() && mode_ == Mode::kReadWrite) {
      ::truncate(path_.c_str(), static_cast<off_t>(truncate_size));
    }
  }

 private:
  std::filesystem::path path_;
  Mode mode_ = Mode::kRead;
  size_t file_offset_ = 0;
};

}  // namespace

std::unique_ptr<MappedMemory> MappedMemory::Open(
    const std::filesystem::path& path, Mode mode, size_t offset, size_t length) {
  std::filesystem::path actual_path = path;
  struct stat st {};
  if (::stat(actual_path.c_str(), &st) != 0) {
    if (mode != Mode::kReadWrite) {
      const std::string fb = fh1::switch_platform::ResolveRomfs2Fallback(actual_path.string());
      if (!fb.empty() && ::stat(fb.c_str(), &st) == 0) {
        actual_path = fb;
      } else {
        return nullptr;
      }
    } else {
      return nullptr;
    }
  }
  const uint64_t file_size = static_cast<uint64_t>(st.st_size);
  if (offset > file_size) {
    return nullptr;
  }

  size_t map_len = length;
  if (map_len == 0) {
    const uint64_t remaining = file_size - offset;
    if (remaining > kSwitchMaxMappedFileBytes) {
      REXLOG_WARN("MappedMemory::Open('{}'): refusing {} bytes (> {} MiB Switch cap)",
                  actual_path.string(), remaining, kSwitchMaxMappedFileBytes / (1024 * 1024));
      return nullptr;
    }
    map_len = static_cast<size_t>(remaining);
  } else if (map_len > kSwitchMaxMappedFileBytes) {
    REXLOG_WARN("MappedMemory::Open('{}'): refusing requested {} bytes (> {} MiB Switch cap)",
                actual_path.string(), map_len, kSwitchMaxMappedFileBytes / (1024 * 1024));
    return nullptr;
  }

  FILE* f = std::fopen(actual_path.c_str(), mode == Mode::kReadWrite ? "r+b" : "rb");
  if (!f) {
    return nullptr;
  }

  void* buf = std::malloc(map_len ? map_len : 1);
  if (!buf) {
    std::fclose(f);
    return nullptr;
  }

  if (map_len > 0) {
    if (fseeko(f, static_cast<off_t>(offset), SEEK_SET) != 0) {
      std::free(buf);
      std::fclose(f);
      return nullptr;
    }
    const size_t nread = std::fread(buf, 1, map_len, f);
    if (nread < map_len) {
      std::memset(static_cast<uint8_t*>(buf) + nread, 0, map_len - nread);
    }
  }
  std::fclose(f);

  return std::make_unique<SwitchMappedMemory>(buf, map_len, actual_path, mode, offset);
}

std::unique_ptr<ChunkedMappedMemoryWriter> ChunkedMappedMemoryWriter::Open(
    const std::filesystem::path& /*path*/, size_t /*chunk_size*/,
    bool /*low_address_space*/) {
  return nullptr;
}

}  // namespace rex::memory
