#include "graphics.hpp"
#include "notification_logo.hpp"
#include <mutex>
#include <chrono>
#include <queue>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <d3d11.h>
#include <imgui.h>

namespace
{
    constexpr float kNotificationHeight = 48.0f;
    constexpr float kCornerRadius = 24.0f; // Tam kapsül yuvarlaklığı (h / 2)
    constexpr float kBottomMargin = 28.0f;
    constexpr float kRightMargin = 20.0f;
    constexpr float kSlideOffset = 32.0f;
    constexpr float kSlideDurationMs = 200.0f;

    struct NotificationItem {
        std::string text;
        DWORD duration_ms = 1500;
        uint64_t id = 0;
    };

    std::mutex g_notifyMutex;
    std::queue<NotificationItem> g_notifyQueue;
    std::chrono::steady_clock::time_point g_lastNotifyTime;
    std::string g_lastNotifyText;

    std::atomic<uint64_t> g_nextNotifyId{ 1 };
    std::atomic<uint64_t> g_dismissedNotifyId{ 0 };

    bool IsDismissed(uint64_t id)
    {
        return id != 0 && g_dismissedNotifyId.load() == id;
    }

    struct ActiveNotification {
        std::string text;
        DWORD duration_ms = 1500;
        uint64_t id = 0;
        std::chrono::steady_clock::time_point startTime;
        bool active = false;
    } g_currentNotification;

    // D3D11 logo texture resources
    ID3D11ShaderResourceView* g_pLogoSRV = nullptr;
    bool g_logoInitialized = false;

    void CreateLogoTexture(ID3D11Device* device)
    {
        if (g_logoInitialized || !device) return;

        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = byte_notification_asset::kWidth;
        desc.Height = byte_notification_asset::kHeight;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA subResource = {};
        subResource.pSysMem = byte_notification_asset::kPixels;
        subResource.SysMemPitch = byte_notification_asset::kStride;

        ID3D11Texture2D* pTexture = nullptr;
        HRESULT hr = device->CreateTexture2D(&desc, &subResource, &pTexture);
        if (SUCCEEDED(hr) && pTexture)
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
            srvDesc.Format = desc.Format;
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = 1;

            device->CreateShaderResourceView(pTexture, &srvDesc, &g_pLogoSRV);
            pTexture->Release();
            g_logoInitialized = true;
        }
    }
}

void Roblox::graphics::InitInternalResources(ID3D11Device* device)
{
    CreateLogoTexture(device);
}

