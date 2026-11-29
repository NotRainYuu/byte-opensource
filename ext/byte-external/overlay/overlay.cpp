#include "overlay/overlay.hpp"
#include "core/config.hpp"
#include "core/memory.hpp"
#include <dwmapi.h>
#include <timeapi.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")

#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Populated in main.cpp at startup with an 8-char lowercase random string.
// Kills the static "ByteOvl" window class signature that a foreign-window
// enumeration could grep for.
extern wchar_t g_overlayClass[9];

// Find Roblox's window by process ID. Enumerating windows and matching by
// PID is dramatically more robust than FindWindowW(nullptr, L"Roblox") —
// Roblox has shipped builds with a trailing space, a different title, and
// occasionally two windows (a splash + the main). Matching PID always lands
// on the process we're already attached to. Only accepts top-level visible
// windows so we don't grab a hidden tooltip / splash.
static HWND findRobloxWindowByPid(DWORD pid) {
    struct S { DWORD pid; HWND best; RECT bestRc; } s{ pid, nullptr, {} };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* s = reinterpret_cast<S*>(lp);
        if (!s->pid) return TRUE;
        DWORD wpid = 0;
        GetWindowThreadProcessId(h, &wpid);
        if (wpid != s->pid) return TRUE;
        if (!IsWindowVisible(h))  return TRUE;
        if (GetWindow(h, GW_OWNER)) return TRUE;   // skip owned popups
        RECT rc;
        if (!GetClientRect(h, &rc)) return TRUE;
        LONG area = (rc.right - rc.left) * (rc.bottom - rc.top);
        LONG bestArea = (s->bestRc.right - s->bestRc.left) * (s->bestRc.bottom - s->bestRc.top);
        if (!s->best || area > bestArea) { s->best = h; s->bestRc = rc; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&s));
    return s.best;
}

// the game renders into the client area only, never the title bar / borders
static bool clientRectOnScreen(HWND h, RECT& out) {
    RECT c;
    if (!GetClientRect(h, &c)) return false;
    POINT tl = { c.left, c.top };
    POINT br = { c.right, c.bottom };
    ClientToScreen(h, &tl);
    ClientToScreen(h, &br);
    out = { tl.x, tl.y, br.x, br.y };
    return (out.right > out.left) && (out.bottom > out.top);
}

// bring a window to the foreground even though we are not the foreground process
static void forceForeground(HWND h) {
    if (!h || !IsWindow(h)) return;
    HWND fg = GetForegroundWindow();
    if (fg == h) return;

    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD me = GetCurrentThreadId();
    bool attached = fgThread && fgThread != me && AttachThreadInput(fgThread, me, TRUE);

    SetForegroundWindow(h);
    SetFocus(h);
    SetActiveWindow(h);

    if (attached) AttachThreadInput(fgThread, me, FALSE);

    if (GetForegroundWindow() != h) {
        // an ALT tap unlocks SetForegroundWindow for background processes
        keybd_event(VK_MENU, 0, 0, 0);
        SetForegroundWindow(h);
        keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
    }
}

LRESULT CALLBACK Overlay::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp))
        return true;

    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST:
        return overlay.menuOpen ? HTCLIENT : HTTRANSPARENT;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
        if (overlay.device && wp != SIZE_MINIMIZED) {
            // The context still holds the back buffer from the last frame's
            // OMSetRenderTargets; ResizeBuffers fails until it's unbound.
            overlay.context->OMSetRenderTargets(0, nullptr, nullptr);
            overlay.cleanRTV();
            if (SUCCEEDED(overlay.swapChain->ResizeBuffers(0, LOWORD(lp), HIWORD(lp), DXGI_FORMAT_UNKNOWN, 0)))
                overlay.createRTV();
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool Overlay::create() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = g_overlayClass;   // random per-run — see main.cpp
    RegisterClassExW(&wc);

    // Match by PID first — reliable across builds that ship with a renamed
    // / trailing-space title. Fall back to the classic title match, built
    // char-by-char so the exe never contains the literal "Roblox".
    targetWnd = findRobloxWindowByPid(mem.processId);
    if (!targetWnd) {
        wchar_t t[] = { 'R','o','b','l','o','x', 0 };
        targetWnd = FindWindowW(nullptr, t);
    }
    if (!targetWnd) return false;

    RECT rc;
    if (!clientRectOnScreen(targetWnd, rc)) return false;
    width = rc.right - rc.left;
    height = rc.bottom - rc.top;

    // DirectComposition owns the overlay visuals without a separate redirection surface.
    // Top-level WS_EX_TRANSPARENT windows need WS_EX_LAYERED for Windows to
    // pass mouse input through to the application beneath them.
    LONG exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED;
    if (!menuOpen) exStyle |= WS_EX_TRANSPARENT;

    overlayWnd = CreateWindowExW(
        exStyle,
        g_overlayClass, L"",
        WS_POPUP,
        rc.left, rc.top, width, height,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr
    );
    if (!overlayWnd) return false;
    SetLayeredWindowAttributes(overlayWnd, 0, 255, LWA_ALPHA);
    if (!initD3D()) return false;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui_ImplWin32_Init(overlayWnd);
    ImGui_ImplDX11_Init(device, context);
    ShowWindow(overlayWnd, SW_SHOWNOACTIVATE);
    UpdateWindow(overlayWnd);
    return true;
}

