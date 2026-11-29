#pragma once
#include "core/config.hpp"
#include <Windows.h>
#include <cstddef>

// Centralized keybind system: every toggleable feature has one entry here.
// The array/enum lets both the poller and the on-screen panel iterate over
// the same list without repeating the switch/case twelve times.
namespace Bindings {

    enum Feature {
        F_ESP,
        F_ESP_BOX,
        F_ESP_NAME,
        F_ESP_HEALTH,
        F_ESP_SKELETON,
        F_ESP_SNAPLINES,
        F_ESP_DISTANCE,
        F_AIMBOT_ENABLED,
        F_AIMBOT_FOV_CIRCLE,
        F_AIMBOT_WALL_CHECK,
        F_SILENT_ENABLED,
        F_SILENT_FOV_CIRCLE,
        F_SILENT_WALL_CHECK,
        F_TRIGGER_HITBOX,
        F_FLY,
        F_INFJUMP,
        F_SPEEDWALK,
        F_NOCLIP,
        F_FOVCHANGER,
        F_TEAM_CHECK,
        F_ALIVE_CHECK,
        F_STREAMPROOF,
        F_SNOW_EFFECT,
        F_COUNT
    };

    // Returns the config bool the feature toggles.
    inline bool* featureBool(int id) {
        switch (id) {
            case F_ESP:                return &cfg.esp.enabled;
            case F_ESP_BOX:            return &cfg.esp.box;
            case F_ESP_NAME:           return &cfg.esp.name;
            case F_ESP_HEALTH:         return &cfg.esp.health;
            case F_ESP_SKELETON:       return &cfg.esp.skeleton;
            case F_ESP_SNAPLINES:      return &cfg.esp.snaplines;
            case F_ESP_DISTANCE:       return &cfg.esp.distance;
            case F_AIMBOT_ENABLED:     return &cfg.aimbot.enabled;
            case F_AIMBOT_FOV_CIRCLE:  return &cfg.aimbot.fovCircle;
            case F_AIMBOT_WALL_CHECK:  return &cfg.aimbot.wallCheck;
            case F_SILENT_ENABLED:     return &cfg.silentAim.enabled;
            case F_SILENT_FOV_CIRCLE:  return &cfg.silentAim.fovCircle;
            case F_SILENT_WALL_CHECK:  return &cfg.silentAim.wallCheck;
            case F_TRIGGER_HITBOX:     return &cfg.triggerbot.showHitbox;
            case F_FLY:                return &cfg.misc.fly;
            case F_INFJUMP:            return &cfg.misc.infJump;
            case F_SPEEDWALK:          return &cfg.misc.speedWalk;
            case F_NOCLIP:             return &cfg.misc.noclip;
            case F_FOVCHANGER:         return &cfg.misc.fovChanger;
            case F_TEAM_CHECK:         return &cfg.teamCheck;
            case F_ALIVE_CHECK:        return &cfg.aliveCheck;
            case F_STREAMPROOF:        return &cfg.streamProof;
            case F_SNOW_EFFECT:        return &cfg.snowEffect;
        }
        return nullptr;
    }

    // Pointer to the config int holding the bound VK for this feature.
    inline int* keySlot(int id) {
        switch (id) {
            case F_ESP:                return &cfg.bindings.esp;
            case F_ESP_BOX:            return &cfg.bindings.espBox;
            case F_ESP_NAME:           return &cfg.bindings.espName;
            case F_ESP_HEALTH:         return &cfg.bindings.espHealth;
            case F_ESP_SKELETON:       return &cfg.bindings.espSkeleton;
            case F_ESP_SNAPLINES:      return &cfg.bindings.espSnaplines;
            case F_ESP_DISTANCE:       return &cfg.bindings.espDistance;
            case F_AIMBOT_ENABLED:     return &cfg.bindings.aimbotEnabled;
            case F_AIMBOT_FOV_CIRCLE:  return &cfg.bindings.aimbotFovCircle;
            case F_AIMBOT_WALL_CHECK:  return &cfg.bindings.aimbotWallCheck;
            case F_SILENT_ENABLED:     return &cfg.bindings.silentEnabled;
            case F_SILENT_FOV_CIRCLE:  return &cfg.bindings.silentFovCircle;
            case F_SILENT_WALL_CHECK:  return &cfg.bindings.silentWallCheck;
            case F_TRIGGER_HITBOX:     return &cfg.bindings.triggerHitbox;
            case F_FLY:                return &cfg.bindings.fly;
            case F_INFJUMP:            return &cfg.bindings.infJump;
            case F_SPEEDWALK:          return &cfg.bindings.speedWalk;
            case F_NOCLIP:             return &cfg.bindings.noclip;
            case F_FOVCHANGER:         return &cfg.bindings.fovChanger;
            case F_TEAM_CHECK:         return &cfg.bindings.teamCheck;
            case F_ALIVE_CHECK:        return &cfg.bindings.aliveCheck;
            case F_STREAMPROOF:        return &cfg.bindings.streamProof;
            case F_SNOW_EFFECT:        return &cfg.bindings.snowEffect;
        }
        return nullptr;
    }

