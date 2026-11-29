#define IMGUI_DEFINE_MATH_OPERATORS
#include "overlay/menu.hpp"
#include "overlay/overlay.hpp"
#include "core/config.hpp"
#include "core/settings.hpp"
#include "core/bindings.hpp"
#include "features/rage.hpp"
#include "sdk/roblox.hpp"
#include "UI/Screens/MainMenuScreen.h"
#include "UI/Theme/Theme.h"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include <Windows.h>
#include <wincodec.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winhttp.lib")

UI::Screens::MainMenuScreen g_byteMainMenu;

namespace {

inline ImU32 withAlpha(ImU32 c, float a) {
    int al = static_cast<int>(a * 255.f);
    if (al < 0) al = 0;
    if (al > 255) al = 255;
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(al) << IM_COL32_A_SHIFT);
}

inline ImU32 lerpCol(ImU32 a, ImU32 b, float t) {
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    auto ch = [](ImU32 c, int s) { return static_cast<int>((c >> s) & 0xFF); };
    auto l  = [&](int s) { return static_cast<int>(ch(a, s) + (ch(b, s) - ch(a, s)) * t); };
    return IM_COL32(l(IM_COL32_R_SHIFT), l(IM_COL32_G_SHIFT), l(IM_COL32_B_SHIFT), l(IM_COL32_A_SHIFT));
}

// Clean single-pass outer glow outline (replaces multi-layered expanding rects to eliminate concentric dark bands on transparent DX11 overlay)
inline void AddOuterGlowPolyfill(ImDrawList* dl, const ImVec2& p_min, const ImVec2& p_max,
                                 ImU32 accentCol, float sigma = 20.f, float rounding = 16.f)
{
    const int layers = 6;
    const float step = sigma / static_cast<float>(layers);

    for (int i = layers; i >= 1; --i) {
        float expand = step * static_cast<float>(i);
        float alphaFactor = (1.f - static_cast<float>(i) / static_cast<float>(layers + 1)) * 0.22f;
        ImU32 glowCol = withAlpha(accentCol, alphaFactor);
        dl->AddRect(
            { p_min.x - expand, p_min.y - expand },
            { p_max.x + expand, p_max.y + expand },
            glowCol, rounding + expand * 0.5f, 0, 1.5f);
    }
}

inline void drawGlowRect(ImDrawList* dl, ImVec2 min_p, ImVec2 max_p, ImU32 col, float radius = 10.f, float rounding = 8.f) {
    AddOuterGlowPolyfill(dl, min_p, max_p, col, radius, rounding);
}

// (renderSnow lives in the second anon namespace below — it references the
//  dynamic accent palette that's declared there.)

} // anon

// ── Dynamic Color Palette & Layout ───────────────────────────────────────────
namespace {

ImU32 C_BG_START  = IM_COL32(11,   7,  18, 255);
ImU32 C_BG_END    = IM_COL32(21,  13,  42, 255);
const ImU32 C_SIDE      = IM_COL32(17,  11,  29, 255);
const ImU32 C_SIDE_ACT  = IM_COL32(43,  25,  72, 255);
const ImU32 C_CONTENT   = IM_COL32(11,   7,  18, 255);
const ImU32 C_GROUP     = IM_COL32(25,  16,  39, 255);
const ImU32 C_GROUP_BRD = IM_COL32(195, 155, 255, 24);
const ImU32 C_BOX       = IM_COL32(34,  23,  51, 255);
const ImU32 C_BOX_H     = IM_COL32(51,  35,  76, 255);
const ImU32 C_OFF       = IM_COL32(49,  37,  70, 255);
const ImU32 C_OFF_H     = IM_COL32(67,  49,  91, 255);
const ImU32 C_TRACK     = IM_COL32(49,  37,  70, 255);
const ImU32 C_KNOB      = IM_COL32(238, 239, 243, 255);
const ImU32 C_TEXT      = IM_COL32(235, 236, 240, 255);
const ImU32 C_MUTED     = IM_COL32(169, 155, 194, 255);
const ImU32 C_DIM       = IM_COL32(108,  91, 132, 255);
const ImU32 C_ICON      = IM_COL32(190, 174, 218, 255);

// Accent colors dynamically assigned in Menu::render
ImU32 C_ACCENT      = IM_COL32(158,  95, 255, 255);
ImU32 C_ACCENT_L    = IM_COL32(218, 191, 255, 255);
ImU32 C_ACCENT_DARK = IM_COL32( 71,  39, 120, 255);

struct LogoTexture {
    ID3D11ShaderResourceView* view = nullptr;
    bool attempted = false;
    ~LogoTexture() { if (view) view->Release(); }
};
LogoTexture g_logo;

struct AvatarTexture {
    ID3D11ShaderResourceView* view = nullptr;
    uint64_t requestedUserId = 0;
    bool loading = false;
    bool failed = false;
    std::mutex mutex;
    std::vector<BYTE> png;
};
AvatarTexture g_avatar;

bool httpRequest(const std::wstring& host, const std::wstring& path, const wchar_t* method,
                 const std::wstring& headers, const std::string& body, std::vector<BYTE>& bytes) {
    HINTERNET session = WinHttpOpen(L"ByteAvatarPreview/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    HINTERNET connection = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, method, path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = false;
    const void* bodyData = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
    DWORD bodySize = static_cast<DWORD>(body.size());
    LPCWSTR headerData = headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str();
    DWORD headerSize = headers.empty() ? 0 : static_cast<DWORD>(-1L);
    if (request && WinHttpSendRequest(request, headerData, headerSize,
            const_cast<void*>(bodyData), bodySize, bodySize, 0) && WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, size = sizeof(status);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) && status == 200) {
            DWORD available = 0;
            ok = true;
            while (WinHttpQueryDataAvailable(request, &available) && available) {
                if (bytes.size() + available > 4 * 1024 * 1024) { ok = false; break; }
                size_t oldSize = bytes.size();
                bytes.resize(oldSize + available);
                DWORD read = 0;
                if (!WinHttpReadData(request, bytes.data() + oldSize, available, &read)) { ok = false; break; }
                bytes.resize(oldSize + read);
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok && !bytes.empty();
}

bool httpGet(const std::wstring& host, const std::wstring& path, std::vector<BYTE>& bytes) {
    return httpRequest(host, path, L"GET", {}, {}, bytes);
}

void fetchAvatar(uint64_t userId) {
    std::vector<BYTE> json;
    const std::wstring query = L"/v1/users/avatar?userIds=" + std::to_wstring(userId) +
        L"&size=420x420&format=Png&isCircular=false";
    if (!userId || !httpGet(L"thumbnails.roblox.com", query, json)) {
        std::lock_guard<std::mutex> lock(g_avatar.mutex);
        if (g_avatar.requestedUserId == userId) { g_avatar.loading = false; g_avatar.failed = true; }
        return;
    }
    const std::string response(json.begin(), json.end());
    const std::string key = "\"imageUrl\":\"";
    size_t start = response.find(key);
    if (start == std::string::npos) {
        std::lock_guard<std::mutex> lock(g_avatar.mutex);
        if (g_avatar.requestedUserId == userId) { g_avatar.loading = false; g_avatar.failed = true; }
        return;
    }
    start += key.size();
    size_t end = response.find('"', start);
    if (end == std::string::npos) {
        std::lock_guard<std::mutex> lock(g_avatar.mutex);
        if (g_avatar.requestedUserId == userId) { g_avatar.loading = false; g_avatar.failed = true; }
        return;
    }
    std::string url = response.substr(start, end - start);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    std::wstring wideUrl(url.begin(), url.end());
    std::vector<BYTE> png;
    if (WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &parts)) {
        std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        httpGet(host, path, png);
    }
    std::lock_guard<std::mutex> lock(g_avatar.mutex);
    if (g_avatar.requestedUserId == userId) {
        if (!png.empty()) g_avatar.png = std::move(png);
        else g_avatar.failed = true;
        g_avatar.loading = false;
    }
}

ID3D11ShaderResourceView* avatarTexture(uint64_t userId) {
    if (!overlay.device || !userId) return nullptr;
    std::vector<BYTE> png;
    {
        std::lock_guard<std::mutex> lock(g_avatar.mutex);
        if (g_avatar.requestedUserId != userId) {
            if (g_avatar.view) { g_avatar.view->Release(); g_avatar.view = nullptr; }
            g_avatar.png.clear();
            g_avatar.requestedUserId = userId;
            g_avatar.loading = true;
            g_avatar.failed = false;
            std::thread(fetchAvatar, userId).detach();
        }
        if (g_avatar.view || g_avatar.png.empty()) return g_avatar.view;
        png.swap(g_avatar.png);
    }

    HRESULT coResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(coResult) && coResult != RPC_E_CHANGED_MODE) return nullptr;
    const bool uninitialize = SUCCEEDED(coResult);
    using Microsoft::WRL::ComPtr;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, png.size());
    if (memory) {
        void* destination = GlobalLock(memory);
        if (destination) { memcpy(destination, png.data(), png.size()); GlobalUnlock(memory); }
    }
    IStream* stream = nullptr;
    if (memory) CreateStreamOnHGlobal(memory, TRUE, &stream);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    HRESULT hr = stream ? CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        __uuidof(IWICImagingFactory), reinterpret_cast<void**>(factory.GetAddressOf())) : E_FAIL;
    if (SUCCEEDED(hr)) hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf());
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, frame.GetAddressOf());
    if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(converter.GetAddressOf());
    if (SUCCEEDED(hr)) hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.f, WICBitmapPaletteTypeCustom);
    UINT width = 0, height = 0;
    if (SUCCEEDED(hr)) hr = converter->GetSize(&width, &height);
    if (SUCCEEDED(hr) && width && height && width <= 1024 && height <= 1024) {
        std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
        hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data());
        if (SUCCEEDED(hr)) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width; desc.Height = height; desc.MipLevels = 1; desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA initial{}; initial.pSysMem = pixels.data(); initial.SysMemPitch = width * 4;
            ID3D11Texture2D* texture = nullptr;
            hr = overlay.device->CreateTexture2D(&desc, &initial, &texture);
            if (SUCCEEDED(hr) && texture) { hr = overlay.device->CreateShaderResourceView(texture, nullptr, &g_avatar.view); texture->Release(); }
        }
    }
    if (stream) stream->Release();
    if (uninitialize) CoUninitialize();
    if (!g_avatar.view) {
        std::lock_guard<std::mutex> lock(g_avatar.mutex);
        g_avatar.failed = true;
    }
    return g_avatar.view;
}

std::wstring executableAssetPath(const wchar_t* relativePath) {
    wchar_t module[MAX_PATH]{};
    DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    std::wstring path = length ? std::wstring(module, length) : std::wstring{};
    size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) path.resize(slash + 1);
    path += relativePath;
    return path;
}

