#pragma once
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/backends/imgui_impl_win32.h"
#include "../vendor/imgui/backends/imgui_impl_dx11.h"
#include "imgui_widgets.hpp"
#include "../core/config.hpp"
#include "../src/Renderer/Texture.h"
#include "../src/Utilities/EmbeddedAssets.h"
#include "../src/Utilities/ImageDecoder.h"
#include "../src/Resources.h"
#include <d3d11.h>
#include <string>
#include <cmath>
#include <cstring>

// ── Color palette (Byte violet theme) ─────────────
namespace MC {
    // Backgrounds
    static constexpr ImU32 BG          = IM_COL32(11,   8,  20,  255); // main window bg
    static constexpr ImU32 TOPBAR      = IM_COL32(22,  14,  39,  255);
    static constexpr ImU32 SIDEBAR     = IM_COL32(15,  11,  27,  255);
    static constexpr ImU32 CARD        = IM_COL32(24,  17,  40,  255); // section card bg
    static constexpr ImU32 CARD_BRD    = IM_COL32(181,145,255, 24);    // card border (subtle)
    static constexpr ImU32 SIDEBAR_ACT = IM_COL32(118, 68,255, 54);    // active sidebar item

    // Text
    static constexpr ImU32 TEXT        = IM_COL32(232,234,240,255);
    static constexpr ImU32 TEXT_DIM    = IM_COL32(163,150,190,255);
    static constexpr ImU32 TEXT_HINT   = IM_COL32(111, 97, 139, 255);

    // Accent
    static constexpr ImU32 ACCENT      = IM_COL32(124, 72,255,255);   // primary purple highlight
    static constexpr ImU32 ACCENT_TAB  = IM_COL32(124, 72,255, 58);   // active tab fill

    // Toggle
    static constexpr ImU32 TOG_OFF     = IM_COL32(48, 35,  72,255);
    static constexpr ImU32 TOG_ON      = IM_COL32(124, 72,255,255);
    static constexpr ImU32 TOG_KNOB    = IM_COL32(240,241,245,255);

    // Slider
    static constexpr ImU32 SLD_TRACK   = IM_COL32(43, 31,  65,255);
    static constexpr ImU32 SLD_FILL    = IM_COL32(124, 72,255,255);
    static constexpr ImU32 SLD_KNOB    = IM_COL32(225,228,238,255);

    // Status dots
    static constexpr ImU32 DOT_GREEN   = IM_COL32(82, 196,122,255);
    static constexpr ImU32 DOT_YELLOW  = IM_COL32(225,185, 55,255);
    static constexpr ImU32 DOT_RED     = IM_COL32(225, 75, 75,255);

    // Divider
    static constexpr ImU32 DIVIDER     = IM_COL32(255,255,255, 16);
}

// ── Layout constants ──────────────────────────────────────────────────────────
namespace ML {
    constexpr float WIN_W   = 950.f;
    constexpr float WIN_H   = 600.f;
    constexpr float TOPBAR  = 50.f;
    constexpr float SIDEBAR = 56.f;
    constexpr float ROUNDING = 14.f;
    constexpr float CARD_R   = 10.f;
    constexpr float PAD      = 18.f;
    constexpr float COL_GAP  = 12.f;
    constexpr float ROW_H    = 36.f;    // height per toggle/slider row
    constexpr float TOG_W    = 36.f;
    constexpr float TOG_H    = 20.f;
    constexpr float SLD_H    = 4.f;     // slider track height
}

enum class Tab { Aimbot, Visuals, Misc, Settings };

// ─────────────────────────────────────────────────────────────────────────────
//  Primitive draw helpers — all operate on the CURRENT window's draw list
// ─────────────────────────────────────────────────────────────────────────────
static void DrawToggle(ImDrawList* dl, ImVec2 pos, float w, float h, bool on, bool hov) {
    // Track
    ImU32 trkCol = on ? (hov ? IM_COL32(110,148,245,255) : MC::TOG_ON)
                      : (hov ? IM_COL32(62, 66, 80,255)  : MC::TOG_OFF);
    dl->AddRectFilled(pos, ImVec2(pos.x+w, pos.y+h), trkCol, h*0.5f);

    // Knob
    float t     = on ? 1.f : 0.f;
    float margin= h * 0.15f;
    float r     = h*0.5f - margin;
    float kx    = pos.x + margin + r + t*(w - 2.f*(margin+r));
    float ky    = pos.y + h*0.5f;
    dl->AddCircleFilled(ImVec2(kx,ky), r, MC::TOG_KNOB, 24);
}

