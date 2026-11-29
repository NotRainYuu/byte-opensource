#pragma once
#include "../vendor/imgui/imgui.h"

namespace ByteTheme {
    // Colors matching the screenshot's dark blue aesthetic
    namespace Colors {
        inline ImVec4 Background() { return ImVec4(0.047f, 0.055f, 0.075f, 1.0f); }      // RGB(12, 14, 19)
        inline ImVec4 TopBar() { return ImVec4(0.071f, 0.078f, 0.106f, 1.0f); }          // RGB(18, 20, 27)
        inline ImVec4 Sidebar() { return ImVec4(0.063f, 0.071f, 0.094f, 1.0f); }         // RGB(16, 18, 24)
        inline ImVec4 TextPrimary() { return ImVec4(0.949f, 0.949f, 0.961f, 1.0f); }     // RGB(242, 242, 245)
        inline ImVec4 TextSecondary() { return ImVec4(0.486f, 0.486f, 0.525f, 1.0f); }   // RGB(124, 124, 134)
        inline ImVec4 TextDisabled() { return ImVec4(0.345f, 0.345f, 0.373f, 1.0f); }    // RGB(88, 88, 95)
        inline ImVec4 Accent() { return ImVec4(0.549f, 0.361f, 1.0f, 1.0f); }          // RGB(135, 155, 245)
        inline ImVec4 AccentHover() { return ImVec4(0.667f, 0.518f, 1.0f, 1.0f); }       // RGB(155, 173, 255)
        inline ImVec4 Toggle() { return ImVec4(1.0f, 1.0f, 1.0f, 0.05f); }              // Semi-transparent white
        inline ImVec4 ToggleActive() { return ImVec4(0.757f, 0.776f, 0.812f, 1.0f); }   // RGB(193, 198, 207)
        inline ImVec4 Border() { return ImVec4(1.0f, 1.0f, 1.0f, 0.055f); }             // Semi-transparent border
        inline ImVec4 Divider() { return ImVec4(1.0f, 1.0f, 1.0f, 0.055f); }            // Same as border
        inline ImVec4 CardSurface() { return ImVec4(1.0f, 1.0f, 1.0f, 0.038f); }        // Subtle card background
        inline ImVec4 SidebarActive() { return ImVec4(1.0f, 1.0f, 1.0f, 0.085f); }      // Active sidebar item
    }

    namespace Metrics {
        constexpr float MenuWidth = 940.0f;
        constexpr float MenuHeight = 620.0f;
        constexpr float TopBarHeight = 58.0f;
        constexpr float SidebarWidth = 58.0f;
        constexpr float PanelGap = 14.0f;
        constexpr float PanelRadius = 20.0f;
        constexpr float OuterMargin = 24.0f;
        constexpr float InnerPadding = 20.0f;
        constexpr float ToggleWidth = 38.0f;
        constexpr float ToggleHeight = 22.0f;
        constexpr float SliderHeight = 26.0f;
    }

    inline void Apply() {
        ImGuiStyle& style = ImGui::GetStyle();
        
        // Window
        style.WindowPadding = ImVec2(0, 0);
        style.WindowRounding = Metrics::PanelRadius;
        style.WindowBorderSize = 0.0f;
        style.ChildRounding = Metrics::PanelRadius;
        style.ChildBorderSize = 0.0f;
        
        // Frame
        style.FramePadding = ImVec2(13, 9);
        style.FrameRounding = 9.0f;
        style.FrameBorderSize = 0.0f;
        
        // Item
        style.ItemSpacing = ImVec2(8, 8);
        style.ItemInnerSpacing = ImVec2(6, 6);
        style.IndentSpacing = 20.0f;
        
        // Scrollbar
        style.ScrollbarSize = 10.0f;
        style.ScrollbarRounding = 9.0f;
        style.GrabMinSize = 8.0f;
        style.GrabRounding = 9.0f;
        
        // Tab
        style.TabRounding = 9.0f;
        
        // Colors
        ImVec4* colors = style.Colors;
        colors[ImGuiCol_WindowBg] = Colors::Background();
        colors[ImGuiCol_ChildBg] = Colors::Background();
        colors[ImGuiCol_Border] = Colors::Border();
        colors[ImGuiCol_FrameBg] = Colors::Toggle();
        colors[ImGuiCol_FrameBgHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.07f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(1.0f, 1.0f, 1.0f, 0.09f);
        colors[ImGuiCol_Button] = Colors::CardSurface();
        colors[ImGuiCol_ButtonHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
        colors[ImGuiCol_ButtonActive] = Colors::SidebarActive();
        colors[ImGuiCol_Header] = ImVec4(1.0f, 1.0f, 1.0f, 0.04f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
        colors[ImGuiCol_HeaderActive] = Colors::SidebarActive();
        colors[ImGuiCol_Separator] = Colors::Divider();
        colors[ImGuiCol_SliderGrab] = Colors::ToggleActive();
        colors[ImGuiCol_SliderGrabActive] = ImVec4(0.906f, 0.914f, 0.937f, 1.0f);
        colors[ImGuiCol_CheckMark] = Colors::ToggleActive();
        colors[ImGuiCol_Text] = Colors::TextPrimary();
        colors[ImGuiCol_TextDisabled] = Colors::TextDisabled();
        colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        colors[ImGuiCol_ScrollbarGrab] = ImVec4(1.0f, 1.0f, 1.0f, 0.15f);
        colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.25f);
        colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(1.0f, 1.0f, 1.0f, 0.35f);
    }
}
