#pragma once
#include "core/config.hpp"
#include "sdk/roblox.hpp"
#include "sdk/math.hpp"
#include "overlay/overlay.hpp"
#include "imgui/imgui.h"
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <algorithm>

// ── Shadow polyfill (same as menu.cpp) ───────────────────────────────────────
#ifndef ImDrawFlags_ShadowCutOutShapeBackground
#define ImDrawFlags_ShadowCutOutShapeBackground  (1 << 30)
#endif

namespace EspShadow {
inline void AddShadowRectPolyfill(ImDrawList* dl, const ImVec2& p_min, const ImVec2& p_max,
                                  ImU32 col, float sigma, ImVec2 offset,
                                  int /*flags*/ = 0, float rounding = 0.f)
{
    const int   layers = 8;
    const float step   = sigma / static_cast<float>(layers);
    const ImU32 baseA  = (col >> IM_COL32_A_SHIFT) & 0xFF;
    for (int i = layers; i >= 1; --i) {
        float expand = step * static_cast<float>(i);
        float alpha  = static_cast<float>(baseA) / static_cast<float>(layers + 1);
        ImU32 layerCol = (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
        dl->AddRectFilled(
            { p_min.x - expand + offset.x, p_min.y - expand + offset.y },
            { p_max.x + expand + offset.x, p_max.y + expand + offset.y },
            layerCol, rounding + expand * 0.5f);
    }
}
} // namespace EspShadow

struct BoneConnection {
    const char* from;
    const char* to;
};

inline const BoneConnection R15_SKELETON[] = {
    { "Head",          "UpperTorso" },
    { "UpperTorso",    "LowerTorso" },
    { "UpperTorso",    "LeftUpperArm" },
    { "LeftUpperArm",  "LeftLowerArm" },
    { "LeftLowerArm",  "LeftHand" },
    { "UpperTorso",    "RightUpperArm" },
    { "RightUpperArm", "RightLowerArm" },
    { "RightLowerArm", "RightHand" },
    { "LowerTorso",    "LeftUpperLeg" },
    { "LeftUpperLeg",  "LeftLowerLeg" },
    { "LeftLowerLeg",  "LeftFoot" },
    { "LowerTorso",    "RightUpperLeg" },
    { "RightUpperLeg", "RightLowerLeg" },
    { "RightLowerLeg", "RightFoot" },
};

inline const BoneConnection R6_SKELETON[] = {
    { "Head",  "Torso" },
    { "Torso", "Left Arm" },
    { "Torso", "Right Arm" },
    { "Torso", "Left Leg" },
    { "Torso", "Right Leg" },
};

namespace EspDraw {
    inline ImU32 rgba(const float* c, float aMul = 1.f) {
        return ImGui::ColorConvertFloat4ToU32({ c[0], c[1], c[2], c[3] * aMul });
    }

    inline ImU32 alpha(ImU32 c, float a) {
        int al = static_cast<int>(a * 255.f);
        al = std::clamp(al, 0, 255);
        return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(al) << IM_COL32_A_SHIFT);
    }

    inline ImU32 mix(ImU32 a, ImU32 b, float t) {
        auto ch = [](ImU32 c, int s) { return static_cast<int>((c >> s) & 0xFF); };
        auto l  = [&](int s) { return static_cast<int>(ch(a, s) + (ch(b, s) - ch(a, s)) * t); };
        return IM_COL32(l(IM_COL32_R_SHIFT), l(IM_COL32_G_SHIFT), l(IM_COL32_B_SHIFT), l(IM_COL32_A_SHIFT));
    }

    inline ImU32 darker(ImU32 c, float f) {
        auto ch = [](ImU32 c, int s) { return static_cast<int>((c >> s) & 0xFF); };
        return IM_COL32(static_cast<int>(ch(c, IM_COL32_R_SHIFT) * f),
                        static_cast<int>(ch(c, IM_COL32_G_SHIFT) * f),
                        static_cast<int>(ch(c, IM_COL32_B_SHIFT) * f),
                        ch(c, IM_COL32_A_SHIFT));
    }

