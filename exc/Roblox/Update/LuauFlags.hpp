#pragma once

#include <cstddef>

namespace LuauFlags
{
    struct SyncStats
    {
        bool bankReady = false;
        std::size_t boolFlagsSeen = 0;
        std::size_t boolFlagsUpdated = 0;
        std::size_t intFlagsSeen = 0;
        std::size_t intFlagsUpdated = 0;
        std::size_t missingFlags = 0;
        std::size_t invalidValues = 0;
        std::size_t prefixedNamesUsed = 0;
    };

    // Synchronizes every Luau FFlag/FInt registered by the embedded sources
    // with the matching value in Roblox's FLogDataBank.
    SyncStats SyncFromRoblox();
}
