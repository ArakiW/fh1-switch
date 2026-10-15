// SPDX-License-Identifier: BSD-3-Clause
// hello-switch/hello.c - minimal Switch homebrew printed "hello" on console.
//
// Stays in `appletMainLoop()` until HOS signals exit (HOME button, sleep,
// focus loss, etc.). The PLUS button is intentionally NOT consumed: it is
// the same physical button that HBL uses to launch homebrew, so a real
// game should reserve PLUS for "start" semantics. Press HOME to exit.
//
// Build (inside ac-switch-builder:latest):
//   docker run --rm -v "$PWD:/work" -w /work/hello-switch \
//     ac-switch-builder:latest bash /work/hello-switch/build-loop.sh

#include <stdio.h>
#include <switch.h>

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello from switch-pinyon-host demo\n");
    printf("press HOME to exit (PLUS is reserved for game start)\n");
    printf("argv[0] = %s\n", argv[0]);

    // appletMainLoop() returns false when HOS signals exit (HOME button,
    // sleep, focus loss, ...). We do NOT break on PLUS — PLUS is reserved
    // for game-start semantics, same physical button HBL uses to launch
    // homebrew. We call padUpdate(nullptr) each frame so the OS knows we
    // are still alive; without it, the kernel may mark the applet as
    // stuck and suspend / kill it after a short timeout.
    while (appletMainLoop()) {
        padUpdate(nullptr);
    }

    consoleExit(nullptr);
    return 0;
}