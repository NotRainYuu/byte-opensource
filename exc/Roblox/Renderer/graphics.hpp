#pragma once
#include <windows.h>
#include <d3d11.h>
#include <imgui.h>
#include <string>
#include <cstdint>

namespace Roblox::graphics
{
    void SendNotification(const std::string& text, DWORD duration_ms = 1500);
    void SendNotificationCStr(const char* text, DWORD duration_ms = 1500) noexcept;
    inline void SendNotification(const std::string& title, const std::string& message, DWORD duration_ms = 1500)
    {
        SendNotification(message.empty() ? title : (title.empty() ? message : message), duration_ms);
    }
    uint64_t SendDismissableNotification(const std::string& text, DWORD duration_ms);
    void DismissNotification(uint64_t id);
    void Initialize();

    // Internal renderer hooks for Present loop
    void InitInternalResources(ID3D11Device* device);
    void RenderInternalNotifications(ImDrawList* drawList, float screenWidth, float screenHeight);
    inline ImFont* g_NotificationFont = nullptr;
}
