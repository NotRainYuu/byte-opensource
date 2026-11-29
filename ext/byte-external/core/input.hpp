#pragma once
#include <Windows.h>
#include <cstdio>

namespace Input {
    inline bool down(int vk) {
        if (vk <= 0 || vk >= 256) return false;
        return (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    // rising-edge detection; caller owns `prev` so nobody else can consume the press
    inline bool pressed(int vk, bool& prev) {
        bool d = down(vk);
        bool edge = d && !prev;
        prev = d;
        return edge;
    }

    inline bool toggle(int vk, bool& prev, bool& state) {
        if (pressed(vk, prev)) state = !state;
        return state;
    }

    // Rising-edge detector for a rebindable key. When the bound key changes,
    // the new key's current state is adopted without firing, so the press
    // that completed a rebind doesn't also trigger the action.
    struct Edge {
        int  vk   = 0;
        bool prev = false;
        bool pressed(int key) {
            if (key != vk) { vk = key; prev = down(key); return false; }
            return Input::pressed(key, prev);
        }
    };

    // Display name for a bound key. Returns `unbound` for 0; uses a shared
    // buffer for generated names, so copy the result before the next call.
    inline const char* keyName(int vk, const char* unbound = "None") {
        static char buf[16];
        switch (vk) {
            case 0:           return unbound;
            case VK_LBUTTON:  return "M1";
            case VK_RBUTTON:  return "M2";
            case VK_MBUTTON:  return "M3";
            case VK_XBUTTON1: return "M4";
            case VK_XBUTTON2: return "M5";
            case VK_BACK:     return "Back";
            case VK_TAB:      return "Tab";
            case VK_RETURN:   return "Enter";
            case VK_SHIFT:    return "Shift";
            case VK_LSHIFT:   return "LShift";
            case VK_RSHIFT:   return "RShift";
            case VK_CONTROL:  return "Ctrl";
            case VK_LCONTROL: return "LCtrl";
            case VK_RCONTROL: return "RCtrl";
            case VK_MENU:     return "Alt";
            case VK_LMENU:    return "LAlt";
            case VK_RMENU:    return "RAlt";
            case VK_CAPITAL:  return "Caps";
            case VK_ESCAPE:   return "Esc";
            case VK_SPACE:    return "Space";
            case VK_INSERT:   return "Ins";
            case VK_DELETE:   return "Del";
            case VK_END:      return "End";
            case VK_HOME:     return "Home";
            default:
                if (vk >= '0' && vk <= '9') { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
                if (vk >= 'A' && vk <= 'Z') { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
                if (vk >= VK_F1 && vk <= VK_F24) { snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1); return buf; }
                snprintf(buf, sizeof(buf), "0x%02X", vk);
                return buf;
        }
    }
}
