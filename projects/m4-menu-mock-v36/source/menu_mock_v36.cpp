// projects/m4-menu-mock-v36/source/menu_mock_v36.cpp
//
// FH1-Switch M4 menu mock — v36-pattern dual-path edition.
//
// Architecture (lifted from AC-SWITCH/release/v36 source:
// ac_switch_nro.cpp + ac_switch_main.cpp, nro SHA 8A7C7067...):
//
//   main()
//     ├── consoleInit(NULL)            ← libnx text console for stdout/stderr
//     ├── try_full_deko3d_init()       ← device + swapchain + cmdbuf + queue
//     │     ├── success → consoleExit() (release window), run_deko3d_menu()
//     │     └── fail    → run_console_menu()   (console still alive, fallback)
//     └── if (!g_console_released) consoleExit(nullptr)
//
// Why this ordering differs slightly from upstream v36:
//   Upstream releases console BEFORE renderer init because their demo loop
//   only writes to a log file (sdmc:/switch/ac_switch_run.log) via
//   freopen. Our fallback path needs the libnx console framebuffer
//   visible so the user sees Drive/Tune/Quit on Eden, so we only
//   release the console once we know deko3d will take over.
//
// On Eden: dkDeviceCreate MAY succeed (it doesn't directly touch NVDRV),
// but dkSwapchainCreate fails because NVDRV is stubbed. We catch that
// and stay on the console path.
//
// On real Switch: full deko3d init succeeds, console is released, the
// hue-animated background renders under the menu.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <exception>
#include <stdexcept>

#include <switch.h>
#include <deko3d.h>

extern "C" bool g_fh1_switch_console_released;
bool g_fh1_switch_console_released = false;

namespace {

enum class Item : int { Drive = 0, Tune, Quit, _Count };
constexpr int kItemCount = static_cast<int>(Item::_Count);

constexpr const char* kItemLabel[kItemCount] = {
    "Drive", "Tune", "Quit",
};

Item g_selected = Item::Drive;

// ---------------------------------------------------------------------------
// Console-only fallback renderer (used when deko3d init fails, e.g. Eden).
// ---------------------------------------------------------------------------
void run_console_menu() {
    consoleClear();
    std::printf("\x1b[1;1H");
    std::printf("\x1b[40;37m=== FH1-Switch M4 Menu Mock ===\x1b[0m\n");
    std::printf("\x1b[40;37m%s\x1b[0m\n",
                "(v36 dual-path; deko3d unavailable, console edition)");
    std::printf("\n");

    auto draw_menu = []() {
        const int first_row = 5;
        for (int i = 0; i < kItemCount; ++i) {
            std::printf("\x1b[%d;1H", first_row + i);
            if (static_cast<int>(g_selected) == i) {
                std::printf("\x1b[47;30m > %-12s\x1b[0m\n", kItemLabel[i]);
            } else {
                std::printf("   %-12s\n", kItemLabel[i]);
            }
        }
        std::printf("\n\x1b[%d;1H", first_row + kItemCount + 2);
        std::printf("[D-Pad Up/Down] move  [A] confirm  [+] exit\n");
    };
    draw_menu();
    consoleUpdate(NULL);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    auto move_selection = [](int delta) {
        int idx = static_cast<int>(g_selected);
        idx = (idx + delta + kItemCount) % kItemCount;
        g_selected = static_cast<Item>(idx);
    };

    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 btns = pad.buttons_cur;
        if (btns & HidNpadButton_Plus) break;

        if (btns & HidNpadButton_Down) {
            move_selection(+1); draw_menu();
        } else if (btns & HidNpadButton_Up) {
            move_selection(-1); draw_menu();
        } else if (btns & HidNpadButton_A) {
            if (g_selected == Item::Quit) break;
            std::printf("\x1b[10;1H");
            std::printf("\x1b[33m[%s pressed — real content blocked on M1-B dump]\x1b[0m\n",
                        kItemLabel[static_cast<int>(g_selected)]);
        }

        consoleUpdate(NULL);
    }
}