    // rounded dark pill with centered text; returns the pill height
    inline float tag(ImDrawList* dl, float cx, float y, const char* text, ImU32 textCol, bool anchorBottom) {
        ImVec2 ts = ImGui::CalcTextSize(text);
        const float padX = 6.f, padY = 2.f;
        float w = ts.x + padX * 2.f, h = ts.y + padY * 2.f;
        float top = anchorBottom ? (y - h) : y;
        ImVec2 a = { cx - w * 0.5f, top };
        ImVec2 b = { cx + w * 0.5f, top + h };
        dl->AddRectFilled(a, b, IM_COL32(8, 10, 14, 170), 5.f);
        dl->AddRect(a, b, IM_COL32(255, 255, 255, 22), 5.f, 0, 1.f);
        dl->AddText({ a.x + padX, top + padY }, textCol, text);
        return h;
    }
}

class Esp {
public:
    void render(const std::vector<PlayerInfo>& players, const CamData& cam) {
        if (!cfg.esp.enabled) return;

        auto* dl = ImGui::GetBackgroundDrawList();
        Vec2 screenCenter = { cam.viewport.x * 0.5f, cam.viewport.y * 0.5f };

        const ImU32 boxCol  = EspDraw::rgba(cfg.esp.boxColor);
        const ImU32 nameCol = EspDraw::rgba(cfg.esp.nameColor);
        const ImU32 skelCol = EspDraw::rgba(cfg.esp.skeletonColor);
        const ImU32 snapCol = EspDraw::rgba(cfg.esp.snaplineColor);

        for (const auto& p : players) {
            if (p.parts.empty()) continue;

            int visCount = 0;
            for (auto& pt : p.parts) if (pt.visible) visCount++;
            if (visCount < 2) continue;

            float dist = cam.position.dist(p.rootPos);
            if (!std::isfinite(dist) || dist > cfg.esp.maxDistance) continue;

            float left, top, right, bottom;
            if (!buildBox(p, cam, left, top, right, bottom)) continue;
            if (!std::isfinite(left) || !std::isfinite(top) || !std::isfinite(right) || !std::isfinite(bottom)) continue;
            if (right <= left || bottom <= top) continue;

            float boxW = right - left;
            float boxH = bottom - top;
            if (boxH < 8.f) continue;

            if (boxW < boxH * 0.35f) {
                float c = (left + right) * 0.5f, w = boxH * 0.40f;
                left = c - w * 0.5f; right = c + w * 0.5f; boxW = w;
            }
            if (boxW > boxH * 1.5f) {
                float c = (left + right) * 0.5f, w = boxH * 0.65f;
                left = c - w * 0.5f; right = c + w * 0.5f; boxW = w;
            }

            const float cx = (left + right) * 0.5f;

            // ?? fill ?????????????????????????????????????????
            if (cfg.esp.box && cfg.esp.filled) {
                dl->AddRectFilledMultiColor(
                    { left, top }, { right, bottom },
                    EspDraw::alpha(boxCol, 0.20f), EspDraw::alpha(boxCol, 0.20f),
                    EspDraw::alpha(boxCol, 0.03f), EspDraw::alpha(boxCol, 0.03f));
            }

            // ?? box + glow ???????????????????????????????????
            // Glow is the same sharp, tight style as the menu toggles. In Cornered mode each
            // bracket segment is glowed individually so the glow traces the L-shapes; in Full
            // mode a hollow square ring glows around the (square-cornered) outline.
            if (cfg.esp.box) {
                const float th   = cfg.esp.boxThickness;
                const float blur = std::clamp(boxH * 0.18f, 14.f, 32.f);
                const ImU32 glowCol = EspDraw::alpha(boxCol, 0.60f);

                // Native shadow ring hugs the full rectangle in both styles, so the glow
                // traces the actual box shape even when only the corner brackets are drawn.
                if (cfg.esp.boxGlow)
                    EspShadow::AddShadowRectPolyfill(dl,
                                      { left - th * 0.5f, top - th * 0.5f },
                                      { right + th * 0.5f, bottom + th * 0.5f },
                                      glowCol, blur, { 0.f, 0.f },
                                      ImDrawFlags_ShadowCutOutShapeBackground, 0.f);

                if (cfg.esp.boxStyle == 1) {
                    float len = std::clamp(std::min(boxW, boxH) * 0.28f, 6.f, 26.f);

                    // outline + inline: dark pass at thickness+2 on the same geometry
                    auto strokes = [&](ImU32 c, float t, float l) {
                        auto arm = [&](float x, float y, float sx, float sy) {
                            dl->AddLine({ x - sx * (t * 0.5f), y }, { x + sx * l, y }, c, t);
                            dl->AddLine({ x, y - sy * (t * 0.5f) }, { x, y + sy * l }, c, t);
                        };
                        arm(left,  top,     1.f,  1.f);
                        arm(right, top,    -1.f,  1.f);
                        arm(left,  bottom,  1.f, -1.f);
                        arm(right, bottom, -1.f, -1.f);
                    };
                    strokes(IM_COL32(0, 0, 0, 200), th + 2.f, len + 1.f);
                    strokes(boxCol, th, len);
                } else {
                    dl->AddRect({ left, top }, { right, bottom }, IM_COL32(0, 0, 0, 200), 0.f, 0, th + 2.f);
                    dl->AddRect({ left, top }, { right, bottom }, boxCol, 0.f, 0, th);
                }
            }

            // ?? health ???????????????????????????????????????
            if (cfg.esp.health) {
                float hp = (std::isfinite(p.health) && std::isfinite(p.maxHealth) && p.maxHealth > 0.f)
                    ? std::clamp(p.health / p.maxHealth, 0.f, 1.f) : 0.f;

                const ImU32 red = IM_COL32(248, 80, 80, 255), yel = IM_COL32(250, 204, 21, 255), grn = IM_COL32(74, 222, 128, 255);
                ImU32 hc = hp > 0.5f ? EspDraw::mix(yel, grn, (hp - 0.5f) * 2.f) : EspDraw::mix(red, yel, hp * 2.f);

                const float bw = 3.f;
                float bx = left - 7.f;
                dl->AddRectFilled({ bx - 1.5f, top - 1.5f }, { bx + bw + 1.5f, bottom + 1.5f }, IM_COL32(0, 0, 0, 180), 3.f);
                dl->AddRectFilled({ bx, top }, { bx + bw, bottom }, IM_COL32(255, 255, 255, 18), 2.f);

                float fillTop = bottom - boxH * hp;
                if (bottom - fillTop >= 1.f)
                    dl->AddRectFilledMultiColor({ bx, fillTop }, { bx + bw, bottom },
                        hc, hc, EspDraw::darker(hc, 0.65f), EspDraw::darker(hc, 0.65f));

                if (cfg.esp.healthText && hp < 0.999f) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%.0f", std::max(0.f, p.health));
                    ImFont* f = overlay.fontEspSmall;
                    if (f) ImGui::PushFont(f);
                    ImVec2 ts = ImGui::CalcTextSize(buf);
                    ImVec2 tp = { bx - ts.x - 4.f, fillTop - ts.y * 0.5f };
                    dl->AddText({ tp.x + 1, tp.y + 1 }, IM_COL32(0, 0, 0, 200), buf);
                    dl->AddText(tp, IM_COL32(255, 255, 255, 235), buf);
                    if (f) ImGui::PopFont();
                }
            }

            // ?? name ?????????????????????????????????????????
            if (cfg.esp.name && !p.name.empty())
                EspDraw::tag(dl, cx, top - 6.f, p.name.c_str(), nameCol, true);

            // ?? distance ?????????????????????????????????????
            if (cfg.esp.distance) {
                char buf[32];
                snprintf(buf, sizeof(buf), "%.0fm", dist);
                ImFont* f = overlay.fontEspSmall;
                if (f) ImGui::PushFont(f);
                EspDraw::tag(dl, cx, bottom + 6.f, buf, IM_COL32(225, 228, 236, 235), false);
                if (f) ImGui::PopFont();
            }

            // ?? skeleton ?????????????????????????????????????
            if (cfg.esp.skeleton)
                drawSkeleton(dl, p, skelCol);

            // ?? snapline ?????????????????????????????????????
            if (cfg.esp.snaplines) {
                ImVec2 origin;
                switch (cfg.esp.snaplineOrigin) {
                    case 0:  origin = { screenCenter.x, 0.f }; break;
                    case 1:  origin = { screenCenter.x, screenCenter.y }; break;
                    default: origin = { screenCenter.x, cam.viewport.y }; break;
                }
                ImVec2 end = { cx, bottom };
                dl->AddLine(origin, end, IM_COL32(0, 0, 0, 120), 2.5f);
                dl->AddLine(origin, end, snapCol, 1.f);
            }
        }
    }

