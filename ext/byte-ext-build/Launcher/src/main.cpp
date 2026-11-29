// Byte External Launcher — WebView2 host.
//
// The UI is the Byte executor's design system (Launcher/ui), embedded in the
// exe as RCDATA and served from memory at https://byte-ext.local/ through
// WebResourceRequested. No ui/ folder, no local HTTP server, no network for
// the UI itself. The page talks to this host over postMessage; all business
// logic lives in app.cpp.
//
// Window: frameless like the executor (HTML titlebar + window buttons,
// CSS app-region for dragging), but the left/right/bottom resize borders are
// kept so the window still resizes and snaps like a normal one.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>

#include <algorithm>
#include <string>
#include <vector>

#include "net.hpp"
#include "app.hpp"
#include "ui_resources.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "shlwapi.lib")

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
using namespace net;

static constexpr wchar_t kClassName[]     = L"ByteExternalLauncherWnd";
static constexpr wchar_t kWindowTitle[]   = L"Byte External";
static constexpr wchar_t kInstanceMutex[] = L"Local\\ByteExternalLauncher.SingleInstance";
static constexpr wchar_t kUiOrigin[]      = L"https://byte-ext.local/";
static constexpr wchar_t kWebView2Download[] = L"https://go.microsoft.com/fwlink/p/?LinkId=2124703";
static constexpr COLORREF kInk = RGB(0x09, 0x09, 0x0b);   // --bg-1
static constexpr int kWinW = 1120, kWinH = 720;           // 96-DPI units
static constexpr int kMinW = 880,  kMinH = 580;

static constexpr UINT WM_APP_POST_JSON = WM_APP + 1;      // lParam: std::wstring* (owned by receiver)
static constexpr UINT_PTR kStateTimer  = 1;

static HWND                          g_hwnd = nullptr;
static ComPtr<ICoreWebView2Environment> g_env;
static ComPtr<ICoreWebView2Controller>  g_controller;
static ComPtr<ICoreWebView2>            g_webview;
static std::string                      g_lastStateJson;
static bool                             g_pageReady = false;
static bool                             g_active = true;
// Colour of the thin resize strip above the page; follows the page's top edge
// (gate background vs. titlebar) so it never shows as a seam.
static COLORREF                         g_stripColor = kInk;
// True when the runtime handles CSS app-region itself; the page then must not
// run its own drag fallback, which would cancel the native drag/double-click.
static bool                             g_nativeDrag = false;

static void LayoutWebView(HWND hwnd);

// With the caption removed, Windows 11 still paints a few pixels of its own
// (dark-mode grey) caption along the top of the client area. Colouring the
// caption like the page's top edge makes that sliver disappear.
static void SetCaptionColor(HWND hwnd, COLORREF c) {
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &c, sizeof(c));
}

// ---------------------------------------------------------------------------
// Posting JSON to the page from any thread
// ---------------------------------------------------------------------------
static void PostJsonNow(const std::wstring& json) {
    if (g_webview) g_webview->PostWebMessageAsJson(json.c_str());
}

// WebView2 must only be touched from the UI thread; app.cpp callbacks arrive
// on worker threads, so they hop over via the message queue.
static void PostJson(const std::string& utf8) {
    if (!g_hwnd) return;
    auto* w = new std::wstring(ToWide(utf8));
    if (!PostMessageW(g_hwnd, WM_APP_POST_JSON, 0, reinterpret_cast<LPARAM>(w))) delete w;
}

static std::string Str(const std::string& s) { return "\"" + JsonEscape(s) + "\""; }
static const char* Bool(bool b) { return b ? "true" : "false"; }

static std::string MaskKey(const std::string& k) {
    if (k.size() <= 8) return k.empty() ? "" : "****";
    return k.substr(0, 4) + "..." + k.substr(k.size() - 4);
}

