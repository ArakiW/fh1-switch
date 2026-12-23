// SPDX-License-Identifier: BSD-3-Clause
// filesystem_switch.cpp -- Horizon OS (SDMC / newlib) rex::filesystem helpers.

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <list>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <rex/filesystem.h>
#include <rex/platform.h>
#include <rex/string.h>

static_assert(REX_PLATFORM_SWITCH, "This file is Switch-only");

namespace rex {

std::string path_to_utf8(const std::filesystem::path& path) {
  return path.string();
}

std::u16string path_to_utf16(const std::filesystem::path& path) {
  return rex::string::to_utf16(path.string());
}

std::filesystem::path to_path(const std::string_view source) {
  return std::filesystem::path(source);
}

std::filesystem::path to_path(const std::u16string_view source) {
  return std::filesystem::path(rex::string::to_utf8(source));
}

namespace filesystem {

namespace {

std::atomic<bool> g_romfs2_mounted{false};

std::string MakeRomfs2FallbackPath(const std::string& p) {
  if (!g_romfs2_mounted.load(std::memory_order_acquire)) {
    return {};
  }
  if (p.size() >= 7 && std::memcmp(p.data(), "romfs:/", 7) == 0) {
    std::string out;
    out.reserve(p.size() + 1);
    out.append("romfs2:/");
    out.append(p.data() + 7, p.size() - 7);
    return out;
  }
  return {};
}

uint64_t ConvertUnixtimeToWinFiletime(time_t unixtime) {
  return (static_cast<uint64_t>(unixtime) * 10000000ULL) + 116444736000000000ULL;
}

bool IsCacheableReadOnlyAssetPath(const std::string& p) {
  if (p.find("/user") != std::string::npos ||
      p.find("/cache") != std::string::npos ||
      p.find("/logs") != std::string::npos ||
      p.find("/tmp") != std::string::npos ||
      p.find("/backups") != std::string::npos) {
    return false;
  }
  return p.find("/game_root") != std::string::npos ||
         p.find("/media/") != std::string::npos;
}

// 64 MiB Read-Only LRU Block Cache (1024 x 64 KiB blocks) for SDMC game assets.
// Covers FH1's full ~56.6 MiB archive/SQLite/index working set with zero
// eviction thrashing while bypassing multi-MB Bink/XMA streams (> 512 KiB).
class ReadOnlyIoBlockCache {
 public:
  static constexpr size_t kBlockShift = 16;
  static constexpr size_t kBlockSize = size_t(1) << kBlockShift;  // 64 KiB
  static constexpr size_t kMaxBlocks = 1024;                      // 64 MiB
  static constexpr size_t kMaxCachedReadBytes = 512u * 1024u;

  uint32_t GetOrAssignFileId(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = path_ids_.find(path);
    if (it != path_ids_.end()) return it->second;
    const uint32_t id = next_file_id_++;
    path_ids_.emplace(path, id);
    return id;
  }

  bool TryReadBlock(uint32_t file_id, uint64_t block_idx, size_t in_block_off,
                    size_t want_bytes, uint8_t* dst, size_t* out_copied,
                    bool* out_reached_eof) {
    const uint64_t key = MakeKey(file_id, block_idx);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = blocks_.find(key);
    if (it == blocks_.end()) {
      misses_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    lru_.splice(lru_.begin(), lru_, it->second.lru_it);
    const uint32_t valid = it->second.valid_bytes;
    if (in_block_off >= valid) {
      *out_copied = 0;
      *out_reached_eof = true;
    } else {
      const size_t avail = static_cast<size_t>(valid) - in_block_off;
      const size_t n = std::min(want_bytes, avail);
      std::memcpy(dst, it->second.data.get() + in_block_off, n);
      *out_copied = n;
      *out_reached_eof = (valid < kBlockSize) && (in_block_off + n >= valid);
    }
    hits_.fetch_add(1, std::memory_order_relaxed);
    return true;
  }

  // Allocates or recycles a 64 KiB buffer for a cache miss (lock-free during I/O).
  std::unique_ptr<uint8_t[]> AcquireScratchBlock() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (blocks_.size() >= kMaxBlocks && !lru_.empty()) {
        const uint64_t victim_key = lru_.back();
        lru_.pop_back();
        auto vit = blocks_.find(victim_key);
        if (vit != blocks_.end()) {
          std::unique_ptr<uint8_t[]> recycled = std::move(vit->second.data);
          blocks_.erase(vit);
          return recycled;
        }
      }
    }
    return std::unique_ptr<uint8_t[]>(new (std::nothrow) uint8_t[kBlockSize]);
  }

