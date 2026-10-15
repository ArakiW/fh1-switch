// menu_mock.cpp - M4 menu integration mock homebrew
//
// Renders a title screen combining:
//   1. A libnx console overlay with "FH1-Switch" title + "Press A
//      to start" prompt + menu items (Drive / Tune / Quit).
//   2. A deko3d-rendered solid-color background that animates hue
//      over time, demonstrating the M3 GPU pipeline can produce
//      a framebuffer under the M4 menu.
//
// This is a SELF-CONTAINED mock of M4 menu integration. It does NOT
// require a real FH1 dump (M1-B / B01) or real Switch hardware
// (M2-C). It runs on:
//   - Real Switch (HBL)         -- user-driven
//   - Eden 0.2.1 GUI            -- user-driven
//   - Any Linux SDL2 host       -- future (when M3-D host backend
//                                 is implemented; for now, Switch only)
//
// The mock proves the integration seam between the menu (libnx
// console + pad input) and the GPU pipeline (deko3d + framebuffer).
// Once a real codegen output (M1-B) provides game content, the
// same menu structure wraps around a real game framebuffer.

#include <cstdint>
#include <cstdio>
#include <cmath>

#include <switch.h>
#include <deko3d.h>

namespace mm {

// Draws a vertical gradient from dark blue to black on a 1280x720
// framebuffer, with a horizontal hue animation.
void RenderBackground(DkCmdBuf& cmd, float time, unsigned w, unsigned h) {
    // For a mock, the simplest approach is a clear-color that we
    // change per frame. The full RGB triangle shader would be a
    // stretch; a clear is sufficient to prove "deko3d can drive a
    // framebuffer under menu code".
    float r = 0.10f + 0.05f * std::cos(time * 0.5f);
    float g = 0.10f + 0.05f * std::cos(time * 0.5f + 2.094f);  // +120 deg
    float b = 0.18f + 0.07f * std::cos(time * 0.5f + 4.189f);  // +240 deg
    dkCmdBufClearColorFloat(cmd, 0, DkColorMask_RGBA, r, g, b, 1.0f);
}

}  // namespace mm

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    // 1. Initialize libnx console FIRST so we can print status
    //    messages during the deko3d setup that follows.
    consoleInit(nullptr);
    std::printf("\x1b[2J");  // clear screen
    std::printf("\x1b[1;1H");
    std::printf("==================================================\n");
    std::printf("  FH1-Switch M4 Menu Mock\n");
    std::printf("  Forza Horizon 1 -> Nintendo Switch recompile\n");
    std::printf("==================================================\n");
    std::printf("\n");
    std::printf("Status: libnx console initialized.\n");

    // 2. Initialize deko3d (framebuffer + queue).
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    DkDevice device = dkDeviceCreate(&dm);
    if (!device) {
        std::printf("[mm] FATAL: dkDeviceCreate failed\n");
        consoleExit(nullptr);
        return 1;
    }
    std::printf("[mm] deko3d device created.\n");

    constexpr unsigned FB_W = 1280;
    constexpr unsigned FB_H = 720;
    constexpr unsigned FB_NUM = 2;
    constexpr unsigned CMD_SIZE = 16 * 1024;

    DkImageLayoutMaker ilm;
    dkImageLayoutMakerDefaults(&ilm, device);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0] = FB_W;
    ilm.dimensions[1] = FB_H;
    DkImageLayout fbLayout;
    dkImageLayoutInitialize(&fbLayout, &ilm);
    uint32_t fbSize = dkImageLayoutGetSize(&fbLayout);
    uint32_t fbAlign = dkImageLayoutGetAlignment(&fbLayout);
    fbSize = (fbSize + fbAlign - 1) & ~(fbAlign - 1);

    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, device, FB_NUM * fbSize);
    mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    DkMemBlock fbMemBlock = dkMemBlockCreate(&mbm);

    DkImage framebuffers[FB_NUM];
    DkImage const* swapchainImages[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        swapchainImages[i] = &framebuffers[i];
        dkImageInitialize(&framebuffers[i], &fbLayout, fbMemBlock, i * fbSize);
    }

    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, device, nwindowGetDefault(), swapchainImages, FB_NUM);
    DkSwapchain swapchain = dkSwapchainCreate(&sm);

    dkMemBlockMakerDefaults(&mbm, device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    DkMemBlock cmdMemBlock = dkMemBlockCreate(&mbm);
    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, device);
    DkCmdBuf cmd = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(cmd, cmdMemBlock, 0, CMD_SIZE);

    // Bind-list per framebuffer.
    DkCmdList cmdsBind[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &framebuffers[i]);
        dkCmdBufBindRenderTarget(cmd, &imageView, nullptr);
        cmdsBind[i] = dkCmdBufFinishList(cmd);
    }

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, device);
    qm.flags = DkQueueFlags_Graphics;
    DkQueue queue = dkQueueCreate(&qm);
    std::printf("[mm] swapchain + cmdbuf + queue ready (%u x %u, FB*%u).\n",
                FB_W, FB_H, FB_NUM);

    // 3. Initialize input.
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    // 4. Render loop.
    std::printf("\n=== Title screen live. Press A to 'start' (or + to exit). ===\n");
    unsigned frame = 0;
    int selected_menu = 0;  // 0=Drive 1=Tune 2=Quit
    const char* menu_items[] = { "> Drive", "  Tune", "  Quit" };
    int last_input_frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        if (kDown & HidNpadButton_Plus) {
            std::printf("\n[mm] + pressed, exiting after %u frames.\n", frame);
            break;
        }
        if (kDown & HidNpadButton_A) {
            std::printf("\n[mm] A pressed on '%s' (frame %u, mock action).\n",
                        menu_items[selected_menu] + 2, frame);
        }
        // Up/Down to navigate menu.
        if (kDown & HidNpadButton_Up) {
            selected_menu = (selected_menu + 2) % 3;
            last_input_frame = frame;
        }
        if (kDown & HidNpadButton_Down) {
            selected_menu = (selected_menu + 1) % 3;
            last_input_frame = frame;
        }
        if ((frame - last_input_frame) < 60) {
            std::printf("\x1b[10;1H");
            for (int i = 0; i < 3; i++) {
                std::printf("%s%s\n", menu_items[i], i == 2 ? "  (press + to exit)" : "");
            }
        }

        // 5. deko3d background render.
        int slot = dkQueueAcquireImage(queue, swapchain);
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &framebuffers[slot]);
        dkCmdBufBindRenderTarget(cmd, &imageView, nullptr);
        mm::RenderBackground(cmd, frame * 0.016f, FB_W, FB_H);
        DkCmdList clearList = dkCmdBufFinishList(cmd);
        dkQueueSubmitCommands(queue, cmdsBind[slot]);
        dkQueueSubmitCommands(queue, clearList);
        dkQueuePresentImage(queue, swapchain, slot);
        frame++;
    }

    // 6. Cleanup.
    dkQueueWaitIdle(queue);
    dkQueueDestroy(queue);
    dkCmdBufDestroy(cmd);
    dkMemBlockDestroy(cmdMemBlock);
    dkSwapchainDestroy(swapchain);
    dkMemBlockDestroy(fbMemBlock);
    dkDeviceDestroy(device);
    consoleExit(nullptr);
    return 0;
}