ID3D11ShaderResourceView* logoTexture() {
    if (g_logo.attempted || !overlay.device) return g_logo.view;
    g_logo.attempted = true;

    HRESULT coResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(coResult) && coResult != RPC_E_CHANGED_MODE) return nullptr;
    const bool uninitialize = SUCCEEDED(coResult);
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            __uuidof(IWICImagingFactory), reinterpret_cast<void**>(factory.GetAddressOf()));
        if (SUCCEEDED(hr)) {
            const std::wstring path = executableAssetPath(L"assets\\logo\\byte-mark.png");
            hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf());
        }
        if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, frame.GetAddressOf());
        if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(converter.GetAddressOf());
        if (SUCCEEDED(hr)) hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0.f, WICBitmapPaletteTypeCustom);

        UINT width = 0, height = 0;
        if (SUCCEEDED(hr)) hr = converter->GetSize(&width, &height);
        if (SUCCEEDED(hr) && width > 0 && height > 0 && width <= 2048 && height <= 2048) {
            std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
            hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data());
            if (SUCCEEDED(hr)) {
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = width;
                desc.Height = height;
                desc.MipLevels = 1;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                D3D11_SUBRESOURCE_DATA initial{};
                initial.pSysMem = pixels.data();
                initial.SysMemPitch = width * 4;
                ID3D11Texture2D* texture = nullptr;
                hr = overlay.device->CreateTexture2D(&desc, &initial, &texture);
                if (SUCCEEDED(hr) && texture) {
                    hr = overlay.device->CreateShaderResourceView(texture, nullptr, &g_logo.view);
                    texture->Release();
                }
            }
        }
    }
    if (uninitialize) CoUninitialize();
    return g_logo.view;
}

void addPurpleGradientText(ImDrawList* draw, ImFont* font, float size, ImVec2 pos, const char* text) {
    const ImVec2 extent = font->CalcTextSizeA(size, 10000.f, 0.f, text);
    const int firstVertex = draw->VtxBuffer.Size;
    draw->AddText(font, size, pos, IM_COL32_WHITE, text);
    for (int i = firstVertex; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float across = std::clamp((vertex.pos.x - pos.x) / std::max(1.f, extent.x), 0.f, 1.f);
        const float down = std::clamp((vertex.pos.y - pos.y) / std::max(1.f, extent.y), 0.f, 1.f);
        const float blend = across * 0.72f + (1.f - down) * 0.28f;
        vertex.col = lerpCol(IM_COL32(116, 42, 233, 255), IM_COL32(198, 157, 255, 255), blend);
    }
}

// ── Ambient Particle Field ────────────────────────────────────────────────────
//  Soft floating orbs with a per-particle sine-breathing brightness and a
//  small tint pull toward the current accent so the field always feels part
//  of the theme.
struct Particle {
    float x, y;
    float r;
    float speed;
    float opacity;
    float sway;
    float phase;   // per-particle sine phase for subtle brightness breathing
    float tintMix; // 0 = white, 1 = accent
};

static std::vector<Particle> g_particles;

void renderSnow(ImDrawList* dl, ImVec2 wp, float winW, float winH) {
    if (g_particles.empty()) {
        g_particles.resize(90);
        for (auto& s : g_particles) {
            s.x       = static_cast<float>(rand() % static_cast<int>(winW));
            s.y       = static_cast<float>(rand() % static_cast<int>(winH));
            s.r       = 1.0f + static_cast<float>(rand() % 30) / 10.f;
            s.speed   = 12.f + static_cast<float>(rand() % 55);
            s.opacity = 0.18f + static_cast<float>(rand() % 55) / 100.f;
            s.sway    = static_cast<float>(rand() % 360);
            s.phase   = static_cast<float>(rand() % 628) / 100.f;
            s.tintMix = (rand() % 100) / 100.f;
        }
    }

    float dt   = ImGui::GetIO().DeltaTime;
    float time = static_cast<float>(ImGui::GetTime());

    for (auto& s : g_particles) {
        s.y    += s.speed * dt;
        s.sway += dt * 1.6f;
        s.x    += sinf(s.sway) * 0.55f;

        if (s.y > winH) {
            s.y = -4.f;
            s.x = static_cast<float>(rand() % static_cast<int>(winW));
        }

        ImVec2 p = { wp.x + s.x, wp.y + s.y };
        if (p.x < wp.x || p.x > wp.x + winW || p.y < wp.y || p.y > wp.y + winH) continue;

        float breathe = 0.75f + 0.25f * sinf(time * 1.4f + s.phase);
        float a = s.opacity * breathe;

        ImU32 base = lerpCol(IM_COL32(240, 230, 255, 255), C_ACCENT_L, s.tintMix * 0.55f);
        dl->AddCircleFilled(p, s.r * 2.2f, withAlpha(base, a * 0.18f), 16);
        dl->AddCircleFilled(p, s.r,        withAlpha(base, a),        14);
    }
}

constexpr float WIN_W      = 900.f;
constexpr float WIN_H      = 590.f;
constexpr float WIN_ROUND  = 23.f;
constexpr float HEADER_H   = 56.f;
constexpr float CONTENT_W  = WIN_W;
constexpr float PAD        = 18.f;
constexpr float COL_GAP    = 16.f;
constexpr float GROUP_PAD  = 14.f;
constexpr float GROUP_GAP  = 14.f;
constexpr float TITLE_H    = 24.f;
constexpr float ROW_H      = 27.f;
constexpr float CTRL       = 17.f;
constexpr float CTRL_GAP   = 10.f;
constexpr float BOX_H      = 28.f;

ImFont* g_fontLabel = nullptr;
ImFont* g_fontTitle = nullptr;
ImFont* g_fontNav   = nullptr;
ImFont* g_fontSmall = nullptr;
ImFont* g_fontHeader = nullptr;

float anim(ImGuiID key, float goal, float speed = 14.f) {
    auto* st = ImGui::GetStateStorage();
    float t = st->GetFloat(key, goal);
    float step = ImGui::GetIO().DeltaTime * speed;
    if (step > 1.f) step = 1.f;
    t += (goal - t) * step;
    if (fabsf(goal - t) < 0.003f) t = goal;
    st->SetFloat(key, t);
    return t;
}

const char* vkName(int vk) {
    static char buf[32];
    switch (vk) {
        case 0:           return "None";
        case VK_LBUTTON:  return "M1";
        case VK_RBUTTON:  return "M2";
        case VK_MBUTTON:  return "M3";
        case VK_XBUTTON1: return "M4";
        case VK_XBUTTON2: return "M5";
        case VK_BACK:     return "Back";
        case VK_TAB:      return "Tab";
        case VK_RETURN:   return "Enter";
        case VK_SHIFT:    return "Shift";
        case VK_LSHIFT:   return "LShift";
        case VK_RSHIFT:   return "RShift";
        case VK_CONTROL:  return "Ctrl";
        case VK_LCONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_MENU:     return "Alt";
        case VK_LMENU:    return "LAlt";
        case VK_RMENU:    return "RAlt";
        case VK_CAPITAL:  return "Caps";
        case VK_ESCAPE:   return "Esc";
        case VK_SPACE:    return "Space";
        case VK_INSERT:   return "Ins";
        case VK_DELETE:   return "Del";
        case VK_END:      return "End";
        case VK_HOME:     return "Home";
        default:
            if (vk >= 0x30 && vk <= 0x39) { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
            if (vk >= 0x41 && vk <= 0x5A) { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
            if (vk >= VK_F1 && vk <= VK_F12) { snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1); return buf; }
            snprintf(buf, sizeof(buf), "0x%02X", vk);
            return buf;
    }
}

// Clean crisp popup glow outline (eliminates dark triangle and banding artifacts)
void popupShadow() {
    ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    auto* dl = ImGui::GetForegroundDrawList();
    dl->AddRect({ p.x - 1.f, p.y - 1.f }, { p.x + s.x + 1.f, p.y + s.y + 1.f }, withAlpha(C_ACCENT_L, 0.4f), 10.f, 0, 1.4f);
}

void chevron(ImDrawList* dl, ImVec2 c, ImU32 col) {
    dl->AddLine({ c.x - 4.f, c.y - 2.f }, { c.x, c.y + 2.f }, col, 1.8f);
    dl->AddLine({ c.x, c.y + 2.f }, { c.x + 4.f, c.y - 2.f }, col, 1.8f);
}

void checkMark(ImDrawList* dl, ImVec2 c, ImU32 col, float s = 1.f) {
    dl->AddLine({ c.x - 4.f * s, c.y + 0.2f * s }, { c.x - 1.2f * s, c.y + 3.f * s }, col, 2.0f);
    dl->AddLine({ c.x - 1.2f * s, c.y + 3.f * s }, { c.x + 4.5f * s, c.y - 3.f * s }, col, 2.0f);
}

// ── Groups & Layout Helpers ───────────────────────────────────────────────────
struct Row {
    ImVec2 p;
    float  w = 0, h = 0, right = 0;
    bool   dim = false;
};

struct GroupState {
    ImVec2 p;
    float  w = 0;
    bool   in = false;
};
GroupState g_grp;

void groupEnd() {
    if (!g_grp.in) return;
    ImGui::Dummy({ 0, GROUP_PAD - 4.f });

    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 end = { g_grp.p.x + g_grp.w, ImGui::GetCursorScreenPos().y };
    dl->ChannelsSetCurrent(0);

    // Fill the card with a genuinely rounded shape (multi-color fills are square).
    dl->AddRectFilled(g_grp.p, end, C_GROUP, 19.f);
    dl->AddRect(g_grp.p, end, C_GROUP_BRD, 19.f, 0, 1.1f);

    dl->ChannelsMerge();

    ImGui::PopID();
    g_grp.in = false;
    ImGui::SetCursorScreenPos({ g_grp.p.x, end.y });
    ImGui::Dummy({ g_grp.w, GROUP_GAP });
}

void groupBegin(const char* title) {
    if (g_grp.in) groupEnd();

    auto* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);

    g_grp.p = ImGui::GetCursorScreenPos();
    g_grp.w = ImGui::GetContentRegionAvail().x;

    // Clean white section title with a quiet purple accent glow.
    ImGui::PushFont(g_fontTitle);
    dl->AddText({ g_grp.p.x + GROUP_PAD + 0.4f, g_grp.p.y + GROUP_PAD - 0.2f },
        withAlpha(C_ACCENT, 0.20f), title);
    dl->AddText({ g_grp.p.x + GROUP_PAD,        g_grp.p.y + GROUP_PAD - 1.f  },
        C_TEXT, title);
    ImGui::PopFont();

    // Underline: short bright bar + a longer soft gradient tail. Reads like a
    // highlight rather than a divider.
    {
        float uy   = g_grp.p.y + GROUP_PAD + TITLE_H - 6.f;
        float x0   = g_grp.p.x + GROUP_PAD;
        float xEnd = g_grp.p.x + g_grp.w - GROUP_PAD;
        float xMid = x0 + 28.f;
        float xTail = std::min(xMid + 105.f, xEnd);

        // Bright core segment.
        dl->AddRectFilled({ x0, uy - 0.7f }, { xMid, uy + 0.7f }, withAlpha(C_ACCENT, 0.58f), 1.f);
        // Fading trail toward the right.
        dl->AddRectFilledMultiColor(
            { xMid,  uy - 0.9f }, { xTail, uy + 0.9f },
            withAlpha(C_ACCENT_L, 0.28f), withAlpha(C_ACCENT_L, 0.0f),
            withAlpha(C_ACCENT_L, 0.0f),  withAlpha(C_ACCENT_L, 0.28f));
    }

    ImGui::SetCursorScreenPos({ g_grp.p.x + GROUP_PAD, g_grp.p.y + GROUP_PAD + TITLE_H - 2.f });
    ImGui::PushID(title);
    g_grp.in = true;
}

Row rowBegin(const char* label, float h = ROW_H, bool dim = false, bool muted = false) {
    Row r;
    r.p = { g_grp.p.x + GROUP_PAD, ImGui::GetCursorScreenPos().y };
    r.w = g_grp.w - GROUP_PAD * 2.f;
    r.h = h;
    r.right = r.p.x + r.w;
    r.dim = dim;

    float th = ImGui::GetTextLineHeight();
    ImU32 col = dim ? C_DIM : (muted ? C_MUTED : C_TEXT);
    ImGui::GetWindowDrawList()->AddText({ r.p.x, r.p.y + (ROW_H - th) * 0.5f }, col, label);

    ImGui::PushID(label);
    return r;
}

