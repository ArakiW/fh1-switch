// SPDX-License-Identifier: BSD-3-Clause
// switch_input_driver.cpp -- Native Nintendo Switch libnx HID input driver.
//
// Maps Switch controllers (Handheld / Pro / Dual Joy-Con / GC) to Xbox 360
// XINPUT state using positional face-button ergonomics:
//   Switch B (bottom) -> Xbox A
//   Switch A (right)  -> Xbox B
//   Switch Y (left)   -> Xbox X
//   Switch X (top)    -> Xbox Y
// Plus HD rumble via hidSendVibrationValue.

#include "switch_input_driver.h"

#include <algorithm>
#include <atomic>
#include <cstring>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(switch_autotest_input, false, "Input",
                    "Emulator QA: pulse Start/A through menus then hold RT throttle (default false).")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace rex::input::sw {

namespace {

inline int16_t ClampStick(s32 raw) {
  return static_cast<int16_t>(std::clamp<s32>(raw, -32768, 32767));
}

}  // namespace

SwitchInputDriver::SwitchInputDriver(rex::ui::Window* window, size_t window_z_order)
    : InputDriver(window, window_z_order) {}

SwitchInputDriver::~SwitchInputDriver() {
  ReleaseFeedback(false);
}

X_STATUS SwitchInputDriver::Setup() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) {
    return X_STATUS_SUCCESS;
  }
  padConfigureInput(1, HidNpadStyleSet_NpadStandard | HidNpadStyleTag_NpadGc);
  padInitializeDefault(&pad_);
  padUpdate(&pad_);
  InitVibrationHandlesLocked();
  initialized_ = true;
  return X_STATUS_SUCCESS;
}

void SwitchInputDriver::InitVibrationHandlesLocked() {
  if (vib_ready_ && vib_count_ > 0) {
    HidVibrationValue zero[2]{};
    hidSendVibrationValues(vib_handles_, zero, vib_count_);
  }
  std::memset(vib_handles_, 0, sizeof(vib_handles_));
  vib_count_ = 0;
  vib_ready_ = false;

  const u32 style = padGetStyleSet(&pad_);
  last_style_set_ = style;

  Result rc = MAKERESULT(Module_Libnx, LibnxError_NotFound);
  if (padIsHandheld(&pad_) || (style & HidNpadStyleTag_NpadHandheld)) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    if (R_SUCCEEDED(rc)) vib_count_ = 2;
  } else if (style & HidNpadStyleTag_NpadJoyDual) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
    if (R_SUCCEEDED(rc)) vib_count_ = 2;
  } else if (style & HidNpadStyleTag_NpadFullKey) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey);
    if (R_SUCCEEDED(rc)) vib_count_ = 1;
  } else if (style & HidNpadStyleTag_NpadJoyLeft) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyLeft);
    if (R_SUCCEEDED(rc)) vib_count_ = 1;
  } else if (style & HidNpadStyleTag_NpadJoyRight) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyRight);
    if (R_SUCCEEDED(rc)) vib_count_ = 1;
  }

  // Startup fallback before first controller poll returns a style mask.
  if (R_FAILED(rc)) {
    rc = hidInitializeVibrationDevices(
        vib_handles_, 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    if (R_SUCCEEDED(rc)) {
      vib_count_ = 2;
    } else {
      rc = hidInitializeVibrationDevices(
          vib_handles_, 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
      if (R_SUCCEEDED(rc)) {
        vib_count_ = 2;
      } else {
        rc = hidInitializeVibrationDevices(
            vib_handles_, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey);
        if (R_SUCCEEDED(rc)) vib_count_ = 1;
      }
    }
  }
  if (R_SUCCEEDED(rc) && vib_count_ > 0) {
    vib_ready_ = true;
  }
}

void SwitchInputDriver::SendVibrationLocked(float left_amp, float right_amp) {
  if (!vib_ready_ || vib_count_ <= 0) return;
  HidVibrationValue vals[2]{};
  if (vib_count_ == 1) {
    // Single motor device (Pro Controller / single Joy-Con): blend Xbox left
    // (low-freq) + right (high-freq) motors directly into the single device.
    vals[0].amp_low = std::clamp(left_amp, 0.0f, 1.0f);
    vals[0].freq_low = 160.0f;
    vals[0].amp_high = std::clamp(right_amp, 0.0f, 1.0f);
    vals[0].freq_high = 320.0f;
    hidSendVibrationValues(vib_handles_, vals, 1);
    return;
  }
  vals[0].amp_low = std::clamp(left_amp, 0.0f, 1.0f);
  vals[0].freq_low = 160.0f;
  vals[0].amp_high = std::clamp(right_amp * 0.5f, 0.0f, 1.0f);
  vals[0].freq_high = 320.0f;

  vals[1].amp_low = std::clamp(left_amp * 0.5f, 0.0f, 1.0f);
  vals[1].freq_low = 160.0f;
  vals[1].amp_high = std::clamp(right_amp, 0.0f, 1.0f);
  vals[1].freq_high = 320.0f;

  hidSendVibrationValues(vib_handles_, vals, 2);
}

void SwitchInputDriver::EnumerateDevices(std::vector<DeviceInfo>& out) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return;
  padUpdate(&pad_);
  DeviceInfo info;
  info.id = kSwitchPadId;
  info.name = padIsHandheld(&pad_) ? "Nintendo Switch Handheld" : "Nintendo Switch Controller";
  info.guid = "switch-npad-0";
  info.synthetic = false;
  info.family = PadFamily::kNintendo;
  info.vendor_id = 0x057E;
  info.product_id = 0x2009;
  out.push_back(std::move(info));
}

