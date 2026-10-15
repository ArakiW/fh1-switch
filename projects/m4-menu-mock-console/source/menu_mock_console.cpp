// projects/m4-menu-mock-console/source/menu_mock_console.cpp
//
// FH1-Switch M4 menu mock — pure libnx console edition.
//
// Why a separate variant:
//   AC-SWITCH ships the same game on real Switch hardware using
//   libnx + deko3d (see E:\AI\AC-SWITCH\runtime\platform\switch\
//   ac_switch_minimal_nro.cpp + ac_switch_nro.cpp). Eden/Yuzu/Ryujinx
//   only stub the NVDRV IOCTL surface, so any deko3d homebrew fails
//   at dk::SwapchainCreate (verified on Eden 0.2.1, error code
//   2001-0000 / NVDRV Initialize STUBBED). To get a visual demo
//   that boots in Eden we drop the deko3d layer and draw everything
//   through libnx's text console (CPU framebuffer + Switch system
//   font). The build recipe mirrors AC-SWITCH's switch.specs link,
//   only without -ldeko3d.
//
// What you see when this runs:
//   - Title screen "FH1-Switch M4 Menu Mock"
//   - Three menu items: Drive / Tune / Quit
//   - D-Pad / Arrow keys to move, A to confirm, + to exit
//   - Selected item rendered with '>' marker and inverted colors
//
// References:
//   AC-SWITCH/runtime/platform/switch/ac_switch_minimal_nro.cpp
//   (the diagnostic .nro that proved consoleInit + libnx + poll
//    loop boots cleanly on real Switch and emulators).
//
// Build:
//   ./build.sh
//   → produces m4-menu-mock-console.nro (≈ 192 KB)

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <switch.h>

namespace {

constexpr int kScreenW = 80;   // libnx console columns
constexpr int kScreenH = 30;   // libnx console rows

// Menu state ------------------------------------------------------------

enum class Item : int { Drive = 0, Tune, Quit, _Count };
constexpr int kItemCount = static_cast<int>(Item::_Count);

constexpr const char* kItemLabel[kItemCount] = {
    "Drive", "Tune", "Quit",
};

Item g_selected = Item::Drive;

// Rendering -------------------------------------------------------------

void clear_screen() {
    consoleClear();
}

void draw_frame_top() {
    std::printf("\x1b[1;1H");                                   // cursor home
    std::printf("\x1b[40;37m=== FH1-Switch M4 Menu Mock ===\x1b[0m\n");
    std::printf("\x1b[40;37m%s\x1b[0m\n",
                "(deko3d-free, libnx console edition)");
    std::printf("\n");
}

void draw_menu_row(int row, int item_index, bool selected) {
    std::printf("\x1b[%d;1H", row);
    if (selected) {
        std::printf("\x1b[47;30m > %-12s\x1b[0m\n", kItemLabel[item_index]);
    } else {
        std::printf("   %-12s\n", kItemLabel[item_index]);
    }
}

void draw_menu() {
    draw_frame_top();
    const int first_row = 5;
    for (int i = 0; i < kItemCount; ++i) {
        draw_menu_row(first_row + i, i,
                      static_cast<int>(g_selected) == i);
    }
    // footer
    std::printf("\n");
    std::printf("\x1b[%d;1H", first_row + kItemCount + 2);
    std::printf("[D-Pad/Arrows] move  [A] confirm  [+] exit\n");
}

void draw_sub_drive() {
    clear_screen();
    std::printf("\x1b[1;1H");
    std::printf("\x1b[40;37m=== Drive (mock) ===\x1b[0m\n\n");
    std::printf("Free-roam placeholder. Real FH1 car + AI + physics\n");
    std::printf("are blocked on M1-B (no FH1 USA dump available).\n\n");
    std::printf("[B] back\n");
}

void draw_sub_tune() {
    clear_screen();
    std::printf("\x1b[1;1H");
    std::printf("\x1b[40;37m=== Tune (mock) ===\x1b[0m\n\n");
    std::printf("Car-setup placeholder. Real FH1 car tuning\n");
    std::printf("depends on M1-B (no FH1 USA dump available).\n\n");
    std::printf("[B] back\n");
}

// Input -----------------------------------------------------------------

void move_selection(int delta) {
    int idx = static_cast<int>(g_selected);
    idx = (idx + delta + kItemCount) % kItemCount;
    g_selected = static_cast<Item>(idx);
}

bool confirm_selected() {
    switch (g_selected) {
        case Item::Drive: draw_sub_drive(); return false;  // enter sub
        case Item::Tune:  draw_sub_tune();  return false;  // enter sub
        case Item::Quit:   return true;                       // exit
        default:          return false;
    }
}

}  // namespace

int main(int argc, char** argv) {
    (void)argc; (void)argv;

    consoleInit(NULL);
    // Full-screen console. libnx uses (x, y, w, h) in characters; NULL
    // means the default window which is what we want.
    // consoleSetWindowTitle is not part of libnx; window titles are a
    // deko3d concept. The console just owns the top framebuffer strip.

    std::printf("[fh1-switch] console online, argc=%d\n", argc);
    std::fflush(stdout);

    // Force a frame so the user sees the banner immediately, even if
    // anything below throws or fails.
    draw_menu();
    consoleUpdate(NULL);

    // Pad init. Use the modern libnx pad API (default style + player 1).
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    // Sub-screen handling: when in a sub, only B returns.
    bool in_sub = false;
    bool should_exit = false;
    u64 prev_buttons = 0;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 btns = pad.buttons_cur;
        // Rising-edge detection: bit set iff currently held and not held
        // on the previous frame. libnx has no public buttons_new field,
        // so compute it ourselves.
        u64 pressed = btns & ~prev_buttons;
        prev_buttons = btns;

        if (btns & HidNpadButton_Plus) {
            should_exit = true;
            break;
        }

        if (in_sub) {
            if (pressed & HidNpadButton_B) {
                in_sub = false;
                draw_menu();
            }
        } else {
            if (pressed & (HidNpadButton_Down | HidNpadButton_Left)) {
                move_selection(+1);
                draw_menu();
            } else if (pressed & (HidNpadButton_Up | HidNpadButton_Right)) {
                move_selection(-1);
                draw_menu();
            } else if (pressed & HidNpadButton_A) {
                if (confirm_selected()) {
                    should_exit = true;
                    break;
                }
                in_sub = true;
            }
        }

        consoleUpdate(NULL);
    }

    std::printf("[fh1-switch] exiting cleanly (should_exit=%d)\n",
                should_exit ? 1 : 0);
    std::fflush(stdout);
    consoleUpdate(NULL);

    consoleExit(NULL);
    return 0;
}