void rowEnd(Row& r) {
    ImGui::PopID();
    ImGui::SetCursorScreenPos({ r.p.x, r.p.y + r.h });
    ImGui::Dummy({ r.w, 0 });
}

void place(Row& r, float cw, float ch) {
    r.right -= cw;
    ImGui::SetCursorScreenPos({ r.right, r.p.y + (ROW_H - ch) * 0.5f });
    r.right -= CTRL_GAP;
}

// ── Interactive Controls ──────────────────────────────────────────────────────
bool checkbox(const char* id, bool* v, bool dim) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float switchW = 34.f;
    const float switchH = 18.f;
    ImGui::InvisibleButton(id, { switchW, switchH });
    bool changed = false;
    if (!dim && ImGui::IsItemClicked()) { *v = !*v; changed = true; }

    float t = anim(ImGui::GetID(id) ^ 0x51A7, *v ? 1.f : 0.f, 18.f);
    auto* dl = ImGui::GetWindowDrawList();
    ImU32 off = dim ? withAlpha(C_OFF, 0.5f) : (ImGui::IsItemHovered() ? C_OFF_H : C_OFF);
    ImU32 on  = dim ? withAlpha(C_ACCENT, 0.4f) : C_ACCENT;

    // Glow halo when on: two-layer accent bloom around the pill.
    if (t > 0.02f && !dim) {
        AddOuterGlowPolyfill(dl,
            { p.x - 2.f, p.y - 2.f }, { p.x + switchW + 2.f, p.y + switchH + 2.f },
            C_ACCENT, 10.f * t, switchH * 0.5f + 2.f);
    }

    // Body with a top-to-bottom sheen so it doesn't look flat.
    ImU32 bgCol = lerpCol(off, on, t);
    dl->AddRectFilled(p, { p.x + switchW, p.y + switchH }, bgCol, switchH * 0.5f);
    dl->AddRect(p, { p.x + switchW, p.y + switchH },
        withAlpha(C_ACCENT_L, 0.35f * t + 0.12f), switchH * 0.5f, 0, 1.2f);

    float knobR = 7.f;
    float knobMinX = p.x + 2.f + knobR;
    float knobMaxX = p.x + switchW - 2.f - knobR;
    float knobX = knobMinX + t * (knobMaxX - knobMinX);
    ImVec2 knob = { knobX, p.y + switchH * 0.5f };

    // Knob halo when on so eye is drawn to the enabled state.
    if (t > 0.02f && !dim)
        dl->AddCircleFilled(knob, knobR + 2.5f * t, withAlpha(C_ACCENT_L, 0.35f * t), 20);

    dl->AddCircleFilled(knob, knobR,        C_KNOB, 20);
    dl->AddCircleFilled(knob, knobR - 2.5f, withAlpha(C_ACCENT_L, 0.35f * t), 16);
    return changed;
}

void palette(const char* id, float* col, bool dim) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, { CTRL, CTRL });
    if (!dim && ImGui::IsItemClicked()) ImGui::OpenPopup("##picker");

    auto* dl = ImGui::GetWindowDrawList();
    ImU32 c = ImGui::ColorConvertFloat4ToU32({ col[0], col[1], col[2], 1.f });
    if (dim) c = withAlpha(c, 0.35f);
    ImVec2 ctr = { p.x + CTRL * 0.5f, p.y + CTRL * 0.5f };
    const float r = CTRL * 0.5f;

    dl->AddCircleFilled(ctr, r, c, 24);
    dl->AddCircle(ctr, r, withAlpha(C_TEXT, 0.4f), 24, 1.2f);

    ImGui::SetNextWindowPos({ p.x + CTRL + 10.f, p.y - 8.f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 10.f, 10.f });
    if (ImGui::BeginPopup("##picker")) {
        popupShadow();
        ImGui::ColorPicker4("##pk", col,
            ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_AlphaBar |
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_PickerHueBar);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

bool keybind(const char* id, int* key, bool dim) {
    static int*  active = nullptr;
    static DWORD start  = 0;
    // Snapshot of every key/button state when capture started. We only accept
    // a bind if the key transitioned from up-at-start to down-now; that lets
    // us allow M1/M2 as valid binds without capturing the click that opened
    // capture in the first place.
    static bool initialState[256] = {};

    bool binding = (active == key);
    const char* txt = binding ? "..." : vkName(*key);

    ImGui::PushFont(g_fontSmall);
    ImVec2 ts = ImGui::CalcTextSize(txt);
    ImGui::PopFont();

    const float h = 20.f;
    float w = ts.x + 18.f;
    if (w < 44.f) w = 44.f;

    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, { w, h });
    if (!dim) {
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            if (binding) {
                active = nullptr;
            } else {
                active = key;
                start  = GetTickCount();
                for (int i = 0; i < 256; ++i)
                    initialState[i] = (GetAsyncKeyState(i) & 0x8000) != 0;
            }
        }
        // Right-click clears the bind, but only when we're NOT actively
        // binding — otherwise you couldn't assign M2 (right-click) as a key.
        if (!binding && ImGui::IsItemClicked(ImGuiMouseButton_Right)) *key = 0;
    }

    auto* dl = ImGui::GetWindowDrawList();
    ImU32 bg = binding ? withAlpha(C_ACCENT, 0.35f) : (ImGui::IsItemHovered() && !dim ? C_BOX_H : C_BOX);
    dl->AddRectFilled(p, { p.x + w, p.y + h }, bg, 14.f);
    dl->AddRect(p, { p.x + w, p.y + h }, binding ? C_ACCENT : C_GROUP_BRD, 14.f, 0, 1.2f);

    ImGui::PushFont(g_fontSmall);
    dl->AddText({ p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f }, dim ? C_DIM : (binding ? C_TEXT : C_ACCENT_L), txt);
    ImGui::PopFont();

    bool changed = false;
    if (binding) {
        ImGui::GetIO().WantCaptureKeyboard = false;
        if (GetTickCount() - start >= 150) {
            if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
                active = nullptr;
            } else {
                for (int vk = 1; vk < 256; vk++) {
                    // Reserved: menu close / app-exit / capture-cancel.
                    if (vk == VK_INSERT || vk == VK_END || vk == VK_ESCAPE) continue;
                    bool cur = (GetAsyncKeyState(vk) & 0x8000) != 0;
                    // Only accept a fresh press — a key held before capture
                    // started (e.g. the M1 that clicked this button) is
                    // ignored until the user releases and presses again.
                    if (cur && !initialState[vk]) {
                        *key = vk;
                        active = nullptr;
                        changed = true;
                        break;
                    }
                    // Once a key comes up we clear its initial-held flag so a
                    // subsequent press-and-hold registers normally.
                    if (!cur && initialState[vk]) initialState[vk] = false;
                }
            }
        }
    }
    return changed;
}

float keyChipWidth(int key) {
    ImGui::PushFont(g_fontSmall);
    float w = ImGui::CalcTextSize(vkName(key)).x + 18.f;
    ImGui::PopFont();
    return w < 44.f ? 44.f : w;
}

bool gearBegin(const char* id, bool dim) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, { CTRL, CTRL });
    if (!dim && ImGui::IsItemClicked()) ImGui::OpenPopup("##gear");

    auto* dl = ImGui::GetWindowDrawList();
    ImU32 col = dim ? C_DIM : (ImGui::IsItemHovered() ? C_TEXT : C_ICON);
    ImVec2 c = { p.x + CTRL * 0.5f, p.y + CTRL * 0.5f };
    for (int i = 0; i < 8; i++) {
        float a = (2.f * 3.14159265f * i) / 8.f;
        dl->AddLine({ c.x + cosf(a) * 3.5f, c.y + sinf(a) * 3.5f }, { c.x + cosf(a) * 6.5f, c.y + sinf(a) * 6.5f }, col, 2.2f);
    }
    dl->AddCircleFilled(c, 4.4f, col, 16);
    dl->AddCircleFilled(c, 1.8f, C_GROUP, 12);

    ImGui::SetNextWindowPos({ p.x + CTRL + 10.f, p.y - 10.f });
    ImGui::SetNextWindowSize({ 220.f, 0.f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 10.f, 10.f });
    bool open = ImGui::BeginPopup("##gear");
    ImGui::PopStyleVar();
    if (open) popupShadow();
    return open;
}

void gearEnd() { ImGui::EndPopup(); }

bool popupItem(const char* label, bool selected) {
    const float h = 26.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton(label, { w, h });
    bool clicked = ImGui::IsItemClicked();
    bool hov = ImGui::IsItemHovered();

    auto* dl = ImGui::GetWindowDrawList();
    if (hov) dl->AddRectFilled(p, { p.x + w, p.y + h }, C_BOX_H, 14.f);

    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText({ p.x + 10.f, p.y + (h - ts.y) * 0.5f }, (selected || hov) ? C_TEXT : C_MUTED, label);
    if (selected) checkMark(dl, { p.x + w - 14.f, p.y + h * 0.5f }, C_ACCENT_L, 0.9f);
    return clicked;
}

// ── Row Presets ───────────────────────────────────────────────────────────────
bool rowCheck(const char* label, bool* v, float* col = nullptr, bool dim = false) {
    Row r = rowBegin(label, ROW_H, dim);
    place(r, 34.f, 18.f);
    bool changed = checkbox("##c", v, dim);
    if (col) { place(r, CTRL, CTRL); palette("##col", col, dim); }
    rowEnd(r);
    return changed;
}

bool rowCheckKey(const char* label, bool* v, int* key, int* keyMode = nullptr, bool dim = false) {
    Row r = rowBegin(label, ROW_H, dim);
    place(r, 34.f, 18.f);
    bool changed = checkbox("##c", v, dim);
    place(r, CTRL, CTRL);
    if (gearBegin("##g", dim)) {
        float th = ImGui::GetTextLineHeight();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::GetWindowDrawList()->AddText({ p.x, p.y + (18.f - th) * 0.5f }, C_TEXT, "Key");
        ImGui::SetCursorScreenPos({ p.x + w - keyChipWidth(*key), p.y });
        keybind("##k", key, false);
        ImGui::SetCursorScreenPos({ p.x, p.y + 28.f });
        if (keyMode) {
            ImVec2 q = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddText({ q.x, q.y + (18.f - th) * 0.5f }, C_TEXT, "Mode");
            for (int i = 0; i < IM_ARRAYSIZE(keyModeLabels); i++) {
                ImGui::PushFont(g_fontSmall);
                ImVec2 ts = ImGui::CalcTextSize(keyModeLabels[i]);
                ImGui::PopFont();
                float bw = ts.x + 16.f;
                float bx = q.x + w - bw - (IM_ARRAYSIZE(keyModeLabels) - 1 - i) * (bw + 4.f);
                ImGui::SetCursorScreenPos({ bx, q.y });
                ImGui::InvisibleButton(keyModeLabels[i], { bw, 20.f });
                if (ImGui::IsItemClicked()) *keyMode = i;
                bool sel = (*keyMode == i);
                auto* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled({ bx, q.y }, { bx + bw, q.y + 20.f }, sel ? C_ACCENT : (ImGui::IsItemHovered() ? C_BOX_H : C_BOX), 12.f);
                ImGui::PushFont(g_fontSmall);
                dl->AddText({ bx + 8.f, q.y + (20.f - ts.y) * 0.5f }, sel ? IM_COL32(255, 255, 255, 255) : C_MUTED, keyModeLabels[i]);
                ImGui::PopFont();
            }
            ImGui::SetCursorScreenPos({ q.x, q.y + 20.f });
            ImGui::Dummy({ w, 0 });
        }
        gearEnd();
    }
    rowEnd(r);
    return changed;
}