// Returns true if the toggle was clicked
static bool ToggleRow(const char* label, bool* val,
                      const char* hint = nullptr, float rowW = 0.f) {
    ImDrawList* dl  = ImGui::GetWindowDrawList();
    ImVec2 pos      = ImGui::GetCursorScreenPos();
    float avail     = rowW > 0.f ? rowW : ImGui::GetContentRegionAvail().x;
    float rowH      = ML::ROW_H + (hint ? 16.f : 0.f);

    // Invisible button for interaction
    ImGui::PushID(label);
    ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
    bool hov = ImGui::IsItemHovered();
    bool clicked = ImGui::IsItemClicked();
    if (clicked) *val = !*val;

    // Label
    ImVec2 lpos = ImVec2(pos.x, pos.y + (ML::ROW_H - ImGui::GetTextLineHeight())*0.5f);
    dl->AddText(lpos, MC::TEXT, label);

    // Hint below label
    if (hint) {
        ImVec2 hpos = ImVec2(pos.x, pos.y + ML::ROW_H);
        dl->AddText(hpos, MC::TEXT_HINT, hint);
    }

    // Toggle pill on the right
    float tx = pos.x + avail - ML::TOG_W;
    float ty = pos.y + (ML::ROW_H - ML::TOG_H)*0.5f;
    DrawToggle(dl, ImVec2(tx,ty), ML::TOG_W, ML::TOG_H, *val, hov);
    ImGui::PopID();
    return clicked;
}

// Slider row — label left, value text right, track below
static bool SliderRow(const char* label, float* val, float vMin, float vMax,
                      const char* fmt = "%.0f", const char* suffix = "",
                      float rowW = 0.f) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos     = ImGui::GetCursorScreenPos();
    float avail    = rowW > 0.f ? rowW : ImGui::GetContentRegionAvail().x;
    float fullH    = ML::ROW_H + 14.f;  // label row + track row

    ImGui::PushID(label);
    ImGui::InvisibleButton("##sldr", ImVec2(avail, fullH));
    bool hov  = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();

    // Clamp value
    *val = *val < vMin ? vMin : (*val > vMax ? vMax : *val);

    // Drag
    bool changed = false;
    if (held) {
        float t = (ImGui::GetIO().MousePos.x - pos.x) / avail;
        t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
        float newVal = vMin + t*(vMax - vMin);
        if (newVal != *val) { *val = newVal; changed = true; }
    }

    // Label
    float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(pos.x, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT, label);

    // Value text (right-aligned)
    char valBuf[64];
    ImFormatString(valBuf, sizeof(valBuf), fmt, *val);
    if (suffix[0]) { strncat(valBuf, " ", sizeof(valBuf)-strlen(valBuf)-1); strncat(valBuf, suffix, sizeof(valBuf)-strlen(valBuf)-1); }
    ImVec2 vs = ImGui::CalcTextSize(valBuf);
    dl->AddText(ImVec2(pos.x + avail - vs.x, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT_DIM, valBuf);

    // Track
    float ty    = pos.y + ML::ROW_H + 5.f;
    float tx0   = pos.x, tx1 = pos.x + avail;
    float grab  = ((*val) - vMin) / (vMax - vMin);
    float fillX = tx0 + grab*(tx1 - tx0);
    float trackR= ML::SLD_H*0.5f;

    dl->AddRectFilled(ImVec2(tx0, ty - trackR), ImVec2(tx1, ty + trackR), MC::SLD_TRACK, trackR);
    if (fillX > tx0)
        dl->AddRectFilled(ImVec2(tx0, ty - trackR), ImVec2(fillX, ty + trackR), MC::SLD_FILL, trackR);
    // Grab knob
    float kr = held ? 7.f : (hov ? 6.5f : 5.5f);
    dl->AddCircleFilled(ImVec2(fillX, ty), kr, MC::SLD_KNOB, 20);

    ImGui::PopID();
    return changed;
}

