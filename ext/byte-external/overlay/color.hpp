#pragma once
#include "imgui/imgui.h"

namespace Color {
    inline int channel(ImU32 c, int shift) { return static_cast<int>((c >> shift) & 0xFF); }

    inline ImU32 alpha(ImU32 c, float a) {
        int al = static_cast<int>(a * 255.f);
        if (al < 0) al = 0;
        if (al > 255) al = 255;
        return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(al) << IM_COL32_A_SHIFT);
    }

    inline ImU32 lerp(ImU32 a, ImU32 b, float t) {
        auto l = [&](int s) { return static_cast<int>(channel(a, s) + (channel(b, s) - channel(a, s)) * t); };
        return IM_COL32(l(IM_COL32_R_SHIFT), l(IM_COL32_G_SHIFT), l(IM_COL32_B_SHIFT), l(IM_COL32_A_SHIFT));
    }

    // scales rgb, keeps alpha
    inline ImU32 scale(ImU32 c, float f) {
        return IM_COL32(static_cast<int>(channel(c, IM_COL32_R_SHIFT) * f),
                        static_cast<int>(channel(c, IM_COL32_G_SHIFT) * f),
                        static_cast<int>(channel(c, IM_COL32_B_SHIFT) * f),
                        channel(c, IM_COL32_A_SHIFT));
    }

    inline ImU32 from(const float* rgba, float alphaMul = 1.f) {
        return ImGui::ColorConvertFloat4ToU32({ rgba[0], rgba[1], rgba[2], rgba[3] * alphaMul });
    }
}