void rowKey(const char* label, int* key, bool dim = false) {
    Row r = rowBegin(label, ROW_H, dim);
    place(r, keyChipWidth(*key), 20.f);
    keybind("##k", key, dim);
    rowEnd(r);
}

void rowColor(const char* label, float* col, bool dim = false) {
    Row r = rowBegin(label, ROW_H, dim);
    place(r, CTRL, CTRL);
    palette("##col", col, dim);
    rowEnd(r);
}

bool rowSlider(const char* label, float* v, float mn, float mx, const char* fmt = "%.1f", bool integer = false, bool dim = false) {
    const float trackY = ROW_H - 2.f;
    Row r = rowBegin(label, trackY + 18.f, dim, true);
    bool changed = false;

    if (*v < mn) *v = mn;
    if (*v > mx) *v = mx;
    if (integer) *v = roundf(*v);

    char val[32];
    snprintf(val, sizeof(val), fmt, *v);
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 vs = ImGui::CalcTextSize(val);
    dl->AddText({ r.right - vs.x, r.p.y + (ROW_H - vs.y) * 0.5f }, dim ? C_DIM : C_TEXT, val);

    float tx0 = r.p.x, tx1 = r.right, ty = r.p.y + trackY + 5.f;
    ImGui::SetCursorScreenPos({ tx0 - 6.f, ty - 10.f });
    ImGui::InvisibleButton("##track", { tx1 - tx0 + 12.f, 20.f });
    bool active = !dim && ImGui::IsItemActive();
    if (active) {
        float t = (ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0);
        if (t < 0.f) t = 0.f;
        if (t > 1.f) t = 1.f;
        *v = mn + t * (mx - mn);
        if (integer) *v = roundf(*v);
        changed = true;
    }

    float t = (mx > mn) ? (*v - mn) / (mx - mn) : 0.f;
    float kx = tx0 + t * (tx1 - tx0);

    dl->AddRectFilled({ tx0, ty - 3.f }, { tx1, ty + 3.f }, C_TRACK, 3.f);
    if (kx - tx0 > 0.5f) {
        // A rounded fill avoids square ends against the pill-shaped track.
        ImU32 fill = lerpCol(C_ACCENT_DARK, C_ACCENT, 0.56f);
        if (dim) fill = withAlpha(fill, 0.4f);
        dl->AddRectFilled({ tx0, ty - 3.f }, { kx, ty + 3.f }, fill, 3.f);
    }

    float ks = anim(ImGui::GetID("##track") ^ 0x2C3D, (active || (!dim && ImGui::IsItemHovered())) ? 1.f : 0.f, 18.f);
    float rad = 6.f + ks * 1.5f;
    // Halo around the knob when hovered or dragging.
    if (ks > 0.02f && !dim) {
        dl->AddCircleFilled({ kx, ty }, rad + 5.f * ks, withAlpha(C_ACCENT_L, 0.28f * ks), 24);
        dl->AddCircleFilled({ kx, ty }, rad + 2.5f * ks, withAlpha(C_ACCENT_L, 0.35f * ks), 20);
    }
    dl->AddCircleFilled({ kx, ty }, rad, dim ? C_DIM : C_KNOB, 20);
    // Tiny accent dot on the knob center reads as a lit indicator.
    if (!dim) dl->AddCircleFilled({ kx, ty }, 1.6f, C_ACCENT, 10);

    rowEnd(r);
    return changed;
}

bool rowCombo(const char* label, int* v, const char* const* items, int n, bool dim = false) {
    Row r = rowBegin(label, ROW_H + BOX_H + 6.f, dim, true);

    if (*v < 0) *v = 0;
    if (*v >= n) *v = n - 1;

    ImVec2 a = { r.p.x, r.p.y + ROW_H - 1.f };
    ImVec2 b = { r.right, a.y + BOX_H };
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##btn", { b.x - a.x, BOX_H });
    bool hov = !dim && ImGui::IsItemHovered();
    if (!dim && ImGui::IsItemClicked()) ImGui::OpenPopup("##pop");

    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, hov ? C_BOX_H : C_BOX, 14.f);
    dl->AddRect(a, b, hov ? withAlpha(C_ACCENT_L, 0.4f) : C_GROUP_BRD, 14.f, 0, 1.1f);

    ImVec2 ts = ImGui::CalcTextSize(items[*v]);
    dl->AddText({ a.x + 12.f, a.y + (BOX_H - ts.y) * 0.5f }, dim ? C_DIM : C_TEXT, items[*v]);
    chevron(dl, { b.x - 14.f, (a.y + b.y) * 0.5f }, dim ? C_DIM : C_MUTED);

    bool changed = false;
    ImGui::SetNextWindowPos({ a.x, b.y + 4.f });
    ImGui::SetNextWindowSize({ b.x - a.x, 0 });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 4.f, 4.f });
    if (ImGui::BeginPopup("##pop")) {
        popupShadow();
        for (int i = 0; i < n; i++)
            if (popupItem(items[i], i == *v)) { *v = i; changed = true; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    rowEnd(r);
    return changed;
}

bool rowButton(const char* label) {
    ImVec2 a = { g_grp.p.x + GROUP_PAD, ImGui::GetCursorScreenPos().y };
    ImVec2 b = { g_grp.p.x + g_grp.w - GROUP_PAD, a.y + BOX_H };
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton(label, { b.x - a.x, BOX_H });
    bool clicked = ImGui::IsItemClicked();
    bool hov  = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();

    // Eased hover state — no snap on enter/leave.
    float hv = anim(ImGui::GetID(label) ^ 0x8B7A, hov ? 1.f : 0.f, 20.f);
    float hd = held ? 1.f : 0.f;

    auto* dl = ImGui::GetWindowDrawList();

    // Bloom underneath when hovered.
    if (hv > 0.02f) {
        AddOuterGlowPolyfill(dl, a, b, C_ACCENT, 10.f * hv, 6.f);
    }

    // Use rounded fills for the base and hover states so the corners stay soft.
    ImU32 body = lerpCol(C_BOX, C_ACCENT_DARK, 0.14f + hv * 0.34f + hd * 0.18f);
    dl->AddRectFilled(a, b, body, 14.f);
    dl->AddRect(a, b, withAlpha(C_ACCENT_L, 0.08f + 0.28f * hv), 14.f, 0, 1.f);

    ImVec2 ts = ImGui::CalcTextSize(label);
    ImU32 txt = lerpCol(C_TEXT, IM_COL32(255, 255, 255, 255), hv);
    dl->AddText({ a.x + (b.x - a.x - ts.x) * 0.5f + 0.5f, a.y + (BOX_H - ts.y) * 0.5f + 0.5f },
        IM_COL32(0, 0, 0, 120), label);
    dl->AddText({ a.x + (b.x - a.x - ts.x) * 0.5f,        a.y + (BOX_H - ts.y) * 0.5f },
        txt, label);

    ImGui::SetCursorScreenPos({ a.x, b.y });
    ImGui::Dummy({ b.x - a.x, 6.f });
    return clicked;
}

// Text input row — used by the ragebot's target-name field.
bool rowText(const char* label, char* buf, size_t bufSize, bool dim = false) {
    Row r = rowBegin(label, ROW_H + BOX_H + 6.f, dim, true);
    ImVec2 a = { r.p.x, r.p.y + ROW_H - 1.f };
    ImVec2 b = { r.right, a.y + BOX_H };
    ImGui::SetCursorScreenPos(a);
    ImGui::PushItemWidth(b.x - a.x);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { 10.f, (BOX_H - ImGui::GetTextLineHeight()) * 0.5f });
    ImGui::PushStyleColor(ImGuiCol_FrameBg,        C_BOX);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, C_BOX_H);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,  C_BOX_H);
    ImGui::PushStyleColor(ImGuiCol_Text,           dim ? C_DIM : C_TEXT);
    ImGui::PushStyleColor(ImGuiCol_Border,         C_GROUP_BRD);
    bool changed = ImGui::InputText("##t", buf, bufSize);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar();
    ImGui::PopItemWidth();
    rowEnd(r);
    return changed;
}

void rowNote(const char* text) {
    ImGui::PushFont(g_fontSmall);
    ImVec2 p = { g_grp.p.x + GROUP_PAD, ImGui::GetCursorScreenPos().y + 2.f };
    ImGui::GetWindowDrawList()->AddText(p, C_MUTED, text);
    ImGui::SetCursorScreenPos({ p.x, p.y + ImGui::GetTextLineHeight() + 6.f });
    ImGui::Dummy({ 0, 0 });
    ImGui::PopFont();
}

// ── Sidebar Icons ─────────────────────────────────────────────────────────────
void iconSkull(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 bg) {
    dl->AddCircleFilled({ c.x, c.y - 2.f }, 9.f, col, 24);
    dl->AddRectFilled({ c.x - 6.f, c.y + 2.f }, { c.x + 6.f, c.y + 10.f }, col, 2.f);
    dl->AddCircleFilled({ c.x - 3.5f, c.y - 3.f }, 2.6f, bg, 12);
    dl->AddCircleFilled({ c.x + 3.5f, c.y - 3.f }, 2.6f, bg, 12);
    dl->AddTriangleFilled({ c.x, c.y + 0.5f }, { c.x - 1.8f, c.y + 3.5f }, { c.x + 1.8f, c.y + 3.5f }, bg);
    dl->AddLine({ c.x - 2.5f, c.y + 6.f }, { c.x - 2.5f, c.y + 10.f }, bg, 1.4f);
    dl->AddLine({ c.x + 2.5f, c.y + 6.f }, { c.x + 2.5f, c.y + 10.f }, bg, 1.4f);
}
void iconEye(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 bg) {
    ImVec2 pts[28];
    for (int i = 0; i < 28; i++) {
        float a = (2.f * 3.14159265f * i) / 28.f;
        pts[i] = { c.x + cosf(a) * 12.f, c.y + sinf(a) * 7.5f };
    }
    dl->AddConvexPolyFilled(pts, 28, col);
    dl->AddCircleFilled(c, 4.2f, bg, 16);
    dl->AddCircleFilled(c, 2.2f, col, 12);
}
void iconLines(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32) {
    for (int i = -1; i <= 1; i++)
        dl->AddRectFilled({ c.x - 11.f, c.y + i * 7.f - 1.5f }, { c.x + 11.f, c.y + i * 7.f + 1.5f }, col, 1.5f);
}
void iconGear(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 bg) {
    for (int i = 0; i < 8; i++) {
        float a = (2.f * 3.14159265f * i) / 8.f;
        dl->AddLine({ c.x + cosf(a) * 6.5f, c.y + sinf(a) * 6.5f }, { c.x + cosf(a) * 11.f, c.y + sinf(a) * 11.f }, col, 3.6f);
    }
    dl->AddCircleFilled(c, 7.8f, col, 24);
    dl->AddCircleFilled(c, 3.2f, bg, 16);
}
void iconFolder(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32) {
    dl->AddRectFilled({ c.x - 11.f, c.y - 9.f }, { c.x - 3.f, c.y - 5.f }, col, 1.8f);
    dl->AddRectFilled({ c.x - 11.f, c.y - 6.f }, { c.x + 11.f, c.y + 9.f }, col, 2.2f);
}
void iconKey(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 bg) {
    // Bow: hollow circle. Blade: horizontal bar with two notches.
    dl->AddCircleFilled({ c.x - 4.f, c.y }, 5.f, col, 20);
    dl->AddCircleFilled({ c.x - 4.f, c.y }, 2.f, bg,  16);
    dl->AddRectFilled({ c.x + 0.5f, c.y - 1.6f }, { c.x + 11.f, c.y + 1.6f }, col, 1.f);
    dl->AddRectFilled({ c.x + 7.f, c.y - 1.6f }, { c.x + 9.f, c.y + 4.f },  col, 1.f);
    dl->AddRectFilled({ c.x + 4.f, c.y - 1.6f }, { c.x + 6.f, c.y + 3.2f }, col, 1.f);
}
// Crosshair-in-ring for RAGE — a target reticle, distinct from the aimbot skull.
void iconCrosshair(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 bg) {
    dl->AddCircle(c, 10.f, col, 28, 1.8f);
    dl->AddCircle(c, 6.f,  col, 22, 1.2f);
    dl->AddLine({ c.x - 12.f, c.y }, { c.x - 4.f,  c.y }, col, 1.6f);
    dl->AddLine({ c.x + 4.f,  c.y }, { c.x + 12.f, c.y }, col, 1.6f);
    dl->AddLine({ c.x, c.y - 12.f }, { c.x, c.y - 4.f  }, col, 1.6f);
    dl->AddLine({ c.x, c.y + 4.f  }, { c.x, c.y + 12.f }, col, 1.6f);
    dl->AddCircleFilled(c, 1.6f, col, 12);
    (void)bg;
}

