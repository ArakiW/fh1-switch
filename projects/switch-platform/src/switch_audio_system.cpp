// SPDX-License-Identifier: BSD-3-Clause
// switch_audio_system.cpp -- Native Nintendo Switch libnx audout audio backend.

#include "switch_audio_system.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#endif

#include <rex/assert.h>
#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/audio/flags.h>
#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(audio_mute, false, "Audio", "Mute audio output");

namespace rex::audio::sw {

namespace {

constexpr size_t kMaxQueuedGuestFrames = 8;  // ~42 ms max audio latency cap

inline int16_t FloatToS16(float v) {
  const float clamped = std::clamp(v, -1.0f, 1.0f);
  const float scaled = clamped * 32767.0f;
  return static_cast<int16_t>(scaled >= 0.0f ? (scaled + 0.5f) : (scaled - 0.5f));
}

void ConvertFloatStereoToS16(int16_t* __restrict dst, const float* __restrict src,
                             uint32_t count) {
  uint32_t i = 0;
#if defined(__aarch64__) || defined(_M_ARM64)
  const float32x4_t vmin = vdupq_n_f32(-1.0f);
  const float32x4_t vmax = vdupq_n_f32(1.0f);
  const float32x4_t vscale = vdupq_n_f32(32767.0f);
  for (; i + 8u <= count; i += 8u) {
    float32x4_t f0 = vmulq_f32(vminq_f32(vmaxq_f32(vld1q_f32(src + i), vmin), vmax), vscale);
    float32x4_t f1 = vmulq_f32(vminq_f32(vmaxq_f32(vld1q_f32(src + i + 4u), vmin), vmax), vscale);
    int16x4_t s0 = vqmovn_s32(vcvtaq_s32_f32(f0));
    int16x4_t s1 = vqmovn_s32(vcvtaq_s32_f32(f1));
    vst1q_s16(dst + i, vcombine_s16(s0, s1));
  }
#endif
  for (; i < count; ++i) {
    dst[i] = FloatToS16(src[i]);
  }
}

}  // namespace

SwitchAudioDriver::SwitchAudioDriver(memory::Memory* memory,
                                     rex::thread::Semaphore* semaphore)
    : AudioDriver(memory), semaphore_(semaphore) {}

SwitchAudioDriver::~SwitchAudioDriver() {
  Shutdown();
}

bool SwitchAudioDriver::Initialize() {
  // Allocate 12 contiguous 4 KiB-aligned buffers for libnx audout.
  slot_mem_ = std::aligned_alloc(kOutBufAlignedBytes, kAudoutSlots * kOutBufAlignedBytes);
  if (slot_mem_) {
    std::memset(slot_mem_, 0, kAudoutSlots * kOutBufAlignedBytes);
    for (size_t i = 0; i < kAudoutSlots; ++i) {
      slots_[i].next = nullptr;
      slots_[i].buffer = static_cast<uint8_t*>(slot_mem_) + i * kOutBufAlignedBytes;
      slots_[i].buffer_size = kOutBufAlignedBytes;
      slots_[i].data_size = kOutDataBytes;
      slots_[i].data_offset = 0;
      slot_in_flight_[i] = false;
    }
  }

  Result rc = audoutInitialize();
  if (R_SUCCEEDED(rc)) {
    audout_initialized_ = true;
    rc = audoutStartAudioOut();
    if (R_SUCCEEDED(rc) && slot_mem_) {
      audout_ready_ = true;
      REXAPU_INFO("SwitchAudioDriver: audout started ({} Hz, {} ch, fmt={})",
                  audoutGetSampleRate(), audoutGetChannelCount(),
                  static_cast<int>(audoutGetPcmFormat()));
    } else {
      REXAPU_WARN("SwitchAudioDriver: audoutStartAudioOut failed (0x{:08X}), using silent pacer",
                  static_cast<uint32_t>(rc));
    }
  } else {
    REXAPU_WARN("SwitchAudioDriver: audoutInitialize failed (0x{:08X}), using silent pacer",
                static_cast<uint32_t>(rc));
  }

  running_.store(true, std::memory_order_release);
  pump_thread_ = std::thread(&SwitchAudioDriver::PumpThreadMain, this);
  return true;
}

void SwitchAudioDriver::SubmitFrame(uint32_t frame_ptr) {
  if (!memory_) return;
  SubmitHostFrame(memory_->TranslateVirtual<const uint32_t*>(frame_ptr));
}

void SwitchAudioDriver::SubmitHostFrame(const uint32_t* input_frame) {
  if (!input_frame) return;
  float* buf = nullptr;
  {
    std::lock_guard<std::mutex> lock(frames_mutex_);
    if (frames_unused_.empty()) {
      buf = new float[kGuestFrameSamples];
    } else {
      buf = frames_unused_.top();
      frames_unused_.pop();
    }
  }
  std::memcpy(buf, input_frame, kGuestFrameSamples * sizeof(float));
  bool dropped_stale = false;
  {
    std::lock_guard<std::mutex> lock(frames_mutex_);
    // Prevent audio latency buildup during fast-load bursts by dropping stale
    // head frames beyond ~42 ms and releasing the guest pacer semaphore.
    if (frames_queued_.size() >= kMaxQueuedGuestFrames) {
      float* stale = frames_queued_.front();
      frames_queued_.pop();
      frames_unused_.push(stale);
      dropped_stale = true;
    }
    frames_queued_.push(buf);
  }
  if (dropped_stale && semaphore_) {
    semaphore_->Release(1, nullptr);
  }
  frames_submitted_.fetch_add(1, std::memory_order_relaxed);
}

void SwitchAudioDriver::DrainReleasedBuffersLocked() {
  if (!audout_ready_ || in_flight_count_ == 0) return;
  AudioOutBuffer* released = nullptr;
  u32 released_count = 0;
  // Non-blocking drain of all completed audout buffers.
  while (in_flight_count_ > 0) {
    released = nullptr;
    released_count = 0;
    Result rc = audoutGetReleasedAudioOutBuffer(&released, &released_count);
    if (R_FAILED(rc) || released_count == 0 || !released) {
      break;
    }
    for (size_t i = 0; i < kAudoutSlots; ++i) {
      if (&slots_[i] == released && slot_in_flight_[i]) {
        slot_in_flight_[i] = false;
        --in_flight_count_;
        break;
      }
    }
  }
}

void SwitchAudioDriver::RecoverAudioOutLocked() {
  if (!audout_initialized_ || !slot_mem_) return;
  AudioOutState st = AudioOutState_Stopped;
  const Result st_rc = audoutGetAudioOutState(&st);
  if (R_SUCCEEDED(st_rc) && st == AudioOutState_Started) {
    audoutStopAudioOut();
  }
  for (size_t i = 0; i < kAudoutSlots; ++i) {
    slot_in_flight_[i] = false;
  }
  in_flight_count_ = 0;
  stall_ticks_ = 0;
  const Result rc = audoutStartAudioOut();
  audout_ready_ = R_SUCCEEDED(rc);
  recoveries_.fetch_add(1, std::memory_order_relaxed);
  REXAPU_INFO("SwitchAudioDriver: audout recovery rc=0x{:08X} ready={}",
              static_cast<uint32_t>(rc), audout_ready_ ? 1 : 0);
}

void SwitchAudioDriver::PumpThreadMain() {
  // Raise audio pacer thread above normal application threads (0x2C) so audio
  // frames stay steady under heavy 3-core CPU load on Tegra X1.
  svcSetThreadPriority(CUR_THREAD_HANDLE, 0x28);

  // Exact 187.5 Hz frame cadence: 256 samples / 48,000 Hz = 5,333,333 ns.
  constexpr auto kFramePeriod = std::chrono::nanoseconds(5333333);
  float stereo_f32[kOutFrameSamples];

  auto next_tick = std::chrono::steady_clock::now();

  while (running_.load(std::memory_order_acquire)) {
    next_tick += kFramePeriod;
    const auto now = std::chrono::steady_clock::now();
    bool resumed_from_suspend = false;
    if (next_tick > now) {
      const auto sleep_ns =
          std::chrono::duration_cast<std::chrono::nanoseconds>(next_tick - now).count();
      if (sleep_ns > 0) {
        svcSleepThread(static_cast<s64>(sleep_ns));
      }
    } else if (now - next_tick > std::chrono::milliseconds(50)) {
      // Catch up cleanly after suspend/pause without burst-draining.
      if (now - next_tick > std::chrono::milliseconds(200)) {
        resumed_from_suspend = true;
      }
      next_tick = now;
    }

    if (resumed_from_suspend && audout_initialized_) {
      AudioOutState st = AudioOutState_Stopped;
      if (R_FAILED(audoutGetAudioOutState(&st)) || st != AudioOutState_Started) {
        RecoverAudioOutLocked();
      }
    }

    if (audout_ready_) {
      const size_t before_drain = in_flight_count_;
      DrainReleasedBuffersLocked();
      if (in_flight_count_ >= kTargetQueuedSlots && in_flight_count_ == before_drain) {
        if (++stall_ticks_ >= 20u) {
          // Horizon audout stalled across sleep/HOME resume: reset & restart cleanly.
          RecoverAudioOutLocked();
        }
      } else {
        stall_ticks_ = 0;
      }
    }

    float* guest_buf = nullptr;
    {
      std::lock_guard<std::mutex> lock(frames_mutex_);
      if (!frames_queued_.empty()) {
        guest_buf = frames_queued_.front();
        frames_queued_.pop();
      }
    }

    if (audout_ready_) {
      // Find a free slot while keeping up to kTargetQueuedSlots (10) cushioned
      // in Horizon's audout queue.
      int free_slot = -1;
      if (in_flight_count_ < kTargetQueuedSlots) {
        for (size_t i = 0; i < kAudoutSlots; ++i) {
          if (!slot_in_flight_[i]) {
            free_slot = static_cast<int>(i);
            break;
          }
        }
      }

      if (free_slot >= 0) {
        auto* dst_s16 = static_cast<int16_t*>(slots_[free_slot].buffer);
        if (!guest_buf || REXCVAR_GET(audio_mute)) {
          std::memset(dst_s16, 0, kOutDataBytes);
        } else {
          const StereoFold fold = GetStereoFold();
          const float gain = GetOutputGain();
          conversion::sequential_6_BE_to_interleaved_2_LE(
              stereo_f32, guest_buf, kChannelSamples, fold, gain);
          ConvertFloatStereoToS16(dst_s16, stereo_f32, kOutFrameSamples);
        }
        slots_[free_slot].data_size = kOutDataBytes;
        Result rc = audoutAppendAudioOutBuffer(&slots_[free_slot]);
        if (R_SUCCEEDED(rc)) {
          slot_in_flight_[free_slot] = true;
          ++in_flight_count_;
          stall_ticks_ = 0;
        } else {
          RecoverAudioOutLocked();
        }
      }
    }

    if (guest_buf) {
      {
        std::lock_guard<std::mutex> lock(frames_mutex_);
        frames_unused_.push(guest_buf);
      }
      if (semaphore_) {
        semaphore_->Release(1, nullptr);
      }
      frames_pumped_.fetch_add(1, std::memory_order_relaxed);
    }
  }
}

void SwitchAudioDriver::Shutdown() {
  if (running_.exchange(false, std::memory_order_acq_rel)) {
    if (pump_thread_.joinable()) {
      pump_thread_.join();
    }
  }
  if (audout_ready_) {
    audoutStopAudioOut();
    audout_ready_ = false;
  }
  if (audout_initialized_) {
    audoutExit();
    audout_initialized_ = false;
  }
  if (slot_mem_) {
    std::free(slot_mem_);
    slot_mem_ = nullptr;
  }
  in_flight_count_ = 0;
  std::lock_guard<std::mutex> lock(frames_mutex_);
  while (!frames_unused_.empty()) {
    delete[] frames_unused_.top();
    frames_unused_.pop();
  }
  while (!frames_queued_.empty()) {
    delete[] frames_queued_.front();
    frames_queued_.pop();
  }
}

// ============================================================================
// SwitchAudioSystem
// ============================================================================

std::unique_ptr<AudioSystem> SwitchAudioSystem::Create(
    runtime::FunctionDispatcher* function_dispatcher) {
  return std::make_unique<SwitchAudioSystem>(function_dispatcher);
}

SwitchAudioSystem::SwitchAudioSystem(runtime::FunctionDispatcher* function_dispatcher)
    : AudioSystem(function_dispatcher) {}

SwitchAudioSystem::~SwitchAudioSystem() = default;

void SwitchAudioSystem::Initialize() {
  AudioSystem::Initialize();
}

X_STATUS SwitchAudioSystem::CreateDriver(size_t /*index*/,
                                         rex::thread::Semaphore* semaphore,
                                         AudioDriver** out_driver) {
  assert_not_null(out_driver);
  auto* driver = new SwitchAudioDriver(memory_, semaphore);
  if (!driver->Initialize()) {
    driver->Shutdown();
    delete driver;
    return X_STATUS_UNSUCCESSFUL;
  }
  *out_driver = driver;
  return X_STATUS_SUCCESS;
}

void SwitchAudioSystem::DestroyDriver(AudioDriver* driver) {
  assert_not_null(driver);
  auto* sw_driver = dynamic_cast<SwitchAudioDriver*>(driver);
  assert_not_null(sw_driver);
  sw_driver->Shutdown();
  delete sw_driver;
}

}  // namespace rex::audio::sw
