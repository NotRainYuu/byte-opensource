#pragma once
#include "core/config.hpp"
#include "core/input.hpp"
#include "sdk/roblox.hpp"
#include "features/mouse.hpp"
#include "features/hitbox.hpp"
#include "imgui/imgui.h"
#include <vector>
#include <string>
#include <cctype>

// Fires when the aim point sits inside a body part's projected hitbox.
// Hitbox X / Y scale each part box about its own center.
class Triggerbot {
public:
    void suspend() { toggleState = false; keyPrev = false; }

    void tick(const std::vector<PlayerInfo>& players, const CamData& cam) {
        if (!cfg.triggerbot.enabled) { suspend(); return; }

        bool active;
        if (cfg.triggerbot.type == 0) {
            active = Input::down(cfg.triggerbot.hotkey);
            toggleState = false;
        } else {
            active = Input::toggle(cfg.triggerbot.hotkey, keyPrev, toggleState);
        }
        if (!active) return;
        if (cfg.triggerbot.knifeCheck && holdingMelee()) return;

        Vec2 origin = aimOrigin(cam);

        for (auto& p : players) {
            if (!targetable(p, cam)) continue;
            Vec3 offset = predictOffset(p);

            for (auto& part : p.parts) {
                if (!part.visible) continue;

                float l, t, r, b;
                if (!partBox(part, cam, cfg.triggerbot.hitboxX, cfg.triggerbot.hitboxY, l, t, r, b, offset)) continue;
                if (!inBox(origin, l, t, r, b)) continue;

                DWORD now = GetTickCount();
                DWORD interval = static_cast<DWORD>(cfg.triggerbot.fireRate);
                if (now - lastFire >= (interval > 0 ? interval : 1)) {
                    Mouse::clickKey(fireVK());
                    lastFire = now;
                }
                return;
            }
        }
    }

    void render(const std::vector<PlayerInfo>& players, const CamData& cam) {
        if (!cfg.triggerbot.enabled || !cfg.triggerbot.showHitbox) return;

        auto* draw = ImGui::GetBackgroundDrawList();
        Vec2 origin = aimOrigin(cam);

        for (auto& p : players) {
            Vec3 offset = predictOffset(p);
            for (auto& part : p.parts) {
                if (!part.visible) continue;

                float l, t, r, b;
                if (!partBox(part, cam, cfg.triggerbot.hitboxX, cfg.triggerbot.hitboxY, l, t, r, b, offset)) continue;

                bool hit = inBox(origin, l, t, r, b);
                if (hit) draw->AddRectFilled({ l, t }, { r, b }, IM_COL32(255, 70, 70, 50));
                draw->AddRect({ l, t }, { r, b }, hit ? IM_COL32(255, 70, 70, 230) : IM_COL32(255, 120, 120, 110), 0, 0, hit ? 1.5f : 1.f);
            }
        }
    }

private:
    DWORD lastFire = 0;
    bool toggleState = false;
    bool keyPrev = false;

    Vec3 predictOffset(const PlayerInfo& p) {
        if (cfg.triggerbot.predictX < 0.01f && cfg.triggerbot.predictY < 0.01f) return {};
        return predictPos({}, p.velocity, cfg.triggerbot.predictX, cfg.triggerbot.predictY, cfg.aimbot.predictMethod);
    }

    static bool holdingMelee() {
        std::string tool = rbx.local.tool;
        for (auto& c : tool) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        static const char* melee[] = { "knife", "machete", "bat", "katana", "sword", "fist" };
        for (auto m : melee)
            if (tool.find(m) != std::string::npos) return true;
        return false;
    }

    int fireVK() const {
        switch (cfg.triggerbot.fireKey) {
            case 1: return VK_MBUTTON;
            case 2: return VK_RBUTTON;
            case 3: return cfg.triggerbot.customFireKey;
            default: return VK_LBUTTON;
        }
    }
};

inline Triggerbot triggerbot;
