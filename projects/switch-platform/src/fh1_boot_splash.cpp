// SPDX-License-Identifier: BSD-3-Clause
// fh1_boot_splash.cpp -- '由 ArakiW 敬献' 1280x720 boot splash decoder & early
// Horizon OS Framebuffer presenter for FH1-Switch.

#include "fh1_boot_splash.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include <switch.h>
#include <stb_image.h>

#include "fh1_boot_splash_data.h"

namespace fh1::switch_platform {

namespace {

constexpr const char* kRomfsSplashPath = "romfs:/splash_arakiw.png";
constexpr const char* kSdSplashPath = "sdmc:/switch/fh1/splash_arakiw.png";
constexpr size_t kMaxSdSplashBytes = 8u * 1024u * 1024u;

Framebuffer g_early_fb{};
bool g_early_fb_active = false;

bool TryReadFile(const char* path, std::vector<uint8_t>& out) {
  std::FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  if (std::fseek(f, 0, SEEK_END) != 0) {
    std::fclose(f);
    return false;
  }
  const long sz = std::ftell(f);
  if (sz <= 0 || static_cast<size_t>(sz) > kMaxSdSplashBytes) {
    std::fclose(f);
    return false;
  }
  std::rewind(f);
  out.resize(static_cast<size_t>(sz));
  const size_t nread = std::fread(out.data(), 1, out.size(), f);
  std::fclose(f);
  if (nread != out.size()) {
    out.clear();
    return false;
  }
  return true;
}

bool DecodePngTo1280x720Rgba(const uint8_t* png_data, size_t png_size,
                             std::vector<uint8_t>& out_rgba) {
  if (!png_data || png_size == 0) return false;
  int w = 0, h = 0, comp = 0;
  stbi_uc* pixels = stbi_load_from_memory(
      png_data, static_cast<int>(png_size), &w, &h, &comp, 4);
  if (!pixels || w <= 0 || h <= 0) {
    if (pixels) stbi_image_free(pixels);
    return false;
  }

  const size_t dst_bytes = static_cast<size_t>(kBootSplashWidth) *
                           static_cast<size_t>(kBootSplashHeight) * 4u;
  out_rgba.resize(dst_bytes);

  if (static_cast<uint32_t>(w) == kBootSplashWidth &&
      static_cast<uint32_t>(h) == kBootSplashHeight) {
    std::memcpy(out_rgba.data(), pixels, dst_bytes);
  } else {
    // Fill obsidian background (#0D0F14) and center-blit custom image safely.
    for (size_t i = 0; i < dst_bytes; i += 4) {
      out_rgba[i + 0] = 13;
      out_rgba[i + 1] = 15;
      out_rgba[i + 2] = 20;
      out_rgba[i + 3] = 255;
    }
    const uint32_t uw = static_cast<uint32_t>(w);
    const uint32_t uh = static_cast<uint32_t>(h);
    const uint32_t copy_w = std::min(uw, kBootSplashWidth);
    const uint32_t copy_h = std::min(uh, kBootSplashHeight);
    const uint32_t src_x0 = (uw > copy_w) ? (uw - copy_w) / 2u : 0u;
    const uint32_t src_y0 = (uh > copy_h) ? (uh - copy_h) / 2u : 0u;
    const uint32_t dst_x0 = (kBootSplashWidth > copy_w) ? (kBootSplashWidth - copy_w) / 2u : 0u;
    const uint32_t dst_y0 = (kBootSplashHeight > copy_h) ? (kBootSplashHeight - copy_h) / 2u : 0u;
    for (uint32_t row = 0; row < copy_h; ++row) {
      const uint8_t* srow = pixels + ((src_y0 + row) * uw + src_x0) * 4u;
      uint8_t* drow = out_rgba.data() + ((dst_y0 + row) * kBootSplashWidth + dst_x0) * 4u;
      std::memcpy(drow, srow, copy_w * 4u);
    }
  }

  stbi_image_free(pixels);
  return true;
}

}  // namespace

bool DecodeBootSplashRgba(std::vector<uint8_t>& out_rgba,
                          uint32_t& out_width,
                          uint32_t& out_height,
                          bool* out_from_sd) {
  if (out_from_sd) *out_from_sd = false;
  const char* paths[2] = {
      envIsNso() ? kRomfsSplashPath : kSdSplashPath,
      envIsNso() ? kSdSplashPath : kRomfsSplashPath,
  };
  for (const char* sp : paths) {
    std::vector<uint8_t> file_png;
    if (TryReadFile(sp, file_png) &&
        DecodePngTo1280x720Rgba(file_png.data(), file_png.size(), out_rgba)) {
      out_width = kBootSplashWidth;
      out_height = kBootSplashHeight;
      if (out_from_sd) *out_from_sd = true;
      return true;
    }
  }
  if (DecodePngTo1280x720Rgba(kBootSplashPngData, kBootSplashPngSize, out_rgba)) {
    out_width = kBootSplashWidth;
    out_height = kBootSplashHeight;
    return true;
  }
  out_width = 0;
  out_height = 0;
  return false;
}

bool ShowEarlyBootSplash(bool* out_from_sd) {
  if (g_early_fb_active) return true;
  std::vector<uint8_t> rgba;
  uint32_t w = 0, h = 0;
  if (!DecodeBootSplashRgba(rgba, w, h, out_from_sd)) {
    return false;
  }

  NWindow* win = nwindowGetDefault();
  if (!win) return false;

  Result rc = framebufferCreate(&g_early_fb, win, kBootSplashWidth, kBootSplashHeight,
                                PIXEL_FORMAT_RGBA_8888, 2);
  if (R_FAILED(rc)) {
    return false;
  }
  rc = framebufferMakeLinear(&g_early_fb);
  if (R_FAILED(rc)) {
    framebufferClose(&g_early_fb);
    return false;
  }

  u32 stride = 0;
  void* dst = framebufferBegin(&g_early_fb, &stride);
  if (!dst || stride < kBootSplashWidth * 4u) {
    if (dst) framebufferEnd(&g_early_fb);
    framebufferClose(&g_early_fb);
    return false;
  }

  auto* dst_bytes = static_cast<uint8_t*>(dst);
  const size_t row_bytes = static_cast<size_t>(kBootSplashWidth) * 4u;
  for (uint32_t y = 0; y < kBootSplashHeight; ++y) {
    std::memcpy(dst_bytes + static_cast<size_t>(y) * stride,
                rgba.data() + static_cast<size_t>(y) * row_bytes,
                row_bytes);
  }
  framebufferEnd(&g_early_fb);
  g_early_fb_active = true;
  return true;
}

void CloseEarlyBootSplash() {
  if (!g_early_fb_active) return;
  framebufferClose(&g_early_fb);
  g_early_fb_active = false;
}

}  // namespace fh1::switch_platform