  void InsertBlock(uint32_t file_id, uint64_t block_idx,
                   std::unique_ptr<uint8_t[]> data, uint32_t valid_bytes) {
    if (!data) return;
    const uint64_t key = MakeKey(file_id, block_idx);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = blocks_.find(key);
    if (it != blocks_.end()) {
      it->second.data = std::move(data);
      it->second.valid_bytes = valid_bytes;
      lru_.splice(lru_.begin(), lru_, it->second.lru_it);
      return;
    }
    while (blocks_.size() >= kMaxBlocks && !lru_.empty()) {
      const uint64_t victim = lru_.back();
      lru_.pop_back();
      blocks_.erase(victim);
    }
    lru_.push_front(key);
    blocks_.emplace(key, BlockEntry{std::move(data), valid_bytes, lru_.begin()});
  }

  void GetStats(uint64_t* out_hits, uint64_t* out_misses, uint64_t* out_blocks) {
    if (out_hits) *out_hits = hits_.load(std::memory_order_relaxed);
    if (out_misses) *out_misses = misses_.load(std::memory_order_relaxed);
    if (out_blocks) {
      std::lock_guard<std::mutex> lock(mutex_);
      *out_blocks = static_cast<uint64_t>(blocks_.size());
    }
  }

  void Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    blocks_.clear();
    lru_.clear();
    hits_.store(0, std::memory_order_relaxed);
    misses_.store(0, std::memory_order_relaxed);
  }

 private:
  struct BlockEntry {
    std::unique_ptr<uint8_t[]> data;
    uint32_t valid_bytes = 0;
    std::list<uint64_t>::iterator lru_it;
  };

  static uint64_t MakeKey(uint32_t file_id, uint64_t block_idx) {
    return (static_cast<uint64_t>(file_id) << 32) | (block_idx & 0xFFFFFFFFULL);
  }

  std::mutex mutex_;
  uint32_t next_file_id_ = 1;
  std::unordered_map<std::string, uint32_t> path_ids_;
  std::list<uint64_t> lru_;
  std::unordered_map<uint64_t, BlockEntry> blocks_;
  std::atomic<uint64_t> hits_{0};
  std::atomic<uint64_t> misses_{0};
};

ReadOnlyIoBlockCache& GetIoBlockCache() {
  static ReadOnlyIoBlockCache cache;
  return cache;
}

class SwitchFileHandle final : public FileHandle {
 public:
  SwitchFileHandle(std::filesystem::path path, int fd, bool read_only_cacheable)
      : FileHandle(std::move(path)),
        fd_(fd),
        cache_file_id_(read_only_cacheable
                           ? GetIoBlockCache().GetOrAssignFileId(this->path().string())
                           : 0u) {}

  ~SwitchFileHandle() override {
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
  }

