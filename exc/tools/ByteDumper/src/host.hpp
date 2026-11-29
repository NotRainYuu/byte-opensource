// ByteDumper -- WebView2 host.
//
// Standard CoreWebView2 bootstrap: create a top-level window, mount WebView2
// into it, serve the bundled UI via SetVirtualHostNameToFolderMapping-style
// navigation (we use a `data:` URI for the HTML so no on-disk unpack), and
// bridge messages both ways via WebMessageReceived / PostWebMessageAsJson.

#pragma once

#include <atomic>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include "dumper.hpp"
#include "fetch.hpp"
#include "ui_bundle.hpp"

namespace byte_dumper::host {

// Append a line to the on-disk diagnostic log next to the exe. Survives any
// UI breakage so a run is never a black box.
// Raw WinAPI append log to %LOCALAPPDATA%\ByteDumper\diag.txt (the same root
// WebView2 writes into, so it's always writable by this process).
inline std::wstring diag_file() {
    wchar_t lad[MAX_PATH]{};
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, lad) == S_OK) {
        std::wstring dir = std::wstring(lad) + L"\\ByteDumper";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\diag.txt";
    }
    return L"C:\\Users\\user\\bytedumper_diag.txt";
}

inline void diag(const std::string& line) {
    static std::mutex m;
    std::lock_guard<std::mutex> lk(m);
    HANDLE h = CreateFileW(diag_file().c_str(),
                           FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st{}; GetLocalTime(&st);
    char buf[32];
    int k = std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d ", st.wHour, st.wMinute, st.wSecond);
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD wrote = 0;
    WriteFile(h, buf, static_cast<DWORD>(k), &wrote, nullptr);
    WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &wrote, nullptr);
    WriteFile(h, "\r\n", 2, &wrote, nullptr);
    CloseHandle(h);
}

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

// Minimal JSON escaping -- strings only, no numbers.
inline std::string js_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char tmp[8];
                    std::snprintf(tmp, sizeof(tmp), "\\u%04x", c);
                    out += tmp;
                } else out.push_back(c);
        }
    }
    out.push_back('"');
    return out;
}

