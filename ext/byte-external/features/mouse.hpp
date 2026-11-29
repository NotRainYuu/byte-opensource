#pragma once
#include <Windows.h>
#include <cstdlib>

class Mouse {
public:
    static void move(int dx, int dy) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dx = dx;
        input.mi.dy = dy;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &input, sizeof(INPUT));
    }

    static void clickKey(int vk) {
        INPUT down{}, up{};
        if (vk == VK_LBUTTON) {
            down.type = INPUT_MOUSE; down.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            up.type = INPUT_MOUSE;   up.mi.dwFlags = MOUSEEVENTF_LEFTUP;
        } else if (vk == VK_MBUTTON) {
            down.type = INPUT_MOUSE; down.mi.dwFlags = MOUSEEVENTF_MIDDLEDOWN;
            up.type = INPUT_MOUSE;   up.mi.dwFlags = MOUSEEVENTF_MIDDLEUP;
        } else if (vk == VK_RBUTTON) {
            down.type = INPUT_MOUSE; down.mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
            up.type = INPUT_MOUSE;   up.mi.dwFlags = MOUSEEVENTF_RIGHTUP;
        } else {
            down.type = INPUT_KEYBOARD; down.ki.wVk = static_cast<WORD>(vk);
            up.type = INPUT_KEYBOARD;   up.ki.wVk = static_cast<WORD>(vk); up.ki.dwFlags = KEYEVENTF_KEYUP;
        }
        SendInput(1, &down, sizeof(INPUT));
        Sleep(5 + rand() % 15);
        SendInput(1, &up, sizeof(INPUT));
    }

    static void lockCenter(int w, int h) {
        int cx = w / 2, cy = h / 2;
        RECT r = { cx - 1, cy - 1, cx + 1, cy + 1 };
        ClipCursor(&r);
    }

    static void unlock() {
        ClipCursor(nullptr);
    }
};
