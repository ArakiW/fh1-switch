// SPDX-License-Identifier: BSD-3-Clause
// switch_xam_ui.cpp -- Native Nintendo Switch XAM dialog provider (libnx swkbd).

#include "switch_xam_ui.h"

#include <algorithm>
#include <cstring>

#include <switch.h>

#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

namespace rex::ui {

// Headless-safe ImGuiDialog implementation for Switch (no ImGuiDrawer needed
// because XAM dialogs route through SwitchXamUiProvider / libnx swkbd).
ImGuiDialog::ImGuiDialog(ImGuiDrawer* imgui_drawer)
    : imgui_drawer_(imgui_drawer), has_close_pending_(false) {}

ImGuiDialog::~ImGuiDialog() {
  for (auto* f : waiting_fences_) {
    if (f) f->Signal();
  }
  waiting_fences_.clear();
}

void ImGuiDialog::Then(rex::thread::Fence* fence) {
  if (!fence) return;
  if (!imgui_drawer_ || has_close_pending_) {
    fence->Signal();
  } else {
    waiting_fences_.push_back(fence);
  }
}

void ImGuiDialog::Close() {
  if (has_close_pending_) return;
  has_close_pending_ = true;
  OnClose();
  for (auto* f : waiting_fences_) {
    if (f) f->Signal();
  }
  waiting_fences_.clear();
}

}  // namespace rex::ui

namespace fh1::switch_platform {

void SwitchXamUiProvider::ShowMessageBox(const std::string& title,
                                         const std::string& text,
                                         const std::vector<std::string>& buttons,
                                         uint32_t default_button,
                                         std::function<void(uint32_t button)> done) {
  const uint32_t chosen =
      (!buttons.empty() && default_button < buttons.size()) ? default_button : 0u;
  REXLOG_INFO("[switch-xam] MessageBox title='{}' text='{}' auto_btn={}/{}",
              title, text, chosen, buttons.size());
  if (done) {
    done(chosen);
  }
}

void SwitchXamUiProvider::ShowKeyboard(
    const std::string& title, const std::string& description,
    const std::string& default_text, size_t max_length,
    std::function<void(bool accepted, std::string text)> done) {
  const size_t clamped_max = std::clamp<size_t>(max_length, 1u, 500u);
  if (headless_fallback_only_) {
    std::string out = default_text.substr(0, clamped_max);
    REXLOG_INFO("[switch-xam] Keyboard (headless) title='{}' -> '{}'", title, out);
    if (done) done(true, std::move(out));
    return;
  }

  SwkbdConfig kbd{};
  const Result create_rc = swkbdCreate(&kbd, 0);
  if (R_FAILED(create_rc)) {
    std::string out = default_text.substr(0, clamped_max);
    REXLOG_WARN("[switch-xam] swkbdCreate failed rc=0x{:08X}; using default '{}'",
                static_cast<uint32_t>(create_rc), out);
    if (done) done(true, std::move(out));
    return;
  }

  swkbdConfigMakePresetDefault(&kbd);
  if (!title.empty()) {
    swkbdConfigSetHeaderText(&kbd, title.c_str());
  }
  if (!description.empty()) {
    swkbdConfigSetSubText(&kbd, description.c_str());
    swkbdConfigSetGuideText(&kbd, description.c_str());
  }
  if (!default_text.empty()) {
    swkbdConfigSetInitialText(&kbd, default_text.c_str());
  }
  swkbdConfigSetStringLenMax(&kbd, static_cast<u32>(clamped_max));

  char out_buf[512]{};
  const Result show_rc = swkbdShow(&kbd, out_buf, sizeof(out_buf));
  swkbdClose(&kbd);

  if (R_SUCCEEDED(show_rc)) {
    std::string result(out_buf);
    if (result.size() > clamped_max) {
      result.resize(clamped_max);
    }
    REXLOG_INFO("[switch-xam] swkbd accepted len={}", result.size());
    if (done) done(true, std::move(result));
  } else {
    REXLOG_INFO("[switch-xam] swkbd cancelled/closed rc=0x{:08X}",
                static_cast<uint32_t>(show_rc));
    if (done) done(false, {});
  }
}

void SwitchXamUiProvider::ShowAchievements(std::function<void()> done) {
  REXLOG_INFO("[switch-xam] ShowAchievements invoked");
  if (done) done();
}

}  // namespace fh1::switch_platform
