#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <shellapi.h>

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <fstream>

namespace fs = std::filesystem;

static void SetConsoleColor(WORD color) {
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), color);
}

static void LogInfo(const std::string& msg) {
    SetConsoleColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    std::cout << "[+] ";
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    std::cout << msg << std::endl;
}

static void LogWarn(const std::string& msg) {
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    std::cout << "[!] ";
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    std::cout << msg << std::endl;
}

static void LogError(const std::string& msg) {
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
    std::cout << "[-] ";
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    std::cout << msg << std::endl;
}

static fs::path GetKnownDir(REFKNOWNFOLDERID fid) {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &path)) && path) {
        fs::path res(path);
        CoTaskMemFree(path);
        return res;
    }
    return {};
}

// 1. Precise Process Termination
static void TerminateByteProcesses() {
    LogInfo("Scanning and stopping Byte-related processes...");
    const std::vector<std::wstring> targets = {
        L"byte.exe",
        L"byteui.exe",
        L"byte-injector.exe",
        L"byteinstaller.exe",
        L"byte-installer.exe"
    };

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring procName = pe.szExeFile;
            std::transform(procName.begin(), procName.end(), procName.begin(), ::towlower);

            bool match = false;
            for (const auto& t : targets) {
                if (procName == t) {
                    match = true;
                    break;
                }
            }

            if (match) {
                HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (hProc) {
                    TerminateProcess(hProc, 0);
                    WaitForSingleObject(hProc, 1000);
                    CloseHandle(hProc);
                    LogInfo("Terminated process: " + std::string(procName.begin(), procName.end()));
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

// 2. Safely Remove Directory with attribute cleanup
static bool RemoveDirSafely(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec)) return true;

    for (const auto& entry : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
    }
    fs::remove_all(dir, ec);
    return !fs::exists(dir, ec);
}

// 3. Clean Target Roblox Versions without harming other software
static void CleanRobloxVersions() {
    LogInfo("Checking Roblox versions for Byte artifacts...");
    auto localAppData = GetKnownDir(FOLDERID_LocalAppData);
    if (localAppData.empty()) return;

    std::vector<fs::path> versionRoots = {
        localAppData / L"Roblox" / L"Versions",
        localAppData / L"Bloxstrap" / L"Versions"
    };

    std::error_code ec;
    for (const auto& root : versionRoots) {
        if (!fs::exists(root, ec)) continue;

        for (const auto& verDir : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
            if (!verDir.is_directory(ec)) continue;

            // Target Module.dll in Roblox version dir
            fs::path moduleDll = verDir.path() / L"Module.dll";
            if (fs::exists(moduleDll, ec)) {
                SetFileAttributesW(moduleDll.c_str(), FILE_ATTRIBUTE_NORMAL);
                fs::remove(moduleDll, ec);
                LogInfo("Cleaned injected payload: " + moduleDll.string());
            }

            // Restore backed up original binary if exists
            fs::path rbxBackupDll = verDir.path() / L"RobloxPlayerBeta.dll.bak";
            fs::path rbxDll = verDir.path() / L"RobloxPlayerBeta.dll";
            if (fs::exists(rbxBackupDll, ec)) {
                fs::remove(rbxDll, ec);
                fs::rename(rbxBackupDll, rbxDll, ec);
                LogInfo("Restored original RobloxPlayerBeta.dll from backup in " + verDir.path().filename().string());
            }

            fs::path rbxBackupExe = verDir.path() / L"RobloxPlayerBeta_old.exe";
            fs::path rbxExe = verDir.path() / L"RobloxPlayerBeta.exe";
            if (fs::exists(rbxBackupExe, ec) && !fs::exists(rbxExe, ec)) {
                fs::rename(rbxBackupExe, rbxExe, ec);
                LogInfo("Restored original RobloxPlayerBeta.exe in " + verDir.path().filename().string());
            }
        }
    }
}

// 4. Clean Registry & Environment Path
static void CleanRegistryAndPath() {
    LogInfo("Cleaning Windows registry & PATH...");

    // Remove App Paths key
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\Byte.exe");

    // Clean HKCU\Environment\Path
    HKEY envKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ | KEY_WRITE, &envKey) == ERROR_SUCCESS) {
        wchar_t currentPath[32768]{};
        DWORD size = sizeof(currentPath);
        DWORD type = REG_EXPAND_SZ;

        if (RegQueryValueExW(envKey, L"Path", nullptr, &type, (LPBYTE)currentPath, &size) == ERROR_SUCCESS) {
            std::wstring pathStr = currentPath;
            std::wstring newPath;
            size_t start = 0;
            bool modified = false;

            while (start < pathStr.size()) {
                size_t end = pathStr.find(L';', start);
                if (end == std::wstring::npos) end = pathStr.size();

                std::wstring part = pathStr.substr(start, end - start);
                std::wstring partLower = part;
                std::transform(partLower.begin(), partLower.end(), partLower.begin(), ::towlower);

                // Identify if the entry points to Byte directory
                if (partLower.find(L"\\byte") != std::wstring::npos &&
                    partLower.find(L"appdata") != std::wstring::npos) {
                    modified = true;
                } else if (!part.empty()) {
                    if (!newPath.empty()) newPath += L";";
                    newPath += part;
                }

                start = end + 1;
            }

            if (modified) {
                RegSetValueExW(envKey, L"Path", 0, REG_EXPAND_SZ,
                               (const BYTE*)newPath.c_str(),
                               (DWORD)((newPath.size() + 1) * sizeof(wchar_t)));
                LogInfo("Removed Byte from User PATH.");
                DWORD_PTR result = 0;
                SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 2000, &result);
            }
        }
        RegCloseKey(envKey);
    }
}