// Any ByteExternal.exe, including one started by an earlier launcher session.
// A process snapshot per state tick is wasteful, so it's refreshed once a second.
static bool ExternalRunningCached() {
    static ULONGLONG at = 0;
    static bool running = false;
    ULONGLONG now = GetTickCount64();
    if (now - at >= 1000) { running = app::IsPayloadProcessRunning(); at = now; }
    return running;
}

static std::string StateJson() {
    app::State s = app::GetState();
    app::ControlKeys keys = app::GetControlKeys();
    std::string o = "{";
    o += "\"booted\":"          + std::string(Bool(s.booted));
    o += ",\"restoring\":"      + std::string(Bool(s.restoring));
    o += ",\"authed\":"         + std::string(Bool(s.authed));
    o += ",\"account\":"        + Str(s.accountName);
    o += ",\"keyMasked\":"      + Str(MaskKey(s.key));
    o += ",\"tier\":"           + Str(s.tier);
    o += ",\"expiresAt\":"      + Str(s.expiresAt);
    o += ",\"hwid\":"           + Str(s.hwid);
    o += ",\"externalVersion\":"+ Str(s.externalVersion);
    o += ",\"launcherVersion\":"+ Str(s.launcherVersion);
    o += ",\"externalStatus\":" + Str(s.externalStatus);
    o += ",\"changelog\":"      + Str(s.externalChangelog);
    o += ",\"robloxTarget\":"   + Str(s.robloxTarget);
    o += ",\"manifestChecked\":"+ std::string(Bool(s.manifestChecked));
    o += ",\"online\":"         + std::string(Bool(s.online));
    o += ",\"updateCheck\":"    + std::string(Bool(s.st_update_check));
    o += ",\"closeOnLaunch\":"  + std::string(Bool(s.st_close_on_launch));
    o += ",\"payloadRunning\":" + std::string(Bool(s.payloadRunning || ExternalRunningCached()));
    o += ",\"menuKey\":"        + std::to_string(keys.menuKey);
    o += ",\"exitKey\":"        + std::to_string(keys.exitKey);
    o += ",\"nativeDrag\":"     + std::string(Bool(g_nativeDrag));
    o += "}";
    return o;
}

// Pushes the state only when something changed; called from a UI-thread timer.
static void PushStateIfChanged() {
    if (!g_pageReady) return;
    std::string st = StateJson();
    if (st == g_lastStateJson) return;
    g_lastStateJson = st;
    PostJsonNow(ToWide("{\"type\":\"state\"," + st.substr(1)));
}

static void PostWindowState() {
    if (!g_pageReady || !g_hwnd) return;
    std::string j = std::string("{\"type\":\"window\",\"maximized\":") + Bool(IsZoomed(g_hwnd) != FALSE)
                  + ",\"active\":" + Bool(g_active) + "}";
    PostJsonNow(ToWide(j));
}

static void Reply(long long id, const std::string& fieldsJson /* without braces, may be empty */) {
    std::string j = "{\"type\":\"reply\",\"id\":" + std::to_string(id);
    if (!fieldsJson.empty()) j += "," + fieldsJson;
    j += "}";
    PostJson(j);
}

static std::string AuthReplyFields(const app::AuthReply& r) {
    return std::string("\"ok\":") + Bool(r.ok) + ",\"code\":" + Str(r.errorCode) + ",\"message\":" + Str(r.message);
}

// ---------------------------------------------------------------------------
// Small native helpers the page asks for
// ---------------------------------------------------------------------------
static void CopyToClipboard(const std::wstring& text) {
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        memcpy(GlobalLock(h), text.c_str(), bytes);
        GlobalUnlock(h);
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
}

// The page names a destination; the host owns the URLs so a compromised page
// can't make the launcher open arbitrary links.
static void OpenTarget(const std::string& target) {
    if (target == "discord") {
        std::string url = app::GetState().discord;
        if (url.rfind("https://discord.gg/", 0) != 0 && url.rfind("https://discord.com/", 0) != 0) {
            url = "https://discord.gg/xbyte";
        }
        app::OpenUrl(url);
    } else if (target == "site") {
        app::OpenUrl("https://projectbyte.cc");
    }
}