  bool Read(size_t file_offset, void* buffer, size_t buffer_length,
            size_t* out_bytes_read) override {
    if (buffer_length == 0) {
      if (out_bytes_read) *out_bytes_read = 0;
      return true;
    }

    // Fast path: 32 MiB read-only LRU block cache for game assets <= 256 KiB.
    if (cache_file_id_ != 0u &&
        buffer_length <= ReadOnlyIoBlockCache::kMaxCachedReadBytes) {
      auto& cache = GetIoBlockCache();
      uint8_t* dst = static_cast<uint8_t*>(buffer);
      size_t total = 0;
      bool cache_oom = false;
      while (total < buffer_length) {
        const size_t cur_off = file_offset + total;
        const uint64_t blk_idx = cur_off >> ReadOnlyIoBlockCache::kBlockShift;
        const size_t in_blk = cur_off & (ReadOnlyIoBlockCache::kBlockSize - 1u);
        const size_t want =
            std::min(buffer_length - total, ReadOnlyIoBlockCache::kBlockSize - in_blk);

        size_t copied = 0;
        bool hit_eof = false;
        if (cache.TryReadBlock(cache_file_id_, blk_idx, in_blk, want,
                               dst + total, &copied, &hit_eof)) {
          total += copied;
          if (hit_eof || copied < want) break;
          continue;
        }

        // Cache miss: read aligned 64 KiB block from SDMC under io_mutex_ only.
        std::unique_ptr<uint8_t[]> blk = cache.AcquireScratchBlock();
        if (!blk) {
          cache_oom = true;
          break;
        }
        size_t blk_read = 0;
        {
          std::lock_guard<std::mutex> lock(io_mutex_);
          if (fd_ < 0) {
            if (out_bytes_read) *out_bytes_read = total;
            return false;
          }
          const off_t blk_off =
              static_cast<off_t>(blk_idx << ReadOnlyIoBlockCache::kBlockShift);
          if (::lseek(fd_, blk_off, SEEK_SET) < 0) {
            if (out_bytes_read) *out_bytes_read = total;
            return false;
          }
          while (blk_read < ReadOnlyIoBlockCache::kBlockSize) {
            const ssize_t n =
                ::read(fd_, blk.get() + blk_read,
                       ReadOnlyIoBlockCache::kBlockSize - blk_read);
            if (n < 0) {
              if (out_bytes_read) *out_bytes_read = total;
              return false;
            }
            if (n == 0) break;
            blk_read += static_cast<size_t>(n);
          }
        }

        if (in_blk < blk_read) {
          const size_t n = std::min(want, blk_read - in_blk);
          std::memcpy(dst + total, blk.get() + in_blk, n);
          total += n;
        }
        const bool eof_here = (blk_read < ReadOnlyIoBlockCache::kBlockSize);
        if (blk_read > 0) {
          cache.InsertBlock(cache_file_id_, blk_idx, std::move(blk),
                            static_cast<uint32_t>(blk_read));
        }
        if (eof_here || in_blk >= blk_read) {
          break;
        }
      }
      if (!cache_oom) {
        if (out_bytes_read) *out_bytes_read = total;
        return true;
      }
    }

    std::lock_guard<std::mutex> lock(io_mutex_);
    if (fd_ < 0) {
      if (out_bytes_read) *out_bytes_read = 0;
      return false;
    }
    if (::lseek(fd_, static_cast<off_t>(file_offset), SEEK_SET) < 0) {
      if (out_bytes_read) *out_bytes_read = 0;
      return false;
    }
    uint8_t* dst = static_cast<uint8_t*>(buffer);
    size_t total = 0;
    while (total < buffer_length) {
      ssize_t n = ::read(fd_, dst + total, buffer_length - total);
      if (n < 0) {
        if (out_bytes_read) *out_bytes_read = total;
        return false;
      }
      if (n == 0) break;
      total += static_cast<size_t>(n);
    }
    if (out_bytes_read) *out_bytes_read = total;
    return true;
  }

  bool Write(size_t file_offset, const void* buffer, size_t buffer_length,
             size_t* out_bytes_written) override {
    std::lock_guard<std::mutex> lock(io_mutex_);
    if (fd_ < 0) {
      if (out_bytes_written) *out_bytes_written = 0;
      return false;
    }
    if (::lseek(fd_, static_cast<off_t>(file_offset), SEEK_SET) < 0) {
      if (out_bytes_written) *out_bytes_written = 0;
      return false;
    }
    const uint8_t* src = static_cast<const uint8_t*>(buffer);
    size_t total = 0;
    while (total < buffer_length) {
      ssize_t n = ::write(fd_, src + total, buffer_length - total);
      if (n < 0) {
        if (out_bytes_written) *out_bytes_written = total;
        return false;
      }
      if (n == 0) break;
      total += static_cast<size_t>(n);
    }
    if (out_bytes_written) *out_bytes_written = total;
    return true;
  }

  bool SetLength(size_t length) override {
    std::lock_guard<std::mutex> lock(io_mutex_);
    if (fd_ < 0) return false;
    return ::ftruncate(fd_, static_cast<off_t>(length)) == 0;
  }

  void Flush() override {
    std::lock_guard<std::mutex> lock(io_mutex_);
    if (fd_ >= 0) {
      ::fsync(fd_);
    }
  }

 private:
  std::mutex io_mutex_;
  int fd_ = -1;
  uint32_t cache_file_id_ = 0;
};

}  // namespace

