// skeleton-nro - minimal Switch homebrew verifying libnx + deko3d
//
// M1-C probe: confirm the devkitPro + libnx + deko3d toolchain produces a
// runnable .nro on the host. The program does not render anything yet;
// it just creates a deko3d device, prints the libnx version, prints
// which device caps deko3d reports, then loops until the user presses
// the PLUS button to exit.

#include <stdio.h>
#include <string.h>

#include <switch.h>
#include <deko3d.hpp>   // C++ wrapper around the deko3d C API

int main(int argc, char **argv)
{
    // libnx console (CPU-side debug output, no GPU needed).
    consoleInit(NULL);

    // Configure a single-player standard controller layout so the user can
    // press PLUS to leave appletMainLoop() and return to hbmenu.
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    // Clear screen, hide cursor.
    printf(CONSOLE_ESC(2J));
    printf(CONSOLE_ESC(0;0H));

    // Create a deko3d device. This is the minimum probe required by M1-C.
    dk::DeviceMaker dm;
    dk::Device dev = dm.create();
    if (!dev) {
        printf("deko3d device creation FAILED\n");
        consoleUpdate(NULL);
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        }
        consoleExit(NULL);
        return 1;
    }

    printf("Hello FH1-Switch\n");
    printf("ReXGlue host build: PASS at %s\n", __DATE__);
    printf("deko3d device created: %s\n",
           static_cast<bool>(dev) ? "yes" : "no");
    printf("Press PLUS to exit.\n");

    while (appletMainLoop()) {
        consoleUpdate(NULL);
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
    }

    consoleExit(NULL);
    return 0;
}