using IconFn = void(*)(ImDrawList*, ImVec2, ImU32, ImU32);

// ── Main Window Chrome ────────────────────────────────────────────────────────
void drawMainWindow(ImDrawList* dl, ImVec2 p) {
    ImVec2 min_p = p;
    ImVec2 max_p = { p.x + WIN_W, p.y + WIN_H };
    dl->AddRectFilled({ p.x + 2.f, p.y + 3.f }, { max_p.x + 2.f, max_p.y + 3.f },
        IM_COL32(0, 0, 0, 52), WIN_ROUND + 1.f);
    dl->AddRectFilled(min_p, max_p, C_BG_START, WIN_ROUND);
    dl->AddRectFilled({ p.x + 1.f, p.y + 1.f }, { max_p.x - 1.f, p.y + HEADER_H }, C_SIDE, WIN_ROUND - 1.f);
    dl->AddRectFilled({ p.x + 1.f, p.y + HEADER_H - 10.f }, { max_p.x - 1.f, p.y + HEADER_H }, C_SIDE, 0.f);
    dl->AddLine({ p.x + 1.f, p.y + HEADER_H }, { max_p.x - 1.f, p.y + HEADER_H }, C_GROUP_BRD, 1.f);
    dl->AddRect(min_p, max_p, C_GROUP_BRD, WIN_ROUND, 0, 1.f);
}

int topNavigation(ImVec2 wp, const char* const* names, const IconFn* icons, int n, int cur) {
    auto* dl = ImGui::GetWindowDrawList();
    if (ID3D11ShaderResourceView* logo = logoTexture()) {
        const ImTextureID textureId = (ImTextureID)(intptr_t)logo;
        dl->AddImage(textureId, { wp.x + 17.f, wp.y + 14.f }, { wp.x + 43.f, wp.y + 42.f });
    }
    addPurpleGradientText(dl, g_fontHeader, 16.f, { wp.x + 50.f, wp.y + 19.f }, "Byte");
    dl->AddLine({ wp.x + 119.f, wp.y + 11.f }, { wp.x + 119.f, wp.y + HEADER_H - 11.f }, C_GROUP_BRD, 1.f);

    constexpr float itemW = 100.f;
    constexpr float itemH = 36.f;
    constexpr float gap = 5.f;
    constexpr float startX = 132.f;
    const float y = wp.y + (HEADER_H - itemH) * 0.5f;
    for (int i = 0; i < n; i++) {
        ImVec2 ip = { wp.x + startX + i * (itemW + gap), y };
        ImGui::SetCursorScreenPos(ip);
        ImGui::InvisibleButton(names[i], { itemW, itemH });
        if (ImGui::IsItemClicked()) cur = i;
        bool act = (i == cur), hov = ImGui::IsItemHovered();
        ImU32 textCol = act ? C_TEXT : (hov ? C_TEXT : C_MUTED);
        if (act) {
            ImU32 tabBody = lerpCol(C_SIDE_ACT, C_ACCENT_DARK, 0.12f);
            dl->AddRectFilled(ip, { ip.x + itemW, ip.y + itemH }, tabBody, 18.f);
            dl->AddRect(ip, { ip.x + itemW, ip.y + itemH }, withAlpha(C_ACCENT_L, 0.18f), 18.f, 0, 1.f);
        } else if (hov) {
            dl->AddRectFilled(ip, { ip.x + itemW, ip.y + itemH }, C_BOX_H, 18.f);
        }
        icons[i](dl, { ip.x + 17.f, ip.y + itemH * 0.5f }, textCol, act ? C_SIDE_ACT : C_SIDE);
        ImGui::PushFont(g_fontNav);
        dl->AddText({ ip.x + 34.f, ip.y + (itemH - ImGui::GetTextLineHeight()) * 0.5f }, textCol, names[i]);
        ImGui::PopFont();
    }
    return cur;
}

bool beginColumn(const char* id, float w, float h) {
    bool ok = ImGui::BeginChild(id, { w, h }, false, ImGuiWindowFlags_NoBackground);
    g_grp.in = false;
    return ok;
}

void endColumn() {
    groupEnd();
    ImGui::EndChild();
}

} // namespace

// ── Tab Renderers ─────────────────────────────────────────────────────────────
static void tabAimbot(float colW, float colH) {
    auto& a = cfg.aimbot;
    beginColumn("al", colW, colH);
    groupBegin("Aimbot");
    rowCheckKey("Enable aimbot", &a.enabled, &a.hotkey, &a.keyMode);
    rowCombo ("Method",        &a.method,     aimMethodLabels,  IM_ARRAYSIZE(aimMethodLabels),  !a.enabled);
    rowCombo ("Target",        &a.targetType, targetTypeLabels, IM_ARRAYSIZE(targetTypeLabels), !a.enabled);
    rowCombo ("Part",          &a.targetPart, partLabels,       IM_ARRAYSIZE(partLabels),       !a.enabled);
    rowCheck ("Sticky target", &a.sticky, nullptr, !a.enabled);
    rowSlider("Smoothness",    &a.smoothing, 0.1f, 100.f, "%.1f", false, !a.enabled);
    rowSlider("Sensitivity",   &a.sensitivity, 0.1f, 5.f, "%.2f", false, !a.enabled || a.method != 0);
    rowSlider("Field of view", &a.fov, 0.1f, 1000.f, "%.0f", false, !a.enabled);
    rowCheck ("Show FOV circle", &a.fovCircle, a.fovColor, !a.enabled);
    rowCheck ("Knock check",   &a.knockCheck, nullptr, !a.enabled);
    rowCheck ("Visible check", &a.wallCheck, nullptr, !a.enabled);
    rowCheck ("Wallbang",      &a.wallbang,  nullptr, !a.enabled);
    rowSlider("Wallbang rate", &a.wallbangRate, 10.f, 500.f, "%.0fms", true, !a.enabled || !a.wallbang);
    groupEnd();

    groupBegin("Prediction");
    rowCombo ("Math",      &a.predictMethod, predictMethodLabels, IM_ARRAYSIZE(predictMethodLabels), !a.enabled);
    rowSlider("Predict X", &a.predictX, 0.f, 100.f, "%.2f", false, !a.enabled);
    rowSlider("Predict Y", &a.predictY, 0.f, 100.f, "%.2f", false, !a.enabled);
    groupEnd();

    groupBegin("Humanize");
    rowSlider("Easing",       &a.easing, 0.f, 50.f, "%.1f", false, !a.enabled);
    rowCombo ("Easing style", &a.easingStyle, easingStyleLabels, IM_ARRAYSIZE(easingStyleLabels), !a.enabled || a.easing <= 0.f);
    rowSlider("Shake X",      &a.shakeX, 0.f, 50.f, "%.1f", false, !a.enabled);
    rowSlider("Shake Y",      &a.shakeY, 0.f, 50.f, "%.1f", false, !a.enabled);
    rowCheck ("Part distribution", &a.partDistEnabled, nullptr, !a.enabled);
    groupEnd();

    // Per-part shot distribution. Weights are unnormalized — the display
    // shows the *effective* percent (weight / Σ weights) next to each slider
    // so the user can see what "30 / 40 / 30" actually plays out as.
    {
        float sum = 0.f;
        for (int i = 0; i < 16; i++) if (a.partWeights[i] > 0.f) sum += a.partWeights[i];

        char header[64];
        if (sum > 0.f) snprintf(header, sizeof(header), "Part distribution (Σ %.0f)", sum);
        else           snprintf(header, sizeof(header), "Part distribution");
        groupBegin(header);
        bool dim = !a.enabled || !a.partDistEnabled;
        rowSlider("Roll rate", &a.partRollRate, 0.f, 500.f, "%.0fms", true, dim);
        for (int i = 0; i < 16; i++) {
            char label[48];
            if (sum > 0.f && a.partWeights[i] > 0.f)
                snprintf(label, sizeof(label), "%s  (%.0f%%)", partLabels[i], 100.f * a.partWeights[i] / sum);
            else
                snprintf(label, sizeof(label), "%s", partLabels[i]);
            rowSlider(label, &a.partWeights[i], 0.f, 100.f, "%.0f", true, dim);
        }
        groupEnd();
    }
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    auto& s = cfg.silentAim;
    auto& t = cfg.triggerbot;
    beginColumn("ar", colW, colH);
    groupBegin("Silent aim");
    rowCheckKey("Enable silent aim", &s.enabled, &s.hotkey, &s.keyMode);
    rowCombo ("Method",        &s.method,   silentMethodLabels, IM_ARRAYSIZE(silentMethodLabels), !s.enabled);
    rowCombo ("Part",          &s.partMode, silentPartLabels,   IM_ARRAYSIZE(silentPartLabels),   !s.enabled || s.partDistEnabled);
    rowSlider("Field of view", &s.fov, 0.1f, 1000.f, "%.0f", false, !s.enabled);
    rowCheck ("Show FOV circle", &s.fovCircle, s.fovColor, !s.enabled);
    rowCheck ("Wall check (raycast)", &s.wallCheck, nullptr, !s.enabled);
    rowSlider("Predict X",     &s.predictX, 0.f, 100.f, "%.2f", false, !s.enabled);
    rowSlider("Predict Y",     &s.predictY, 0.f, 100.f, "%.2f", false, !s.enabled);
    rowCheck ("Part distribution", &s.partDistEnabled, nullptr, !s.enabled);
    groupEnd();

    // Same shape as aimbot's distribution — a per-shot weighted roll that
    // overrides the "Part" combo above when enabled.
    {
        float sum = 0.f;
        for (int i = 0; i < 16; i++) if (s.partWeights[i] > 0.f) sum += s.partWeights[i];

        char header[64];
        if (sum > 0.f) snprintf(header, sizeof(header), "Silent part distribution (Σ %.0f)", sum);
        else           snprintf(header, sizeof(header), "Silent part distribution");
        groupBegin(header);
        bool dim = !s.enabled || !s.partDistEnabled;
        rowSlider("Roll rate", &s.partRollRate, 0.f, 500.f, "%.0fms", true, dim);
        for (int i = 0; i < 16; i++) {
            char label[48];
            if (sum > 0.f && s.partWeights[i] > 0.f)
                snprintf(label, sizeof(label), "%s  (%.0f%%)", partLabels[i], 100.f * s.partWeights[i] / sum);
            else
                snprintf(label, sizeof(label), "%s", partLabels[i]);
            rowSlider(label, &s.partWeights[i], 0.f, 100.f, "%.0f", true, dim);
        }
        groupEnd();
    }

    groupBegin("Triggerbot");
    rowCheckKey("Enable triggerbot", &t.enabled, &t.hotkey, &t.type);
    rowCheck ("Knife check",   &t.knifeCheck, nullptr, !t.enabled);
    rowCheck ("Show hitbox",   &t.showHitbox, nullptr, !t.enabled);
    rowCombo ("Fire key",      &t.fireKey, fireKeyLabels, IM_ARRAYSIZE(fireKeyLabels), !t.enabled);
    if (t.fireKey == 3) rowKey("Custom fire key", &t.customFireKey, !t.enabled);
    rowSlider("Interval",      &t.fireRate, 0.f, 50.f, "%.0fms", true, !t.enabled);
    rowSlider("Hitbox X",      &t.hitboxX, 0.1f, 20.f, "%.2f", false, !t.enabled);
    rowSlider("Hitbox Y",      &t.hitboxY, 0.1f, 20.f, "%.2f", false, !t.enabled);
    rowSlider("Predict X",     &t.predictX, 0.f, 100.f, "%.2f", false, !t.enabled);
    rowSlider("Predict Y",     &t.predictY, 0.f, 100.f, "%.2f", false, !t.enabled);
    groupEnd();
    endColumn();
}

