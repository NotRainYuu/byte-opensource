// ByteDumper -- headless command-line runner.
//
// Usage:
//   ByteDumper.exe --cli [--hash <version-...|path>] [--profile <name>]
//                        [--mode attach|launch|auto] [--raw] [--out <dir>]
//                        [--list] [--anchor "<string>"]...
//
// Runs the full dump pipeline synchronously, streaming the log to a console
// (allocated on demand) and writing the result files. No WebView2 needed.

#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include <windows.h>

#include "dumper.hpp"
#include "process.hpp"

namespace byte_dumper::cli {

inline void ensure_console() {
    // If stdout is already redirected (e.g. `ByteDumper --cli > out.txt`),
    // leave it alone so the redirect captures our output. Otherwise attach to
    // the parent console or allocate one.
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD type = out ? GetFileType(out) : FILE_TYPE_UNKNOWN;
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
}

inline std::string wto(const std::wstring& w) { return process::narrow_utf8(w); }

inline const wchar_t* find_arg(int argc, wchar_t** argv, const wchar_t* key) {
    for (int i = 1; i < argc - 1; ++i) if (_wcsicmp(argv[i], key) == 0) return argv[i + 1];
    return nullptr;
}
inline bool has_flag(int argc, wchar_t** argv, const wchar_t* key) {
    for (int i = 1; i < argc; ++i) if (_wcsicmp(argv[i], key) == 0) return true;
    return false;
}

inline std::uint32_t profile_mask(const std::wstring& p) {
    using namespace sigs;
    if (p == L"minimal")    return PROFILE_MINIMAL | PROFILE_STANDARD | PROFILE_FULL;
    if (p == L"standard")   return PROFILE_STANDARD | PROFILE_FULL;
    if (p == L"full")       return PROFILE_ALL;
    if (p == L"everything") return PROFILE_ALL;
    if (p == L"network")    return PROFILE_FULL | PROFILE_NETWORK | PROFILE_STANDARD;
    if (p == L"renderer")   return PROFILE_FULL | PROFILE_RENDERER | PROFILE_STANDARD;
    if (p == L"luau")       return PROFILE_FULL | PROFILE_LUAUVM | PROFILE_STANDARD;
    return PROFILE_STANDARD | PROFILE_FULL;
}

inline int run(int argc, wchar_t** argv) {
    ensure_console();
    std::printf("\nByteDumper CLI\n");
    std::printf("https://discord.gg/xbyte\n\n");

    if (has_flag(argc, argv, L"--list")) {
        auto all = process::list_versions();
        std::printf("discovered %zu version(s):\n", all.size());
        for (auto& v : all)
            std::printf("  %-28s  %s\n  %s\n", wto(v.hash).c_str(),
                        v.file_version.c_str(), wto(v.folder.wstring()).c_str());
        if (all.empty())
            std::printf("  (none under Roblox/Fishstrap/Bloxstrap/Voidstrap)\n");
        return 0;
    }

    dumper::Options opts;
    if (auto h = find_arg(argc, argv, L"--hash")) opts.hash = h;
    if (auto p = find_arg(argc, argv, L"--profile")) opts.profile_mask = profile_mask(p);
    if (auto m = find_arg(argc, argv, L"--mode")) {
        std::wstring mode = m;
        if (mode == L"attach") opts.mode = dumper::Options::Mode::AttachOnly;
        else if (mode == L"launch") opts.mode = dumper::Options::Mode::LaunchOnly;
    }
    opts.dump_raw_sections = has_flag(argc, argv, L"--raw");
    if (auto o = find_arg(argc, argv, L"--out")) opts.output_root = std::filesystem::path(o);
    else opts.output_root = std::filesystem::current_path() / "results";
    for (int i = 1; i < argc - 1; ++i)
        if (_wcsicmp(argv[i], L"--anchor") == 0) opts.freeform_anchors.push_back(wto(argv[i + 1]));

    bool done = false;
    auto log_sink = [](const dumper::LogEvent& ev) {
        const char* tag = "..";
        switch (ev.level) {
            case dumper::LogLevel::Info:  tag = "  "; break;
            case dumper::LogLevel::Ok:    tag = "ok"; break;
            case dumper::LogLevel::Warn:  tag = "!!"; break;
            case dumper::LogLevel::Err:   tag = "XX"; break;
            case dumper::LogLevel::Stage: tag = ">>"; break;
        }
        std::printf("[%s] %s\n", tag, ev.message.c_str());
        std::fflush(stdout);
    };
    int rows = 0;
    auto result_sink = [&](const dumper::ResultEvent& ev) { ++rows; };

    dumper::Runner runner(log_sink, result_sink);
    runner.run(std::move(opts));
    // Block until the worker finishes.
    while (runner.busy()) Sleep(100);
    (void)done;
    std::printf("\n%d rows emitted. results under the output dir.\n", rows);
    std::printf("press Enter to exit...\n");
    (void)std::getchar();
    return 0;
}

} // namespace byte_dumper::cli