X_RESULT SwitchInputDriver::GetDeviceCapabilities(DeviceId id, uint32_t /*flags*/,
                                                  X_INPUT_CAPABILITIES* out_caps) {
  if (id != kSwitchPadId) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (out_caps) {
    std::memset(out_caps, 0, sizeof(*out_caps));
    out_caps->type = XINPUT_DEVTYPE_GAMEPAD;
    out_caps->sub_type = 0x01;  // XINPUT_DEVSUBTYPE_GAMEPAD
    out_caps->flags = X_INPUT_CAPS_FFB_SUPPORTED;
    out_caps->gamepad.buttons = 0xFFFF;
    out_caps->gamepad.left_trigger = 0xFF;
    out_caps->gamepad.right_trigger = 0xFF;
    out_caps->gamepad.thumb_lx = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_ly = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_rx = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_ry = static_cast<int16_t>(0x7FFF);
    out_caps->vibration.left_motor_speed = 0xFFFF;
    out_caps->vibration.right_motor_speed = 0xFFFF;
  }
  return X_ERROR_SUCCESS;
}

X_RESULT SwitchInputDriver::GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) {
  if (id != kSwitchPadId) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (!out_state) {
    return X_ERROR_SUCCESS;
  }
  std::memset(out_state, 0, sizeof(*out_state));
  if (!is_active()) {
    out_state->packet_number = packet_number_;
    return X_ERROR_SUCCESS;
  }

  padUpdate(&pad_);
  const u32 cur_style = padGetStyleSet(&pad_);
  if (cur_style != 0 && cur_style != last_style_set_) {
    // Re-bind HD rumble handles cleanly after dock/undock or Pro Controller switch.
    InitVibrationHandlesLocked();
  }
  const u64 k = padGetButtons(&pad_);

  uint16_t buttons = 0;
  if (k & HidNpadButton_Up) buttons |= X_INPUT_GAMEPAD_DPAD_UP;
  if (k & HidNpadButton_Down) buttons |= X_INPUT_GAMEPAD_DPAD_DOWN;
  if (k & HidNpadButton_Left) buttons |= X_INPUT_GAMEPAD_DPAD_LEFT;
  if (k & HidNpadButton_Right) buttons |= X_INPUT_GAMEPAD_DPAD_RIGHT;
  if (k & HidNpadButton_Plus) buttons |= X_INPUT_GAMEPAD_START;
  if (k & HidNpadButton_Minus) buttons |= X_INPUT_GAMEPAD_BACK;
  if (k & HidNpadButton_StickL) buttons |= X_INPUT_GAMEPAD_LEFT_THUMB;
  if (k & HidNpadButton_StickR) buttons |= X_INPUT_GAMEPAD_RIGHT_THUMB;
  if (k & HidNpadButton_L) buttons |= X_INPUT_GAMEPAD_LEFT_SHOULDER;
  if (k & HidNpadButton_R) buttons |= X_INPUT_GAMEPAD_RIGHT_SHOULDER;

  // Positional mapping matching Xbox 360 physical diamond layout.
  if (k & HidNpadButton_B) buttons |= X_INPUT_GAMEPAD_A;
  if (k & HidNpadButton_A) buttons |= X_INPUT_GAMEPAD_B;
  if (k & HidNpadButton_Y) buttons |= X_INPUT_GAMEPAD_X;
  if (k & HidNpadButton_X) buttons |= X_INPUT_GAMEPAD_Y;

  uint8_t lt = (k & HidNpadButton_ZL) ? 255 : 0;
  uint8_t rt = (k & HidNpadButton_ZR) ? 255 : 0;
  if (padGetStyleSet(&pad_) & HidNpadStyleTag_NpadGc) {
    const u32 gc_l = padGetGcTriggerPos(&pad_, 0);
    const u32 gc_r = padGetGcTriggerPos(&pad_, 1);
    if (gc_l > 0) lt = static_cast<uint8_t>(std::min<u32>((gc_l * 255U) / 0x7FFFU, 255U));
    if (gc_r > 0) rt = static_cast<uint8_t>(std::min<u32>((gc_r * 255U) / 0x7FFFU, 255U));
  }

  const HidAnalogStickState ls = padGetStickPos(&pad_, 0);
  const HidAnalogStickState rs = padGetStickPos(&pad_, 1);
  const int16_t lx = ClampStick(ls.x);
  const int16_t ly = ClampStick(ls.y);
  const int16_t rx = ClampStick(rs.x);
  const int16_t ry = ClampStick(rs.y);

  if (REXCVAR_GET(switch_autotest_input)) {
    static std::atomic<uint64_t> s_auto_polls{0};
    const uint64_t poll = s_auto_polls.fetch_add(1, std::memory_order_relaxed);
    // Title screen -> Single Player -> New Game/Assists -> Live 3D Driving:
    // Pulse START only during early title-screen window (never pause driving),
    // pulse A through menu confirmations, then release buttons & hold full RT!
    if (poll >= 120ULL && poll < 420ULL) {
      if ((poll % 90ULL) < 8ULL) {
        buttons |= X_INPUT_GAMEPAD_START;
      }
    } else if (poll >= 420ULL && poll < 1140ULL) {
      if ((poll % 75ULL) < 8ULL) {
        buttons |= X_INPUT_GAMEPAD_A;
      }
    }
    if (poll >= 1140ULL) {
      rt = 255;
    }
  }

  if (buttons != last_buttons_ || lt != last_lt_ || rt != last_rt_ ||
      lx != last_lx_ || ly != last_ly_ || rx != last_rx_ || ry != last_ry_) {
    ++packet_number_;
    last_buttons_ = buttons;
    last_lt_ = lt;
    last_rt_ = rt;
    last_lx_ = lx;
    last_ly_ = ly;
    last_rx_ = rx;
    last_ry_ = ry;
  }

  out_state->packet_number = packet_number_;
  out_state->gamepad.buttons = buttons;
  out_state->gamepad.left_trigger = lt;
  out_state->gamepad.right_trigger = rt;
  out_state->gamepad.thumb_lx = lx;
  out_state->gamepad.thumb_ly = ly;
  out_state->gamepad.thumb_rx = rx;
  out_state->gamepad.thumb_ry = ry;
  return X_ERROR_SUCCESS;
}