static void tabVisuals(float colW, float colH) {
    auto& e = cfg.esp;
    beginColumn("vl", colW, colH);
    groupBegin("Enemies");
    rowCheck ("Enable",          &e.enabled);
    rowSlider("Render distance", &e.maxDistance, 50.f, 10000.f, "%.0fM", true, !e.enabled);
    rowCheck ("Box",             &e.box, e.boxColor, !e.enabled);
    rowCombo ("Box style",       &e.boxStyle, boxStyleLabels, IM_ARRAYSIZE(boxStyleLabels), !e.enabled || !e.box);
    rowSlider("Box thickness",   &e.boxThickness, 0.5f, 5.f, "%.1f", false, !e.enabled || !e.box);
    rowCheck ("Box glow",        &e.boxGlow, nullptr, !e.enabled || !e.box);
    rowCheck ("Box fill",        &e.filled, nullptr, !e.enabled || !e.box);
    rowCheck ("Name",            &e.name, e.nameColor, !e.enabled);
    rowCheck ("Distance",        &e.distance, nullptr, !e.enabled);
    rowCheck ("Health bar",      &e.health, nullptr, !e.enabled);
    rowCheck ("Health text",     &e.healthText, nullptr, !e.enabled || !e.health);
    rowCheck ("Skeleton",        &e.skeleton, e.skeletonColor, !e.enabled);
    groupEnd();
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    beginColumn("vr", colW, colH);
    groupBegin("ESP Preview");
    {
        const float previewH = 222.f;
        const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
        const float canvasW = g_grp.w - GROUP_PAD * 2.f;
        const ImVec2 canvasMax = { canvasMin.x + canvasW, canvasMin.y + previewH };
        ImGui::InvisibleButton("##esp-preview", { canvasW, previewH });

        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(canvasMin, canvasMax, C_BG_START, 14.f);
        draw->AddRect(canvasMin, canvasMax, C_GROUP_BRD, 14.f, 0, 1.f);

        const float centerX = (canvasMin.x + canvasMax.x) * 0.5f;
        const float frameW = 112.f, frameH = 164.f;
        const float frameX = centerX - frameW * 0.5f;
        const float frameY = canvasMin.y + 30.f;
        const ImVec2 frameMin = { frameX, frameY };
        const ImVec2 frameMax = { frameX + frameW, frameY + frameH };

        // Optional snapline preview, drawn behind the avatar and ESP frame.
        if (e.snaplines) {
            float startY = canvasMax.y - 4.f;
            if (e.snaplineOrigin == 0) startY = canvasMin.y + 4.f;
            else if (e.snaplineOrigin == 1) startY = (canvasMin.y + canvasMax.y) * 0.5f;
            ImU32 snap = ImGui::ColorConvertFloat4ToU32({ e.snaplineColor[0], e.snaplineColor[1], e.snaplineColor[2], e.snaplineColor[3] });
            draw->AddLine({ canvasMin.x + canvasW - 18.f, startY }, { centerX, frameMax.y - 4.f }, snap, 1.5f);
        }

        if (e.box && e.filled)
            draw->AddRectFilled(frameMin, frameMax, withAlpha(ImGui::ColorConvertFloat4ToU32({ e.boxColor[0], e.boxColor[1], e.boxColor[2], 1.f }), 0.12f));

        // Use the saved account id, and capture it automatically when the game is available.
        // The request runs asynchronously; WIC decoding and GPU upload happen here
        // on the render thread once the downloaded PNG is ready.
        uint64_t userId = cfg.avatarUserId;
        if (rbx.localPlayer) {
            uint64_t liveUserId = mem.read<uint64_t>(rbx.localPlayer + Offsets::Player::UserId);
            if (liveUserId && liveUserId != cfg.avatarUserId) {
                cfg.avatarUserId = liveUserId;
                Settings::save();
            }
            if (liveUserId) userId = liveUserId;
        }
        if (ID3D11ShaderResourceView* avatar = avatarTexture(userId)) {
            draw->AddImage((ImTextureID)(intptr_t)avatar, frameMin, frameMax);
        } else if (userId) {
            const char* loading = "Loading avatar...";
            bool failed = false;
            { std::lock_guard<std::mutex> lock(g_avatar.mutex); failed = g_avatar.failed; }
            if (failed) loading = "Avatar unavailable";
            ImVec2 loadingSize = ImGui::CalcTextSize(loading);
            draw->AddText({ centerX - loadingSize.x * 0.5f, frameY + frameH * 0.5f - loadingSize.y * 0.5f }, C_MUTED, loading);
        } else {
            const char* waiting = "Avatar loads when Roblox account is detected";
            ImVec2 waitingSize = ImGui::CalcTextSize(waiting);
            draw->AddText({ centerX - waitingSize.x * 0.5f, frameY + frameH * 0.5f - waitingSize.y * 0.5f }, C_MUTED, waiting);
        }

        if (e.skeleton) {
            ImU32 bone = ImGui::ColorConvertFloat4ToU32({ e.skeletonColor[0], e.skeletonColor[1], e.skeletonColor[2], e.skeletonColor[3] });
            const ImVec2 neck = { centerX, frameY + frameH * 0.31f }, chest = { centerX, frameY + frameH * 0.52f }, hips = { centerX, frameY + frameH * 0.68f };
            draw->AddLine(neck, chest, bone, 1.5f);
            draw->AddLine({ centerX - 36.f, frameY + frameH * 0.39f }, { centerX + 36.f, frameY + frameH * 0.39f }, bone, 1.5f);
            draw->AddLine(chest, hips, bone, 1.5f);
            draw->AddLine(hips, { centerX - 18.f, frameY + frameH * 0.9f }, bone, 1.5f);
            draw->AddLine(hips, { centerX + 18.f, frameY + frameH * 0.9f }, bone, 1.5f);
        }

        if (e.box) {
            ImU32 box = ImGui::ColorConvertFloat4ToU32({ e.boxColor[0], e.boxColor[1], e.boxColor[2], e.boxColor[3] });
            float thickness = std::max(1.f, e.boxThickness);
            if (e.boxGlow) draw->AddRect(frameMin, frameMax, withAlpha(box, 0.20f), 0.f, 0, thickness + 3.f);
            if (e.boxStyle == 0) {
                draw->AddRect(frameMin, frameMax, box, 0.f, 0, thickness);
            } else {
                const float corner = 18.f;
                auto cornerLine = [&](float x, float y, float dx, float dy) {
                    draw->AddLine({ x, y }, { x + dx, y }, box, thickness);
                    draw->AddLine({ x, y }, { x, y + dy }, box, thickness);
                };
                cornerLine(frameMin.x, frameMin.y, corner, corner);
                cornerLine(frameMax.x, frameMin.y, -corner, corner);
                cornerLine(frameMin.x, frameMax.y, corner, -corner);
                cornerLine(frameMax.x, frameMax.y, -corner, -corner);
            }
        }

        if (e.name) {
            const char* previewName = "Player";
            ImU32 nameColor = ImGui::ColorConvertFloat4ToU32({ e.nameColor[0], e.nameColor[1], e.nameColor[2], e.nameColor[3] });
            ImVec2 textSize = ImGui::CalcTextSize(previewName);
            draw->AddText({ centerX - textSize.x * 0.5f, canvasMin.y + 7.f }, nameColor, previewName);
        }
        if (e.health) {
            const float barTop = frameY + 35.f, barBottom = frameY + 137.f;
            draw->AddRectFilled({ frameX - 9.f, barTop }, { frameX - 5.f, barBottom }, C_TRACK, 2.f);
            draw->AddRectFilled({ frameX - 9.f, barTop + (barBottom - barTop) * 0.15f }, { frameX - 5.f, barBottom }, IM_COL32(91, 190, 126, 255), 2.f);
            if (e.healthText) draw->AddText({ frameX - 28.f, barTop - 3.f }, C_TEXT, "85");
        }
        if (e.distance) {
            const char* distanceText = "24 studs";
            ImVec2 textSize = ImGui::CalcTextSize(distanceText);
            draw->AddText({ centerX - textSize.x * 0.5f, frameMax.y + 7.f }, C_MUTED, distanceText);
        }
    }
    groupEnd();

    groupBegin("Snaplines");
    rowCheck("Enable", &e.snaplines, e.snaplineColor, !e.enabled);
    rowCombo("Origin", &e.snaplineOrigin, snaplineOrigins, IM_ARRAYSIZE(snaplineOrigins), !e.enabled || !e.snaplines);
    groupEnd();

    groupBegin("Overlays");
    rowCheck("Aimbot FOV circle",     &cfg.aimbot.fovCircle,    cfg.aimbot.fovColor,    !cfg.aimbot.enabled);
    rowCheck("Silent aim FOV circle", &cfg.silentAim.fovCircle, cfg.silentAim.fovColor, !cfg.silentAim.enabled);
    rowCheck("Triggerbot hitbox",     &cfg.triggerbot.showHitbox, nullptr, !cfg.triggerbot.enabled);
    groupEnd();
    endColumn();
}

