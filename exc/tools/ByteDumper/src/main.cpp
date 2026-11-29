// ByteDumper -- entry point.

#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include "cli.hpp"
#include "host.hpp"

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    byte_dumper::host::diag("wWinMain entered");

    // Headless path: `ByteDumper.exe --cli ...` runs the pipeline on the
    // console with no WebView2.
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool cli = false;
    for (int i = 1; i < argc; ++i) if (_wcsicmp(argv[i], L"--cli") == 0) cli = true;
    if (cli) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        int rc = byte_dumper::cli::run(argc, argv);
        CoUninitialize();
        LocalFree(argv);
        return rc;
    }
    LocalFree(argv);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    byte_dumper::host::Host host;
    const auto rc = host.run(hInstance, nCmdShow);
    byte_dumper::host::diag("wWinMain exiting rc=" + std::to_string(rc));
    CoUninitialize();
    return rc;
}
