// SPDX-License-Identifier: BSD-3-Clause
// switch_xam_ui.h -- Native Nintendo Switch Horizon OS WindowedAppContext and
// XamUiProvider backed by libnx software keyboard (swkbd) applet.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <rex/kernel/xam/ui_provider.h>
#include <rex/ui/windowed_app_context.h>

namespace fh1::switch_platform {

// Horizon OS main-thread UI context enabling rex::kernel::xam::XamUiProvider
// (XamShowKeyboardUI, XamShowMessageBoxUI, XamShowAchievementsUI) to execute
// safely on the Switch main appletMainLoop() thread where libnx swkbd runs.
class SwitchAppContext final : public rex::ui::WindowedAppContext {
 public:
  SwitchAppContext() = default;
  ~SwitchAppContext() override = default;

  bool quit_requested() const {
    return quit_requested_.load(std::memory_order_acquire);
  }
  bool ConsumePendingNotification() {
    return pending_notified_.exchange(false, std::memory_order_acq_rel);
  }

 protected:
  void NotifyUILoopOfPendingFunctions() override {
    pending_notified_.store(true, std::memory_order_release);
  }
  void PlatformQuitFromUIThread() override {
    quit_requested_.store(true, std::memory_order_release);
  }

 private:
  std::atomic<bool> pending_notified_{false};
  std::atomic<bool> quit_requested_{false};
};

// Native Switch XAM dialog provider:
//   - ShowKeyboard: invokes libnx swkbd applet on the Switch UI thread (falls
//     back to default_text cleanly if swkbdCreate fails in headless/emulator).
//   - ShowMessageBox: logs message and returns default_button immediately.
//   - ShowAchievements: logs and completes without blocking gameplay.
class SwitchXamUiProvider final : public rex::kernel::xam::XamUiProvider {
 public:
  explicit SwitchXamUiProvider(bool headless_fallback_only = false)
      : headless_fallback_only_(headless_fallback_only) {}
  ~SwitchXamUiProvider() override = default;

  void ShowMessageBox(const std::string& title, const std::string& text,
                      const std::vector<std::string>& buttons, uint32_t default_button,
                      std::function<void(uint32_t button)> done) override;

  void ShowKeyboard(const std::string& title, const std::string& description,
                    const std::string& default_text, size_t max_length,
                    std::function<void(bool accepted, std::string text)> done) override;

  void ShowAchievements(std::function<void()> done) override;

 private:
  bool headless_fallback_only_ = false;
};

}  // namespace fh1::switch_platform
