#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <atomic>

struct ImFont;

class Overlay {
public:
    HWND overlayWnd = nullptr;
    HWND targetWnd = nullptr;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    IDCompositionDevice* compositionDevice = nullptr;
    IDCompositionTarget* compositionTarget = nullptr;
    IDCompositionVisual* compositionVisual = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;

    int width = 0;
    int height = 0;
    bool menuOpen = false;
    std::atomic<bool> running = true;   // cleared by main, the game thread and the console handler
    bool visible = true;   // window is shown iff Roblox is the active/visible app

    // small font shared with the ESP renderer, set by Menu::style
    ImFont* fontEspSmall = nullptr;

    bool create();
    void destroy();
    void beginFrame();
    void endFrame();
    void updatePosition();

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

private:
    bool initD3D();
    void createRTV();
    void cleanRTV();
};

inline Overlay overlay;