static void tabOther(float colW, float colH) {
    beginColumn("ol", colW, colH);
    groupBegin("Movement");
    rowCheck ("Speed walk", &cfg.misc.speedWalk);
    // Roblox's default WalkSpeed is 16. Most PvP games server-validate
    // roughly 2–3× that (~30–50) before snap-back kicks in; a handful of
    // titles tolerate more. 500 gives headroom for casual games, but past
    // ~50–100 you're rolling the dice on server anti-cheat.
    rowSlider("Walk speed", &cfg.misc.walkSpeed, 1.f, 500.f, "%.0f", true, !cfg.misc.speedWalk);
    rowCheck ("Fly",        &cfg.misc.fly);
    rowKey("Toggle ascent", &cfg.misc.flyUpKey);
    rowKey("Toggle descent", &cfg.misc.flyDownKey);
    // Same range as walk speed for parity — 5 = crawl (pixel-precise),
    // 20 = jog, 50 = sprint, 100+ = launch-off-map territory in tight maps.
    // 500 is the same effective ceiling as walk speed above.
    rowSlider("Fly speed",  &cfg.misc.flySpeed, 5.f, 500.f, "%.0f", true, !cfg.misc.fly);
    rowNote("WASD move | hold Space up | bind toggles ascent/descent | Ctrl boost");
    rowCheck ("FOV changer", &cfg.misc.fovChanger);
    rowSlider("Custom FOV",  &cfg.misc.customFov, 30.f, 140.f, "%.0f", true, !cfg.misc.fovChanger);
    rowCheck ("Noclip",        &cfg.misc.noclip);
    rowCheck ("Infinite jump", &cfg.misc.infJump);
    rowNote("Hold Space to jump again while airborne");
    groupEnd();
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    beginColumn("or", colW, colH);
    groupBegin("Mouse");
    rowCheckKey("Mouse lock", &cfg.mouseLock.enabled, &cfg.mouseLock.hotkey);
    groupEnd();
    endColumn();
}

static void tabSettings(float colW, float colH) {
    beginColumn("sl", colW, colH);
    groupBegin("Targeting");
    rowCheck("Team check",  &cfg.teamCheck);
    rowCheck("Alive check", &cfg.aliveCheck);
    groupEnd();

    groupBegin("Render");
    rowCheck ("VSync",        &cfg.vsync);
    rowSlider("FPS cap",      &cfg.fpsCap, 30.f, 1000.f, "%.0f", true, cfg.vsync);
    rowCheck ("Stream proof", &cfg.streamProof);
    groupEnd();
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    beginColumn("sr", colW, colH);
    groupBegin("Menu Customization");
    rowColor("Accent color", cfg.menuAccent);
    rowColor("Gradient color", cfg.menuBgGradient);
    rowCheck("Snow particles", &cfg.snowEffect);
    rowKey  ("Menu key", &cfg.menuKey);
    rowNote ("Right-click a key to clear it. ESC cancels capture.");
    groupEnd();
    endColumn();
}

static void tabConfigs(float colW, float colH) {
    static const char* status = nullptr;
    static DWORD statusAt = 0;

    beginColumn("cl", colW, colH);
    groupBegin("Config");
    if (rowButton("Save"))              { status = Settings::save() ? "Saved."  : "Save failed."; statusAt = GetTickCount(); }
    if (rowButton("Load"))              { status = Settings::load() ? "Loaded." : "Nothing to load."; statusAt = GetTickCount(); }
    if (rowButton("Reset to defaults")) { Settings::reset(); status = "Defaults restored."; statusAt = GetTickCount(); }
    if (status && GetTickCount() - statusAt < 2500) rowNote(status);
    groupEnd();
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    beginColumn("cr", colW, colH);
    groupBegin("Location");
    rowNote("%APPDATA%\\Byte\\config.ini");
    rowNote("Saved automatically on exit.");
    groupEnd();
    endColumn();
}

// ── Ragebot Tab ───────────────────────────────────────────────────────────────
static void tabRage(float colW, float colH) {
    auto& r = cfg.rage;

    beginColumn("rgl", colW, colH);
    groupBegin("Target");
    rowCheck("Enable ragebot",   &r.enabled);
    rowText ("Name (partial)",   r.targetName, sizeof(r.targetName), !r.enabled);
    rowKey  ("Lock in-view key", &r.lockKey,   !r.enabled);
    // Hold = while held, re-picks nearest-to-crosshair every frame + drops on release.
    // Toggle = press picks target; re-pressing on same target clears the lock.
    rowCombo("Lock key mode", &r.lockKeyMode, keyModeLabels, IM_ARRAYSIZE(keyModeLabels), !r.enabled);
    rowNote ("Press the lock key while pointing at someone to hard-lock them.");
    rowNote ("Type a name to lock by username substring (case-insensitive).");
    groupEnd();

    groupBegin("Behavior");
    rowCheck ("Strafe fly (orbit target)", &r.strafeFly,   nullptr, !r.enabled);
    rowSlider("Strafe radius",             &r.strafeRadius, 3.f, 40.f, "%.1fm", false, !r.enabled || !r.strafeFly);
    rowSlider("Strafe speed",              &r.strafeSpeed,  0.5f, 12.f, "%.1frad/s", false, !r.enabled || !r.strafeFly);
    rowSlider("Vertical offset",           &r.verticalBias, -10.f, 20.f, "%.1fm", false, !r.enabled || !r.strafeFly);
    groupEnd();
    endColumn();

    ImGui::SameLine(0, COL_GAP);

    beginColumn("rgr", colW, colH);
    groupBegin("Fire");
    rowSlider("Fire interval", &r.fireRate, 10.f, 500.f, "%.0fms", true, !r.enabled);
    rowCheck ("Auto-relock (survive respawn)", &r.autoRelock, nullptr, !r.enabled);
    rowNote ("Fire interval is how often we click LMB. 60 ms ≈ 16 shots/sec.");
    rowNote ("Auto-relock keeps firing across their respawn cooldown so damage");
    rowNote ("lands the instant invulnerability drops.");
    groupEnd();

    groupBegin("Status");
    char buf[160];
    if (rage.targetInstance) {
        const char* who = !rage.targetName.empty() ? rage.targetName.c_str() : "(resolving...)";
        snprintf(buf, sizeof(buf), "Locked → %s", who);
    } else if (!rage.lastTargetName.empty()) {
        snprintf(buf, sizeof(buf), "No target (last: %s)", rage.lastTargetName.c_str());
    } else {
        snprintf(buf, sizeof(buf), "No target locked");
    }
    rowNote(buf);
    if (rowButton("Clear target")) {
        rage.targetInstance = 0;
        rage.targetName.clear();
    }
    groupEnd();
    endColumn();
}

// ── Keybinds Tab ──────────────────────────────────────────────────────────────
//  Layout:
//    Left column:  Feature Hotkeys (aimbot / silent / trigger / mouse-lock
//                  activation keys) + first half of toggle bindings.
//    Right column: second half of toggle bindings.
//  Both feature hotkeys AND toggle bindings live here so the tab is a single
//  place to see every key in use; the inline chips in the AIMBOT tab remain
//  as a quick shortcut.

// Row for a "feature hotkey" — the key that activates the feature while
// held/toggled, as opposed to a toggle binding that flips its enabled bool.
// mode may be null (mouse lock has no per-key mode; the row shows a static "Toggle").
static void rowFeatureHotkey(const char* label, bool* enabled, int* key, int* mode) {
    Row r = rowBegin(label, ROW_H, false);
    bool on = enabled && *enabled;

    float chipW = keyChipWidth(*key);
    place(r, chipW, 20.f);
    keybind("##fh_k", key, false);

    const char* modeLabel = mode ? ((*mode == 0) ? "Hold" : "Toggle") : "Toggle";
    ImGui::PushFont(g_fontSmall);
    ImVec2 mts = ImGui::CalcTextSize(modeLabel);
    ImGui::PopFont();
    float mw = mts.x + 14.f;
    place(r, mw, 20.f);
    {
        ImVec2 mp = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##fh_m", { mw, 20.f });
        if (mode && ImGui::IsItemClicked()) *mode = 1 - *mode;
        auto* dl = ImGui::GetWindowDrawList();
        ImU32 bg = (mode && ImGui::IsItemHovered()) ? C_BOX_H : C_BOX;
        dl->AddRectFilled(mp, { mp.x + mw, mp.y + 20.f }, bg, 13.f);
        dl->AddRect(mp, { mp.x + mw, mp.y + 20.f }, C_GROUP_BRD, 13.f, 0, 1.2f);
        ImGui::PushFont(g_fontSmall);
        ImU32 mCol = (!mode) ? C_MUTED
                             : ((*mode == 0) ? IM_COL32(255, 180, 100, 255) : C_ACCENT_L);
        dl->AddText({ mp.x + (mw - mts.x) * 0.5f, mp.y + (20.f - mts.y) * 0.5f }, mCol, modeLabel);
        ImGui::PopFont();
    }

    // State dot: whether the feature itself is currently enabled.
    {
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(
            { r.right - 4.f, r.p.y + ROW_H * 0.5f + 0.5f },
            3.5f,
            on ? IM_COL32(80, 230, 140, 255) : IM_COL32(120, 120, 140, 180),
            14);
    }
    rowEnd(r);
}

static void tabKeybinds(float colW, float colH) {
    static const int LEFT[]  = {
        Bindings::F_ESP, Bindings::F_ESP_BOX, Bindings::F_ESP_NAME,
        Bindings::F_ESP_HEALTH, Bindings::F_ESP_SKELETON,
        Bindings::F_ESP_SNAPLINES, Bindings::F_ESP_DISTANCE,
        -1,  // group break sentinel
        Bindings::F_AIMBOT_ENABLED,
        Bindings::F_AIMBOT_FOV_CIRCLE, Bindings::F_AIMBOT_WALL_CHECK,
        Bindings::F_SILENT_ENABLED, Bindings::F_SILENT_FOV_CIRCLE,
        Bindings::F_SILENT_WALL_CHECK, Bindings::F_TRIGGER_HITBOX,
    };
    static const int RIGHT[] = {
        Bindings::F_FLY, Bindings::F_INFJUMP, Bindings::F_SPEEDWALK,
        Bindings::F_NOCLIP, Bindings::F_FOVCHANGER,
        -1,
        Bindings::F_TEAM_CHECK, Bindings::F_ALIVE_CHECK,
        Bindings::F_STREAMPROOF, Bindings::F_SNOW_EFFECT,
    };

    auto renderCol = [&](const char* colId, const int* ids, int n, bool leftCol) {
        beginColumn(colId, colW, colH);

        // Left column starts with the feature-activation hotkeys (aimbot,
        // silent, triggerbot, mouse lock). These are the same keys shown on
        // the AIMBOT tab; putting them here too means one place to see every
        // keybind in the app.
        if (leftCol) {
            groupBegin("Feature Hotkeys");
            rowFeatureHotkey("Aimbot",     &cfg.aimbot.enabled,     &cfg.aimbot.hotkey,     &cfg.aimbot.keyMode);
            rowFeatureHotkey("Silent aim", &cfg.silentAim.enabled,  &cfg.silentAim.hotkey,  &cfg.silentAim.keyMode);
            rowFeatureHotkey("Triggerbot", &cfg.triggerbot.enabled, &cfg.triggerbot.hotkey, &cfg.triggerbot.type);
            rowFeatureHotkey("Mouse lock", &cfg.mouseLock.enabled,  &cfg.mouseLock.hotkey,  nullptr);
            rowNote("These fire the feature. Right-click a key to clear.");
            groupEnd();
        }

        // Track which group we're in so we can open/close groupBegin/End.
        const char* curGroup = nullptr;
        for (int i = 0; i < n; ++i) {
            int id = ids[i];
            if (id < 0) {                       // sentinel = "break group"
                if (curGroup) { groupEnd(); curGroup = nullptr; }
                continue;
            }
            const char* g = Bindings::featureGroup(id);
            if (g != curGroup) {
                if (curGroup) groupEnd();
                groupBegin(g);
                curGroup = g;
            }

            int* slot = Bindings::keySlot(id);
            bool* b   = Bindings::featureBool(id);
            bool  on  = b && *b;

            // Row layout: [label]  [state dot]  [mode chip]  [key chip]
            Row r = rowBegin(Bindings::featureName(id), ROW_H, false);
            int* mode = Bindings::modeSlot(id);

            // Rightmost: key chip (placed first because `place` walks leftward).
            float chipW = keyChipWidth(*slot);
            place(r, chipW, 20.f);
            keybind("##k", slot, false);

            // Left of that: mode chip. Click to cycle Hold ↔ Toggle.
            const char* modeLabel = (*mode == 0) ? "Hold" : "Toggle";
            ImGui::PushFont(g_fontSmall);
            ImVec2 mts = ImGui::CalcTextSize(modeLabel);
            ImGui::PopFont();
            float mw = mts.x + 14.f;
            place(r, mw, 20.f);
            {
                ImVec2 mp = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##m", { mw, 20.f });
                if (ImGui::IsItemClicked()) *mode = 1 - *mode;
                auto* dl2 = ImGui::GetWindowDrawList();
                ImU32 bg = ImGui::IsItemHovered() ? C_BOX_H : C_BOX;
                dl2->AddRectFilled(mp, { mp.x + mw, mp.y + 20.f }, bg, 13.f);
                dl2->AddRect(mp, { mp.x + mw, mp.y + 20.f }, C_GROUP_BRD, 13.f, 0, 1.2f);
                ImGui::PushFont(g_fontSmall);
                // Hold = warm amber, Toggle = accent — makes the two modes visually distinct.
                ImU32 modeCol = (*mode == 0)
                    ? IM_COL32(255, 180, 100, 255)
                    : C_ACCENT_L;
                dl2->AddText({ mp.x + (mw - mts.x) * 0.5f, mp.y + (20.f - mts.y) * 0.5f },
                    modeCol, modeLabel);
                ImGui::PopFont();
            }

            // State dot: sits at the current r.right (just left of the mode chip).
            {
                auto* dl = ImGui::GetWindowDrawList();
                dl->AddCircleFilled(
                    { r.right - 4.f, r.p.y + ROW_H * 0.5f + 0.5f },
                    3.5f,
                    on ? IM_COL32(80, 230, 140, 255) : IM_COL32(120, 120, 140, 180),
                    14);
            }
            rowEnd(r);
        }
        if (curGroup) groupEnd();

        // Panel controls sit only in the left column so the layout stays balanced.
        if (leftCol) {
            groupBegin("Keybinds Panel");
            rowCheck("Show on-screen panel", &cfg.bindings.panelVisible);
            rowKey  ("Panel toggle (Ctrl+key)", &cfg.bindings.panelKey);
            rowNote ("Panel toggle needs Ctrl held. Right-click a key to clear it.");
            groupEnd();
        }
        endColumn();
    };

    renderCol("kl", LEFT,  IM_ARRAYSIZE(LEFT),  true);
    ImGui::SameLine(0, COL_GAP);
    renderCol("kr", RIGHT, IM_ARRAYSIZE(RIGHT), false);
}