static void WindowAction(const std::string& action) {
    if (action == "min") {
        ShowWindow(g_hwnd, SW_MINIMIZE);
    } else if (action == "max") {
        ShowWindow(g_hwnd, IsZoomed(g_hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    } else if (action == "close") {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (action == "drag") {
        // Fallback for runtimes without app-region support.
        ReleaseCapture();
        SendMessageW(g_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
}

// ---------------------------------------------------------------------------
// Page -> host commands
// ---------------------------------------------------------------------------
static void HandleMessage(const std::string& msg) {
    long long id = JsonGetInt(msg, "id").value_or(0);
    std::string cmd = JsonGetString(msg, "cmd").value_or("");

    if (cmd == "ready") {
        g_pageReady = true;
        g_lastStateJson = StateJson();
        Reply(id, "\"ok\":true,\"state\":" + g_lastStateJson);
        PostWindowState();
    } else if (cmd == "login") {
        app::Login(JsonGetString(msg, "username").value_or(""), JsonGetString(msg, "password").value_or(""),
                   [id](app::AuthReply r) { Reply(id, AuthReplyFields(r)); });
    } else if (cmd == "register") {
        app::Register(JsonGetString(msg, "username").value_or(""), JsonGetString(msg, "password").value_or(""),
                      JsonGetString(msg, "license").value_or(""),
                      [id](app::AuthReply r) { Reply(id, AuthReplyFields(r)); });
    } else if (cmd == "redeem") {
        app::RedeemKey(JsonGetString(msg, "license").value_or(""),
                       [id](app::AuthReply r) { Reply(id, AuthReplyFields(r)); });
    } else if (cmd == "logout") {
        app::Logout();
        Reply(id, "\"ok\":true");
    } else if (cmd == "launch") {
        app::LaunchPayload([id](std::string err) {
            Reply(id, std::string("\"ok\":") + Bool(err.empty()) + ",\"code\":" + Str(err));
        });
    } else if (cmd == "stop") {
        app::StopPayload();
        Reply(id, "\"ok\":true");
    } else if (cmd == "checkUpdate") {
        app::CheckUpdate([id](app::UpdateCheck u) {
            std::string comps = "[";
            for (size_t i = 0; i < u.components.size(); ++i) comps += (i ? "," : "") + Str(u.components[i]);
            comps += "]";
            Reply(id, std::string("\"ok\":true,\"needsUpdate\":") + Bool(u.needsUpdate)
                      + ",\"components\":" + comps + ",\"error\":" + Str(u.manifestError));
        });
    } else if (cmd == "applyUpdate") {
        std::vector<std::string> comps;
        std::string list = JsonGetString(msg, "components").value_or("");
        size_t start = 0;
        while (start < list.size()) {
            size_t comma = list.find(',', start);
            if (comma == std::string::npos) comma = list.size();
            if (comma > start) comps.push_back(list.substr(start, comma - start));
            start = comma + 1;
        }
        app::ApplyUpdate(comps, [id](app::UpdateApplyResult r) {
            Reply(id, std::string("\"ok\":") + Bool(r.ok) + ",\"restart\":" + Bool(r.restartRequired)
                      + ",\"code\":" + Str(r.errorCode));
        });
    } else if (cmd == "restart") {
        app::RestartLauncher();
        Reply(id, "\"ok\":true");
    } else if (cmd == "setSetting") {
        app::SetSetting(JsonGetString(msg, "name").value_or(""), JsonGetBool(msg, "value").value_or(false));
        Reply(id, "\"ok\":true");
    } else if (cmd == "open") {
        OpenTarget(JsonGetString(msg, "target").value_or(""));
        Reply(id, "\"ok\":true");
    } else if (cmd == "copy") {
        CopyToClipboard(ToWide(JsonGetString(msg, "text").value_or("")));
        Reply(id, "\"ok\":true");
    } else if (cmd == "win") {
        Reply(id, "\"ok\":true");
        WindowAction(JsonGetString(msg, "action").value_or(""));
    } else if (cmd == "setKey") {
        std::string err = app::SetControlKey(JsonGetString(msg, "which").value_or(""),
                                             (int)JsonGetInt(msg, "vk").value_or(0));
        Reply(id, std::string("\"ok\":") + Bool(err.empty()) + ",\"code\":" + Str(err));
        PushStateIfChanged();
    } else if (cmd == "chrome") {
        // The page reports what colour its top edge is so the resize strip
        // above it matches: gate background or titlebar.
        g_stripColor = JsonGetBool(msg, "gate").value_or(true) ? kInk : RGB(0x12, 0x12, 0x15);
        SetCaptionColor(g_hwnd, g_stripColor);
        InvalidateRect(g_hwnd, nullptr, TRUE);
        Reply(id, "\"ok\":true");
    } else {
        Reply(id, "\"ok\":false,\"code\":\"unknown_command\"");
    }
}

// ---------------------------------------------------------------------------
// Embedded UI
// ---------------------------------------------------------------------------
struct UiFile { const wchar_t* path; int id; const wchar_t* mime; };
static const UiFile kUiFiles[] = {
    { L"",                       IDR_UI_INDEX,     L"text/html; charset=utf-8" },
    { L"index.html",             IDR_UI_INDEX,     L"text/html; charset=utf-8" },
    { L"styles.css",             IDR_UI_STYLES,    L"text/css; charset=utf-8" },
    { L"app.js",                 IDR_UI_APP,       L"text/javascript; charset=utf-8" },
    { L"img/logo.png",           IDR_UI_LOGO,      L"image/png" },
    { L"fonts/geist.woff2",      IDR_UI_FONT_SANS, L"font/woff2" },
    { L"fonts/geist-mono.woff2", IDR_UI_FONT_MONO, L"font/woff2" },
};

static bool LoadUiResource(int id, const void*& data, DWORD& size) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    if (!g) return false;
    data = LockResource(g);
    size = SizeofResource(nullptr, r);
    return data && size;
}

static void ServeUiRequest(ICoreWebView2WebResourceRequestedEventArgs* args) {
    ComPtr<ICoreWebView2WebResourceRequest> req;
    if (FAILED(args->get_Request(&req)) || !req) return;
    LPWSTR uriRaw = nullptr;
    req->get_Uri(&uriRaw);
    std::wstring uri = uriRaw ? uriRaw : L"";
    CoTaskMemFree(uriRaw);

    std::wstring path = uri.substr(wcslen(kUiOrigin));
    size_t cut = path.find_first_of(L"?#");
    if (cut != std::wstring::npos) path.resize(cut);

    const UiFile* file = nullptr;
    for (const auto& f : kUiFiles) if (path == f.path) { file = &f; break; }

    const void* data = nullptr; DWORD size = 0;
    ComPtr<ICoreWebView2WebResourceResponse> resp;
    if (file && LoadUiResource(file->id, data, size)) {
        ComPtr<IStream> stream;
        stream.Attach(SHCreateMemStream(static_cast<const BYTE*>(data), size));
        std::wstring headers = std::wstring(L"Content-Type: ") + file->mime + L"\r\nCache-Control: no-store";
        g_env->CreateWebResourceResponse(stream.Get(), 200, L"OK", headers.c_str(), &resp);
    } else {
        g_env->CreateWebResourceResponse(nullptr, 404, L"Not Found", L"Content-Type: text/plain", &resp);
    }
    if (resp) args->put_Response(resp.Get());
}

// ---------------------------------------------------------------------------
// WebView2
// ---------------------------------------------------------------------------
static void WebViewUnavailable(HRESULT hr) {
    wchar_t msg[512];
    swprintf_s(msg,
        L"Byte External needs the Microsoft Edge WebView2 Runtime, and it could not be started (0x%08X).\n\n"
        L"Press OK to open Microsoft's download page, install the runtime, then start Byte External again.",
        (unsigned)hr);
    if (MessageBoxW(g_hwnd, msg, L"Byte External", MB_OKCANCEL | MB_ICONERROR) == IDOK) {
        ShellExecuteW(nullptr, L"open", kWebView2Download, nullptr, nullptr, SW_SHOWNORMAL);
    }
    PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
}

static void ConfigureWebView() {
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(g_controller.As(&c2))) {
        // Matches the page background so there's no white flash before first paint.
        c2->put_DefaultBackgroundColor({ 255, GetRValue(kInk), GetGValue(kInk), GetBValue(kInk) });
    }

    ComPtr<ICoreWebView2Settings> s;
    g_webview->get_Settings(&s);
    if (s) {
        s->put_AreDefaultContextMenusEnabled(FALSE);
        s->put_IsStatusBarEnabled(FALSE);
        s->put_IsZoomControlEnabled(FALSE);
        s->put_AreDevToolsEnabled(FALSE);
        s->put_IsBuiltInErrorPageEnabled(FALSE);
        ComPtr<ICoreWebView2Settings3> s3;
        if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        ComPtr<ICoreWebView2Settings4> s4;
        if (SUCCEEDED(s.As(&s4))) { s4->put_IsPasswordAutosaveEnabled(FALSE); s4->put_IsGeneralAutofillEnabled(FALSE); }
        ComPtr<ICoreWebView2Settings5> s5;
        if (SUCCEEDED(s.As(&s5))) s5->put_IsPinchZoomEnabled(FALSE);
        ComPtr<ICoreWebView2Settings6> s6;
        if (SUCCEEDED(s.As(&s6))) s6->put_IsSwipeNavigationEnabled(FALSE);
        // CSS app-region: drag on the titlebar (runtime 123+). Older runtimes
        // fall back to the page asking for a native drag.
        ComPtr<ICoreWebView2Settings9> s9;
        if (SUCCEEDED(s.As(&s9))) g_nativeDrag = SUCCEEDED(s9->put_IsNonClientRegionSupportEnabled(TRUE));
    }

    g_webview->AddWebResourceRequestedFilter((std::wstring(kUiOrigin) + L"*").c_str(),
                                             COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    g_webview->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                ServeUiRequest(args);
                return S_OK;
            }).Get(), nullptr);

    // The launcher only ever shows its own page.
    g_webview->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                args->get_Uri(&uri);
                bool ours = uri && wcsncmp(uri, kUiOrigin, wcslen(kUiOrigin)) == 0;
                CoTaskMemFree(uri);
                if (!ours) args->put_Cancel(TRUE);
                return S_OK;
            }).Get(), nullptr);
    g_webview->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(), nullptr);

    g_webview->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                LPWSTR src = nullptr;
                args->get_Source(&src);
                bool ours = src && wcsncmp(src, kUiOrigin, wcslen(kUiOrigin)) == 0;
                CoTaskMemFree(src);
                if (!ours) return S_OK;
                LPWSTR json = nullptr;
                if (SUCCEEDED(args->get_WebMessageAsJson(&json)) && json) {
                    HandleMessage(ToUtf8(json));
                    CoTaskMemFree(json);
                }
                return S_OK;
            }).Get(), nullptr);

    g_webview->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                BOOL ok = FALSE;
                args->get_IsSuccess(&ok);
                if (!ok) {
                    COREWEBVIEW2_WEB_ERROR_STATUS st{};
                    args->get_WebErrorStatus(&st);
                    // Cancelled navigations (our own guard) aren't failures.
                    if (st != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) {
                        wchar_t m[256];
                        swprintf_s(m, L"The launcher UI failed to load (error %d). Reinstall Byte External.", (int)st);
                        MessageBoxW(g_hwnd, m, L"Byte External", MB_ICONERROR);
                    }
                }
                return S_OK;
            }).Get(), nullptr);
}

