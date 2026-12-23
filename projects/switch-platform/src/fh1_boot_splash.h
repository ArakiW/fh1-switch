// SPDX-License-Identifier: BSD-3-Clause
// fh1_boot_splash.h -- '由 ArakiW 敬献' 1280x720 boot splash decoder & early
// Horizon OS Framebuffer presenter for FH1-Switch.

#pragma once

#include <cstdint>
#include <vector>

namespace fh1::switch_platform {

inline constexpr uint32_t kBootSplashWidth = 1280u;
inline constexpr uint32_t kBootSplashHeight = 720u;

// Decodes sdmc:/switch/fh1/splash_arakiw.png if present, otherwise falls back
// to the embedded 1280x720 '由 ArakiW 敬献' PNG. Always outputs an exact
// 1280x720 RGBA8 buffer (3,686,400 bytes) on success.
bool DecodeBootSplashRgba(std::vector<uint8_t>& out_rgba,
                          uint32_t& out_width,
                          uint32_t& out_height,
                          bool* out_from_sd = nullptr);

// Immediately presents the 1280x720 splash on nwindowGetDefault() via libnx
// linear Framebuffer so the screen is populated within ~20 ms of launch.
// Must be paired with CloseEarlyBootSplash() BEFORE dkSwapchainCreate().
bool ShowEarlyBootSplash(bool* out_from_sd = nullptr);

// Closes the early Framebuffer and releases all NWindow buffers cleanly so
// deko3d can attach its triple-buffered DkSwapchain without conflict.
void CloseEarlyBootSplash();

}  // namespace fh1::switch_platform