// ── Public Interface ──────────────────────────────────────────────────────────
void Menu::style() {
    auto& io = ImGui::GetIO();
    io.Fonts->Clear();

    ImFontConfig fc;
    fc.OversampleH = 3;
    fc.OversampleV = 2;

    auto fontPath = [](const char* file) {
        char module[MAX_PATH]{};
        DWORD length = GetModuleFileNameA(nullptr, module, MAX_PATH);
        std::string path = length ? std::string(module, length) : std::string{};
        const size_t slash = path.find_last_of("\\/");
        if (slash != std::string::npos) path.resize(slash + 1);
        path += "assets\\fonts\\";
        path += file;
        return path;
    };
    const std::string geist = fontPath("Geist-Regular.ttf");
    const std::string geistSemiBold = fontPath("Geist-SemiBold.ttf");
    const char* segoe  = "C:\\Windows\\Fonts\\segoeui.ttf";
    const char* segoeB = "C:\\Windows\\Fonts\\segoeuib.ttf";
    const char* segoeS = "C:\\Windows\\Fonts\\seguisb.ttf";

    ImFont* espFont = io.Fonts->AddFontFromFileTTF(geist.c_str(), 14.f, &fc);
    if (!espFont) espFont = io.Fonts->AddFontDefault();

    g_fontLabel = io.Fonts->AddFontFromFileTTF(geist.c_str(), 13.5f, &fc);
    if (!g_fontLabel) g_fontLabel = io.Fonts->AddFontFromFileTTF(segoe, 13.5f, &fc);
    if (!g_fontLabel) g_fontLabel = espFont;

    g_fontTitle = io.Fonts->AddFontFromFileTTF(geistSemiBold.c_str(), 13.5f, &fc);
    if (!g_fontTitle) g_fontTitle = io.Fonts->AddFontFromFileTTF(segoeS, 13.5f, &fc);
    if (!g_fontTitle) g_fontTitle = g_fontLabel;

    g_fontNav = io.Fonts->AddFontFromFileTTF(geistSemiBold.c_str(), 10.f, &fc);
    if (!g_fontNav) g_fontNav = io.Fonts->AddFontFromFileTTF(segoeB, 10.f, &fc);
    if (!g_fontNav) g_fontNav = g_fontLabel;

    g_fontSmall = io.Fonts->AddFontFromFileTTF(geist.c_str(), 11.5f, &fc);
    if (!g_fontSmall) g_fontSmall = io.Fonts->AddFontFromFileTTF(segoe, 11.5f, &fc);
    if (!g_fontSmall) g_fontSmall = g_fontLabel;

    g_fontHeader = io.Fonts->AddFontFromFileTTF(geistSemiBold.c_str(), 16.f, &fc);
    if (!g_fontHeader) g_fontHeader = io.Fonts->AddFontFromFileTTF(segoeB, 16.f, &fc);
    if (!g_fontHeader) g_fontHeader = g_fontTitle;

    io.FontDefault = espFont;
    overlay.fontEspSmall = g_fontSmall;

    auto& s = ImGui::GetStyle();
    auto& c = s.Colors;

    s.WindowRounding    = 0.f;
    s.WindowBorderSize  = 0.f;
    s.WindowPadding     = { 0, 0 };
    s.PopupRounding     = 16.f;
    s.PopupBorderSize   = 1.f;
    s.ChildRounding     = 19.f;
    s.FrameRounding     = 14.f;
    s.FramePadding      = { 8, 4 };
    s.GrabRounding      = 14.f;
    s.ItemSpacing       = { 8, 6 };
    s.ScrollbarSize     = 5.f;
    s.ScrollbarRounding = 10.f;
    s.TabRounding       = 15.f;

    c[ImGuiCol_WindowBg]            = { 0, 0, 0, 0 };
    c[ImGuiCol_ChildBg]             = { 0, 0, 0, 0 };
    c[ImGuiCol_PopupBg]             = ImGui::ColorConvertU32ToFloat4(C_GROUP);
    c[ImGuiCol_Border]              = ImGui::ColorConvertU32ToFloat4(C_GROUP_BRD);
    c[ImGuiCol_Text]                = ImGui::ColorConvertU32ToFloat4(C_TEXT);
    c[ImGuiCol_TextDisabled]        = ImGui::ColorConvertU32ToFloat4(C_MUTED);
    c[ImGuiCol_FrameBg]             = ImGui::ColorConvertU32ToFloat4(C_BOX);
    c[ImGuiCol_FrameBgHovered]      = ImGui::ColorConvertU32ToFloat4(C_BOX_H);
    c[ImGuiCol_FrameBgActive]       = ImGui::ColorConvertU32ToFloat4(C_BOX_H);
    c[ImGuiCol_ScrollbarBg]         = { 0, 0, 0, 0 };
    c[ImGuiCol_ScrollbarGrab]       = { 1.f, 1.f, 1.f, 0.12f };
    c[ImGuiCol_ScrollbarGrabHovered]= { 1.f, 1.f, 1.f, 0.20f };
    c[ImGuiCol_ScrollbarGrabActive] = { 1.f, 1.f, 1.f, 0.28f };
    c[ImGuiCol_SliderGrab]          = ImGui::ColorConvertU32ToFloat4(C_ACCENT);
    c[ImGuiCol_SliderGrabActive]    = ImGui::ColorConvertU32ToFloat4(C_ACCENT);
    c[ImGuiCol_Button]              = ImGui::ColorConvertU32ToFloat4(C_ACCENT_DARK);
    c[ImGuiCol_ButtonHovered]       = ImGui::ColorConvertU32ToFloat4(C_ACCENT);
    c[ImGuiCol_ButtonActive]        = ImGui::ColorConvertU32ToFloat4(C_ACCENT_L);

    auto& typography = UI::Theme::Get().MutableTypography();
    typography.Heading = g_fontHeader;
    typography.Body = g_fontLabel;
    typography.BodyMedium = g_fontTitle;
    typography.Small = g_fontSmall;
    g_byteMainMenu.Initialize(overlay.device);
    g_byteMainMenu.SyncFromConfig();
}

void Menu::update(float deltaSeconds) {
    g_byteMainMenu.SyncFromConfig();
    g_byteMainMenu.Update(deltaSeconds);
    // Keyboard and mouse menu keys are toggled in main.cpp; only a gamepad
    // bind relies on the screen's own request.
    if (g_byteMainMenu.ConsumeToggleRequest() && g_byteMainMenu.UsesGamepadMenuButton()) {
        overlay.menuOpen = !overlay.menuOpen;
        if (!overlay.menuOpen) cancelCapture();
    }
    g_byteMainMenu.SyncToConfig();
}

void Menu::cancelCapture() {
    g_byteMainMenu.CancelCaptures();
}

void Menu::render() {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(overlay.width),
        static_cast<float>(overlay.height)), ImGuiCond_Always);
    constexpr ImGuiWindowFlags canvasFlags = ImGuiWindowFlags_NoTitleBar
        | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("##byte_main_menu_canvas", nullptr, canvasFlags);
    g_byteMainMenu.Draw(ImVec2(0.0f, 0.0f),
        ImVec2(static_cast<float>(overlay.width), static_cast<float>(overlay.height)));
    ImGui::End();
    g_byteMainMenu.SyncToConfig();
}
void Menu::fovCircles() {
    auto* draw = ImGui::GetBackgroundDrawList();
    float cx = overlay.width / 2.f;
    float cy = overlay.height / 2.f;

    if (cfg.aimbot.method == 0 && !overlay.menuOpen) {
        auto inBounds = [](Vec2 m) {
            return m.x >= 0.f && m.y >= 0.f && m.x <= overlay.width && m.y <= overlay.height;
        };
        Vec2 m = rbx.mousePos();
        if (!inBounds(m)) {
            ImVec2 im = ImGui::GetIO().MousePos;
            m = { im.x, im.y };
        }
        if (inBounds(m)) { cx = m.x; cy = m.y; }
    }

    auto ring = [&](float radius, const float* col4) {
        ImU32 col = ImGui::ColorConvertFloat4ToU32({ col4[0], col4[1], col4[2], col4[3] });
        draw->AddCircle({ cx, cy }, radius, IM_COL32(0, 0, 0, 120), 96, 3.f);
        draw->AddCircle({ cx, cy }, radius, col, 96, 1.5f);
    };

    if (cfg.aimbot.enabled    && cfg.aimbot.fovCircle)    ring(cfg.aimbot.fov,    cfg.aimbot.fovColor);
    if (cfg.silentAim.enabled && cfg.silentAim.fovCircle) ring(cfg.silentAim.fov, cfg.silentAim.fovColor);
}
