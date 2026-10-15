// SPDX-License-Identifier: BSD-3-Clause
// deko3d_init.h - deko3d device + framebuffer + cmdbuf lifecycle.
//
// This is the lowest level of the FH1 Switch deko3d backend. It owns
// the deko3d device, swapchain, code mem block, cmd mem block, and
// framebuffer images. It is intentionally Switch-only and has no
// dependency on ReXGlue host headers, so it can be compiled on
// ac-switch-builder-llvm18 without the rexglue-sdk include tree.
//
// Higher-level code (graphics_system.cpp) just calls into this module
// to record/present a frame.
//
// Provenance: the init sequence is the devkitPro deko_basic sample
// stripped to its essentials, then hardened with explicit teardown
// and a "headless" mode for tests that do not need a real NWindow.

#pragma once

#include <cstdint>

// We include the C API header here directly. The deko3d C++ wrapper
// (deko3d.hpp) is not used because it adds heap-allocating operator
// new/delete that fights with our ownership model. The C struct
// types are POD wrappers around opaque handles -- they are
// trivially copyable and can be safely embedded in our structs.
#include <deko3d.h>

namespace fh1::deko3d {

// Tunable constants (kept identical to m3-deko3d-hello-triangle so
// visual regressions are easy to spot).
constexpr unsigned kFbNum   = 2;
constexpr unsigned kFbW     = 1280;
constexpr unsigned kFbH     = 720;
constexpr unsigned kCmdSize = 64 * 1024;
constexpr unsigned kCodeSize = 128 * 1024;

// All resources are owned by the singleton returned by Init(). It is
// safe to call Shutdown() multiple times. Init() must be called
// exactly once before any rendering; subsequent calls return the
// existing instance.
//
// We embed the deko3d C handle structs directly (not pointers) so
// passing them by value through the API stays cheap. Each handle
// wraps an opaque handle; they are default-constructible to a
// "null" state and freed by the matching dk*Destroy() call.
struct BackendResources {
    DkDevice     device        {};
    DkMemBlock   fbMemBlock    {};
    DkImage      framebuffers[kFbNum] {};
    DkSwapchain  swapchain     {};
    DkMemBlock   codeMemBlock  {};
    DkMemBlock   cmdbufMemBlock {};
    DkCmdBuf     cmdbuf        {};
    DkQueue      renderQueue   {};
    DkCmdList    bindList[kFbNum] {};
    bool         headless      = false;    // true if no NWindow
    bool         initialised   = false;
    uint32_t     codeMemOffset = 0;
};

// headless=true: do not touch the libnx NWindow or create a swapchain.
// Useful for compile-only / synthetic-frame tests. The framebuffer
// still gets allocated so shaders / cmd lists can target it.
//
// Returns nullptr on failure; on success the returned pointer is
// owned by this module and remains stable for the process lifetime.
BackendResources* Init(bool headless = false);

// Release everything. Safe to call from any state.
void Shutdown();

// Bind the framebuffer for the current swapchain slot into cmdbuf and
// return the resulting DkCmdList handle. Must be called on the UI
// thread (libnx rule).
//
// Returns nullptr if backend is not initialized or slot is invalid.
void* AcquireAndBindSlot();

// Submit the given cmd list and present. slot must come from
// AcquireAndBindSlot in the same frame.
void SubmitAndPresent(void* cmd_list);

// Alloc and copy N bytes of shader code into the code mem block. The
// returned offset is 0x100-aligned. Returns ~0u on overflow.
uint32_t AllocCodeOffset(uint32_t size);

// After AllocCodeOffset, copy bytes into the reserved offset.
void CopyIntoCode(uint32_t offset, const uint8_t* src, uint32_t size);

// Clear cmd buffer to start recording a fresh list.
void ResetCmdBuf();

// Convenience accessors. The deko3d C API takes handles by value
// (the typedef is a wrapped pointer), so we return by value too.
// Default-constructed handles are safe no-ops.
DkCmdBuf   cmdbuf();
DkQueue    render_queue();
BackendResources* resources();

}  // namespace fh1::deko3d