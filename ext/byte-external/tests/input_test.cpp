// Regression tests for key-edge handling (core/input.hpp, core/bindings.hpp).
// Holds F24 via SendInput (unused by games and apps) so GetAsyncKeyState
// reports a real held key. Needs an interactive desktop session.
#include "core/input.hpp"
#include "core/bindings.hpp"
#include <cstdio>

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond) do { \
    if (cond) { ++g_passed; } \
    else { ++g_failed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static void key(WORD vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
    Sleep(30);
}

// Rebinding to a key that is held right now must not fire on the next poll.
static void testEdgeRebindWhileHeld() {
    Input::Edge e;
    CHECK(!e.pressed(VK_END));
    key(VK_F24, true);
    CHECK(!e.pressed(VK_F24));      // bound while held: adopted, no fire
    CHECK(!e.pressed(VK_F24));
    key(VK_F24, false);
    CHECK(!e.pressed(VK_F24));
    key(VK_F24, true);
    CHECK(e.pressed(VK_F24));       // a real press after the rebind fires
    CHECK(!e.pressed(VK_F24));      // once
    key(VK_F24, false);
}

// A bound key that is already down when bindings become active (menu closed
// with it, or the click that refocused Roblox) must not toggle the feature.
static void testPollReentryWithHeldKey() {
    cfg = Config{};
    cfg.bindings.fly = VK_F24;
    cfg.bindings.flyMode = 1;   // toggle
    cfg.misc.fly = false;

    Bindings::poll(true);
    key(VK_F24, true);
    Bindings::poll(false);      // menu open / Roblox unfocused while held
    Bindings::poll(true);
    CHECK(cfg.misc.fly == false);
    key(VK_F24, false);
    Bindings::poll(true);
    key(VK_F24, true);
    Bindings::poll(true);
    CHECK(cfg.misc.fly == true);  // a fresh press still toggles
    key(VK_F24, false);
    Bindings::poll(true);
}

// Hold mode restores the menu-side state when bindings go inactive mid-hold.
static void testHoldReleasedOnDeactivate() {
    cfg = Config{};
    cfg.bindings.noclip = VK_F24;
    cfg.bindings.noclipMode = 0;   // hold
    cfg.misc.noclip = false;

    Bindings::poll(true);
    key(VK_F24, true);
    Bindings::poll(true);
    CHECK(cfg.misc.noclip == true);
    Bindings::poll(false);
    CHECK(cfg.misc.noclip == false);
    key(VK_F24, false);
    Bindings::poll(true);
    CHECK(cfg.misc.noclip == false);
}

int main() {
    key(VK_F24, false);
    testEdgeRebindWhileHeld();
    testPollReentryWithHeldKey();
    testHoldReleasedOnDeactivate();
    key(VK_F24, false);
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