X_RESULT SwitchInputDriver::SetDeviceVibration(DeviceId id,
                                               X_INPUT_VIBRATION* vibration) {
  if (id != kSwitchPadId) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return X_ERROR_DEVICE_NOT_CONNECTED;
  const float left_amp =
      vibration ? (static_cast<float>(static_cast<uint16_t>(vibration->left_motor_speed)) / 65535.0f)
                : 0.0f;
  const float right_amp =
      vibration ? (static_cast<float>(static_cast<uint16_t>(vibration->right_motor_speed)) / 65535.0f)
                : 0.0f;
  SendVibrationLocked(left_amp, right_amp);
  return X_ERROR_SUCCESS;
}

X_RESULT SwitchInputDriver::GetDeviceKeystroke(DeviceId id, uint32_t /*flags*/,
                                               X_INPUT_KEYSTROKE* /*out_keystroke*/) {
  if (id != kSwitchPadId) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  return X_ERROR_EMPTY;
}

void SwitchInputDriver::ReleaseFeedback(bool crashing) {
  if (crashing) {
    if (vib_ready_ && vib_count_ > 0) {
      HidVibrationValue zero[2]{};
      hidSendVibrationValues(vib_handles_, zero, vib_count_);
    }
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  SendVibrationLocked(0.0f, 0.0f);
}

}  // namespace rex::input::sw

namespace rex::input {

std::unique_ptr<InputDriver> CreateSwitchInputDriver(rex::ui::Window* window,
                                                     size_t window_z_order) {
  return std::make_unique<sw::SwitchInputDriver>(window, window_z_order);
}

}  // namespace rex::input
