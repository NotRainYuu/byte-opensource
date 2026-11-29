#pragma once
#define IMGUI_DEFINE_MATH_OPERATORS
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace ByteWidgets {
    // Custom toggle switch matching the screenshot aesthetic
    inline bool Toggle(const char* label, bool* v, float width = 0.0f) {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        const ImGuiStyle& style = g.Style;
        const ImGuiID id = window->GetID(label);
        const ImVec2 label_size = ImGui::CalcTextSize(label, NULL, true);

        const float toggle_width = 38.0f;
        const float toggle_height = 22.0f;
        
        float avail = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
        float label_width = label_size.x > 0.0f ? label_size.x + style.ItemInnerSpacing.x : 0.0f;
        
        ImVec2 pos = window->DC.CursorPos;
        ImVec2 size(avail, toggle_height);
        
        const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
        ImGui::ItemSize(size, style.FramePadding.y);
        if (!ImGui::ItemAdd(bb, id))
            return false;

        bool hovered, held;
        bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
        if (pressed) {
            *v = !(*v);
            ImGui::MarkItemEdited(id);
        }

        // Draw label
        if (label_size.x > 0.0f) {
            ImGui::RenderText(ImVec2(pos.x, pos.y + (size.y - label_size.y) * 0.5f), label);
        }

        // Draw toggle on the right
        ImVec2 toggle_pos(pos.x + avail - toggle_width, pos.y);
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        
        // Animate toggle state
        float t = *v ? 1.0f : 0.0f;
        float animation_speed = 6.0f;
        t = ImSaturate(t);
        
        // Background track
        ImU32 track_color;
        if (*v) {
            int intensity = 42 + (int)(166.0f * t) + (hovered ? 7 : 0);
            track_color = IM_COL32(intensity, intensity + 2, intensity + 7, 255);
        } else {
            int intensity = 42 + (hovered ? 7 : 0);
            track_color = IM_COL32(intensity, intensity + 2, intensity + 7, 255);
        }
        
        draw_list->AddRectFilled(
            toggle_pos,
            ImVec2(toggle_pos.x + toggle_width, toggle_pos.y + toggle_height),
            track_color,
            toggle_height * 0.5f
        );
        
        // Knob
        float knob_radius = 7.0f;
        float knob_x = toggle_pos.x + 11.0f + t * (toggle_width - 22.0f);
        float knob_y = toggle_pos.y + toggle_height * 0.5f;
        ImU32 knob_color = *v ? IM_COL32(19, 21, 27, 255) : IM_COL32(151, 154, 164, 255);
        draw_list->AddCircleFilled(ImVec2(knob_x, knob_y), knob_radius, knob_color, 18);

        return pressed;
    }

    // Custom slider matching screenshot
    inline bool Slider(const char* label, float* v, float v_min, float v_max, const char* format = "%.0f", float width = 0.0f) {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (window->SkipItems)
            return false;

        ImGuiContext& g = *GImGui;
        const ImGuiStyle& style = g.Style;
        const ImGuiID id = window->GetID(label);
        const ImVec2 label_size = ImGui::CalcTextSize(label, NULL, true);

        float avail = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
        float label_width = label_size.x > 0.0f ? label_size.x + style.ItemInnerSpacing.x : 0.0f;
        
        const float slider_height = 26.0f;
        ImVec2 pos = window->DC.CursorPos;
        ImVec2 size(avail, slider_height);
        
        const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
        ImGui::ItemSize(size, style.FramePadding.y);
        if (!ImGui::ItemAdd(bb, id))
            return false;

        bool hovered, held;
        bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, ImGuiButtonFlags_PressedOnClick);
        
        // Handle drag
        bool value_changed = false;
        if (held) {
            float slider_width = avail - 14.0f;
            float grab_t = ImClamp((g.IO.MousePos.x - pos.x - 7.0f) / slider_width, 0.0f, 1.0f);
            float new_value = ImLerp(v_min, v_max, grab_t);
            if (*v != new_value) {
                *v = new_value;
                value_changed = true;
            }
        }

        // Draw label
        if (label_size.x > 0.0f) {
            ImGui::RenderText(ImVec2(pos.x, pos.y + (slider_height - label_size.y) * 0.5f), label);
        }

        // Draw value
        char value_buf[64];
        ImFormatString(value_buf, IM_ARRAYSIZE(value_buf), format, *v);
        ImVec2 value_size = ImGui::CalcTextSize(value_buf);
        ImGui::RenderText(ImVec2(pos.x + avail - value_size.x, pos.y + (slider_height - value_size.y) * 0.5f), value_buf);

        // Draw slider below
        float slider_y = pos.y + slider_height + 4.0f;
        float slider_width = avail - 14.0f;
        float grab_t = ImClamp((*v - v_min) / (v_max - v_min), 0.0f, 1.0f);
        
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        float center_y = slider_y + 2.0f;
        
        // Track
        draw_list->AddRectFilled(
            ImVec2(pos.x + 7.0f, center_y - 2.0f),
            ImVec2(pos.x + 7.0f + slider_width, center_y + 2.0f),
            IM_COL32(42, 45, 54, 255),
            2.0f
        );
        
        // Filled portion
        draw_list->AddRectFilled(
            ImVec2(pos.x + 7.0f, center_y - 2.0f),
            ImVec2(pos.x + 7.0f + slider_width * grab_t, center_y + 2.0f),
            IM_COL32(193, 197, 207, 255),
            2.0f
        );
        
        // Grab
        float knob_radius = held ? 7.0f : (hovered ? 6.5f : 6.0f);
        draw_list->AddCircleFilled(
            ImVec2(pos.x + 7.0f + slider_width * grab_t, center_y),
            knob_radius,
            IM_COL32(231, 233, 239, 255),
            20
        );

        // Add extra height for the slider
        ImGui::ItemSize(ImVec2(0, 6.0f));

        return value_changed;
    }

    // Section divider
    inline void SectionDivider() {
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float width = ImGui::GetContentRegionAvail().x;
        draw_list->AddLine(
            pos,
            ImVec2(pos.x + width, pos.y),
            IM_COL32(255, 255, 255, 14), // ~0.055 alpha
            1.0f
        );
        ImGui::Dummy(ImVec2(0, 1.0f));
    }

    // Section card/panel
    inline void BeginSectionCard(const char* title) {
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 10)); // 0.038 alpha
        ImGui::BeginChild(title, ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar);
        
        if (title && title[0]) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 12.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(242, 242, 245, 255));
            ImGui::Text("%s", title);
            ImGui::PopStyleColor();
            ImGui::Spacing();
            SectionDivider();
            ImGui::Spacing();
        }
    }

    inline void EndSectionCard() {
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    // Dropdown/Combo
    inline bool Dropdown(const char* label, int* current_item, const char* const items[], int items_count, float width = 0.0f) {
        float avail = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
        
        ImGui::PushItemWidth(avail - ImGui::CalcTextSize(label).x - ImGui::GetStyle().ItemInnerSpacing.x);
        bool changed = ImGui::Combo(label, current_item, items, items_count);
        ImGui::PopItemWidth();
        
        return changed;
    }

    // Status indicator (for the System status panel)
    inline void StatusIndicator(const char* label, const char* value, bool active) {
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        
        // Draw label
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(124, 124, 134, 255)); // Secondary text
        ImGui::Text("%s", label);
        ImGui::PopStyleColor();
        
        ImGui::SameLine(avail - ImGui::CalcTextSize(value).x - 8.0f);
        
        // Draw colored indicator dot
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        ImVec2 dot_pos = ImGui::GetCursorScreenPos();
        ImU32 dot_color = active ? IM_COL32(90, 220, 110, 255) : IM_COL32(235, 190, 60, 255);
        draw_list->AddCircleFilled(ImVec2(dot_pos.x - 12.0f, dot_pos.y + 8.0f), 4.0f, dot_color, 12);
        
        // Draw value
        ImGui::Text("%s", value);
    }
}
