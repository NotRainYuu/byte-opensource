#include "LuauFlags.hpp"

#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Update/Offsets.hpp>

#include <Luau/Common.h>

#include <Windows.h>

#include <charconv>
#include <cctype>
#include <cstring>
#include <string>

namespace
{
    uintptr_t ReadDataBankPointer() noexcept
    {
        __try
        {
            if (!Utils::CheckMemory(Offsets::FLogDataBank))
                return 0;

            return *reinterpret_cast<const uintptr_t*>(Offsets::FLogDataBank);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    bool ParseBool(const std::string& text, bool& value)
    {
        std::string normalized;
        normalized.reserve(text.size());

        for (unsigned char character : text)
            normalized.push_back(static_cast<char>(std::tolower(character)));

        if (normalized == "true" || normalized == "1" || normalized == "yes" || normalized == "on")
        {
            value = true;
            return true;
        }

        if (normalized == "false" || normalized == "0" || normalized == "no" || normalized == "off")
        {
            value = false;
            return true;
        }

        return false;
    }

    bool ParseInt(const std::string& text, int& value)
    {
        const char* first = text.data();
        const char* last = first + text.size();
        const auto result = std::from_chars(first, last, value);

        return result.ec == std::errc{} && result.ptr == last;
    }

    bool ReadRobloxFlag(
        uintptr_t dataBank,
        const char* flagName,
        bool dynamic,
        bool integer,
        std::string& value,
        bool& usedPrefix)
    {
        if (!flagName || !*flagName)
            return false;

        const char* prefix = nullptr;
        if (integer)
            prefix = dynamic ? "DFInt" : "FInt";
        else
            prefix = dynamic ? "DFFlag" : "FFlag";

        const char* candidates[2] = {flagName, nullptr};
        std::string prefixedName;
        if (std::strncmp(flagName, prefix, std::strlen(prefix)) != 0)
        {
            prefixedName.reserve(std::strlen(prefix) + std::strlen(flagName));
            prefixedName.append(prefix);
            prefixedName.append(flagName);
            candidates[1] = prefixedName.c_str();
        }

        for (const char* candidate : candidates)
        {
            if (!candidate)
                continue;

            std::string name(candidate);
            if (Hyperion::GetFFlag(dataBank, &name, &value, true) != 0)
            {
                usedPrefix = candidate != flagName;
                return true;
            }
        }

        return false;
    }

    void OverrideTransportFlag(uintptr_t dataBank)
    {
        // 745 has a direct global variable for UseRbxTransportClient
        __try
        {
            if (Offsets::Raknet::UseRbxTransportClient && Utils::CheckMemory(Offsets::Raknet::UseRbxTransportClient))
            {
                *reinterpret_cast<bool*>(Offsets::Raknet::UseRbxTransportClient) = false;
                OutputDebugStringA("[LuauFlags] Set Raknet::UseRbxTransportClient to false\n");
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            OutputDebugStringA("[LuauFlags] Failed to set Raknet::UseRbxTransportClient\n");
        }
    }

    void LogSyncStats(const LuauFlags::SyncStats& stats)
    {
        char message[256]{};
        sprintf_s(
            message,
            "[LuauFlags] bank=%d bool=%zu/%zu int=%zu/%zu missing=%zu invalid=%zu prefixed=%zu\n",
            stats.bankReady ? 1 : 0,
            stats.boolFlagsUpdated,
            stats.boolFlagsSeen,
            stats.intFlagsUpdated,
            stats.intFlagsSeen,
            stats.missingFlags,
            stats.invalidValues,
            stats.prefixedNamesUsed);
        OutputDebugStringA(message);
    }
}

namespace LuauFlags
{
    SyncStats SyncFromRoblox()
    {
        SyncStats stats;

        const uintptr_t dataBank = ReadDataBankPointer();
        if (!dataBank)
            return stats;

        if (!Utils::CheckMemory(dataBank))
            return stats;

        stats.bankReady = true;

        OverrideTransportFlag(dataBank);

        for (Luau::FValue<bool>* flag = Luau::FValue<bool>::list; flag; flag = flag->next)
        {
            ++stats.boolFlagsSeen;

            std::string value;
            bool usedPrefix = false;
            if (!ReadRobloxFlag(dataBank, flag->name, flag->dynamic, false, value, usedPrefix))
            {
                ++stats.missingFlags;
                continue;
            }

            bool parsedValue = false;
            if (!ParseBool(value, parsedValue))
            {
                ++stats.invalidValues;
                continue;
            }

            flag->value = parsedValue;
            ++stats.boolFlagsUpdated;
            stats.prefixedNamesUsed += usedPrefix ? 1 : 0;
        }

        for (Luau::FValue<int>* flag = Luau::FValue<int>::list; flag; flag = flag->next)
        {
            ++stats.intFlagsSeen;

            std::string value;
            bool usedPrefix = false;
            if (!ReadRobloxFlag(dataBank, flag->name, flag->dynamic, true, value, usedPrefix))
            {
                ++stats.missingFlags;
                continue;
            }

            int parsedValue = 0;
            if (!ParseInt(value, parsedValue))
            {
                ++stats.invalidValues;
                continue;
            }

            flag->value = parsedValue;
            ++stats.intFlagsUpdated;
            stats.prefixedNamesUsed += usedPrefix ? 1 : 0;
        }

        LogSyncStats(stats);
        return stats;
    }
}
