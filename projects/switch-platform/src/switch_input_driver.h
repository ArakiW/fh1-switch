// SPDX-License-Identifier: BSD-3-Clause
// switch_input_driver.h -- Native Nintendo Switch libnx HID input driver
// for ShiftGlue SDK (zero SDL3 dependency).

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include <switch.h>

#include <rex/input/input_driver.h>

namespace rex::input::sw {

class SwitchInputDriver final : public InputDriver {
 public:
  explicit SwitchInputDriver(rex::ui::Window* window, size_t window_z_order = 0);
  ~SwitchInputDriver() override;

  X_STATUS Setup() override;
  void EnumerateDevices(std::vector<DeviceInfo>& out) override;
  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) override;
  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t flags,
                                 X_INPUT_CAPABILITIES* out_caps) override;
  X_RESULT SetDeviceVibration(DeviceId id, X_INPUT_VIBRATION* vibration) override;
  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t flags,
                              X_INPUT_KEYSTROKE* out_keystroke) override;
  void ReleaseFeedback(bool crashing) override;

 private:
  static constexpr DeviceId kSwitchPadId = static_cast<DeviceId>(0x4E585031ULL);  // "NXP1"

  void InitVibrationHandlesLocked();
  void SendVibrationLocked(float left_amp, float right_amp);

  std::mutex mutex_;
  bool initialized_ = false;
  PadState pad_{};
  u32 last_style_set_ = 0;
  HidVibrationDeviceHandle vib_handles_[2]{};
  s32 vib_count_ = 0;
  bool vib_ready_ = false;
  uint32_t packet_number_ = 0;
  uint16_t last_buttons_ = 0;
  uint8_t last_lt_ = 0;
  uint8_t last_rt_ = 0;
  int16_t last_lx_ = 0;
  int16_t last_ly_ = 0;
  int16_t last_rx_ = 0;
  int16_t last_ry_ = 0;
};

}  // namespace rex::input::sw
