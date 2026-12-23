// SPDX-License-Identifier: BSD-3-Clause
// fh1_switch_stubs.cpp -- Clean no-op Switch stubs for desktop-only
// scripted render-test & SDL audio-probe observers.

#include <cerrno>
#include <cstdlib>
#include <functional>
#include <malloc.h>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include <rex/audio/host_music.h>

#include "fh1_render_test.h"
#include "dlc/rally_audio_probe.h"

namespace pinyon_shift::fh1_render_test {

void Configure(rex::RuntimeConfig& /*config*/) {}
bool Enabled() { return false; }
bool WantsAudioCapture() { return false; }
std::filesystem::path OutputDirectory() { return {}; }
bool ObserveOutput(const rex::system::NativeGuestOutputRenderContext& /*context*/) {
  return false;
}
void ObserveVehiclePose(float /*x*/, float /*y*/, float /*z*/) {}
void ObserveMovieOpened(std::string_view /*guest_path*/) {}
void ObserveFileOpened(std::string_view /*guest_path*/) {}
void ObserveRallyStageSaved() {}
void ObserveGameMode(uint32_t /*mode*/) {}
uint64_t CurrentFrame() { return 0; }
void Start(rex::system::IGraphicsSystem* /*graphics_system*/,
           rex::ui::WindowedAppContext* /*app_context*/,
           rex::ui::Window* /*window*/,
           std::function<void()> /*before_close*/) {}
void Stop() {}

}  // namespace pinyon_shift::fh1_render_test

namespace pinyon_shift::rally {

void ConfigureAudioProbe(rex::RuntimeConfig& /*config*/) {}
void BeginAudioProbeCapture() {}
void FlushAudioProbeCapture() {}

}  // namespace pinyon_shift::rally

namespace rex::audio {

bool HostMusicHasTheMusic() { return false; }

struct HostMusicPlayer::Impl {};
HostMusicPlayer::HostMusicPlayer() = default;
HostMusicPlayer::~HostMusicPlayer() = default;
HostMusicPlayer& HostMusicPlayer::Get() {
  static HostMusicPlayer instance;
  return instance;
}
std::vector<std::filesystem::path> HostMusicPlayer::FindTracks(const std::filesystem::path&) {
  return {};
}
bool HostMusicPlayer::CanDecodeMp3() { return false; }
bool HostMusicPlayer::Play(const std::filesystem::path&) { return false; }
void HostMusicPlayer::Stop() {}
void HostMusicPlayer::SetPaused(bool) {}
void HostMusicPlayer::Next() {}
void HostMusicPlayer::Previous() {}
void HostMusicPlayer::SetVolume(float) {}
void HostMusicPlayer::SetShuffle(bool) {}
HostMusicPlayer::Status HostMusicPlayer::GetStatus() const { return {}; }
void HostMusicPlayer::SetActiveCallback(std::function<void(bool)>) {}
void HostMusicPlayer::Close() {}
std::vector<float> HostMusicPlayer::DecodeForTest(const std::filesystem::path&, int& sr) {
  sr = 0;
  return {};
}

}  // namespace rex::audio

namespace rex::ui {

bool IsTemporalUpscalerActive() { return false; }

namespace {
std::mutex& BindMutex() {
  static std::mutex m;
  return m;
}
std::unordered_map<std::string, std::function<void()>>& BindRegistry() {
  static std::unordered_map<std::string, std::function<void()>> r;
  return r;
}
}  // namespace

void RegisterBind(std::string_view name, std::string_view /*default_key*/,
                  std::string_view /*description*/, std::function<void()> callback) {
  std::lock_guard<std::mutex> lock(BindMutex());
  BindRegistry()[std::string(name)] = std::move(callback);
}

void UnregisterBind(std::string_view name) {
  std::lock_guard<std::mutex> lock(BindMutex());
  BindRegistry().erase(std::string(name));
}

bool TriggerBind(std::string_view name) {
  std::function<void()> cb;
  {
    std::lock_guard<std::mutex> lock(BindMutex());
    auto it = BindRegistry().find(std::string(name));
    if (it == BindRegistry().end() || !it->second) return false;
    cb = it->second;
  }
  cb();
  return true;
}

}  // namespace rex::ui