private:
    bool buildBox(const PlayerInfo& p, const CamData& cam, float& l, float& t, float& r, float& b) {
        constexpr float INF = 1e9f;
        l = INF; t = INF; r = -INF; b = -INF;
        int n = 0;

        for (const auto& pt : p.parts) {
            float hx = std::fabs(pt.size.x) * 0.5f;
            float hy = std::fabs(pt.size.y) * 0.5f;
            float hz = std::fabs(pt.size.z) * 0.5f;
            if (hx < 0.05f && hy < 0.05f && hz < 0.05f) continue;

            for (int i = 0; i < 8; ++i) {
                Vec3 c = pt.position;
                c.x += (i & 1) ? hx : -hx;
                c.y += (i & 2) ? hy : -hy;
                c.z += (i & 4) ? hz : -hz;

                Vec2 s;
                if (!worldToScreen(c, cam.position, cam.rotation, cam.fov, cam.viewport, s)) continue;
                if (!std::isfinite(s.x) || !std::isfinite(s.y)) continue;

                l = std::min(l, s.x); t = std::min(t, s.y);
                r = std::max(r, s.x); b = std::max(b, s.y);
                ++n;
            }
        }
        if (n >= 4) return true;

        if (!std::isfinite(p.rootPos.x) || !std::isfinite(p.rootPos.y) || !std::isfinite(p.rootPos.z)) return false;
        if (p.rootPos.x == 0.f && p.rootPos.y == 0.f && p.rootPos.z == 0.f) return false;

        constexpr float HW = 2.f, UP = 3.f, DN = 3.f;
        l = INF; t = INF; r = -INF; b = -INF;
        int m = 0;
        for (int i = 0; i < 8; ++i) {
            Vec3 c = p.rootPos;
            c.x += (i & 1) ? HW : -HW;
            c.y += (i & 2) ? UP : -DN;
            c.z += (i & 4) ? HW : -HW;
            Vec2 s;
            if (!worldToScreen(c, cam.position, cam.rotation, cam.fov, cam.viewport, s)) continue;
            l = std::min(l, s.x); t = std::min(t, s.y);
            r = std::max(r, s.x); b = std::max(b, s.y);
            ++m;
        }
        return m >= 4;
    }

    void drawSkeleton(ImDrawList* dl, const PlayerInfo& p, ImU32 col) {
        auto find = [&](const char* name, Vec2& out) -> bool {
            for (const auto& part : p.parts) {
                if (part.name != name) continue;
                if (!part.visible) return false;
                if (!std::isfinite(part.screen.x) || !std::isfinite(part.screen.y)) return false;
                out = part.screen;
                return true;
            }
            return false;
        };

        auto bone = [&](const BoneConnection& bc) {
            Vec2 a, b;
            if (!find(bc.from, a) || !find(bc.to, b)) return;
            dl->AddLine({ a.x, a.y }, { b.x, b.y }, IM_COL32(0, 0, 0, 150), 3.5f);
            dl->AddLine({ a.x, a.y }, { b.x, b.y }, col, 1.6f);
        };

        for (const auto& bc : R15_SKELETON) bone(bc);
        for (const auto& bc : R6_SKELETON)  bone(bc);

        // joints
        for (const auto& part : p.parts) {
            if (!part.visible) continue;
            bool head = (part.name == "Head");
            float r = head ? 3.2f : 2.f;
            dl->AddCircleFilled({ part.screen.x, part.screen.y }, r + 1.f, IM_COL32(0, 0, 0, 160), 10);
            dl->AddCircleFilled({ part.screen.x, part.screen.y }, r, head ? IM_COL32(255, 255, 255, 240) : col, 10);
        }
    }
};

inline Esp esp;