// Section divider line
static void Divider(float indent = 0.f) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w    = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(pos.x + indent, pos.y), ImVec2(pos.x + w, pos.y), MC::DIVIDER);
    ImGui::Dummy(ImVec2(0, 1.f));
}

// Card begin/end — draws a rounded filled + bordered panel
static void BeginCard(const char* id, float w, float h) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x+w, pos.y+h), MC::CARD, ML::CARD_R);
    dl->AddRect(pos, ImVec2(pos.x+w, pos.y+h), MC::CARD_BRD, ML::CARD_R);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ML::CARD_R);
    ImGui::BeginChild(id, ImVec2(w, h), false, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetCursorPos(ImVec2(ML::PAD, ML::PAD));
}
static void EndCard() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

// Card title inside a card
static void CardTitle(const char* t) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    // Bold-ish via two draws
    dl->AddText(pos, MC::TEXT, t);
    ImGui::Dummy(ImVec2(0, ImGui::GetTextLineHeight() + 6.f));
    Divider();
    ImGui::Dummy(ImVec2(0, 6.f));
}

// Status row (for settings/home tabs)
static void StatusRow(const char* label, const char* value, ImU32 dotColor) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float avail = ImGui::GetContentRegionAvail().x;
    float lh = ImGui::GetTextLineHeight();
    float cy = pos.y + ML::ROW_H*0.5f;

    // Dot
    dl->AddCircleFilled(ImVec2(pos.x + 6.f, cy), 4.5f, dotColor, 14);
    // Label
    dl->AddText(ImVec2(pos.x + 18.f, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT, label);
    // Value (right)
    ImVec2 vs = ImGui::CalcTextSize(value);
    dl->AddText(ImVec2(pos.x + avail - vs.x, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT_DIM, value);

    ImGui::Dummy(ImVec2(avail, ML::ROW_H));
}

// ─────────────────────────────────────────────────────────────────────────────
//  ImGuiMenu class
// ─────────────────────────────────────────────────────────────────────────────
class ImGuiMenu {
public:
    void Initialize(ID3D11Device* device, ID3D11DeviceContext*) {
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.IniFilename = nullptr;
        ApplyStyle();

        const Utilities::EmbeddedAsset asset = Utilities::LoadEmbeddedAsset(IDR_IMAGE_BYTE_MARK);
        Utilities::DecodedImage image = Utilities::DecodeImage(asset.Data, asset.Size);
        if (image.IsValid()) {
            Utilities::ResampleImage(image, 30, 33);
            m_logo.Create(device, image.Frames.front().Pixels.data(), image.Width, image.Height);
        }
    }
    void Shutdown() { m_logo.Release(); }
    void SetVisible(bool visible) { m_visible = visible; }
    void Render() {
        if (!m_visible) return;
        ImGui::SetNextWindowSize(ImVec2(ML::WIN_W, ML::WIN_H), ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(80, 60), ImGuiCond_FirstUseEver);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ML::ROUNDING);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(MC::BG));
        ImGui::Begin("##menu_wnd", nullptr,
            ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|
            ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoCollapse|
            ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();

        DrawTopBar();
        DrawSidebar();
        DrawContent();

        ImGui::End();
    }

    void Toggle()         { m_visible = !m_visible; }
    bool IsVisible() const{ return m_visible; }

private:
    bool m_visible   = true;
    Tab  m_tab       = Tab::Aimbot;
    bool m_dirty     = false;
    Renderer::Texture m_logo;

    // ── Style ─────────────────────────────────────────────────────────────────
    void ApplyStyle() {
        ImGuiStyle& s = ImGui::GetStyle();
        s.WindowPadding     = ImVec2(0,0);
        s.FramePadding      = ImVec2(10,6);
        s.ItemSpacing       = ImVec2(8,6);
        s.ScrollbarSize     = 8.f;
        s.ScrollbarRounding = 4.f;
        s.GrabRounding      = 4.f;
        s.FrameRounding     = 6.f;
        s.WindowBorderSize  = 0.f;
        s.ChildBorderSize   = 0.f;

        ImVec4* c = s.Colors;
        auto u2f = [](ImU32 u){ return ImGui::ColorConvertU32ToFloat4(u); };
        c[ImGuiCol_WindowBg]        = u2f(MC::BG);
        c[ImGuiCol_ChildBg]         = u2f(MC::BG);
        c[ImGuiCol_Text]            = u2f(MC::TEXT);
        c[ImGuiCol_TextDisabled]    = u2f(MC::TEXT_HINT);
        c[ImGuiCol_Border]          = u2f(MC::CARD_BRD);
        c[ImGuiCol_FrameBg]         = u2f(MC::TOG_OFF);
        c[ImGuiCol_Button]          = ImVec4(1,1,1,0.05f);
        c[ImGuiCol_ButtonHovered]   = ImVec4(1,1,1,0.09f);
        c[ImGuiCol_ButtonActive]    = ImVec4(1,1,1,0.14f);
        c[ImGuiCol_Header]          = ImVec4(1,1,1,0.05f);
        c[ImGuiCol_HeaderHovered]   = ImVec4(1,1,1,0.09f);
        c[ImGuiCol_ScrollbarBg]     = ImVec4(0,0,0,0);
        c[ImGuiCol_ScrollbarGrab]   = ImVec4(1,1,1,0.15f);
        c[ImGuiCol_Separator]       = u2f(MC::DIVIDER);
    }

    // ── Top bar ───────────────────────────────────────────────────────────────
    // Matches screenshot: dark bar across the top, "Byte" title on the
    // left, tab buttons in the center, × close on the right.
    void DrawTopBar() {
        ImDrawList* dl  = ImGui::GetWindowDrawList();
        ImVec2 wp       = ImGui::GetWindowPos();

        // Background
        dl->AddRectFilled(wp, ImVec2(wp.x+ML::WIN_W, wp.y+ML::TOPBAR), MC::TOPBAR, ML::ROUNDING, ImDrawFlags_RoundCornersTop);
        // Bottom border line
        dl->AddLine(ImVec2(wp.x, wp.y+ML::TOPBAR), ImVec2(wp.x+ML::WIN_W, wp.y+ML::TOPBAR), MC::DIVIDER);

        // Title "Byte"
        if (m_logo.IsValid())
            dl->AddImage(reinterpret_cast<ImTextureID>(m_logo.View()), ImVec2(wp.x + 16.f, wp.y + 10.f),
                ImVec2(wp.x + 46.f, wp.y + 43.f));
        float lh = ImGui::GetTextLineHeight();
        dl->AddText(ImVec2(wp.x + 54.f, wp.y + (ML::TOPBAR - lh)*0.5f), MC::TEXT, "Byte");

        // Tab buttons — drawn after the title width + gap
        // Layout: icon tabs starting after sidebar
        struct TabDef { const char* icon; const char* label; Tab tab; };
        static TabDef tabs[] = {
            { "\xef\x81\xbd", "Aimbot",   Tab::Aimbot   },
            { "\xef\x81\xae", "Visuals",  Tab::Visuals  },
            { "\xef\x80\xad", "Misc",     Tab::Misc     },
            { "\xef\x80\x93", "Settings", Tab::Settings },
        };

        // Start drawing tabs after a fixed offset
        float tx = wp.x + ML::SIDEBAR + 62.f;
        float ty = wp.y;
        float btnH = ML::TOPBAR;
        ImGui::SetCursorScreenPos(ImVec2(tx, ty));

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,  ImVec2(4.f,  0.f));

        for (auto& td : tabs) {
            bool active = m_tab == td.tab;
            ImVec2 cur  = ImGui::GetCursorScreenPos();

            // Active tab gets a light rounded fill
            if (active) {
                float bx0 = cur.x - 2.f, bx1 = cur.x + ImGui::CalcTextSize(td.label).x + 30.f;
                dl->AddRectFilled(ImVec2(bx0, cur.y + 6.f), ImVec2(bx1, cur.y + btnH - 6.f),
                    MC::ACCENT_TAB, 8.f);
            }

            // Text button
            ImGui::PushStyleColor(ImGuiCol_Text, active ? MC::TEXT : MC::TEXT_DIM);
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1,1,1,0.06f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(1,1,1,0.10f));

            char btnId[64]; snprintf(btnId, sizeof(btnId), "%s##tab", td.label);
            if (ImGui::Button(btnId, ImVec2(0, btnH))) m_tab = td.tab;

            ImGui::PopStyleColor(4);
            ImGui::SameLine();
        }
        ImGui::PopStyleVar(2);

        // × close button (top-right)
        float cx = wp.x + ML::WIN_W - 36.f;
        float cy = wp.y + (ML::TOPBAR - 22.f)*0.5f;
        ImGui::SetCursorScreenPos(ImVec2(cx, cy));
        ImGui::PushStyleColor(ImGuiCol_Text,          MC::TEXT_DIM);
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(200,60,60,60));
        if (ImGui::Button("\xc3\x97##close", ImVec2(26.f, 22.f))) m_visible = false;
        ImGui::PopStyleColor(3);
    }

    // ── Sidebar ───────────────────────────────────────────────────────────────
    // Thin dark column on the left with icon buttons for each tab.
    void DrawSidebar() {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp      = ImGui::GetWindowPos();
        float y0       = wp.y + ML::TOPBAR;
        float y1       = wp.y + ML::WIN_H;
        dl->AddRectFilled(ImVec2(wp.x, y0), ImVec2(wp.x+ML::SIDEBAR, y1),
            MC::SIDEBAR, ML::ROUNDING, ImDrawFlags_RoundCornersBottomLeft);
        dl->AddLine(ImVec2(wp.x+ML::SIDEBAR, y0), ImVec2(wp.x+ML::SIDEBAR, y1), MC::DIVIDER);

        // Icons — using simple Unicode symbols as proxies
        // Each maps to a tab
        struct SIcon { const char* sym; Tab tab; };
        static SIcon icons[] = {
            { "\xef\x81\xbd", Tab::Aimbot   },  // crosshair/aim icon
            { "i",            Tab::Visuals  },  // eye/visuals
            { "\xef\x80\xad", Tab::Misc     },  // globe/misc
            { "\xe2\x9a\xa1", Tab::Settings },  // settings-ish (layers)
        };

        float iconSz = 32.f;
        float ix     = wp.x + (ML::SIDEBAR - iconSz)*0.5f;
        float iy     = y0 + 14.f;

        ImGui::SetCursorScreenPos(ImVec2(ix, iy));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f);

        for (auto& ic : icons) {
            bool active = m_tab == ic.tab;
            if (active)
                dl->AddRectFilled(ImVec2(ix-2.f, iy-2.f), ImVec2(ix+iconSz+2.f, iy+iconSz+2.f), MC::SIDEBAR_ACT, 8.f);

            ImGui::SetCursorScreenPos(ImVec2(ix, iy));
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1,1,1,0.07f));
            ImGui::PushStyleColor(ImGuiCol_Text, active ? MC::TEXT : MC::TEXT_DIM);

            char id[32]; snprintf(id, sizeof(id), "%s##sb", ic.sym);
            if (ImGui::Button(id, ImVec2(iconSz, iconSz))) m_tab = ic.tab;

            ImGui::PopStyleColor(3);
            iy += iconSz + 8.f;
        }
        ImGui::PopStyleVar();
    }

    // ── Content area ─────────────────────────────────────────────────────────
    void DrawContent() {
        float cx = ML::SIDEBAR + 1.f;
        float cy = ML::TOPBAR  + 1.f;
        float cw = ML::WIN_W - cx - 1.f;
        float ch = ML::WIN_H - cy - 1.f;

        ImGui::SetCursorPos(ImVec2(cx, cy));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(MC::BG));
        ImGui::BeginChild("##content", ImVec2(cw, ch), false);

        switch (m_tab) {
            case Tab::Aimbot:   RenderAimbot();   break;
            case Tab::Visuals:  RenderVisuals();  break;
            case Tab::Misc:     RenderMisc();     break;
            case Tab::Settings: RenderSettings(); break;
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // ── Helpers to lay out two-column tab pages ───────────────────────────────
    // Returns content width for each column
    void TwoCols(float& colW, float& colX2) {
        float avail = ImGui::GetContentRegionAvail().x;
        colW  = (avail - ML::COL_GAP) * 0.5f;
        colX2 = colW + ML::COL_GAP;
    }

    // ── Aimbot tab ────────────────────────────────────────────────────────────
    void RenderAimbot() {
        float pad = ML::PAD;
        float avail = ImGui::GetContentRegionAvail().x;
        float colW, colX2; TwoCols(colW, colX2);
        float cardH = 260.f;

        ImGui::SetCursorPos(ImVec2(pad, pad));

        // ── Left: Aimbot card ────────────────────────────────────────────────
        BeginCard("##ab_left", colW, cardH);
        {
            CardTitle("Aimbot");
            ToggleRow("Enable Aimbot", &cfg.aimbot.enabled);
            ImGui::Dummy(ImVec2(0, 4.f));
            Divider();
            ImGui::Dummy(ImVec2(0, 4.f));
            ToggleRow("Draw FOV Circle",     &cfg.aimbot.fovCircle);
            ToggleRow("Visibility Check",    &cfg.aimbot.wallCheck);
            ToggleRow("Bone Randomization",  &cfg.aimbot.partDistEnabled);
            static bool closestBone = false;
            ToggleRow("Closest Bone Select", &closestBone);
        }
        EndCard();

        // ── Left: Per Weapon card ────────────────────────────────────────────
        ImGui::SetCursorPos(ImVec2(pad, pad + cardH + ML::COL_GAP));
        float pwH = 90.f;
        BeginCard("##ab_pw", colW, pwH);
        {
            CardTitle("Per Weapon");
            ToggleRow("Enable Per Weapon", &cfg.aimbot.partDistEnabled);
        }
        EndCard();

        // ── Right: Tuning card ───────────────────────────────────────────────
        ImGui::SetCursorPos(ImVec2(pad + colX2, pad));
        float tuneH = cardH;
        BeginCard("##ab_tune", colW, tuneH);
        {
            CardTitle("Tuning");
            SliderRow("Field of View", &cfg.aimbot.fov, 0.f, 180.f, "%.0f", "deg");
            ImGui::Dummy(ImVec2(0,6.f));
            SliderRow("Smoothness", &cfg.aimbot.smoothing, 0.f, 100.f, "%.0f", "%");
            ImGui::Dummy(ImVec2(0,6.f));
            static float maxDist = 150.f;
            SliderRow("Max Distance", &maxDist, 10.f, 500.f, "%.0f", "m");
        }
        EndCard();

        // ── Right: Customization card ────────────────────────────────────────
        ImGui::SetCursorPos(ImVec2(pad + colX2, pad + tuneH + ML::COL_GAP));
        float custH = 130.f;
        BeginCard("##ab_cust", colW, custH);
        {
            CardTitle("Customization");
            static bool disableAim = false;
            ToggleRow("Disable",          &disableAim);
            ToggleRow("Optimize Aimbot",  &cfg.aimbot.wallbang);
            static bool drawPred = false;
            ToggleRow("Draw Prediction Lead", &drawPred);
        }
        EndCard();
    }

    // ── Visuals tab ───────────────────────────────────────────────────────────
    void RenderVisuals() {
        float pad = ML::PAD;
        float colW, colX2; TwoCols(colW, colX2);

        ImGui::SetCursorPos(ImVec2(pad, pad));

        // Left: Body ESP
        float espH = 210.f;
        BeginCard("##vis_esp", colW, espH);
        {
            CardTitle("Body ESP");
            ToggleRow("Enable Boxes",    &cfg.esp.box);
            ToggleRow("Draw Skeleton",   &cfg.esp.skeleton);
            ToggleRow("Draw Head Circle",&cfg.esp.health);
            static bool reloadBar = false;
            ToggleRow("Draw Reload Bar", &reloadBar);
        }
        EndCard();

        // Right: Filtering
        ImGui::SetCursorPos(ImVec2(pad + colX2, pad));
        float filtH = 210.f;
        BeginCard("##vis_filt", colW, filtH);
        {
            CardTitle("Filtering");
            static bool showBots = false, visOnly = false, lobbyEsp = false;
            ToggleRow("Show Bots",    &showBots);
            ToggleRow("Visible Only", &visOnly);
            ToggleRow("Lobby ESP",    &lobbyEsp);
            ImGui::Dummy(ImVec2(0, 4.f));
            SliderRow("Max ESP Distance", &cfg.esp.maxDistance, 10.f, 500.f, "%.0f", "m");
        }
        EndCard();
    }

    // ── Misc tab ──────────────────────────────────────────────────────────────
    void RenderMisc() {
        float pad = ML::PAD;
        float colW, colX2; TwoCols(colW, colX2);

        ImGui::SetCursorPos(ImVec2(pad, pad));

        // Left: General exploits
        float genH = 280.f;
        BeginCard("##misc_gen", colW, genH);
        {
            CardTitle("General exploits");

            // Each item: bold label + dimmed hint line + toggle right
            auto item = [&](const char* lbl, const char* hint, bool* v) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 pos = ImGui::GetCursorScreenPos();
                float avail = ImGui::GetContentRegionAvail().x;
                float lh = ImGui::GetTextLineHeight();
                float rowH = ML::ROW_H + 14.f;

                ImGui::PushID(lbl);
                ImGui::InvisibleButton("##r", ImVec2(avail, rowH));
                bool hov = ImGui::IsItemHovered();
                if (ImGui::IsItemClicked()) *v = !*v;

                dl->AddText(ImVec2(pos.x, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT, lbl);
                dl->AddText(ImVec2(pos.x, pos.y + ML::ROW_H), MC::TEXT_HINT, hint);
                float tx = pos.x + avail - ML::TOG_W;
                float ty = pos.y + (ML::ROW_H - ML::TOG_H)*0.5f;
                DrawToggle(dl, ImVec2(tx,ty), ML::TOG_W, ML::TOG_H, *v, hov);
                ImGui::PopID();
            };

            item("FOV changer",        "Override the default field of view.", &cfg.misc.fovChanger);
            item("FOV zoom",           "Hold a bound key to zoom.",           &cfg.misc.fovChanger); // placeholder
            static bool forceTpose = false;
            item("Force T-pose",       "Force the local player pose.",        &forceTpose);
            static bool instantInteract = false;
            item("Instant interaction","Remove interaction hold time.",        &instantInteract);
        }
        EndCard();

        // Right: Combat
        ImGui::SetCursorPos(ImVec2(pad + colX2, pad));
        float combH = 280.f;
        BeginCard("##misc_comb", colW, combH);
        {
            CardTitle("Combat");

            auto itemC = [&](const char* lbl, const char* hint, bool* v) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 pos = ImGui::GetCursorScreenPos();
                float avail = ImGui::GetContentRegionAvail().x;
                float lh = ImGui::GetTextLineHeight();
                float rowH = ML::ROW_H + 14.f;

                ImGui::PushID(lbl);
                ImGui::InvisibleButton("##r", ImVec2(avail, rowH));
                bool hov = ImGui::IsItemHovered();
                if (ImGui::IsItemClicked()) *v = !*v;
                dl->AddText(ImVec2(pos.x, pos.y + (ML::ROW_H - lh)*0.5f), MC::TEXT, lbl);
                dl->AddText(ImVec2(pos.x, pos.y + ML::ROW_H), MC::TEXT_HINT, hint);
                float tx = pos.x + avail - ML::TOG_W;
                float ty = pos.y + (ML::ROW_H - ML::TOG_H)*0.5f;
                DrawToggle(dl, ImVec2(tx,ty), ML::TOG_W, ML::TOG_H, *v, hov);
                ImGui::PopID();
            };

            static bool spinbot = false, playerSize = false, tinyPlayer = false;
            itemC("Spinbot",      "Continuously rotate the player.",    &spinbot);
            itemC("Player size",  "Apply a custom player scale.",       &playerSize);
            itemC("Tiny player",  "Use the smallest player preset.",    &tinyPlayer);
        }
        EndCard();
    }

    // ── Settings tab ─────────────────────────────────────────────────────────
    void RenderSettings() {
        float pad = ML::PAD;
        float colW, colX2; TwoCols(colW, colX2);

        ImGui::SetCursorPos(ImVec2(pad, pad));

        // Left: Menu key + toggles
        float leftH = 320.f;
        BeginCard("##set_left", colW, leftH);
        {
            // Menu key row
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 pos = ImGui::GetCursorScreenPos();
            float avail = ImGui::GetContentRegionAvail().x;
            float lh = ImGui::GetTextLineHeight();

            dl->AddText(ImVec2(pos.x, pos.y), MC::TEXT, "Menu key");
            dl->AddText(ImVec2(pos.x, pos.y + lh + 2.f), MC::TEXT_HINT, "Keyboard, mouse, or controller button.");

            // "Insert" button on the right
            ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + avail - 64.f, ImGui::GetCursorPosY() - lh));
            ImGui::PushStyleColor(ImGuiCol_Button,        ImGui::ColorConvertU32ToFloat4(MC::CARD_BRD));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1,1,1,0.10f));
            ImGui::PushStyleColor(ImGuiCol_Text,          ImGui::ColorConvertU32ToFloat4(MC::TEXT));
            ImGui::Button("Insert", ImVec2(64.f, ML::ROW_H));
            ImGui::PopStyleColor(3);

            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10.f);
            Divider();
            ImGui::Dummy(ImVec2(0, 6.f));

            // Toggles with hints
            auto settingItem = [&](const char* lbl, const char* hint, bool* v) {
                ImDrawList* dlc = ImGui::GetWindowDrawList();
                ImVec2 p = ImGui::GetCursorScreenPos();
                float aw = ImGui::GetContentRegionAvail().x;
                float h  = ML::ROW_H + 14.f;
                ImGui::PushID(lbl);
                ImGui::InvisibleButton("##si", ImVec2(aw, h));
                bool hov = ImGui::IsItemHovered();
                if (ImGui::IsItemClicked()) *v = !*v;
                float lhh = ImGui::GetTextLineHeight();
                dlc->AddText(ImVec2(p.x, p.y + (ML::ROW_H - lhh)*0.5f), MC::TEXT, lbl);
                dlc->AddText(ImVec2(p.x, p.y + ML::ROW_H), MC::TEXT_HINT, hint);
                float tx = p.x + aw - ML::TOG_W;
                float ty = p.y + (ML::ROW_H - ML::TOG_H)*0.5f;
                DrawToggle(dlc, ImVec2(tx,ty), ML::TOG_W, ML::TOG_H, *v, hov);
                ImGui::PopID();
            };

            settingItem("Stream-proof mode", "Exclude the interface from supported captures.", &cfg.streamProof);
            settingItem("Show watermark",    "Display a compact session indicator in-game.",   &cfg.snowEffect);
            static bool fpsCap = false;
            settingItem("Enable FPS cap",   "Limit the maximum rendered frame rate.",           &fpsCap);
        }
        EndCard();

        // Right: System status
        ImGui::SetCursorPos(ImVec2(pad + colX2, pad));
        float statusH = 200.f;
        BeginCard("##set_status", colW, statusH);
        {
            CardTitle("System status");

            // Sub-label
            ImVec2 pos = ImGui::GetCursorScreenPos();
            float lh = ImGui::GetTextLineHeight();
            ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x, pos.y - 8.f), MC::TEXT_HINT, "All core services available");
            ImGui::Dummy(ImVec2(0, lh + 4.f));
            Divider();
            ImGui::Dummy(ImVec2(0, 6.f));

            StatusRow("Driver",  "Active",      MC::DOT_GREEN);
            StatusRow("Game",    "Not running",  MC::DOT_YELLOW);
            StatusRow("License", "29d 14h",     MC::DOT_GREEN);
        }
        EndCard();
    }
};

inline ImGuiMenu g_menu;