std::filesystem::path GetExecutablePath() {
  return std::filesystem::path("sdmc:/switch/fh1/fh1-switch.nro");
}

std::filesystem::path GetExecutableFolder() {
  return std::filesystem::path("sdmc:/switch/fh1");
}

std::filesystem::path GetUserFolder() {
  return std::filesystem::path("sdmc:/switch/fh1/user");
}

FILE* OpenFile(const std::filesystem::path& path, const std::string_view mode) {
  std::string m(mode);
  FILE* f = std::fopen(path.c_str(), m.c_str());
  if (!f && m.find('w') == std::string::npos && m.find('a') == std::string::npos &&
      m.find('+') == std::string::npos) {
    const std::string fb = MakeRomfs2FallbackPath(path.string());
    if (!fb.empty()) {
      f = std::fopen(fb.c_str(), m.c_str());
    }
  }
  return f;
}

bool Seek(FILE* file, int64_t offset, int origin) {
  return ::fseeko(file, static_cast<off_t>(offset), origin) == 0;
}

int64_t Tell(FILE* file) {
  return static_cast<int64_t>(::ftello(file));
}

bool TruncateStdioFile(FILE* file, uint64_t length) {
  if (!file || std::fflush(file) != 0) {
    return false;
  }
  const int64_t pos = Tell(file);
  if (pos < 0) {
    return false;
  }
  if (::ftruncate(::fileno(file), static_cast<off_t>(length)) != 0) {
    return false;
  }
  if (static_cast<uint64_t>(pos) > length) {
    if (!Seek(file, 0, SEEK_END)) {
      return false;
    }
  }
  return true;
}

bool CreateEmptyFile(const std::filesystem::path& path) {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    ::close(fd);
    return true;
  }
  return false;
}

std::unique_ptr<FileHandle> FileHandle::OpenExisting(
    const std::filesystem::path& path, uint32_t desired_access,
    bool /*allow_share_delete*/) {
  constexpr uint32_t kReadRights =
      FileAccess::kGenericRead | FileAccess::kGenericAll | FileAccess::kFileReadData;
  constexpr uint32_t kWriteRights =
      FileAccess::kGenericWrite | FileAccess::kGenericAll |
      FileAccess::kFileWriteData | FileAccess::kFileAppendData;

  const bool want_read = (desired_access & kReadRights) != 0;
  const bool want_write = (desired_access & kWriteRights) != 0;

  int open_access = O_RDONLY;
  if (want_read && want_write) {
    open_access = O_RDWR;
  } else if (want_write) {
    open_access = O_WRONLY;
  }

  std::filesystem::path actual_path = path;
  int fd = ::open(actual_path.c_str(), open_access);
  if (fd < 0 && open_access == O_RDONLY) {
    const std::string fb = MakeRomfs2FallbackPath(actual_path.string());
    if (!fb.empty()) {
      fd = ::open(fb.c_str(), open_access);
      if (fd >= 0) {
        actual_path = fb;
      }
    }
  }
  if (fd < 0) {
    return nullptr;
  }
  const bool ro_cacheable =
      (open_access == O_RDONLY) && IsCacheableReadOnlyAssetPath(actual_path.string());
  return std::make_unique<SwitchFileHandle>(actual_path, fd, ro_cacheable);
}

namespace {

// Persistent SDMC directory & stat cache for read-only game asset paths.
// Avoids 2,400+ slow Horizon SD card stat()/readdir() calls across boots.
struct VfsStatCache {
  static constexpr char kMagic[8] = {'F', 'H', '1', 'V', 'F', 'S', '0', '1'};
  static constexpr const char* kRomfsIndexPath = "romfs:/vfs_index.bin";
  static constexpr const char* kRomfsSentinel = "romfs:/game_root/default.xex";
  static constexpr const char* kIndexPath = "sdmc:/switch/fh1/cache/vfs_index.bin";
  static constexpr const char* kSdmcSentinel = "sdmc:/switch/fh1/game_root/default.xex";

  std::mutex mutex;
  bool loaded_from_disk = false;
  bool using_romfs = false;
  bool dirty = false;
  std::unordered_map<std::string, FileInfo> info_cache;
  std::unordered_map<std::string, std::vector<FileInfo>> dir_cache;

