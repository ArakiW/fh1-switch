// SPDX-License-Identifier: BSD-3-Clause
// dynlib_switch.cpp -- Horizon OS rex::platform::DynamicLibrary with static
// recompiled-module registry for Switch NRO executables (no dlopen/dlsym).
//
// Allows KernelState::LoadUserModule("SpeechFacade_default.xex" /
// "XMediaFacade_default.xex") to resolve ReXModule_Register and
// ReXModule_GetImageInfo from statically-linked facade translation units.

#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

#include <rex/platform.h>
#include <rex/platform/dynlib.h>

static_assert(REX_PLATFORM_SWITCH, "This file is Switch-only");

namespace fh1::switch_platform {

struct StaticModuleEntry {
  void* register_fn = nullptr;
  void* get_image_info_fn = nullptr;
};

namespace {

std::mutex& RegistryMutex() {
  static std::mutex m;
  return m;
}

std::unordered_map<std::string, StaticModuleEntry>& Registry() {
  static std::unordered_map<std::string, StaticModuleEntry> r;
  return r;
}

std::string NormalizeModuleKey(const std::filesystem::path& path) {
  std::string name = path.stem().string();
  if (name.rfind("lib", 0) == 0 && name.size() > 3) {
    name.erase(0, 3);
  }
  return name;
}

}  // namespace

void RegisterStaticRecompiledModule(const char* shared_lib_name,
                                    void* register_fn,
                                    void* get_image_info_fn) {
  if (!shared_lib_name) return;
  std::lock_guard<std::mutex> lock(RegistryMutex());
  Registry()[shared_lib_name] = StaticModuleEntry{register_fn, get_image_info_fn};
}

}  // namespace fh1::switch_platform

namespace rex::platform {

DynamicLibrary::~DynamicLibrary() {
  Close();
}

DynamicLibrary::DynamicLibrary(DynamicLibrary&& other) noexcept
    : handle_(other.handle_) {
  other.handle_ = nullptr;
}

DynamicLibrary& DynamicLibrary::operator=(DynamicLibrary&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    other.handle_ = nullptr;
  }
  return *this;
}

bool DynamicLibrary::Load(const std::filesystem::path& path,
                          SymbolResolution /*mode*/) {
  Close();
  const std::string key = fh1::switch_platform::NormalizeModuleKey(path);
  std::lock_guard<std::mutex> lock(fh1::switch_platform::RegistryMutex());
  auto& reg = fh1::switch_platform::Registry();
  auto it = reg.find(key);
  if (it == reg.end()) {
    it = reg.find(path.filename().string());
  }
  if (it == reg.end()) {
    return false;
  }
  handle_ = &it->second;
  return true;
}

bool DynamicLibrary::Attach(const std::filesystem::path& path) {
  return Load(path);
}

void DynamicLibrary::Close() {
  handle_ = nullptr;
}

void* DynamicLibrary::GetRawSymbol(const char* name) const {
  if (!handle_ || !name) return nullptr;
  const auto* entry =
      static_cast<const fh1::switch_platform::StaticModuleEntry*>(handle_);
  if (std::strcmp(name, "ReXModule_Register") == 0) {
    return entry->register_fn;
  }
  if (std::strcmp(name, "ReXModule_GetImageInfo") == 0) {
    return entry->get_image_info_fn;
  }
  return nullptr;
}

}  // namespace rex::platform