    // 0 = Hold (feature is ON while key is held, restored to saved state on
    // release), 1 = Toggle (each press flips the feature).
    inline int* modeSlot(int id) {
        switch (id) {
            case F_ESP:                return &cfg.bindings.espMode;
            case F_ESP_BOX:            return &cfg.bindings.espBoxMode;
            case F_ESP_NAME:           return &cfg.bindings.espNameMode;
            case F_ESP_HEALTH:         return &cfg.bindings.espHealthMode;
            case F_ESP_SKELETON:       return &cfg.bindings.espSkeletonMode;
            case F_ESP_SNAPLINES:      return &cfg.bindings.espSnaplinesMode;
            case F_ESP_DISTANCE:       return &cfg.bindings.espDistanceMode;
            case F_AIMBOT_ENABLED:     return &cfg.bindings.aimbotEnabledMode;
            case F_AIMBOT_FOV_CIRCLE:  return &cfg.bindings.aimbotFovCircleMode;
            case F_AIMBOT_WALL_CHECK:  return &cfg.bindings.aimbotWallCheckMode;
            case F_SILENT_ENABLED:     return &cfg.bindings.silentEnabledMode;
            case F_SILENT_FOV_CIRCLE:  return &cfg.bindings.silentFovCircleMode;
            case F_SILENT_WALL_CHECK:  return &cfg.bindings.silentWallCheckMode;
            case F_TRIGGER_HITBOX:     return &cfg.bindings.triggerHitboxMode;
            case F_FLY:                return &cfg.bindings.flyMode;
            case F_INFJUMP:            return &cfg.bindings.infJumpMode;
            case F_SPEEDWALK:          return &cfg.bindings.speedWalkMode;
            case F_NOCLIP:             return &cfg.bindings.noclipMode;
            case F_FOVCHANGER:         return &cfg.bindings.fovChangerMode;
            case F_TEAM_CHECK:         return &cfg.bindings.teamCheckMode;
            case F_ALIVE_CHECK:        return &cfg.bindings.aliveCheckMode;
            case F_STREAMPROOF:        return &cfg.bindings.streamProofMode;
            case F_SNOW_EFFECT:        return &cfg.bindings.snowEffectMode;
        }
        return nullptr;
    }

    inline const char* featureName(int id) {
        switch (id) {
            case F_ESP:                return "ESP";
            case F_ESP_BOX:            return "ESP Box";
            case F_ESP_NAME:           return "ESP Name";
            case F_ESP_HEALTH:         return "ESP Health";
            case F_ESP_SKELETON:       return "ESP Skeleton";
            case F_ESP_SNAPLINES:      return "ESP Snaplines";
            case F_ESP_DISTANCE:       return "ESP Distance";
            case F_AIMBOT_ENABLED:     return "Aimbot";
            case F_AIMBOT_FOV_CIRCLE:  return "Aimbot FOV Circle";
            case F_AIMBOT_WALL_CHECK:  return "Aimbot Wall Check";
            case F_SILENT_ENABLED:     return "Silent Aim";
            case F_SILENT_FOV_CIRCLE:  return "Silent FOV Circle";
            case F_SILENT_WALL_CHECK:  return "Silent Wall Check";
            case F_TRIGGER_HITBOX:     return "Trigger Hitbox";
            case F_FLY:                return "Fly";
            case F_INFJUMP:            return "Infinite Jump";
            case F_SPEEDWALK:          return "Speed Walk";
            case F_NOCLIP:             return "Noclip";
            case F_FOVCHANGER:         return "FOV Changer";
            case F_TEAM_CHECK:         return "Team Check";
            case F_ALIVE_CHECK:        return "Alive Check";
            case F_STREAMPROOF:        return "Stream Proof";
            case F_SNOW_EFFECT:        return "Snow Particles";
        }
        return "?";
    }