bool Overlay::initD3D() {
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION,
        &device, &fl, &context
    );
    if (FAILED(hr)) return false;

    IDXGIDevice* dxgiDevice = nullptr;
    hr = device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice);
    if (SUCCEEDED(hr) && dxgiDevice) {
        IDXGIAdapter* dxgiAdapter = nullptr;
        hr = dxgiDevice->GetAdapter(&dxgiAdapter);
        if (SUCCEEDED(hr) && dxgiAdapter) {
            IDXGIFactory2* dxgiFactory = nullptr;
            hr = dxgiAdapter->GetParent(__uuidof(IDXGIFactory2), (void**)&dxgiFactory);
            dxgiAdapter->Release();
            if (SUCCEEDED(hr) && dxgiFactory) {
                DXGI_SWAP_CHAIN_DESC1 sd1{};
                sd1.Width = width;
                sd1.Height = height;
                sd1.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                sd1.Stereo = FALSE;
                sd1.SampleDesc = { 1, 0 };
                sd1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                sd1.BufferCount = 2;
                sd1.Scaling = DXGI_SCALING_STRETCH;
                // Composition swap chains require the sequential flip model.
                sd1.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
                sd1.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

                IDXGISwapChain1* swapChain1 = nullptr;
                hr = dxgiFactory->CreateSwapChainForComposition(device, &sd1, nullptr, &swapChain1);
                dxgiFactory->Release();
                if (SUCCEEDED(hr) && swapChain1) {
                    swapChain = swapChain1;
                    hr = DCompositionCreateDevice(dxgiDevice, __uuidof(IDCompositionDevice),
                        reinterpret_cast<void**>(&compositionDevice));
                    if (SUCCEEDED(hr) && compositionDevice)
                        hr = compositionDevice->CreateTargetForHwnd(overlayWnd, TRUE, &compositionTarget);
                    if (SUCCEEDED(hr) && compositionTarget)
                        hr = compositionDevice->CreateVisual(&compositionVisual);
                    if (SUCCEEDED(hr) && compositionVisual)
                        hr = compositionVisual->SetContent(swapChain1);
                    if (SUCCEEDED(hr) && compositionTarget)
                        hr = compositionTarget->SetRoot(compositionVisual);
                    if (SUCCEEDED(hr) && compositionDevice)
                        hr = compositionDevice->Commit();
                    if (FAILED(hr)) {
                        if (compositionVisual) { compositionVisual->Release(); compositionVisual = nullptr; }
                        if (compositionTarget) { compositionTarget->Release(); compositionTarget = nullptr; }
                        if (compositionDevice) { compositionDevice->Release(); compositionDevice = nullptr; }
                        swapChain1->Release(); swapChain = nullptr;
                    }
                }
            }
        }
    }

    if (dxgiDevice) { dxgiDevice->Release(); dxgiDevice = nullptr; }

    if (!swapChain) return false;

    createRTV();
    return true;
}

void Overlay::createRTV() {
    ID3D11Texture2D* backBuf = nullptr;
    swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf));
    if (backBuf) {
        device->CreateRenderTargetView(backBuf, nullptr, &rtv);
        backBuf->Release();
    }
}

void Overlay::cleanRTV() {
    if (rtv) { rtv->Release(); rtv = nullptr; }
}

