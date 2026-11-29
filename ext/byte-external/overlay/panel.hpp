#pragma once
#include "core/config.hpp"
#include "core/bindings.hpp"
#include "core/input.hpp"
#include "overlay/overlay.hpp"
#include "imgui/imgui.h"
#include <cstdio>

// On-screen keybinds HUD. Draws to the foreground drawlist directly (no ImGui
// window), which means it costs nothing to input-passthrough — the user keeps
// full control of the game while it's showing. Ctrl + panelKey toggles it.
namespace Panel {

    inline void render() {
        if (!cfg.bindings.panelVisible) return;

        // Collect only features with a bound key — the panel is a live index,
        // not a settings dump.
        int rows[Bindings::F_COUNT];
        int n = 0;
        for (int i = 0; i < Bindings::F_COUNT; ++i)
            if (*Bindings::keySlot(i)) rows[n++] = i;

        auto* dl = ImGui::GetForegroundDrawList();
        const float W  = 232.f;
        const float pad = 12.f;
        const float rowH = 22.f;
        const float titleH = 30.f;

        // Even with nothing bound, still show the empty card so the user
        // knows where to look after their first bind.
        float H = titleH + pad + rowH * (n > 0 ? n : 1) + pad;
        ImVec2 p = { 18.f, 90.f };
        ImVec2 q = { p.x + W, p.y + H };

        float t = static_cast<float>(ImGui::GetTime());
        float pulse = 0.6f + 0.4f * (0.5f + 0.5f * sinf(t * 1.35f));

        // Soft outer bloom in the current accent.
        ImU32 accent   = ImGui::ColorConvertFloat4ToU32({ cfg.menuAccent[0], cfg.menuAccent[1], cfg.menuAccent[2], 1.f });
        ImU32 accentL  = ImGui::ColorConvertFloat4ToU32({
            (cfg.menuAccent[0] + 0.35f > 1.f ? 1.f : cfg.menuAccent[0] + 0.35f),
            (cfg.menuAccent[1] + 0.35f > 1.f ? 1.f : cfg.menuAccent[1] + 0.35f),
            (cfg.menuAccent[2] + 0.35f > 1.f ? 1.f : cfg.menuAccent[2] + 0.35f), 1.f });
        for (int i = 5; i >= 1; --i) {
            float e = 4.f * i;
            float a = 0.10f * (1.f - i / 6.f) * pulse;
            int   ai = static_cast<int>(a * 255.f);
            if (ai > 255) ai = 255; if (ai < 0) ai = 0;
            ImU32 g = (accent & ~IM_COL32_A_MASK) | (static_cast<ImU32>(ai) << IM_COL32_A_SHIFT);
            dl->AddRect({ p.x - e, p.y - e }, { q.x + e, q.y + e }, g, 12.f + e * 0.5f, 0, 1.5f);
        }

        // Background card + subtle vertical gradient.
        dl->AddRectFilled(p, q, IM_COL32(14, 11, 26, 220), 12.f);
        dl->AddRectFilledMultiColor({ p.x, p.y }, { q.x, p.y + titleH },
            IM_COL32(30, 20, 55, 240), IM_COL32(30, 20, 55, 240),
            IM_COL32(14, 11, 26, 0),   IM_COL32(14, 11, 26, 0));
        dl->AddRect(p, q, (accentL & ~IM_COL32_A_MASK) | 0x66000000u, 12.f, 0, 1.4f);

        // Title
        dl->AddText({ p.x + pad,        p.y + 8.f }, accentL, "KEYBINDS");
        dl->AddText({ p.x + pad + 82.f, p.y + 9.f },
            IM_COL32(150, 130, 190, 200),
            "  Ctrl+O to toggle");

        // Underline
        dl->AddLine({ p.x + pad, p.y + titleH - 5.f },
                    { q.x - pad, p.y + titleH - 5.f },
                    (accentL & ~IM_COL32_A_MASK) | 0x33000000u, 1.f);

        float y = p.y + titleH + 2.f;

        if (n == 0) {
            dl->AddText({ p.x + pad, y + 4.f },
                IM_COL32(160, 150, 190, 200),
                "(bind keys in the menu)");
            return;
        }

        for (int i = 0; i < n; ++i) {
            int   id = rows[i];
            bool* b  = Bindings::featureBool(id);
            bool  on = b && *b;
            int   vk = *Bindings::keySlot(id);

            // State dot: green on, dim off.
            ImU32 dot = on ? IM_COL32(80, 230, 140, 255) : IM_COL32(120, 120, 140, 180);
            dl->AddCircleFilled({ p.x + pad + 3.f, y + rowH * 0.5f + 0.5f }, 4.f, dot, 14);
            if (on) dl->AddCircleFilled({ p.x + pad + 3.f, y + rowH * 0.5f + 0.5f }, 6.5f,
                (dot & ~IM_COL32_A_MASK) | 0x40000000u, 14);

            // Feature name
            ImU32 txt = on ? IM_COL32(240, 235, 250, 255) : IM_COL32(175, 165, 195, 220);
            dl->AddText({ p.x + pad + 16.f, y + 4.f }, txt, Bindings::featureName(id));

            // Key chip on the right — small dark pill with accent border.
            const char* kb = Input::keyName(vk, "-");
            ImVec2 ts = ImGui::CalcTextSize(kb);
            float chipW = ts.x + 14.f;
            ImVec2 ca = { q.x - pad - chipW, y + 2.f };
            ImVec2 cb = { q.x - pad,          y + rowH - 2.f };
            dl->AddRectFilled(ca, cb, IM_COL32(24, 18, 44, 220), 4.f);
            dl->AddRect(ca, cb, (accentL & ~IM_COL32_A_MASK) | 0x55000000u, 4.f, 0, 1.f);
            dl->AddText({ ca.x + 7.f, ca.y + (rowH - 4.f - ts.y) * 0.5f }, accentL, kb);

            // Small mode letter to the left of the chip — H (Hold) in amber
            // or T (Toggle) in accent. Makes the interaction model obvious.
            int mode = *Bindings::modeSlot(id);
            const char* mLetter = (mode == 0) ? "H" : "T";
            ImU32 mCol = (mode == 0) ? IM_COL32(255, 180, 100, 220) : (accentL & ~IM_COL32_A_MASK) | 0xC0000000u;
            ImVec2 mts = ImGui::CalcTextSize(mLetter);
            dl->AddText({ ca.x - mts.x - 6.f, ca.y + (rowH - 4.f - mts.y) * 0.5f }, mCol, mLetter);

            y += rowH;
        }
    }
}