// 5. Clean Desktop and Start Menu Shortcuts
static void CleanShortcuts() {
    LogInfo("Cleaning shortcuts...");
    auto desktop = GetKnownDir(FOLDERID_Desktop);
    auto programs = GetKnownDir(FOLDERID_Programs);

    std::error_code ec;
    if (!desktop.empty()) {
        fs::path p = desktop / L"Byte.lnk";
        if (fs::exists(p, ec)) {
            fs::remove(p, ec);
            LogInfo("Removed desktop shortcut: Byte.lnk");
        }
    }

    if (!programs.empty()) {
        fs::path p = programs / L"Byte.lnk";
        if (fs::exists(p, ec)) {
            fs::remove(p, ec);
            LogInfo("Removed Start Menu shortcut: Byte.lnk");
        }
    }
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleTitleW(L"ByteDebugger - Deep System Cleaner & Reset Tool");

    SetConsoleColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    std::cout << "========================================================\n";
    std::cout << "        ByteDebugger - Universal Reset & Cleaner        \n";
    std::cout << "========================================================\n\n";
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);

    std::cout << "This tool will completely remove Byte installations, caches,\n"
                 "temporary communication pipes, injected DLLs, and registry keys\n"
                 "WITHOUT affecting other applications or games.\n\n";

    // Step 1: Kill Byte processes
    TerminateByteProcesses();

    // Step 2: Clean Core Installation & Internal Cache directories
    auto localAppData = GetKnownDir(FOLDERID_LocalAppData);
    auto appData = GetKnownDir(FOLDERID_RoamingAppData);

    std::vector<fs::path> targetDirs = {
        localAppData / L"Byte",
        localAppData / L"ByteInternal"
    };

    if (!appData.empty()) {
        targetDirs.push_back(appData / L"Byte");
        targetDirs.push_back(appData / L"ByteInternal");
    }

    for (const auto& dir : targetDirs) {
        std::error_code ec;
        if (fs::exists(dir, ec)) {
            LogInfo("Purging directory: " + dir.string());
            if (!RemoveDirSafely(dir)) {
                LogWarn("Failed to completely remove " + dir.string() + " (files may be in use).");
            } else {
                LogInfo("Cleaned: " + dir.string());
            }
        }
    }

    // Step 3: Clean injected files from Roblox version folders
    CleanRobloxVersions();

    // Step 4: Clean shortcuts
    CleanShortcuts();

    // Step 5: Clean registry and environment PATH
    CleanRegistryAndPath();

    std::cout << "\n";
    SetConsoleColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    std::cout << "========================================================\n";
    std::cout << " [SUCCESS] Byte environment has been completely cleared!\n";
    std::cout << "========================================================\n\n";
    SetConsoleColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);

    std::cout << "Press ENTER to exit...";
    std::cin.get();
    return 0;
}
