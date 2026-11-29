#include "Communication.hpp"

#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <system_error>

#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Core/debug_trace.hpp>
#include <Core/auth.hpp>

namespace fs = std::filesystem;

namespace
{
    std::atomic<bool> Running{ false };
    std::thread CommunicationThread;

    fs::path ComDirectory;
    fs::path ProcessDirectory;
    fs::path CommunicationFile;

    constexpr size_t MaxScriptSize = 8 * 1024 * 1024;

    std::wstring GetLocalAppData()
    {
        wchar_t Buffer[MAX_PATH]{};

        DWORD Length = GetEnvironmentVariableW(
            L"LOCALAPPDATA",
            Buffer,
            MAX_PATH
        );

        if (Length == 0 || Length >= MAX_PATH)
            return {};

        return std::wstring(Buffer, Length);
    }

    bool IsProcessRunning(DWORD ProcessId)
    {
        if (ProcessId == 0)
            return false;

        HANDLE ProcessHandle = OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
            FALSE,
            ProcessId
        );

        if (!ProcessHandle)
        {

            ProcessHandle = OpenProcess(
                SYNCHRONIZE,
                FALSE,
                ProcessId
            );

            if (!ProcessHandle)
                return false;
        }

        DWORD ExitCode = STILL_ACTIVE;

        if (!GetExitCodeProcess(ProcessHandle, &ExitCode))
        {
            CloseHandle(ProcessHandle);
            return false;
        }

        const bool Alive = (ExitCode == STILL_ACTIVE);

        CloseHandle(ProcessHandle);

        return Alive;
    }

    bool IsNumericPidFolder(const fs::path& Path, DWORD& OutPid)
    {
        if (!fs::is_directory(Path))
            return false;

        const std::wstring Name = Path.filename().wstring();

        if (Name.empty())
            return false;

        for (wchar_t Character : Name)
        {
            if (Character < L'0' || Character > L'9')
                return false;
        }

        try
        {
            unsigned long long Value = std::stoull(Name);

            if (Value == 0 || Value > MAXDWORD)
                return false;

            OutPid = static_cast<DWORD>(Value);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    void CleanupDeadProcesses()
    {
        std::error_code Error;

        if (!fs::exists(ComDirectory, Error))
            return;

        for (const auto& Entry : fs::directory_iterator(
            ComDirectory,
            fs::directory_options::skip_permission_denied,
            Error))
        {
            if (Error)
                break;

            DWORD ProcessId = 0;

            if (!IsNumericPidFolder(Entry.path(), ProcessId))
                continue;

            if (ProcessId == GetCurrentProcessId())
                continue;

            if (!IsProcessRunning(ProcessId))
            {
                std::error_code RemoveError;

                fs::remove_all(
                    Entry.path(),
                    RemoveError
                );
            }
        }
    }

    bool ClearFile()
    {
        std::ofstream File(
            CommunicationFile,
            std::ios::binary |
            std::ios::trunc
        );

        return File.good();
    }

    bool ReadAndClearFile(std::string& OutScript)
    {
        OutScript.clear();

        std::error_code Error;

        if (!fs::exists(CommunicationFile, Error))
            return false;

        const auto FileSize = fs::file_size(
            CommunicationFile,
            Error
        );

        if (Error || FileSize == 0)
            return false;

        if (FileSize > MaxScriptSize)
        {

            ClearFile();
            return false;
        }

        std::ifstream File(
            CommunicationFile,
            std::ios::binary
        );

        if (!File.is_open())
            return false;

        OutScript.resize(static_cast<size_t>(FileSize));

        File.read(
            OutScript.data(),
            static_cast<std::streamsize>(FileSize)
        );

        const std::streamsize BytesRead = File.gcount();

        File.close();

        if (BytesRead <= 0)
        {
            OutScript.clear();
            return false;
        }

        OutScript.resize(static_cast<size_t>(BytesRead));

        ClearFile();

        return !OutScript.empty();
    }

    void CommunicationLoop()
    {
        BYTE_TRACE("CommunicationLoop: enter, polling '%ls'",
                   CommunicationFile.wstring().c_str());
        unsigned iter = 0;
        while (Running.load(std::memory_order_acquire))
        {
            iter++;
            if ((iter % 400) == 0)
                BYTE_TRACE("CommunicationLoop: heartbeat iter=%u (~10s)", iter);

            std::string Script;

            if (ReadAndClearFile(Script))
            {
                BYTE_TRACE("CommunicationLoop: picked up script len=%u",
                           (unsigned)Script.size());
                // Covers the gap between a missed heartbeat and the watchdog
                // ending the process: no live session, no execution.
                if (!auth::is_live())
                {
                    BYTE_TRACE("CommunicationLoop: auth not live, script dropped");
                    continue;
                }
                try
                {
                    TaskScheduler::SendScript(Script);
                }
                catch (...)
                {
                    BYTE_TRACE("CommunicationLoop: SendScript threw, swallowed");
                }
            }

            std::this_thread::sleep_for(
                std::chrono::milliseconds(25)
            );
        }
        BYTE_TRACE("CommunicationLoop: exit (Running=false)");
    }
}

void Communication::Initialize()
{
    BYTE_TRACE("Communication::Initialize: enter");

    bool Expected = false;

    if (!Running.compare_exchange_strong(
        Expected,
        true,
        std::memory_order_acq_rel))
    {
        BYTE_TRACE("Communication::Initialize: already running, bailing");
        return;
    }

    const std::wstring LocalAppData = GetLocalAppData();

    if (LocalAppData.empty())
    {
        BYTE_TRACE("Communication::Initialize: LOCALAPPDATA env empty, aborting");
        Running.store(false, std::memory_order_release);
        return;
    }

    ComDirectory =
        fs::path(LocalAppData) /
        L"ByteInternal" /
        L"Com";

    BYTE_TRACE("Communication::Initialize: ComDirectory='%ls'",
               ComDirectory.wstring().c_str());

    std::error_code Error;

    fs::create_directories(
        ComDirectory,
        Error
    );

    if (Error)
    {
        BYTE_TRACE("Communication::Initialize: create_directories(Com) FAILED: %s",
                   Error.message().c_str());
        Running.store(false, std::memory_order_release);
        return;
    }

    BYTE_TRACE("Communication::Initialize: sweeping dead PID folders");
    CleanupDeadProcesses();

    const DWORD ProcessId = GetCurrentProcessId();
    BYTE_TRACE("Communication::Initialize: own PID=%lu", ProcessId);

    ProcessDirectory =
        ComDirectory /
        std::to_wstring(ProcessId);

    fs::create_directories(
        ProcessDirectory,
        Error
    );

    if (Error)
    {
        BYTE_TRACE("Communication::Initialize: create_directories(pid) FAILED: %s",
                   Error.message().c_str());
        Running.store(false, std::memory_order_release);
        return;
    }

    CommunicationFile =
        ProcessDirectory /
        L"txt.txt";

    BYTE_TRACE("Communication::Initialize: CommunicationFile='%ls'",
               CommunicationFile.wstring().c_str());

    ClearFile();

    CommunicationThread = std::thread(
        CommunicationLoop
    );

    CommunicationThread.detach();
    BYTE_TRACE("Communication::Initialize: exit — CommunicationLoop thread detached");
}