  static bool IsCacheable(const std::string& p) {
    // Only cache immutable base game_root metadata (exclude /mods/ so newly
    // added or edited user mod overlays are always scanned live).
    if (p.find("/mods") != std::string::npos) return false;
    return p.find("/game_root") != std::string::npos &&
           IsCacheableReadOnlyAssetPath(p);
  }

  static void WriteStr(std::FILE* f, const std::string& s) {
    const uint32_t n = static_cast<uint32_t>(s.size());
    std::fwrite(&n, sizeof(n), 1, f);
    if (n) std::fwrite(s.data(), 1, n, f);
  }
  static bool ReadStr(std::FILE* f, std::string& out) {
    uint32_t n = 0;
    if (std::fread(&n, sizeof(n), 1, f) != 1 || n > 4096u) return false;
    out.resize(n);
    return n == 0 || std::fread(out.data(), 1, n, f) == n;
  }
  static void WriteInfo(std::FILE* f, const FileInfo& fi) {
    const uint8_t ty = (fi.type == FileInfo::Type::kDirectory) ? 1u : 0u;
    std::fwrite(&ty, 1, 1, f);
    const uint64_t sz = static_cast<uint64_t>(fi.total_size);
    std::fwrite(&sz, sizeof(sz), 1, f);
    std::fwrite(&fi.create_timestamp, sizeof(uint64_t), 1, f);
    std::fwrite(&fi.access_timestamp, sizeof(uint64_t), 1, f);
    std::fwrite(&fi.write_timestamp, sizeof(uint64_t), 1, f);
    WriteStr(f, fi.path.string());
    WriteStr(f, fi.name.string());
  }
  static bool ReadInfo(std::FILE* f, FileInfo& fi) {
    uint8_t ty = 0;
    uint64_t sz = 0;
    if (std::fread(&ty, 1, 1, f) != 1 ||
        std::fread(&sz, sizeof(sz), 1, f) != 1 ||
        std::fread(&fi.create_timestamp, sizeof(uint64_t), 1, f) != 1 ||
        std::fread(&fi.access_timestamp, sizeof(uint64_t), 1, f) != 1 ||
        std::fread(&fi.write_timestamp, sizeof(uint64_t), 1, f) != 1) {
      return false;
    }
    std::string p, nm;
    if (!ReadStr(f, p) || !ReadStr(f, nm)) return false;
    fi.type = ty ? FileInfo::Type::kDirectory : FileInfo::Type::kFile;
    fi.total_size = static_cast<size_t>(sz);
    fi.path = p;
    fi.name = nm;
    return true;
  }

  void EnsureLoadedLocked() {
    if (loaded_from_disk) return;
    loaded_from_disk = true;
    struct stat rom_st {};
    const bool has_romfs_game = (::stat(kRomfsSentinel, &rom_st) == 0);
    using_romfs = has_romfs_game;
    const char* idx_path = using_romfs ? kRomfsIndexPath : kIndexPath;
    std::FILE* f = std::fopen(idx_path, "rb");
    if (!f) return;
    char magic[8]{};
    uint32_t info_cnt = 0, dir_cnt = 0;
    if (std::fread(magic, 1, 8, f) != 8 || std::memcmp(magic, kMagic, 8) != 0 ||
        std::fread(&info_cnt, sizeof(info_cnt), 1, f) != 1 ||
        std::fread(&dir_cnt, sizeof(dir_cnt), 1, f) != 1 ||
        info_cnt > 100000u || dir_cnt > 20000u) {
      std::fclose(f);
      return;
    }
    info_cache.reserve(info_cnt);
    for (uint32_t i = 0; i < info_cnt; ++i) {
      std::string k;
      FileInfo fi;
      if (!ReadStr(f, k) || !ReadInfo(f, fi)) {
        info_cache.clear();
        dir_cache.clear();
        std::fclose(f);
        return;
      }
      info_cache.emplace(std::move(k), std::move(fi));
    }
    dir_cache.reserve(dir_cnt);
    for (uint32_t i = 0; i < dir_cnt; ++i) {
      std::string k;
      uint32_t n = 0;
      if (!ReadStr(f, k) || std::fread(&n, sizeof(n), 1, f) != 1 || n > 50000u) {
        info_cache.clear();
        dir_cache.clear();
        std::fclose(f);
        return;
      }
      std::vector<FileInfo> entries;
      entries.reserve(n);
      for (uint32_t j = 0; j < n; ++j) {
        FileInfo fi;
        if (!ReadInfo(f, fi)) {
          info_cache.clear();
          dir_cache.clear();
          std::fclose(f);
          return;
        }
        entries.push_back(std::move(fi));
      }
      dir_cache.emplace(std::move(k), std::move(entries));
    }
    std::fclose(f);

    // Self-validate pre-built/cached index against default.xex on disk (1 stat)
    // so missing game_root or switching between base disc and Title Update v4
    // auto-invalidates cleanly instead of returning stale phantom hits.
    const char* sentinel = using_romfs ? kRomfsSentinel : kSdmcSentinel;
    auto sit = info_cache.find(sentinel);
    if (sit != info_cache.end()) {
      struct stat st {};
      if (::stat(sentinel, &st) != 0 ||
          static_cast<size_t>(st.st_size) != sit->second.total_size) {
        info_cache.clear();
        dir_cache.clear();
      }
    } else if (using_romfs) {
      info_cache.clear();
      dir_cache.clear();
    }
  }