void Roblox::graphics::RenderInternalNotifications(ImDrawList* drawList, float screenWidth, float screenHeight)
{
    if (!drawList) return;

    auto now = std::chrono::steady_clock::now();

    {
        std::lock_guard<std::mutex> lock(g_notifyMutex);
        if (!g_currentNotification.active && !g_notifyQueue.empty())
        {
            while (!g_notifyQueue.empty())
            {
                NotificationItem next = g_notifyQueue.front();
                g_notifyQueue.pop();
                if (!IsDismissed(next.id))
                {
                    g_currentNotification.text = next.text;
                    g_currentNotification.duration_ms = next.duration_ms;
                    g_currentNotification.id = next.id;
                    g_currentNotification.startTime = now;
                    g_currentNotification.active = true;
                    break;
                }
            }
        }
    }

    if (!g_currentNotification.active)
        return;

    if (IsDismissed(g_currentNotification.id))
    {
        g_currentNotification.active = false;
        return;
    }

    float elapsedMs = (float)std::chrono::duration_cast<std::chrono::milliseconds>(now - g_currentNotification.startTime).count();
    float totalLifeMs = (float)g_currentNotification.duration_ms;

    if (elapsedMs >= totalLifeMs + kSlideDurationMs)
    {
        g_currentNotification.active = false;
        return;
    }

    // Animation: slide in, hold, slide out
    float animAlpha = 1.0f;
    float slideOffset = 0.0f;
    float timerProgress = 1.0f;

    if (elapsedMs < kSlideDurationMs)
    {
        // Ease-out cubic slide in
        float t = elapsedMs / kSlideDurationMs;
        float inv = 1.0f - t;
        float eased = 1.0f - inv * inv * inv;
        animAlpha = 1.0f;
        slideOffset = kSlideOffset * (1.0f - eased);
        timerProgress = 1.0f;
    }
    else if (elapsedMs < totalLifeMs)
    {
        // Hold & drain timer
        animAlpha = 1.0f;
        slideOffset = 0.0f;
        float middleElapsed = elapsedMs - kSlideDurationMs;
        float middleTotal = totalLifeMs - kSlideDurationMs;
        if (middleTotal > 0.0f)
            timerProgress = std::clamp(1.0f - (middleElapsed / middleTotal), 0.0f, 1.0f);
        else
            timerProgress = 0.0f;
    }
    else
    {
        // Slide out + fade out
        float outElapsed = elapsedMs - totalLifeMs;
        float t = std::clamp(outElapsed / kSlideDurationMs, 0.0f, 1.0f);
        float eased = t * t * t;
        animAlpha = 1.0f - t;
        slideOffset = kSlideOffset * eased;
        timerProgress = 0.0f;
    }

    // Measure notification card dimensions
    const float height = kNotificationHeight;
    const float iconWidth = (float)(byte_notification_asset::kWidth - 2 * byte_notification_asset::kPadding);
    const float iconHeight = (float)(byte_notification_asset::kHeight - 2 * byte_notification_asset::kPadding);
    const float iconXOffset = 16.0f;
    const float contentGap = 12.0f;

    ImFont* font = Roblox::graphics::g_NotificationFont ? Roblox::graphics::g_NotificationFont : ImGui::GetFont();
    float fontSize = font ? font->FontSize : 17.0f;
    ImVec2 textSize = font ? font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, g_currentNotification.text.c_str()) : ImVec2(100.0f, 20.0f);

    float width = std::ceil(iconXOffset + iconWidth + contentGap + textSize.x) + height / 2.0f + 4.0f;
    float maxWidth = screenWidth - 40.0f;
    float minWidth = 120.0f;
    if (width > maxWidth) width = maxWidth;
    if (width < minWidth) width = minWidth;

    float endX = screenWidth - width - kRightMargin + slideOffset;
    float endY = screenHeight - height - kBottomMargin;

    ImVec2 cardMin(endX, endY);
    ImVec2 cardMax(endX + width, endY + height);

    ImU32 colBg = ImGui::ColorConvertFloat4ToU32(ImVec4(0.0f, 0.0f, 0.0f, animAlpha));
    ImU32 colBorder = ImGui::ColorConvertFloat4ToU32(ImVec4(0.0f, 0.0f, 0.0f, animAlpha));
    ImU32 colText = ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, animAlpha));
    ImU32 colWhite = ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, animAlpha));

    // 1. Draw capsule background (pure black pill)
    drawList->AddRectFilled(cardMin, cardMax, colBg, kCornerRadius);
    drawList->AddRect(cardMin, cardMax, colBorder, kCornerRadius, 0, 1.0f);

    // 2. Draw logo (32x32 asset texture with 2px padding offset)
    float iconLift = 1.0f;
    float contentX = cardMin.x + iconXOffset;
    float logoY = cardMin.y + (height - iconHeight) * 0.5f - (float)byte_notification_asset::kPadding - iconLift;
    ImVec2 logoMin(contentX - (float)byte_notification_asset::kPadding, logoY);
    ImVec2 logoMax(logoMin.x + (float)byte_notification_asset::kWidth, logoMin.y + (float)byte_notification_asset::kHeight);

    if (g_pLogoSRV)
    {
        drawList->AddImage((ImTextureID)g_pLogoSRV, logoMin, logoMax, ImVec2(0, 0), ImVec2(1, 1), colWhite);
    }

    // 3. Draw notification text (vertically centered)
    ImVec2 textPos(contentX + iconWidth + contentGap, cardMin.y + (height - textSize.y) * 0.5f);
    drawList->AddText(font, fontSize, textPos, colText, g_currentNotification.text.c_str());

    // 4. Draw bottom progress timer line (1:1 with external GDI+ DrawBottomTimer geometry)
    if (timerProgress > 0.0f)
    {
        const float radius = height * 0.5f;
        const float centerY = cardMin.y + radius;
        const float leftCenter = cardMin.x + radius;
        const float rightCenter = cardMax.x - radius;
        const float top = cardMax.y - 2.0f;
        const float bottom = cardMax.y;
        const float deltaY = top - centerY;
        const float halfChord = std::sqrt(radius * radius - deltaY * deltaY);
        const float visibleLeft = leftCenter - halfChord;
        const float visibleRight = rightCenter + halfChord;
        const float edge = visibleLeft + (visibleRight - visibleLeft) * timerProgress;
        constexpr float pi = 3.14159265358979323846f;
        const float topAngle = std::asin(deltaY / radius);

        drawList->PathClear();
        drawList->PathLineTo(ImVec2(visibleLeft, top));
        drawList->PathLineTo(ImVec2(edge, top));

        if (edge < leftCenter)
        {
            const float dx = edge - leftCenter;
            const float edgeY = centerY + std::sqrt(radius * radius - dx * dx);
            const float angle = std::acos(dx / radius);
            drawList->PathLineTo(ImVec2(edge, edgeY));
            drawList->PathArcTo(ImVec2(leftCenter, centerY), radius, angle, pi - topAngle, 16);
        }
        else
        {
            if (edge > rightCenter)
            {
                const float dx = edge - rightCenter;
                const float edgeY = centerY + std::sqrt(radius * radius - dx * dx);
                const float angle = std::acos(dx / radius);
                drawList->PathLineTo(ImVec2(edge, edgeY));
                drawList->PathArcTo(ImVec2(rightCenter, centerY), radius, angle, 0.5f * pi, 16);
                drawList->PathLineTo(ImVec2(rightCenter, bottom));
                drawList->PathLineTo(ImVec2(leftCenter, bottom));
            }
            else
            {
                drawList->PathLineTo(ImVec2(edge, bottom));
                drawList->PathLineTo(ImVec2(leftCenter, bottom));
            }
            drawList->PathArcTo(ImVec2(leftCenter, centerY), radius, 0.5f * pi, pi - topAngle, 16);
        }

        drawList->PathFillConvex(colWhite);
    }
}

void Roblox::graphics::SendNotification(const std::string& text, DWORD duration_ms)
{
    {
        std::lock_guard<std::mutex> lock(g_notifyMutex);
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - g_lastNotifyTime).count();
        if (text == g_lastNotifyText && elapsed < 3500)
            return;
        g_lastNotifyText = text;
        g_lastNotifyTime = now;
        g_notifyQueue.push({ text, duration_ms, g_nextNotifyId.fetch_add(1) });
    }
}

void Roblox::graphics::SendNotificationCStr(const char* text, DWORD duration_ms) noexcept
{
    if (!text || !*text) return;
    try {
        SendNotification(std::string(text), duration_ms);
    } catch (...) {
    }
}

void Roblox::graphics::Initialize()
{
}

uint64_t Roblox::graphics::SendDismissableNotification(const std::string& text, DWORD duration_ms)
{
    const uint64_t id = g_nextNotifyId.fetch_add(1);
    {
        std::lock_guard<std::mutex> lock(g_notifyMutex);
        g_notifyQueue.push({ text, duration_ms, id });
    }
    return id;
}

void Roblox::graphics::DismissNotification(uint64_t id)
{
    if (id != 0)
        g_dismissedNotifyId.store(id);
}