// ---------------------------------------------------------------------------
// deko3d main path (used on real Switch).
// ---------------------------------------------------------------------------
constexpr unsigned kFbW = 1280;
constexpr unsigned kFbH = 720;
constexpr unsigned kFbNum = 2;
constexpr unsigned kCmdSize = 16 * 1024;

void RenderBackground(DkCmdBuf cmd, float time) {
    float cr = 0.10f + 0.05f * std::cos(time * 0.5f);
    float cg = 0.10f + 0.05f * std::cos(time * 0.5f + 2.094f);
    float cb = 0.18f + 0.07f * std::cos(time * 0.5f + 4.189f);
    dkCmdBufClearColorFloat(cmd, 0, DkColorMask_RGBA, cr, cg, cb, 1.0f);
}

// All-in-one deko3d init. Returns true only if EVERY step succeeds.
// On Eden this fails (with a thrown exception) at the first NVDRV-touching
// call — dkSwapchainCreate or earlier. We mirror AC-SWITCH v36's
// try/catch around renderer init (ac_switch_main.cpp:386-401) so that
// Eden's stubbed NVDRV doesn't bring down the .nro.
bool try_full_deko3d_init(DkDevice* device,
                          DkSwapchain* swapchain,
                          DkMemBlock* fb_mb,
                          DkImage* fb,
                          DkMemBlock* cmd_mb,
                          DkCmdBuf* cmd,
                          DkQueue* queue) {
    try {
        DkDeviceMaker dm;
        dkDeviceMakerDefaults(&dm);
        *device = dkDeviceCreate(&dm);
        if (!*device) {
            std::printf("[fh1-switch] dkDeviceCreate returned null\n");
            std::fflush(stdout);
            return false;
        }

        DkImageLayoutMaker ilm;
        dkImageLayoutMakerDefaults(&ilm, *device);
        ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
        ilm.format = DkImageFormat_RGBA8_Unorm;
        ilm.dimensions[0] = kFbW;
        ilm.dimensions[1] = kFbH;
        DkImageLayout fbLayout;
        dkImageLayoutInitialize(&fbLayout, &ilm);
        uint32_t fbSize = dkImageLayoutGetSize(&fbLayout);
        uint32_t fbAlign = dkImageLayoutGetAlignment(&fbLayout);
        fbSize = (fbSize + fbAlign - 1) & ~(fbAlign - 1);

        DkMemBlockMaker mbm;
        dkMemBlockMakerDefaults(&mbm, *device, kFbNum * fbSize);
        mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
        *fb_mb = dkMemBlockCreate(&mbm);

        DkImage const* swapchainImages[kFbNum];
        for (unsigned i = 0; i < kFbNum; ++i) {
            dkImageInitialize(&fb[i], &fbLayout, *fb_mb, i * fbSize);
            swapchainImages[i] = &fb[i];
        }

        DkSwapchainMaker sm;
        dkSwapchainMakerDefaults(&sm, *device, nwindowGetDefault(),
                                swapchainImages, kFbNum);
        *swapchain = dkSwapchainCreate(&sm);
        if (!*swapchain) {
            std::printf("[fh1-switch] dkSwapchainCreate returned null\n");
            std::fflush(stdout);
            return false;
        }

        dkMemBlockMakerDefaults(&mbm, *device, kCmdSize);
        mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
        *cmd_mb = dkMemBlockCreate(&mbm);

        DkCmdBufMaker cm;
        dkCmdBufMakerDefaults(&cm, *device);
        *cmd = dkCmdBufCreate(&cm);
        dkCmdBufAddMemory(*cmd, *cmd_mb, 0, kCmdSize);

        DkQueueMaker qm;
        dkQueueMakerDefaults(&qm, *device);
        qm.flags = DkQueueFlags_Graphics;
        *queue = dkQueueCreate(&qm);
        return true;
    } catch (const std::exception& e) {
        std::printf("[fh1-switch] deko3d init threw std::exception: %s\n", e.what());
        std::fflush(stdout);
        return false;
    } catch (...) {
        std::printf("[fh1-switch] deko3d init threw unknown exception (NVDRV stub?)\n");
        std::fflush(stdout);
        return false;
    }
}