    // Groups the feature belongs to — used only for menu-tab layout.
    inline const char* featureGroup(int id) {
        switch (id) {
            case F_ESP: case F_ESP_BOX: case F_ESP_NAME: case F_ESP_HEALTH:
            case F_ESP_SKELETON: case F_ESP_SNAPLINES: case F_ESP_DISTANCE:
                return "ESP";
            case F_AIMBOT_ENABLED: case F_AIMBOT_FOV_CIRCLE: case F_AIMBOT_WALL_CHECK:
                return "Aimbot";
            case F_SILENT_ENABLED: case F_SILENT_FOV_CIRCLE: case F_SILENT_WALL_CHECK:
                return "Silent Aim";
            case F_TRIGGER_HITBOX:
                return "Triggerbot";
            case F_FLY: case F_INFJUMP: case F_SPEEDWALK: case F_NOCLIP: case F_FOVCHANGER:
                return "Movement";
        }
        return "Other";
    }

    // Poll every binding.
    //   Toggle mode: press-edge flips the feature bool.
    //   Hold mode:   while the key is held, feature = true; on release,
    //                feature is restored to whatever it was before the hold
    //                started. This preserves the user's menu-side state.
    // Only fires when Roblox is focused AND the menu is closed — otherwise
    // clicking checkboxes in the menu (M1) would trigger any M1-bound feature.
    inline void poll(bool active) {
        static bool prev[F_COUNT]       = {};
        static bool holdActive[F_COUNT] = {};
        static bool savedState[F_COUNT] = {};
        static bool panelPrev           = false;

        if (!active) {
            // Release any features currently held so they don't get stuck ON
            // when the user tabs away from Roblox mid-hold. Track the live key
            // state so a key still down on re-entry (the click that refocused
            // Roblox, the key that closed the menu) isn't a fresh press.
            for (int i = 0; i < F_COUNT; ++i) {
                if (holdActive[i]) {
                    if (bool* b = featureBool(i)) *b = savedState[i];
                    holdActive[i] = false;
                }
                int vk = *keySlot(i);
                prev[i] = vk && (GetAsyncKeyState(vk) & 0x8000) != 0;
            }
            panelPrev = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && cfg.bindings.panelKey &&
                        (GetAsyncKeyState(cfg.bindings.panelKey) & 0x8000);
            return;
        }

        for (int i = 0; i < F_COUNT; ++i) {
            int vk = *keySlot(i);
            if (!vk) { prev[i] = false; continue; }

            bool* b   = featureBool(i);
            int   mode = *modeSlot(i);
            bool  down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (!b) { prev[i] = down; continue; }

            if (mode == 0) {
                // Hold — feature mirrors the key while held, restores on release.
                if (down && !prev[i]) {
                    savedState[i] = *b;
                    holdActive[i] = true;
                    *b = true;
                } else if (!down && prev[i]) {
                    if (holdActive[i]) {
                        *b = savedState[i];
                        holdActive[i] = false;
                    }
                } else if (down && holdActive[i]) {
                    // Keep the feature pinned ON while held, even if some
                    // other code (menu click, another bind) tried to flip it.
                    *b = true;
                }
            } else {
                // Toggle — press-edge flips.
                if (down && !prev[i]) *b = !*b;
            }
            prev[i] = down;
        }

        // Ctrl + panelKey → toggle the on-screen keybinds HUD.
        bool ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool panel = ctrl && cfg.bindings.panelKey &&
                     ((GetAsyncKeyState(cfg.bindings.panelKey) & 0x8000) != 0);
        if (panel && !panelPrev) cfg.bindings.panelVisible = !cfg.bindings.panelVisible;
        panelPrev = panel;
    }
}