void Overlay::updatePosition() {
    if (!targetWnd || !IsWindow(targetWnd)) {
        targetWnd = findRobloxWindowByPid(mem.processId);
        if (!targetWnd) {
            wchar_t t[] = { 'R','o','b','l','o','x', 0 };
            targetWnd = FindWindowW(nullptr, t);
        }
        if (!targetWnd) {
            if (visible) { ShowWindow(overlayWnd, SW_HIDE); visible = false; }
            return;
        }
    }

    // Hide the overlay whenever Roblox is not the active app or is minimized/hidden.
    // Without this the ESP/FOV/menu bleed on top of Chrome, Discord, or anything
    // the user alt-tabs into — WS_EX_TOPMOST alone would keep it above everything.
    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);

    bool robloxActive = (fg == targetWnd) || (fg == overlayWnd) ||
        (fgPid != 0 && mem.processId != 0 && fgPid == mem.processId);
    bool robloxShown = !IsIconic(targetWnd) && IsWindowVisible(targetWnd);
    bool shouldShow = robloxActive && robloxShown;

    if (shouldShow != visible) {
        ShowWindow(overlayWnd, shouldShow ? SW_SHOWNOACTIVATE : SW_HIDE);
        visible = shouldShow;
        // Back from alt-tab with the menu still open: take focus again, or the
        // non-transparent overlay eats clicks while Roblox keeps the cursor.
        if (shouldShow && menuOpen) forceForeground(overlayWnd);
    }
    if (!shouldShow) return;

    RECT rc;
    if (!clientRectOnScreen(targetWnd, rc)) return;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    RECT cur;
    GetWindowRect(overlayWnd, &cur);
    if (cur.left != rc.left || cur.top != rc.top ||
        (cur.right - cur.left) != w || (cur.bottom - cur.top) != h) {
        width = w;
        height = h;
        MoveWindow(overlayWnd, rc.left, rc.top, w, h, FALSE);
    }

    // re-asserting z-order every frame forces a DWM re-composite and shows up as flicker
    static HWND lastFg = nullptr;
    if (fg != lastFg) {
        lastFg = fg;
        if (fg == targetWnd || fg == overlayWnd)
            SetWindowPos(overlayWnd, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
    }
}

void Overlay::beginFrame() {
    const LONG base = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED;
    LONG want = menuOpen ? base : (base | WS_EX_TRANSPARENT);
    if (GetWindowLongW(overlayWnd, GWL_EXSTYLE) != want) {
        SetWindowLongW(overlayWnd, GWL_EXSTYLE, want);
        SetWindowPos(overlayWnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    // menu open: overlay takes focus so the game releases the cursor; closed: hand it back
    static bool prevOpen = false;
    if (menuOpen != prevOpen) {
        if (menuOpen) forceForeground(overlayWnd);
        else          forceForeground(targetWnd);
        prevOpen = menuOpen;
    }

    static int prevStreamProof = -1;
    if (prevStreamProof != static_cast<int>(cfg.streamProof)) {
        prevStreamProof = cfg.streamProof;
        SetWindowDisplayAffinity(overlayWnd, cfg.streamProof ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();

    // While transparent (menu closed) the overlay never receives WM_MOUSEMOVE, so ImGui's
    // mouse position would otherwise go stale. Feed it every frame when menu is closed.
    if (!menuOpen) {
        POINT pt;
        if (GetCursorPos(&pt) && ScreenToClient(overlayWnd, &pt))
            ImGui::GetIO().AddMousePosEvent(static_cast<float>(pt.x), static_cast<float>(pt.y));
    }

    ImGui::NewFrame();
}

void Overlay::endFrame() {
    ImGui::Render();

    const float clear[4] = { 0.f, 0.f, 0.f, 0.f };
    context->OMSetRenderTargets(1, &rtv, nullptr);
    context->ClearRenderTargetView(rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    swapChain->Present(cfg.vsync ? 1 : 0, 0);

    // non-vsync frame limiter: coarse sleep, then a short spin for accuracy
    if (!cfg.vsync && cfg.fpsCap >= 1.f) {
        static LARGE_INTEGER freq{};
        static LARGE_INTEGER last{};
        static bool periodSet = false;
        if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
        if (!periodSet) { timeBeginPeriod(1); periodSet = true; }

        const double target = 1.0 / static_cast<double>(cfg.fpsCap);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);

        if (last.QuadPart) {
            double elapsed = static_cast<double>(now.QuadPart - last.QuadPart) / static_cast<double>(freq.QuadPart);
            double remain = target - elapsed;
            if (remain > 0.0025)
                Sleep(static_cast<DWORD>((remain - 0.0015) * 1000.0));
            do {
                QueryPerformanceCounter(&now);
            } while (static_cast<double>(now.QuadPart - last.QuadPart) / static_cast<double>(freq.QuadPart) < target);
        }
        last = now;
    }
}

void Overlay::destroy() {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    cleanRTV();
    if (compositionVisual) { compositionVisual->Release(); compositionVisual = nullptr; }
    if (compositionTarget) { compositionTarget->Release(); compositionTarget = nullptr; }
    if (compositionDevice) { compositionDevice->Release(); compositionDevice = nullptr; }
    if (swapChain) { swapChain->Release(); swapChain = nullptr; }
    if (context) { context->Release();   context = nullptr; }
    if (device) { device->Release();    device = nullptr; }
    if (overlayWnd) { DestroyWindow(overlayWnd); overlayWnd = nullptr; }
}