void run_deko3d_menu(DkDevice device, DkSwapchain swapchain,
                     DkMemBlock fb_mb, DkImage* fb,
                     DkMemBlock cmd_mb, DkCmdBuf cmd, DkQueue queue) {
    DkCmdList cmdsBind[kFbNum];
    for (unsigned i = 0; i < kFbNum; ++i) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &fb[i]);
        dkCmdBufBindRenderTarget(cmd, &imageView, nullptr);
        cmdsBind[i] = dkCmdBufFinishList(cmd);
    }

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 btns = pad.buttons_cur;
        if (btns & HidNpadButton_Plus) break;

        if (btns & HidNpadButton_Down) {
            int idx = static_cast<int>(g_selected);
            idx = (idx + 1 + kItemCount) % kItemCount;
            g_selected = static_cast<Item>(idx);
        } else if (btns & HidNpadButton_Up) {
            int idx = static_cast<int>(g_selected);
            idx = (idx - 1 + kItemCount) % kItemCount;
            g_selected = static_cast<Item>(idx);
        } else if (btns & HidNpadButton_A) {
            if (g_selected == Item::Quit) break;
        }

        int slot = dkQueueAcquireImage(queue, swapchain);
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &fb[slot]);
        dkCmdBufBindRenderTarget(cmd, &imageView, nullptr);
        RenderBackground(cmd, frame * 0.016f);
        DkCmdList clearList = dkCmdBufFinishList(cmd);
        dkQueueSubmitCommands(queue, cmdsBind[slot]);
        dkQueueSubmitCommands(queue, clearList);
        dkQueuePresentImage(queue, swapchain, slot);
        ++frame;
    }

    dkQueueWaitIdle(queue);
    dkQueueDestroy(queue);
    dkCmdBufDestroy(cmd);
    dkMemBlockDestroy(cmd_mb);
    dkSwapchainDestroy(swapchain);
    dkMemBlockDestroy(fb_mb);
    dkDeviceDestroy(device);
}

}  // namespace

int main(int argc, char** argv) {
    (void)argc; (void)argv;

    consoleInit(NULL);
    std::printf("[fh1-switch] v36 dual-path menu mock online\n");
    std::printf("[fh1-switch] argc=%d\n", argc);
    std::fflush(stdout);

    // Try full deko3d init — does NOT release console yet. Console stays
    // alive so the fallback path can display on screen.
    DkDevice    device    = nullptr;
    DkSwapchain swapchain = nullptr;
    DkMemBlock  fb_mb = nullptr;
    DkImage     fb[kFbNum];
    DkMemBlock  cmd_mb = nullptr;
    DkCmdBuf    cmd = nullptr;
    DkQueue     queue = nullptr;

    if (try_full_deko3d_init(&device, &swapchain, &fb_mb, fb,
                             &cmd_mb, &cmd, &queue)) {
        // Everything worked. NOW release the libnx console window
        // before letting deko3d own it (both bind nwindowGetDefault()).
        // v36 critical note from ac_switch_main.cpp:362.
        std::fflush(stdout); std::fflush(stderr);
        consoleExit(nullptr);
        g_fh1_switch_console_released = true;

        run_deko3d_menu(device, swapchain, fb_mb, fb, cmd_mb, cmd, queue);
    } else {
        // deko3d init failed (Eden). Console is still alive; run the
        // text menu directly. No need to re-init console.
        std::printf("[fh1-switch] deko3d init failed — using console fallback\n");
        std::fflush(stdout);
        run_console_menu();
    }

    std::printf("[fh1-switch] exiting\n");
    std::fflush(stdout);
    if (!g_fh1_switch_console_released) consoleUpdate(nullptr);
    if (!g_fh1_switch_console_released) consoleExit(nullptr);
    return 0;
}