  static std::string NormalizeKey(const std::string& p) {
    std::string k = p;
    while (k.size() > 1 && k.back() == '/') {
      if (k.size() >= 2 && k[k.size() - 2] == ':') break;  // preserve "sdmc:/" & "romfs:/"
      k.pop_back();
    }
    return k;
  }

  void SaveLocked() {
    if (using_romfs || !dirty || (info_cache.empty() && dir_cache.empty())) return;
    std::FILE* f = std::fopen(kIndexPath, "wb");
    if (!f) return;
    std::fwrite(kMagic, 1, 8, f);
    const uint32_t info_cnt = static_cast<uint32_t>(info_cache.size());
    const uint32_t dir_cnt = static_cast<uint32_t>(dir_cache.size());
    std::fwrite(&info_cnt, sizeof(info_cnt), 1, f);
    std::fwrite(&dir_cnt, sizeof(dir_cnt), 1, f);
    for (const auto& [k, fi] : info_cache) {
      WriteStr(f, k);
      WriteInfo(f, fi);
    }
    for (const auto& [k, vec] : dir_cache) {
      WriteStr(f, k);
      const uint32_t n = static_cast<uint32_t>(vec.size());
      std::fwrite(&n, sizeof(n), 1, f);
      for (const auto& fi : vec) WriteInfo(f, fi);
    }
    std::fclose(f);
    dirty = false;
  }
};

VfsStatCache& GetVfsCache() {
  static VfsStatCache c;
  return c;
}

}  // namespace

bool GetInfo(const std::filesystem::path& path, FileInfo* out_info) {
  const std::string key = VfsStatCache::NormalizeKey(path.string());
  const std::filesystem::path norm_path(key);
  const bool cacheable = VfsStatCache::IsCacheable(key);
  if (cacheable) {
    auto& cache = GetVfsCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.EnsureLoadedLocked();
    auto it = cache.info_cache.find(key);
    if (it != cache.info_cache.end()) {
      *out_info = it->second;
      return true;
    }
    // O(1) negative-probe fast path: if the parent read-only directory has
    // already been enumerated (e.g. via pre-built vfs_index.bin), any child
    // absent from info_cache does not exist — skip the SDMC stat() IPC!
    const std::string parent_key =
        VfsStatCache::NormalizeKey(norm_path.parent_path().string());
    if (!parent_key.empty() &&
        cache.dir_cache.find(parent_key) != cache.dir_cache.end()) {
      return false;
    }
  }
  struct stat st {};
  if (::stat(key.c_str(), &st) != 0) {
    const std::string fb = MakeRomfs2FallbackPath(key);
    if (fb.empty() || ::stat(fb.c_str(), &st) != 0) {
      return false;
    }
  }
  if (S_ISDIR(st.st_mode)) {
    out_info->type = FileInfo::Type::kDirectory;
    out_info->total_size = 0;
  } else {
    out_info->type = FileInfo::Type::kFile;
    out_info->total_size = static_cast<size_t>(st.st_size);
  }
  out_info->path = norm_path.parent_path();
  out_info->name = norm_path.filename();
  out_info->create_timestamp = ConvertUnixtimeToWinFiletime(st.st_ctime);
  out_info->access_timestamp = ConvertUnixtimeToWinFiletime(st.st_atime);
  out_info->write_timestamp = ConvertUnixtimeToWinFiletime(st.st_mtime);
  if (cacheable) {
    auto& cache = GetVfsCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.info_cache.emplace(key, *out_info);
    cache.dirty = true;
  }
  return true;
}