static void InitWebView() {
    std::wstring userData = LocalDataDir() + L"\\WebView2";
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(hr) || !env) { WebViewUnavailable(hr); return S_OK; }
                g_env = env;
                env->CreateCoreWebView2Controller(g_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(hr) || !controller) { WebViewUnavailable(hr); return S_OK; }
                            g_controller = controller;
                            g_controller->get_CoreWebView2(&g_webview);
                            LayoutWebView(g_hwnd);
                            ConfigureWebView();
                            g_webview->Navigate((std::wstring(kUiOrigin) + L"index.html").c_str());
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
    if (FAILED(hr)) WebViewUnavailable(hr);
}

// ---------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------
static int FrameThicknessY(HWND hwnd) {
    UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

// Height of the strip above the WebView that stays with this window so the
// top edge can still be dragged to resize (the WebView would swallow it).
static int TopStripPx(HWND hwnd) {
    return IsZoomed(hwnd) ? 0 : MulDiv(4, GetDpiForWindow(hwnd), 96);
}

static void LayoutWebView(HWND hwnd) {
    if (!g_controller) return;
    RECT rc; GetClientRect(hwnd, &rc);
    rc.top += TopStripPx(hwnd);
    g_controller->put_Bounds(rc);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wp) {
                // Let Windows lay out the normal frame (keeps the invisible
                // left/right/bottom resize borders and snapping), then take
                // the caption away so the HTML titlebar sits at the very top.
                auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                LONG top = p->rgrc[0].top;
                DefWindowProcW(hwnd, msg, wp, lp);
                p->rgrc[0].top = top;
                // Maximized windows overhang the monitor by the frame size.
                if (IsZoomed(hwnd)) p->rgrc[0].top += FrameThicknessY(hwnd);
                return 0;
            }
            break;
        case WM_NCHITTEST: {
            // The caption is gone, so the top edge is the strip above the
            // WebView; it resizes (with corners) like the other three edges.
            LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
            if (hit == HTCLIENT) {
                POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
                ScreenToClient(hwnd, &pt);
                if (pt.y < TopStripPx(hwnd)) {
                    RECT rc; GetClientRect(hwnd, &rc);
                    int corner = MulDiv(12, GetDpiForWindow(hwnd), 96);
                    if (pt.x < corner) return HTTOPLEFT;
                    if (pt.x >= rc.right - corner) return HTTOPRIGHT;
                    return HTTOP;
                }
            }
            return hit;
        }
        case WM_ERASEBKGND:
            return 1;  // WM_PAINT covers everything
        case WM_PAINT: {
            // Plain GDI writes alpha 0, and DWM still treats the top rows as
            // frame, so a FillRect there shows a grey tint of the old caption
            // through it. Buffered paint with alpha forced to 255 keeps the
            // strip exactly the page's colour.
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            HBRUSH b = CreateSolidBrush(g_stripColor);
            HDC mem = nullptr;
            HPAINTBUFFER pb = BeginBufferedPaint(hdc, &rc, BPBF_TOPDOWNDIB, nullptr, &mem);
            if (pb) {
                FillRect(mem, &rc, b);
                BufferedPaintSetAlpha(pb, &rc, 255);
                EndBufferedPaint(pb, TRUE);
            } else {
                FillRect(hdc, &rc, b);
            }
            DeleteObject(b);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            LayoutWebView(hwnd);
            PostWindowState();
            break;
        case WM_MOVE:
        case WM_MOVING:
            if (g_controller) g_controller->NotifyParentWindowPositionChanged();
            break;
        case WM_ACTIVATE:
            g_active = LOWORD(wp) != WA_INACTIVE;
            PostWindowState();
            break;
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            UINT dpi = GetDpiForWindow(hwnd);
            if (!dpi) dpi = 96;
            mm->ptMinTrackSize.x = MulDiv(kMinW, dpi, 96);
            mm->ptMinTrackSize.y = MulDiv(kMinH, dpi, 96);
            return 0;
        }
        case WM_DPICHANGED: {
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_TIMER:
            if (wp == kStateTimer) PushStateIfChanged();
            return 0;
        case WM_APP_POST_JSON: {
            auto* w = reinterpret_cast<std::wstring*>(lp);
            PostJsonNow(*w);
            delete w;
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kStateTimer);
            if (g_controller) g_controller->Close();
            g_controller.Reset();
            g_webview.Reset();
            g_env.Reset();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ApplyDarkFrame(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    int corner = 2; /* DWMWCP_ROUND */
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    COLORREF border = RGB(0x27, 0x27, 0x2d);  // --bd-2
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
    SetCaptionColor(hwnd, g_stripColor);
}

// ---------------------------------------------------------------------------
// Single instance
// ---------------------------------------------------------------------------
static void FocusExistingWindow() {
    HWND other = FindWindowW(kClassName, nullptr);
    if (!other) return;
    if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
    SetForegroundWindow(other);
}

// After a self-update the new launcher is started with --wait-pid=<old pid>;
// it has to outlive the old process before it can take the instance lock.
static void WaitForPreviousInstance(LPWSTR cmdLine) {
    std::wstring cl = cmdLine ? cmdLine : L"";
    size_t at = cl.find(L"--wait-pid=");
    if (at == std::wstring::npos) return;
    DWORD pid = (DWORD)wcstoul(cl.c_str() + at + 11, nullptr, 10);
    if (!pid) return;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return;
    WaitForSingleObject(h, 15000);
    CloseHandle(h);
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR cmdLine, int nShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WaitForPreviousInstance(cmdLine);
    HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, kInstanceMutex);
    if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        // A second click on the shortcut (or the installer's Finish while one
        // is already open) brings the running launcher forward instead.
        FocusExistingWindow();
        CloseHandle(instanceMutex);
        return 0;
    }

    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    BufferedPaintInit();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    wc.hIconSm       = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_SHARED);
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(kInk);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    // Size in DPI-aware pixels, centred and clamped to the work area.
    UINT dpi = GetDpiForSystem();
    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int workW = work.right - work.left, workH = work.bottom - work.top;
    int w = std::min(MulDiv(kWinW, dpi, 96), workW);
    int h = std::min(MulDiv(kWinH, dpi, 96), workH);
    int x = work.left + (workW - w) / 2;
    int y = work.top  + (workH - h) / 2;

    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW, kClassName, kWindowTitle,
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             x, y, w, h, nullptr, nullptr, hInstance, nullptr);
    if (!g_hwnd) { CloseHandle(instanceMutex); return 1; }

    ApplyDarkFrame(g_hwnd);
    SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    app::SetUpdateProgressSink([](app::UpdateProgress p) {
        PostJson("{\"type\":\"progress\",\"phase\":" + Str(p.phase) + ",\"percent\":" + std::to_string(p.percent)
                 + ",\"detail\":" + Str(p.detail) + "}");
    });
    app::Boot();

    ShowWindow(g_hwnd, nShow);
    UpdateWindow(g_hwnd);
    InitWebView();
    SetTimer(g_hwnd, kStateTimer, 200, nullptr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    app::Shutdown();
    BufferedPaintUnInit();
    UnregisterClassW(kClassName, hInstance);
    if (co == S_OK || co == S_FALSE) CoUninitialize();
    CloseHandle(instanceMutex);
    return (int)msg.wParam;
}