inline std::wstring widen(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
inline std::string narrow(std::wstring_view s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                nullptr, 0, nullptr, nullptr);
    std::string u(static_cast<std::size_t>(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        u.data(), n, nullptr, nullptr);
    return u;
}

class Host {
public:
    int run(HINSTANCE hInst, int nCmdShow) {
        WNDCLASSW wc{};
        wc.lpfnWndProc   = &Host::proc_thunk;
        wc.hInstance     = hInst;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = L"ByteDumperHost";
        RegisterClassW(&wc);

        hwnd_ = CreateWindowExW(0, L"ByteDumperHost", L"ByteDumper",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1180, 760, nullptr, nullptr, hInst, this);
        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);

        bootstrap_webview();

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
        runner_.reset();
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK proc_thunk(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCT*>(l);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto self = reinterpret_cast<Host*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (self) return self->proc(h, m, w, l);
        return DefWindowProcW(h, m, w, l);
    }

    LRESULT proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        switch (m) {
            case WM_SIZE:
                if (controller_) {
                    RECT r{}; GetClientRect(h, &r);
                    controller_->put_Bounds(r);
                }
                return 0;
            case WM_APP + 1: {
                auto* ptr = reinterpret_cast<std::wstring*>(w);
                if (webview_ && ptr) webview_->PostWebMessageAsJson(ptr->c_str());
                delete ptr;
                return 0;
            }
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    void bootstrap_webview() {
        diag("=== ByteDumper start ===");
        // Use an explicit, writable user-data folder in %LOCALAPPDATA% so the
        // runtime never falls back to a non-writable location next to the exe.
        wchar_t lad[MAX_PATH]{};
        std::wstring udf;
        if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, lad) == S_OK) {
            udf = std::wstring(lad) + L"\\ByteDumper\\WebView2";
            std::error_code ec; std::filesystem::create_directories(udf, ec);
        }
        diag("user data folder: " + narrow(udf));
        auto opts = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        auto hr = CreateCoreWebView2EnvironmentWithOptions(nullptr,
            udf.empty() ? nullptr : udf.c_str(), opts.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [this](HRESULT envhr, ICoreWebView2Environment* env) -> HRESULT {
                    diag("env cb hr=" + std::to_string(envhr));
                    if (!env) { diag("env creation FAILED"); return E_FAIL; }
                    diag("env created");
                    env->CreateCoreWebView2Controller(hwnd_,
                        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                            [this](HRESULT rc, ICoreWebView2Controller* ctrl) -> HRESULT {
                                diag("controller cb hr=" + std::to_string(rc));
                                return on_controller(ctrl);
                            }).Get());
                    return S_OK;
                }).Get());
        if (FAILED(hr)) diag("CreateCoreWebView2Environment hr=" + std::to_string(hr));
    }

    HRESULT on_controller(ICoreWebView2Controller* ctrl) {
        if (!ctrl) return E_FAIL;
        controller_ = ctrl;
        controller_->get_CoreWebView2(&webview_);
        RECT r{}; GetClientRect(hwnd_, &r);
        controller_->put_Bounds(r);

        ComPtr<ICoreWebView2Settings> settings;
        webview_->get_Settings(&settings);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDevToolsEnabled(TRUE);

        // Relay uncaught JS errors + an "alive" ping to the on-disk log, so
        // UI-side failures are never silent.
        webview_->AddScriptToExecuteOnDocumentCreated(
            L"window.addEventListener('error',function(e){try{window.chrome.webview.postMessage("
            L"JSON.stringify({type:'diag',message:'JS ERROR: '+e.message+' @'+e.filename+':'+e.lineno}));}catch(_){}});"
            L"try{window.chrome.webview.postMessage(JSON.stringify({type:'diag',message:'js-alive'}));}catch(_){}",
            nullptr);

        webview_->add_WebMessageReceived(
            Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                    LPWSTR raw = nullptr;
                    if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw) {
                        auto s = narrow(raw);
                        diag("UI->host: " + s);
                        handle_message(s);
                        CoTaskMemFree(raw);
                    }
                    return S_OK;
                }).Get(), nullptr);

        // Post a banner once the page is live so the log pane is never blank
        // -- also an end-to-end proof the host<->ui bridge works.
        webview_->add_NavigationCompleted(
            Callback<ICoreWebView2NavigationCompletedEventHandler>(
                [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                    diag("navigation completed; posting banner");
                    auto all = process::list_versions();
                    post_json("{\"type\":\"log\",\"level\":\"stage\",\"message\":"
                              + js_escape("ByteDumper ready") + "}");
                    post_json("{\"type\":\"log\",\"level\":\"info\",\"message\":"
                              + js_escape(std::to_string(all.size()) + " Roblox version(s) discovered") + "}");
                    if (all.empty()) {
                        post_json("{\"type\":\"log\",\"level\":\"warn\",\"message\":"
                                  + js_escape("none found -- paste a full path to a version folder / RobloxPlayerBeta.exe") + "}");
                    }
                    send_versions();
                    return S_OK;
                }).Get(), nullptr);

        navigate_ui();
        return S_OK;
    }

    std::wstring data_dir() const {
        wchar_t lad[MAX_PATH]{};
        if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, lad) == S_OK)
            return std::wstring(lad) + L"\\ByteDumper";
        wchar_t tmp[MAX_PATH]{}; GetTempPathW(MAX_PATH, tmp);
        return std::wstring(tmp) + L"ByteDumper";
    }

    void navigate_ui() {
        // Extract the bundled single-file UI to a real folder and serve it
        // over a virtual host. This is the reliable pattern: inline scripts
        // and window.chrome.webview are always available, no size/origin
        // quirks like NavigateToString.
        const auto ui_dir = data_dir() + L"\\ui";
        std::error_code ec;
        std::filesystem::create_directories(ui_dir, ec);
        const auto index = ui_dir + L"\\index.html";
        {
            std::ofstream os(index, std::ios::binary | std::ios::trunc);
            os.write(ui_bundle::kHtml, static_cast<std::streamsize>(std::char_traits<char>::length(ui_bundle::kHtml)));
        }
        diag("ui extracted to " + narrow(index));

        ComPtr<ICoreWebView2_3> wv3;
        if (SUCCEEDED(webview_->QueryInterface(IID_PPV_ARGS(&wv3))) && wv3) {
            auto hr = wv3->SetVirtualHostNameToFolderMapping(
                L"bytedumper.ui", ui_dir.c_str(),
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
            diag("SetVirtualHostNameToFolderMapping hr=" + std::to_string(hr));
            auto nhr = webview_->Navigate(L"https://bytedumper.ui/index.html");
            diag("Navigate hr=" + std::to_string(nhr));
        } else {
            // Fall back to NavigateToString if the _3 interface is absent.
            diag("ICoreWebView2_3 unavailable; falling back to NavigateToString");
            const auto html = widen(ui_bundle::kHtml);
            webview_->NavigateToString(html.c_str());
        }
    }

    // ---- message handling -------------------------------------------------
    //
    // We keep message formats stable and tiny -- the UI uses postMessage
    // with a `type` field and strings, nothing else.

    void handle_message(const std::string& msg) {
        if (msg.find("\"diag\"") != std::string::npos) {
            // Already written to disk by the receiver; nothing else to do.
            return;
        }
        if (msg.find("\"listVersions\"") != std::string::npos) {
            send_versions();
            return;
        }
        if (msg.find("\"run\"") != std::string::npos) {
            dumper::Options opts;
            opts.hash = extract_hash(msg);
            opts.mode = extract_mode(msg);
            opts.output_root = std::filesystem::current_path() / "results";
            opts.profile_mask = extract_profile_mask(msg);
            opts.dump_raw_sections = extract_bool(msg, "rawSections", false);
            opts.dump_vtables      = extract_bool(msg, "dumpVtables", true);
            opts.dump_global_tables= extract_bool(msg, "dumpTables",  true);
            opts.freeform_anchors  = extract_list(msg, "anchors");
            start_run(std::move(opts));
            return;
        }
        if (msg.find("\"stop\"") != std::string::npos) {
            if (runner_) runner_->stop();
            return;
        }
        if (msg.find("\"fetch\"") != std::string::npos) {
            auto hash = extract_field(msg, "hash");
            auto channel = extract_field(msg, "channel");
            start_fetch(hash, channel);
        }
    }

    std::string extract_field(const std::string& msg, const char* key) const {
        std::string pattern = std::string("\"") + key + "\":\"";
        auto k = msg.find(pattern);
        if (k == std::string::npos) return {};
        auto start = k + pattern.size();
        auto end = msg.find('"', start);
        if (end == std::string::npos) return {};
        return msg.substr(start, end - start);
    }

    std::wstring extract_hash(const std::string& msg) const {
        const std::string key = "\"hash\":\"";
        auto k = msg.find(key);
        if (k == std::string::npos) return {};
        auto start = k + key.size();
        auto end = msg.find('"', start);
        if (end == std::string::npos) return {};
        return widen(msg.substr(start, end - start));
    }

    dumper::Options::Mode extract_mode(const std::string& msg) const {
        if (msg.find("\"mode\":\"attach\"") != std::string::npos)
            return dumper::Options::Mode::AttachOnly;
        if (msg.find("\"mode\":\"launch\"") != std::string::npos)
            return dumper::Options::Mode::LaunchOnly;
        return dumper::Options::Mode::AttachOrLaunch;
    }

    std::uint32_t extract_profile_mask(const std::string& msg) const {
        using namespace byte_dumper::sigs;
        auto p = extract_field(msg, "profile");
        if (p == "minimal")  return PROFILE_MINIMAL | PROFILE_STANDARD | PROFILE_FULL;
        if (p == "standard") return PROFILE_STANDARD | PROFILE_FULL;
        if (p == "full")     return PROFILE_ALL;
        if (p == "everything") return PROFILE_ALL;
        if (p == "network")  return PROFILE_FULL | PROFILE_NETWORK | PROFILE_STANDARD;
        if (p == "renderer") return PROFILE_FULL | PROFILE_RENDERER | PROFILE_STANDARD;
        if (p == "luau")     return PROFILE_FULL | PROFILE_LUAUVM | PROFILE_STANDARD;
        return PROFILE_STANDARD | PROFILE_FULL;
    }

    bool extract_bool(const std::string& msg, const char* key, bool dflt) const {
        std::string p1 = std::string("\"") + key + "\":true";
        std::string p2 = std::string("\"") + key + "\":false";
        if (msg.find(p1) != std::string::npos) return true;
        if (msg.find(p2) != std::string::npos) return false;
        return dflt;
    }

    std::vector<std::string> extract_list(const std::string& msg, const char* key) const {
        std::vector<std::string> out;
        std::string pattern = std::string("\"") + key + "\":[";
        auto k = msg.find(pattern);
        if (k == std::string::npos) return out;
        auto start = k + pattern.size();
        auto end = msg.find(']', start);
        if (end == std::string::npos) return out;
        std::size_t i = start;
        while (i < end) {
            if (msg[i] != '"') { ++i; continue; }
            auto e = msg.find('"', i + 1);
            if (e == std::string::npos || e > end) break;
            out.push_back(msg.substr(i + 1, e - i - 1));
            i = e + 1;
        }
        return out;
    }

    void send_versions() {
        auto all = process::list_versions();
        std::ostringstream os;
        os << "{\"type\":\"versions\",\"items\":[";
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (i) os << ",";
            os << "{\"hash\":"
               << js_escape(narrow(all[i].hash))
               << ",\"file_version\":"
               << js_escape(all[i].file_version)
               << ",\"folder\":"
               << js_escape(narrow(all[i].folder.wstring()))
               << "}";
        }
        os << "]}";
        post_json(os.str());
    }

    void start_run(dumper::Options opts) {
        if (runner_ && runner_->busy()) {
            post_json("{\"type\":\"log\",\"level\":\"warn\",\"message\":\"already running\"}");
            return;
        }
        runner_.reset();
        auto log_sink = [this](const dumper::LogEvent& ev) {
            std::string lvl = "info";
            switch (ev.level) {
                case dumper::LogLevel::Info:  lvl = "info";  break;
                case dumper::LogLevel::Ok:    lvl = "ok";    break;
                case dumper::LogLevel::Warn:  lvl = "warn";  break;
                case dumper::LogLevel::Err:   lvl = "err";   break;
                case dumper::LogLevel::Stage: lvl = "stage"; break;
            }
            std::string json = "{\"type\":\"log\",\"level\":\"" + lvl +
                               "\",\"message\":" + js_escape(ev.message) + "}";
            post_json(json);
            if (ev.level == dumper::LogLevel::Stage ||
                ev.level == dumper::LogLevel::Err   ||
                ev.level == dumper::LogLevel::Warn) {
                diag("runner[" + lvl + "]: " + ev.message);
            }
        };
        auto result_sink = [this](const dumper::ResultEvent& ev) {
            std::string json =
                std::string("{\"type\":\"result\",\"category\":") + js_escape(ev.category) +
                ",\"group\":" + js_escape(ev.group) +
                ",\"slug\":"  + js_escape(ev.slug) +
                ",\"value\":" + js_escape(ev.value) +
                ",\"note\":"  + js_escape(ev.note)  + "}";
            post_json(json);
        };
        runner_ = std::make_unique<dumper::Runner>(log_sink, result_sink);
        runner_->run(std::move(opts));
    }

    void start_fetch(std::string hash, std::string channel) {
        post_json("{\"type\":\"log\",\"level\":\"stage\",\"message\":\"stage: fetch\"}");
        std::thread([this, h = std::move(hash), c = std::move(channel)]() mutable {
            std::string want = h;
            if (want.empty()) {
                post_json("{\"type\":\"log\",\"level\":\"info\",\"message\":"
                          + js_escape("resolving channel " + (c.empty() ? std::string("live") : c)) + "}");
                auto resolved = fetch::resolve_channel(c);
                if (!resolved) {
                    post_json("{\"type\":\"log\",\"level\":\"err\",\"message\":\"channel lookup failed\"}");
                    return;
                }
                want = *resolved;
                post_json("{\"type\":\"log\",\"level\":\"ok\",\"message\":" + js_escape("channel -> " + want) + "}");
            }
            post_json("{\"type\":\"log\",\"level\":\"info\",\"message\":" + js_escape("fetching " + want) + "}");
            auto s = fetch::stage(want);
            if (!s.ok) {
                post_json("{\"type\":\"log\",\"level\":\"err\",\"message\":" + js_escape("fetch failed: " + s.error) + "}");
                return;
            }
            char nbuf[64];
            std::snprintf(nbuf, sizeof(nbuf), "%llu", (unsigned long long)s.bytes);
            post_json("{\"type\":\"log\",\"level\":\"ok\",\"message\":"
                      + js_escape(std::string("staged ") + s.hash + "  (" + nbuf + " bytes exe)") + "}");
            post_json("{\"type\":\"log\",\"level\":\"info\",\"message\":"
                      + js_escape("folder: " + s.folder.string()) + "}");
            // Refresh the version list so the UI picks up the new hash.
            send_versions();
        }).detach();
    }

    void post_json(const std::string& json) {
        if (!webview_) return;
        const auto w = widen(json);
        // WebView2 marshalling must happen on the UI thread.
        PostMessageW(hwnd_, WM_APP + 1,
                     reinterpret_cast<WPARAM>(new std::wstring(w)), 0);
    }

    HWND hwnd_ = nullptr;
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> webview_;
    std::unique_ptr<dumper::Runner> runner_;
};

} // namespace byte_dumper::host