std::vector<FileInfo> ListFiles(const std::filesystem::path& path) {
  const std::string key = VfsStatCache::NormalizeKey(path.string());
  const std::filesystem::path norm_path(key);
  const bool cacheable = VfsStatCache::IsCacheable(key);
  if (cacheable) {
    auto& cache = GetVfsCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.EnsureLoadedLocked();
    auto it = cache.dir_cache.find(key);
    if (it != cache.dir_cache.end()) {
      return it->second;
    }
  }
  std::vector<FileInfo> result;
  std::string list_root = key;
  DIR* dir = ::opendir(list_root.c_str());
  if (!dir) {
    const std::string fb = MakeRomfs2FallbackPath(key);
    if (!fb.empty()) {
      dir = ::opendir(fb.c_str());
      if (dir) {
        list_root = fb;
      }
    }
  }
  if (!dir) {
    return result;
  }
  const std::filesystem::path list_root_path(list_root);
  while (auto* ent = ::readdir(dir)) {
    if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) {
      continue;
    }
    FileInfo info;
    info.name = ent->d_name;
    info.path = norm_path;
    struct stat st {};
    const auto full = norm_path / info.name;
    const auto stat_target = list_root_path / info.name;
    if (::stat(stat_target.c_str(), &st) == 0) {
      info.create_timestamp = ConvertUnixtimeToWinFiletime(st.st_ctime);
      info.access_timestamp = ConvertUnixtimeToWinFiletime(st.st_atime);
      info.write_timestamp = ConvertUnixtimeToWinFiletime(st.st_mtime);
      if (S_ISDIR(st.st_mode)) {
        info.type = FileInfo::Type::kDirectory;
        info.total_size = 0;
      } else {
        info.type = FileInfo::Type::kFile;
        info.total_size = static_cast<size_t>(st.st_size);
      }
    } else if (ent->d_type == DT_DIR) {
      info.type = FileInfo::Type::kDirectory;
      info.total_size = 0;
    } else {
      info.type = FileInfo::Type::kFile;
      info.total_size = 0;
    }
    if (cacheable) {
      auto& cache = GetVfsCache();
      std::lock_guard<std::mutex> lock(cache.mutex);
      cache.info_cache.emplace(full.string(), info);
      cache.dirty = true;
    }
    result.push_back(std::move(info));
  }
  ::closedir(dir);
  if (cacheable) {
    auto& cache = GetVfsCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.dir_cache.emplace(key, result);
    cache.dirty = true;
  }
  return result;
}

}  // namespace filesystem
}  // namespace rex

namespace fh1::switch_platform {

void SaveVfsIndexCache() {
  auto& cache = rex::filesystem::GetVfsCache();
  std::lock_guard<std::mutex> lock(cache.mutex);
  cache.SaveLocked();
}

void GetIoBlockCacheStats(uint64_t* out_hits, uint64_t* out_misses,
                          uint64_t* out_blocks_resident) {
  rex::filesystem::GetIoBlockCache().GetStats(out_hits, out_misses, out_blocks_resident);
}

void ClearIoBlockCache() {
  rex::filesystem::GetIoBlockCache().Clear();
}

void GetVfsIndexCacheStats(size_t* out_info_entries, size_t* out_dir_entries) {
  auto& cache = rex::filesystem::GetVfsCache();
  std::lock_guard<std::mutex> lock(cache.mutex);
  cache.EnsureLoadedLocked();
  if (out_info_entries) *out_info_entries = cache.info_cache.size();
  if (out_dir_entries) *out_dir_entries = cache.dir_cache.size();
}

void SetRomfs2Mounted(bool mounted) {
  rex::filesystem::g_romfs2_mounted.store(mounted, std::memory_order_release);
}

bool IsRomfs2Mounted() {
  return rex::filesystem::g_romfs2_mounted.load(std::memory_order_acquire);
}

std::string ResolveRomfs2Fallback(const std::string& p) {
  return rex::filesystem::MakeRomfs2FallbackPath(p);
}

}  // namespace fh1::switch_platform
