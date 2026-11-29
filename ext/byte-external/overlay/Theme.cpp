#include "Theme.h"

namespace UI
{
    static ImVec4 RGBA(int r, int g, int b, float a)
    {
        return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
    }

    Theme::Theme()
    {
        m_Colors.Background = RGBA(10, 8, 18, 1.0f);
        m_Colors.InputSurface = RGBA(255, 255, 255, 0.040f);
        m_Colors.InputSurfaceHover = RGBA(255, 255, 255, 0.060f);
        m_Colors.InputSurfaceFocus = RGBA(116, 61, 255, 0.17f);
        m_Colors.TextPrimary = RGBA(242, 242, 245, 1.0f);
        m_Colors.TextSecondary = RGBA(164, 153, 191, 1.0f);
        m_Colors.TextPlaceholder = RGBA(112, 101, 138, 1.0f);
        m_Colors.TextDisabled = RGBA(96, 86, 119, 1.0f);
        m_Colors.Accent = RGBA(116, 61, 255, 1.0f);
        m_Colors.AccentHover = RGBA(145, 105, 255, 1.0f);
        m_Colors.AccentPressed = RGBA(89, 37, 224, 1.0f);
        m_Colors.AccentText = RGBA(255, 255, 255, 1.0f);
        m_Colors.AccentDisabled = RGBA(133, 86, 255, 0.14f);
        m_Colors.Border = RGBA(191, 163, 255, 0.10f);
        m_Colors.BorderFocus = RGBA(157, 117, 255, 0.45f);
        m_Colors.ControlHover = RGBA(133, 86, 255, 0.14f);
        m_Colors.CloseHover = RGBA(232, 78, 71, 0.90f);
        m_Colors.SnowParticle = RGBA(236, 240, 248, 1.0f);
        m_Colors.CardSurface = RGBA(126, 84, 220, 0.075f);
        m_Colors.CardSurfaceHover = RGBA(145, 105, 255, 0.12f);
        m_Colors.CardBorder = RGBA(191, 163, 255, 0.10f);
        m_Colors.OutlineSurface = RGBA(255, 255, 255, 0.030f);
        m_Colors.OutlineSurfaceHover = RGBA(255, 255, 255, 0.070f);
        m_Colors.OutlineBorder = RGBA(183, 152, 255, 0.20f);
        m_Colors.SidebarActive = RGBA(133, 86, 255, 0.14f);
        m_Colors.Divider = RGBA(191, 163, 255, 0.10f);
        m_Colors.Danger = RGBA(232, 96, 88, 1.0f);
        m_Colors.GlassSurface = RGBA(95, 54, 180, 0.08f);
        m_Colors.GlassSheen = RGBA(191, 163, 255, 0.10f);
        m_Colors.GlassBorder = RGBA(191, 163, 255, 0.13f);
        m_Colors.Shadow = RGBA(0, 0, 0, 1.0f);

        m_Metrics.ContentWidth = 252.0f;
        m_Metrics.InputHeight = 38.0f;
        m_Metrics.InputRadius = 9.0f;
        m_Metrics.InputPaddingX = 13.0f;
        m_Metrics.ButtonHeight = 40.0f;
        m_Metrics.ButtonRadius = 9.0f;
        m_Metrics.IconButtonSize = 34.0f;
        m_Metrics.WindowControlSize = 26.0f;
        m_Metrics.TitleBarHeight = 42.0f;

        m_Animation.HoverSeconds = 0.10f;
        m_Animation.FocusSeconds = 0.12f;
        m_Animation.PressSeconds = 0.06f;
        m_Animation.TransitionSeconds = 0.17f;
        m_Animation.ScreenOutSeconds = 0.11f;
        m_Animation.ScreenInSeconds = 0.19f;

        m_Snow.ParticleCount = 95;
        m_Snow.MinSize = 1.1f;
        m_Snow.MaxSize = 2.7f;
        m_Snow.MinFallSpeed = 7.0f;
        m_Snow.MaxFallSpeed = 22.0f;
        m_Snow.MinOpacity = 0.05f;
        m_Snow.MaxOpacity = 0.26f;
        m_Snow.DriftAmount = 12.0f;
        m_Snow.DriftSpeed = 0.32f;
        m_Snow.BlurredFraction = 0.35f;
    }

    Theme& Theme::Get()
    {
        static Theme instance;
        return instance;
    }
}
