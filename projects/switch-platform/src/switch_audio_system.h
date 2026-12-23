// SPDX-License-Identifier: BSD-3-Clause
// switch_audio_system.h -- Native Nintendo Switch libnx audout audio backend
// for ShiftGlue SDK (zero SDL3 dependency).
//
// Incorporates fh1nx.nro pacing design:
//   - 48 kHz, 2-channel, S16 PCM via libnx audout.
//   - ARM64 NEON 5.1 BE float -> interleaved stereo LE float downmix via
//     rex::audio::conversion::sequential_6_BE_to_interleaved_2_LE.
//   - 187.5 Hz (5.333 ms = 256 samples / 48 kHz) paced pump thread +
//     10-frame queue cushion to avoid FMOD starvation / stutter on Switch.

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <queue>
#include <stack>
#include <thread>

#include <switch.h>

#include <rex/audio/audio_driver.h>
#include <rex/audio/audio_system.h>
#include <rex/thread.h>

namespace rex::audio::sw {

class SwitchAudioDriver final : public AudioDriver {
 public:
  SwitchAudioDriver(memory::Memory* memory, rex::thread::Semaphore* semaphore);
  ~SwitchAudioDriver() override;

  bool Initialize();
  void SubmitFrame(uint32_t frame_ptr) final;
  void SubmitHostFrame(const uint32_t* frame) override;
  void Shutdown();

  bool audout_active() const { return audout_ready_; }
  uint64_t frames_submitted() const { return frames_submitted_.load(std::memory_order_relaxed); }
  uint64_t frames_pumped() const { return frames_pumped_.load(std::memory_order_relaxed); }
  uint64_t audout_recoveries() const { return recoveries_.load(std::memory_order_relaxed); }

 private:
  void PumpThreadMain();
  void DrainReleasedBuffersLocked();
  void RecoverAudioOutLocked();

  static constexpr uint32_t kSampleRate = 48000;
  static constexpr uint32_t kGuestChannels = 6;
  static constexpr uint32_t kOutChannels = 2;
  static constexpr uint32_t kChannelSamples = 256;
  static constexpr uint32_t kGuestFrameSamples = kGuestChannels * kChannelSamples;  // 1536 floats
  static constexpr uint32_t kOutFrameSamples = kOutChannels * kChannelSamples;      // 512 int16
  static constexpr size_t kOutDataBytes = kOutFrameSamples * sizeof(int16_t);       // 1024 B
  static constexpr size_t kOutBufAlignedBytes = 0x1000;                             // 4 KiB page
  // 10-frame queue cushion + 2 spare slots = 12 page-aligned audout buffers.
  static constexpr size_t kAudoutSlots = 12;
  static constexpr size_t kTargetQueuedSlots = 10;

  rex::thread::Semaphore* semaphore_ = nullptr;
  bool audout_initialized_ = false;
  bool audout_ready_ = false;

  AudioOutBuffer slots_[kAudoutSlots]{};
  void* slot_mem_ = nullptr;
  bool slot_in_flight_[kAudoutSlots]{};
  size_t in_flight_count_ = 0;
  uint32_t stall_ticks_ = 0;

  std::thread pump_thread_;
  std::atomic<bool> running_{false};
  std::atomic<uint64_t> frames_submitted_{0};
  std::atomic<uint64_t> frames_pumped_{0};
  std::atomic<uint64_t> recoveries_{0};

  std::mutex frames_mutex_;
  std::queue<float*> frames_queued_;
  std::stack<float*> frames_unused_;
};

class SwitchAudioSystem final : public AudioSystem {
 public:
  explicit SwitchAudioSystem(runtime::FunctionDispatcher* function_dispatcher);
  ~SwitchAudioSystem() override;

  static bool IsAvailable() { return true; }
  static std::unique_ptr<AudioSystem> Create(runtime::FunctionDispatcher* function_dispatcher);

  X_STATUS CreateDriver(size_t index, rex::thread::Semaphore* semaphore,
                        AudioDriver** out_driver) override;
  void DestroyDriver(AudioDriver* driver) override;

 protected:
  void Initialize() override;
};

}  // namespace rex::audio::sw
