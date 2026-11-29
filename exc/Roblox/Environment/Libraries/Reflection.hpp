#pragma once

#include <lstate.h>
#include <lualib.h>
#include <Roblox/Update/Offsets.hpp>
#include <Roblox/Shared/CrashHandler.hpp>
#include <Core/debug_trace.hpp>
#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <stdio.h>
#include <stdarg.h>

// Per-call reflection tracing. Each line costs two file open/append/close
// cycles, so it is compiled out unless explicitly requested.
#if defined(BYTE_REFLECTION_DEBUG)
#define REFL_DBG(...) ::CrashHandler::DebugLog(__VA_ARGS__)
#else
#define REFL_DBG(...) ((void)0)
#endif

static bool IsRobloxInstance(lua_State* L, int idx)
{
    if (!lua_isuserdata(L, idx)) return false;
    lua_getglobal(L, "typeof");
    lua_pushvalue(L, idx);
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) { lua_pop(L, 1); return false; }
    bool ok = lua_isstring(L, -1) && strcmp(lua_tostring(L, -1), "Instance") == 0;
    lua_pop(L, 1);
    return ok;
}

namespace Reflection
{
    inline std::uint64_t fnv1a_property_name(const char* bytes, size_t length) noexcept
    {
        constexpr std::uint64_t offset = 0xCBF29CE484222325ull;
        constexpr std::uint64_t prime = 0x100000001B3ull;
        std::uint64_t hash = offset;
        if (!bytes) return 0;
        for (size_t i = 0; i < length; ++i)
        {
            hash ^= static_cast<std::uint8_t>(bytes[i]);
            hash *= prime;
        }
        return hash;
    }

    struct CallbackRecord
    {
        int FunctionRef = LUA_NOREF;
        uint64_t Generation = 0;
    };

    struct ScriptableOverride
    {
        bool enabled = false;
        uintptr_t entry = 0;
        uintptr_t descriptor = 0;
    };
    inline std::unordered_map<uintptr_t, std::unordered_map<std::string, ScriptableOverride>> scriptable_overrides;
    inline std::unordered_map<uintptr_t, bool> scriptable_defaults;
    inline std::unordered_map<uintptr_t, std::unordered_map<std::string, CallbackRecord>> callback_values;
    inline std::recursive_mutex reflection_call_mutex;
    inline std::recursive_mutex reflection_state_mutex;
    inline std::recursive_mutex descriptor_mutation_mutex;
    inline std::atomic<bool> accepting_reflection_calls{false};
    inline global_State* reflection_global = nullptr;
    inline int reflection_instance_tag = -1;
    inline bool IsActiveState(lua_State* L);
    inline int native_memory_fault_filter(unsigned long code) noexcept
    {
        return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR
            ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
    }
    inline constexpr unsigned long MsvcCppExceptionCode = 0xE06D7363;
    inline int native_getter_fault_filter(unsigned long code) noexcept
    {
        return code == MsvcCppExceptionCode ? EXCEPTION_EXECUTE_HANDLER : native_memory_fault_filter(code);
    }
    inline std::recursive_mutex shared_string_ref_mutex;
    inline bool can_read(uintptr_t address, size_t size = sizeof(uintptr_t)) noexcept;
    inline bool can_write(uintptr_t address, size_t size) noexcept;
    inline bool can_execute(uintptr_t address) noexcept;
    inline bool checked_add(uintptr_t base, uintptr_t offset, uintptr_t& result) noexcept;
    inline bool is_valid_property_descriptor(uintptr_t prop) noexcept;
    template <typename T>
    static bool read_value(uintptr_t address, T& value);
    inline uintptr_t seh_read_ptr(uintptr_t addr) noexcept;
    inline bool seh_write_u32(uintptr_t addr, uint32_t val) noexcept;
    inline uint32_t seh_read_u32(uintptr_t addr) noexcept;

    inline void ResetLibraryState()
    {
        accepting_reflection_calls.store(false, std::memory_order_release);
        REFL_DBG("ResetLibraryState");
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);
        std::lock_guard<std::recursive_mutex> descriptor_lock(descriptor_mutation_mutex);
        std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
        scriptable_overrides.clear();
        scriptable_defaults.clear();
        callback_values.clear();
        reflection_global = nullptr;
        reflection_instance_tag = -1;
    }

    inline void TrackCallbackValue(lua_State* L, int instanceIndex, int propertyIndex, int valueIndex)
    {
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);
        if (!L || !lua_isuserdata(L, instanceIndex) || !lua_isstring(L, propertyIndex) ||
            !lua_isfunction(L, valueIndex))
            return;

        uintptr_t instance = 0;
        void* userdata = lua_touserdata(L, instanceIndex);
        if (!userdata || !can_read(reinterpret_cast<uintptr_t>(userdata)) ||
            !(instance = *reinterpret_cast<uintptr_t*>(userdata)))
            return;

        const char* property = lua_tostring(L, propertyIndex);
        if (!property || !property[0])
            return;

        lua_pushvalue(L, valueIndex);
        const int functionRef = lua_ref(L, -1);
        lua_pop(L, 1);
        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            callback_values[instance][property] = {
                functionRef
            };
        }
    }

    inline bool can_read(uintptr_t address, size_t size) noexcept
    {
        if (address < 0x10000 || size == 0 ||
            address > (std::numeric_limits<uintptr_t>::max)() - (size - 1))
            return false;

        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0)
            return false;

        if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            return false;

        const uintptr_t regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        if (regionBase > (std::numeric_limits<uintptr_t>::max)() - mbi.RegionSize)
            return false;

        const uintptr_t regionEnd = regionBase + mbi.RegionSize;
        const bool ok = address >= regionBase && address < regionEnd &&
            size <= regionEnd - address;
        return ok;
    }

    inline bool checked_add(uintptr_t base, uintptr_t offset, uintptr_t& result) noexcept
    {
        if (base > (std::numeric_limits<uintptr_t>::max)() - offset)
            return false;

        result = base + offset;
        return true;
    }

    inline bool can_write(uintptr_t address, size_t size) noexcept
    {
        if (!can_read(address, size))
            return false;

        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0)
            return false;

        const DWORD protect = mbi.Protect & 0xFFu;
        return protect == PAGE_READWRITE ||
            protect == PAGE_WRITECOPY ||
            protect == PAGE_EXECUTE_READWRITE ||
            protect == PAGE_EXECUTE_WRITECOPY;
    }

    inline bool can_execute(uintptr_t address) noexcept
    {
        if (address < 0x10000)
            return false;

        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0 ||
            mbi.State != MEM_COMMIT ||
            (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
            return false;

        const DWORD protect = mbi.Protect & 0xFFu;
        return protect == PAGE_EXECUTE ||
            protect == PAGE_EXECUTE_READ ||
            protect == PAGE_EXECUTE_READWRITE ||
            protect == PAGE_EXECUTE_WRITECOPY;
    }

    inline uintptr_t seh_read_ptr(uintptr_t addr) noexcept {
        __try { return *reinterpret_cast<uintptr_t*>(addr); }
        __except (EXCEPTION_EXECUTE_HANDLER) { REFL_DBG("seh_read_ptr EXCEPTION @ 0x%llX", (unsigned long long)addr); return 0; }
    }
    inline bool seh_write_u32(uintptr_t addr, uint32_t val) noexcept {
        __try { *reinterpret_cast<uint32_t*>(addr) = val; return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { REFL_DBG("seh_write_u32 EXCEPTION @ 0x%llX", (unsigned long long)addr); return false; }
    }
    inline uint32_t seh_read_u32(uintptr_t addr) noexcept {
        __try { return *reinterpret_cast<uint32_t*>(addr); }
        __except (EXCEPTION_EXECUTE_HANDLER) { REFL_DBG("seh_read_u32 EXCEPTION @ 0x%llX", (unsigned long long)addr); return 0; }
    }
    inline uint64_t seh_read_u64(uintptr_t addr) noexcept {
        __try { return *reinterpret_cast<uint64_t*>(addr); }
        __except (EXCEPTION_EXECUTE_HANDLER) { REFL_DBG("seh_read_u64 EXCEPTION @ 0x%llX", (unsigned long long)addr); return 0; }
    }

    template<typename T>
    static bool read_value(std::uintptr_t address, T& result)
    {
        static_assert(std::is_trivially_copyable_v<T>);

        if (!address || !can_read(address, sizeof(T)))
            return false;

        __try
        {
            std::memcpy(&result, reinterpret_cast<const void*>(address), sizeof(T));
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("read_value EXCEPTION @ 0x%llX size=%zu",
                (unsigned long long)address, sizeof(T));
            return false;
        }
    }

    inline bool is_valid_property_descriptor(uintptr_t prop) noexcept
    {
        if (prop < 0x10000)
            return false;

        uintptr_t nameAddress = 0;
        uintptr_t typeInfoAddress = 0;
        uintptr_t flagsAddress = 0;
        uintptr_t getSetAddress = 0;
        if (!checked_add(prop, Offsets::Property::Name, nameAddress) ||
            !checked_add(prop, Offsets::Property::TypeInfo, typeInfoAddress) ||
            !checked_add(prop, Offsets::Property::Flags, flagsAddress) ||
            !checked_add(prop, Offsets::Property::GetSet, getSetAddress) ||
            !can_read(nameAddress, sizeof(uintptr_t)) ||
            !can_read(typeInfoAddress, sizeof(uintptr_t)) ||
            !can_read(flagsAddress, sizeof(std::uint32_t)) ||
            !can_read(getSetAddress, sizeof(uintptr_t)))
            return false;

        const uintptr_t name = seh_read_ptr(nameAddress);
        const uintptr_t typeInfo = seh_read_ptr(typeInfoAddress);
        const uintptr_t getSet = seh_read_ptr(getSetAddress);
        uintptr_t typeNumAddress = 0;
        if (!name || !typeInfo || !getSet ||
            !can_read(name, sizeof(uintptr_t)) ||
            !checked_add(typeInfo, Offsets::TypeInfo::TypeNum, typeNumAddress) ||
            !can_read(typeNumAddress, sizeof(std::uint32_t)) ||
            !can_read(getSet, sizeof(uintptr_t)))
            return false;

        std::uint32_t type = 0;
        if (!read_value(typeNumAddress, type) ||
            type > static_cast<std::uint32_t>(
            Offsets::ReflectionValueType::Type_ScopedInstanceIdentity))
            return false;

        return true;
    }

    inline bool copy_embedded_msvc_string_seh(uintptr_t string_object, std::string& output);

    inline bool find_property_by_name(uintptr_t entries, std::uint32_t memberCount,
        const char* propertyName, size_t propertyNameLength,
        std::uintptr_t& out_prop, std::uintptr_t* out_entry)
    {
        for (std::uint32_t slot = 0; slot < memberCount; ++slot)
        {
            const uintptr_t entry = entries + static_cast<uintptr_t>(slot) * Offsets::MemberMap::EntryStride;
            std::uint32_t kind = 0;
            if (!read_value(entry + sizeof(uintptr_t), kind) || (kind != 0 && kind != 4))
                continue;

            const uintptr_t candidate = seh_read_ptr(entry);
            if (!candidate || !is_valid_property_descriptor(candidate))
                continue;

            std::string candidateName;
            if (!copy_embedded_msvc_string_seh(seh_read_ptr(candidate + Offsets::Property::Name), candidateName))
                continue;

            if (candidateName.size() == propertyNameLength &&
                std::memcmp(candidateName.data(), propertyName, propertyNameLength) == 0)
            {
                REFL_DBG("resolve_property: name-scan hit slot=%u desc=0x%llX", slot,
                    (unsigned long long)candidate);
                out_prop = candidate;
                if (out_entry) *out_entry = entry;
                return true;
            }
        }
        return false;
    }

    struct ReflectedMemberTable
    {
        uintptr_t entries = 0;
        std::uint32_t count = 0;
    };

    inline bool resolve_property(lua_State* L, std::uintptr_t& out_instance,
        std::uintptr_t& out_prop, std::uintptr_t* out_entry = nullptr,
        ReflectedMemberTable* out_table = nullptr)
    {
        out_instance = 0;
        out_prop = 0;
        if (out_entry) *out_entry = 0;
        if (out_table) *out_table = {};

        if (!IsActiveState(L) || lua_type(L, 1) != LUA_TUSERDATA || lua_type(L, 2) != LUA_TSTRING ||
            reflection_instance_tag < 0 || lua_userdatatag(L, 1) != reflection_instance_tag ||
            lua_objlen(L, 1) < static_cast<int>(sizeof(uintptr_t)))
        {
            REFL_DBG("resolve_property: reject guard-A type1=%d type2=%d tag=%d objlen=%d",
                lua_type(L, 1), lua_type(L, 2), lua_userdatatag(L, 1), (int)lua_objlen(L, 1));
            return false;
        }

        void* userdata = lua_touserdata(L, 1);
        if (!userdata || !read_value(reinterpret_cast<std::uintptr_t>(userdata), out_instance) ||
            !out_instance ||
            out_instance > (std::numeric_limits<uintptr_t>::max)() -
                Offsets::Instance::ClassDescriptor - sizeof(uintptr_t) ||
            !can_read(out_instance + Offsets::Instance::ClassDescriptor, sizeof(uintptr_t)))
        {
            REFL_DBG("resolve_property: reject guard-B inst=0x%llX",
                (unsigned long long)out_instance);
            return false;
        }

        uintptr_t self = 0;
        if (!read_value(out_instance + sizeof(uintptr_t), self) || self != out_instance)
        {
            REFL_DBG("resolve_property: reject guard-C inst=0x%llX self=0x%llX",
                (unsigned long long)out_instance, (unsigned long long)self);
            return false;
        }

        size_t propertyNameLength = 0;
        const char* propertyName = lua_tolstring(L, 2, &propertyNameLength);
        if (!propertyName || propertyNameLength == 0 ||
            std::memchr(propertyName, '\0', propertyNameLength) != nullptr)
        {
            REFL_DBG("resolve_property: reject guard-D name=%s len=%zu",
                propertyName ? propertyName : "(null)", propertyNameLength);
            return false;
        }

        uintptr_t propertyKey = 0;
        int atom = -1;
        const uintptr_t ktable = reinterpret_cast<uintptr_t>(Hyperion::KTable);
        constexpr std::uintptr_t MaxAtom = 0x100000;
        if (lua_tostringatom(L, 2, &atom) && atom >= 0 && ktable &&
            static_cast<std::uintptr_t>(atom) < MaxAtom)
        {
            const uintptr_t keyAddress = ktable +
                static_cast<std::uintptr_t>(atom) * sizeof(uintptr_t);
            if (!can_read(keyAddress, sizeof(uintptr_t)) || !read_value(keyAddress, propertyKey))
                propertyKey = 0;
        }

        uintptr_t classDescriptor = 0;
        if (!read_value(out_instance + Offsets::Instance::ClassDescriptor, classDescriptor) ||
            !classDescriptor ||
            classDescriptor > (std::numeric_limits<uintptr_t>::max)() -
                Offsets::MemberMap::Shift - sizeof(uintptr_t))
        {
            REFL_DBG("resolve_property: reject guard-E name=%s cd=0x%llX",
                propertyName, (unsigned long long)classDescriptor);
            return false;
        }
        const uintptr_t propertyMap = classDescriptor + Offsets::RobloxProperty::PropertyMapOffset;
        if (propertyMap < classDescriptor ||
            !can_read(propertyMap, sizeof(uintptr_t)))
        {
            REFL_DBG("resolve_property: reject guard-F name=%s pmap=0x%llX",
                propertyName, (unsigned long long)propertyMap);
            return false;
        }

        uintptr_t ctrl = 0;
        uintptr_t entries = 0;
        std::uint32_t mask = 0;
        std::uint32_t shift = 0;

        if (!read_value(classDescriptor + Offsets::MemberMap::Ctrl, ctrl) ||
            !read_value(classDescriptor + Offsets::MemberMap::Entries, entries) ||
            !read_value(classDescriptor + Offsets::MemberMap::Mask, mask) ||
            !read_value(classDescriptor + Offsets::MemberMap::Shift, shift) ||
            !ctrl || !entries || shift == 0 || shift > 20 || mask > 0x00FFFFFFu)
        {
            REFL_DBG("resolve_property: reject guard-G name=%s ctrl=0x%llX entries=0x%llX mask=0x%X shift=%u",
                propertyName, (unsigned long long)ctrl, (unsigned long long)entries, mask, shift);
            return false;
        }

        const std::uint64_t bucketCount = std::uint64_t{1} << shift;
        const std::uint64_t controlBytes = bucketCount * sizeof(std::uint32_t);
        const std::uint64_t entryCount = static_cast<std::uint64_t>(mask) + 1;
        const std::uint64_t entryBytes = entryCount * Offsets::MemberMap::EntryStride;
        if (controlBytes > (std::numeric_limits<size_t>::max)() ||
            entryBytes > (std::numeric_limits<size_t>::max)() ||
            !can_read(ctrl, static_cast<size_t>(controlBytes)) ||
            !can_read(entries, static_cast<size_t>(entryBytes)))
        {
            REFL_DBG("resolve_property: reject guard-H name=%s ctrlBytes=%llu entryBytes=%llu",
                propertyName, (unsigned long long)controlBytes, (unsigned long long)entryBytes);
            return false;
        }

        std::uint32_t memberCount = 0;
        if (!read_value(propertyMap, memberCount) || memberCount == 0 || memberCount > entryCount)
            memberCount = static_cast<std::uint32_t>(entryCount);
        if (out_table)
            *out_table = { entries, memberCount };

        struct CanonicalLookupResult
        {
            RobloxPropertyLookupResult native{};
            std::uintptr_t key = 0;
            std::uint64_t name_hash = 0;
            bool success = false;
        } canonical{};
        canonical.key = propertyKey;
        canonical.name_hash = fnv1a_property_name(propertyName, propertyNameLength);

        __try
        {
            if (propertyKey && can_execute(reinterpret_cast<uintptr_t>(Hyperion::GetProperty)))
            {
                canonical.success = Hyperion::GetProperty(
                    propertyMap,
                    &canonical.native,
                    &propertyKey,
                    false
                ) != nullptr && canonical.native.missing == 0;
                REFL_DBG("canonical property lookup hash=0x%llX success=%d index=%u",
                    (unsigned long long)canonical.name_hash,
                    canonical.success ? 1 : 0, canonical.native.index);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            canonical.success = false;
        }

        if (canonical.success)
        {
            const std::uint64_t maxControlIndex = bucketCount;

            if (canonical.native.index < maxControlIndex)
            {
                const std::uint64_t controlOffset =
                    static_cast<std::uint64_t>(canonical.native.index) * sizeof(std::uint32_t);
                if (controlOffset <= (std::numeric_limits<uintptr_t>::max)() - ctrl)
                {
                    const uintptr_t controlAddress = ctrl + static_cast<uintptr_t>(controlOffset);
                    if (can_read(controlAddress, sizeof(std::uint32_t)))
                    {
                        const std::uint32_t storedHash = seh_read_u32(controlAddress);
                        if (storedHash == 0xFFFFFFFFu)
                            return false;

                        const std::uint32_t bucket = mask & storedHash;
                        const std::uint64_t entryOffset =
                            static_cast<std::uint64_t>(bucket) * Offsets::MemberMap::EntryStride;

                        if (entryOffset <= (std::numeric_limits<uintptr_t>::max)() - entries)
                        {
                            const uintptr_t entry = entries + static_cast<uintptr_t>(entryOffset);
                            if (can_read(entry, Offsets::MemberMap::EntryStride))
                            {
                                const uintptr_t propertyDescriptor = seh_read_ptr(entry);
                                if (propertyDescriptor &&
                                    is_valid_property_descriptor(propertyDescriptor) &&
                                    seh_read_ptr(propertyDescriptor + Offsets::Property::Name) == propertyKey)
                                {
                                    out_prop = propertyDescriptor;
                                    if (out_entry) *out_entry = entry;
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }

        return find_property_by_name(entries, memberCount, propertyName, propertyNameLength,
            out_prop, out_entry);
    }

    inline bool read_scriptable_flag(uintptr_t prop) noexcept
    {
        std::lock_guard<std::recursive_mutex> lock(descriptor_mutation_mutex);
        if (!is_valid_property_descriptor(prop) ||
            !can_read(prop + Offsets::Property::Flags, sizeof(uint32_t)))
        {
            REFL_DBG("read_scriptable_flag: rejected descriptor 0x%llX",
                (unsigned long long)prop);
            return false;
        }

        uint32_t v = seh_read_u32(prop + Offsets::Property::Flags);
        bool scriptable = (v & Offsets::Property::FlagScriptable) != 0;
        REFL_DBG("read_scriptable_flag prop=0x%llX flags=0x%X scriptable=%d", (unsigned long long)prop, v, scriptable);
        return scriptable;
    }

    inline bool cached_scriptable_state(uintptr_t prop) noexcept
    {
        if (!is_valid_property_descriptor(prop))
        {
            REFL_DBG("cached_scriptable_state: rejected stale descriptor 0x%llX",
                (unsigned long long)prop);
            return false;
        }

        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            auto it = scriptable_defaults.find(prop);
            if (it != scriptable_defaults.end())
                return it->second;
        }

        const bool def = read_scriptable_flag(prop);
        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            const auto [it, inserted] = scriptable_defaults.emplace(prop, def);
            if (!inserted)
                return it->second;
        }
        return def;
    }

    inline bool effective_scriptable_state(uintptr_t instance, uintptr_t prop,
        const char* property_name)
    {
        if (property_name)
        {
            std::lock_guard<std::recursive_mutex> state_lock(reflection_state_mutex);
            const auto instance_it = scriptable_overrides.find(instance);
            if (instance_it != scriptable_overrides.end())
            {
                const auto property_it = instance_it->second.find(property_name);
                if (property_it != instance_it->second.end())
                    return property_it->second.enabled;
            }
        }
        // No override for this instance: report the descriptor's original
        // state, not the live flag. setscriptable flips the flag on the shared
        // class descriptor, so the live value leaks to every other instance.
        return cached_scriptable_state(prop);
    }

    inline bool write_scriptable_flag(uintptr_t prop, bool state) noexcept
    {
        std::lock_guard<std::recursive_mutex> lock(descriptor_mutation_mutex);
        if (!is_valid_property_descriptor(prop) ||
            !can_write(prop + Offsets::Property::Flags, sizeof(uint32_t)))
        {
            REFL_DBG("write_scriptable_flag: rejected descriptor/write @ 0x%llX",
                (unsigned long long)prop);
            return false;
        }

        // Record the untouched state before the first write so instances
        // without an override keep reporting it (see effective_scriptable_state).
        cached_scriptable_state(prop);

        uint32_t flags = 0;
        if (!read_value(prop + Offsets::Property::Flags, flags))
            return false;
        const bool wrote = seh_write_u32(prop + Offsets::Property::Flags,
            (flags & ~Offsets::Property::FlagScriptable) |
            (state ? Offsets::Property::FlagScriptable : 0));
        REFL_DBG("write_scriptable_flag prop=0x%llX state=%d old=0x%X wrote=%d",
            (unsigned long long)prop, state, flags, wrote);
        return wrote;
    }

    inline int isscriptable(lua_State* L)
    {
		Shared::VmWorkLease vm_work;
		if (!vm_work) { lua_pushboolean(L, false); return 1; }
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checktype(L, 2, LUA_TSTRING);
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);

        uintptr_t inst = 0;
        uintptr_t prop = 0;
        if (!resolve_property(L, inst, prop) || !prop)
        {
            REFL_DBG("isscriptable: property resolution failed");
            lua_pushboolean(L, false);
            return 1;
        }

        lua_pushboolean(L, effective_scriptable_state(inst, prop, lua_tostring(L, 2)));
        return 1;
    }

    inline int setscriptable(lua_State* L)
    {
		Shared::VmWorkLease vm_work;
		if (!vm_work) { lua_pushboolean(L, false); return 1; }
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checktype(L, 2, LUA_TSTRING);
        luaL_checktype(L, 3, LUA_TBOOLEAN);
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);

        uintptr_t inst = 0;
        uintptr_t prop = 0;
        uintptr_t entry = 0;
        if (!resolve_property(L, inst, prop, &entry) || !prop)
        {
            REFL_DBG("setscriptable: property resolution failed");
            lua_pushboolean(L, false);
            return 1;
        }
        const bool requested = lua_toboolean(L, 3) != 0;
        const char* property_name = lua_tostring(L, 2);
        if (!property_name)
        {
            lua_pushboolean(L, false);
            return 1;
        }
        const bool previous = effective_scriptable_state(inst, prop, property_name);

        if (!write_scriptable_flag(prop, requested))
        {
            REFL_DBG("setscriptable: descriptor flag write failed prop=0x%llX",
                (unsigned long long)prop);
            lua_pushboolean(L, false);
            return 1;
        }

        {
            std::lock_guard<std::recursive_mutex> state_lock(reflection_state_mutex);
            scriptable_overrides[inst][property_name] = {requested, entry, prop};
        }

        lua_pushboolean(L, previous);
        return 1;
    }

    namespace Checker {
        static bool CheckPointer(uintptr_t Address) {
            __try {
                if (Address < 0x10000) {
                    return false;
                }

                MEMORY_BASIC_INFORMATION MemoryInfo = {};
                if (VirtualQuery(reinterpret_cast<LPCVOID>(Address), &MemoryInfo, sizeof(MemoryInfo)) == 0) {
                    return false;
                }

                if (MemoryInfo.State != MEM_COMMIT) {
                    return false;
                }

                if (MemoryInfo.Protect & (PAGE_GUARD | PAGE_NOACCESS)) {
                    return false;
                }

                return can_read(Address, sizeof(uintptr_t)) &&
                    (MemoryInfo.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                    PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                REFL_DBG("CheckPointer EXCEPTION @ 0x%llX", (unsigned long long)Address);
                return false;
            }
        }

        static bool CheckExecutable(uintptr_t Address) {
            if (Address < 0x10000)
                return false;

            for (unsigned attempt = 0; attempt < 4; ++attempt)
            {
                if (can_execute(Address))
                    return true;
                if (attempt != 3)
                    SwitchToThread();
            }

            MEMORY_BASIC_INFORMATION info{};
            const SIZE_T queried = VirtualQuery(reinterpret_cast<void*>(Address), &info, sizeof(info));
            REFL_DBG("CheckExecutable rejected after 4 probes addr=0x%llX queried=%zu state=0x%lX protect=0x%lX",
                (unsigned long long)Address, static_cast<size_t>(queried), info.State, info.Protect);
            return false;
        }
    }

    inline int get_property_type(uintptr_t prop) {
        std::lock_guard<std::recursive_mutex> lock(descriptor_mutation_mutex);
        if (!is_valid_property_descriptor(prop))
            return -1;

        uintptr_t ttype = seh_read_ptr(prop + Offsets::Property::TypeInfo);
        if (!ttype || !Checker::CheckPointer(ttype) ||
            ttype > (std::numeric_limits<uintptr_t>::max)() -
                Offsets::TypeInfo::TypeNum - sizeof(uint32_t) ||
            !can_read(ttype + Offsets::TypeInfo::TypeNum, sizeof(uint32_t))) {
            REFL_DBG("get_property_type: bad ttype @ 0x%llX (prop=0x%llX)", (unsigned long long)ttype, (unsigned long long)prop);
            return -1;
        }
        uint32_t rawType = 0;
        if (!read_value(ttype + Offsets::TypeInfo::TypeNum, rawType))
            return -1;
        int t = static_cast<int>(rawType);
        if (t < static_cast<int>(Offsets::ReflectionValueType::Type_Void) ||
            t > static_cast<int>(Offsets::ReflectionValueType::Type_ScopedInstanceIdentity))
        {
            REFL_DBG("get_property_type: unsupported type=%d prop=0x%llX",
                t, (unsigned long long)prop);
            return -1;
        }
        REFL_DBG("get_property_type prop=0x%llX type=%d", (unsigned long long)prop, t);
        return t;
    }

    constexpr int LuaStringType = static_cast<int>(Offsets::ReflectionValueType::String);
    constexpr int BinaryStringType = static_cast<int>(Offsets::ReflectionValueType::BinaryString);
    constexpr int ProtectedStringType = static_cast<int>(Offsets::ReflectionValueType::ProtectedString);
    constexpr int SharedStringType = Offsets::SharedString::shared_string_type;

    struct ScopedLuaStringType
    {
        uintptr_t prop_desc = 0;
        uintptr_t saved_name = 0;
        uintptr_t type_info = 0;
        uintptr_t type_address = 0;
        uint32_t original_type = 0;
        bool active = false;
        std::unique_lock<std::recursive_mutex> mutation_lock;

        bool arm(uintptr_t prop)
        {
            if (!prop)
                return false;

            mutation_lock = std::unique_lock<std::recursive_mutex>(descriptor_mutation_mutex);
            if (!is_valid_property_descriptor(prop))
            {
                mutation_lock.unlock();
                return false;
            }

            type_info = seh_read_ptr(prop + Offsets::Property::TypeInfo);
            if (!type_info ||
                !checked_add(type_info, Offsets::TypeInfo::TypeNum, type_address) ||
                !can_write(type_address, sizeof(uint32_t)))
            {
                mutation_lock.unlock();
                return false;
            }

            if (!read_value(type_address, original_type))
            {
                mutation_lock.unlock();
                return false;
            }

            if (original_type != BinaryStringType &&
                original_type != ProtectedStringType &&
                original_type != SharedStringType)
            {
                mutation_lock.unlock();
                return false;
            }

            if (!seh_write_u32(type_address, LuaStringType))
            {
                type_address = 0;
                mutation_lock.unlock();
                return false;
            }

            prop_desc = prop;
            saved_name = seh_read_ptr(prop + Offsets::Property::Name);
            active = true;
            return true;
        }

        void disarm() noexcept
        {
            if (!active || !type_address)
                return;

            const bool identity_matches =
                is_valid_property_descriptor(prop_desc) &&
                seh_read_ptr(prop_desc + Offsets::Property::Name) == saved_name &&
                seh_read_ptr(prop_desc + Offsets::Property::TypeInfo) == type_info &&
                can_write(type_address, sizeof(uint32_t));
            if (identity_matches)
                seh_write_u32(type_address, original_type);
            else
                REFL_DBG("ScopedLuaStringType::disarm skipped stale descriptor restore");
            active = false;
            if (mutation_lock.owns_lock())
                mutation_lock.unlock();
        }

        ~ScopedLuaStringType()
        {
            disarm();
        }
    };

    inline uintptr_t get_property_getter(uintptr_t prop) {
        if (!is_valid_property_descriptor(prop))
            return 0;

        uintptr_t get_set_impl = seh_read_ptr(prop + Offsets::Property::GetSet);
        if (!get_set_impl || !Checker::CheckPointer(get_set_impl)) {
            REFL_DBG("get_property_getter: bad get_set_impl @ 0x%llX", (unsigned long long)get_set_impl);
            return 0;
        }

        uintptr_t get_set_vft = seh_read_ptr(get_set_impl);
        if (!get_set_vft || !Checker::CheckPointer(get_set_vft) ||
            get_set_vft > (std::numeric_limits<uintptr_t>::max)() - 0x18 - sizeof(uintptr_t) ||
            !can_read(get_set_vft + 0x18, sizeof(uintptr_t))) {
            REFL_DBG("get_property_getter: bad vft @ 0x%llX", (unsigned long long)get_set_vft);
            return 0;
        }

        uintptr_t getter = seh_read_ptr(get_set_vft + 0x18);
        if (!getter || !Checker::CheckExecutable(getter))
        {
            REFL_DBG("get_property_getter: suspect getter @ 0x%llX", (unsigned long long)getter);
            return 0;
        }
        REFL_DBG("get_property_getter prop=0x%llX getter=0x%llX", (unsigned long long)prop, (unsigned long long)getter);
        return getter;
    }

    inline uintptr_t get_property_setter(uintptr_t prop) {
        if (!is_valid_property_descriptor(prop))
            return 0;

        uintptr_t get_set_impl = seh_read_ptr(prop + Offsets::Property::GetSet);
        if (!get_set_impl || !Checker::CheckPointer(get_set_impl))
            return 0;

        uintptr_t get_set_vft = seh_read_ptr(get_set_impl);
        if (!get_set_vft || !Checker::CheckPointer(get_set_vft) ||
            get_set_vft > (std::numeric_limits<uintptr_t>::max)() - 0x20 - sizeof(uintptr_t) ||
            !can_read(get_set_vft + 0x20, sizeof(uintptr_t)))
            return 0;

        uintptr_t setter = seh_read_ptr(get_set_vft + 0x20);
        if (!setter || !Checker::CheckExecutable(setter))
            return 0;
        REFL_DBG("get_property_setter prop=0x%llX setter=0x%llX", (unsigned long long)prop, (unsigned long long)setter);
        return setter;
    }

    typedef void(__fastcall* BinaryStringGetter)(uintptr_t, void*, uintptr_t);
    typedef void(__fastcall* BinaryStringSetter)(uintptr_t, void*, uintptr_t);

    inline int protected_getfield(lua_State* L)
    {
        const char* property = luaL_checkstring(L, 2);
        REFL_DBG("protected_getfield '%s'", property);
        luaL_checktype(L, 1, LUA_TUSERDATA);
        lua_getfield(L, 1, property);
        return 1;
    }

    inline int protected_setfield(lua_State* L)
    {
        const char* property = luaL_checkstring(L, 2);
        REFL_DBG("protected_setfield '%s'", property);
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checkany(L, 3);
        lua_pushvalue(L, 3);
        lua_setfield(L, 1, property);
        return 0;
    }

    inline bool add_tag_property(lua_State* L, int instanceIndex, int valueIndex)
    {
        if (!L || !lua_isstring(L, valueIndex))
            return false;

        instanceIndex = lua_absindex(L, instanceIndex);
        valueIndex = lua_absindex(L, valueIndex);
        const int top = lua_gettop(L);

        lua_getfield(L, instanceIndex, "AddTag");
        if (!lua_isfunction(L, -1))
        {
            lua_settop(L, top);
            return false;
        }

        lua_pushvalue(L, instanceIndex);
        lua_pushvalue(L, valueIndex);
        if (lua_pcall(L, 2, 0, 0) != LUA_OK)
        {
            REFL_DBG("add_tag_property: AddTag failed: %s", lua_tostring(L, -1));
            lua_settop(L, top);
            return false;
        }

        lua_settop(L, top);
        return true;
    }

    inline bool push_property_value(lua_State* L, int instanceIndex, int propertyIndex)
    {
        instanceIndex = lua_absindex(L, instanceIndex);
        propertyIndex = lua_absindex(L, propertyIndex);
        const int top = lua_gettop(L);

        lua_pushcfunction(L, protected_getfield, "gethiddenproperty_get");
        lua_pushvalue(L, instanceIndex);
        lua_pushvalue(L, propertyIndex);

        if (lua_pcall(L, 2, 1, 0) != LUA_OK)
        {
            REFL_DBG("push_property_value: pcall failed: %s", lua_tostring(L, -1));
            lua_settop(L, top);
            return false;
        }

        return true;
    }

    inline bool push_tags_fallback(lua_State* L, int instanceIndex)
    {
        instanceIndex = lua_absindex(L, instanceIndex);
        const int top = lua_gettop(L);

        lua_getfield(L, instanceIndex, "GetTags");
        if (!lua_isfunction(L, -1))
        {
            lua_settop(L, top);
            return false;
        }

        lua_pushvalue(L, instanceIndex);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK)
        {
            lua_settop(L, top);
            return false;
        }

        return true;
    }

    inline bool set_property_value(lua_State* L, int instanceIndex, int propertyIndex, int valueIndex)
    {
        instanceIndex = lua_absindex(L, instanceIndex);
        propertyIndex = lua_absindex(L, propertyIndex);
        valueIndex = lua_absindex(L, valueIndex);
        const int top = lua_gettop(L);

        lua_pushcfunction(L, protected_setfield, "sethiddenproperty_set");
        lua_pushvalue(L, instanceIndex);
        lua_pushvalue(L, propertyIndex);
        lua_pushvalue(L, valueIndex);

        if (lua_pcall(L, 3, 0, 0) != LUA_OK)
        {
            REFL_DBG("set_property_value: pcall failed: %s", lua_tostring(L, -1));
            lua_settop(L, top);
            return false;
        }

        lua_settop(L, top);
        return true;
    }

    struct NativeReflectionString
    {
        union { char inlineBuffer[16]; uintptr_t heap; } storage{};
        size_t size = 0;
        size_t capacity = 15;
    };
    static_assert(sizeof(NativeReflectionString) == 0x20);
    static_assert(offsetof(NativeReflectionString, size) == 0x10);
    static_assert(offsetof(NativeReflectionString, capacity) == 0x18);
    inline constexpr size_t MaximumReflectionStringLength = 64u * 1024u * 1024u;

    inline bool copy_shared_string_bytes_seh(uintptr_t source, char* destination, size_t size) noexcept;

    inline HANDLE reflection_heap() noexcept
    {
        static HANDLE heap = HeapCreate(0, 0, 0);
        return heap;
    }

    inline uintptr_t allocate_reflection_memory_seh(size_t size) noexcept
    {
        if (!size)
            return 0;

        __try
        {
            HANDLE heap = reflection_heap();
            return heap ? reinterpret_cast<uintptr_t>(HeapAlloc(heap, 0, size)) : 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("reflection allocator fault size=%zu", size);
            return 0;
        }
    }

    inline bool free_reflection_memory_seh(uintptr_t allocation) noexcept
    {
        if (!allocation)
            return false;

        __try
        {
            HANDLE heap = reflection_heap();
            return heap && HeapFree(heap, 0, reinterpret_cast<void*>(allocation)) != FALSE;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("reflection deallocator fault allocation=0x%llX",
                (unsigned long long)allocation);
            return false;
        }
    }

    inline bool destroy_native_string_seh(NativeReflectionString& value,
        bool local_allocation = false) noexcept
    {
        __try
        {
            if (value.capacity >= 16)
            {
                if (value.capacity > MaximumReflectionStringLength + 15 || !value.storage.heap)
                    return false;
                uintptr_t allocation = value.storage.heap;
                if (value.capacity + 1 >= 0x1000)
                {
                    if (allocation < sizeof(uintptr_t)) return false;
                    const uintptr_t data = allocation;
                    if (!read_value(data - sizeof(uintptr_t), allocation) ||
                        allocation > data - sizeof(uintptr_t) ||
                        data - allocation - sizeof(uintptr_t) > 0x1F)
                        return false;
                }
                if (local_allocation)
                {
                    if (!free_reflection_memory_seh(allocation))
                        return false;
                }
                else
                {
                    using DeleteFn = void(__fastcall*)(uintptr_t);
                    if (!can_execute(Offsets::SharedString::rbx_operator_delete))
                        return false;
                    reinterpret_cast<DeleteFn>(Offsets::SharedString::rbx_operator_delete)(allocation);
                }
            }
            value.size = 0;
            value.capacity = 15;
            value.storage.inlineBuffer[0] = 0;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("Native reflection string destruction fault");
            return false;
        }
    }

    inline bool destroy_reflected_string_result_seh(NativeReflectionString& value) noexcept
    {
        const uintptr_t destroy = Offsets::ReflectionRuntime::string_result_destroy;
        if (!can_execute(destroy))
            return false;
        __try
        {
            using DestroyFn = void(__fastcall*)(void*);
            reinterpret_cast<DestroyFn>(destroy)(&value);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("Reflected type-6 string destructor fault");
            return false;
        }
    }

    inline bool make_native_string_seh(const char* bytes, size_t length, NativeReflectionString& value) noexcept
    {
        if (!bytes || length > MaximumReflectionStringLength)
            return false;
        __try
        {
            value = NativeReflectionString{};
            if (length < 16)
            {
                std::memcpy(value.storage.inlineBuffer, bytes, length);
                value.storage.inlineBuffer[length] = 0;
            }
            else
            {
                const size_t capacity = (std::max)(length | size_t(0xF), size_t(22));
                const bool aligned = capacity + 1 >= 0x1000;
                const uintptr_t allocation = allocate_reflection_memory_seh(
                    capacity + 1 + (aligned ? 0x27 : 0));
                if (!allocation) return false;
                uintptr_t data = allocation;
                if (aligned)
                {
                    data = (allocation + 0x27) & ~uintptr_t(0x1F);
                    *reinterpret_cast<uintptr_t*>(data - sizeof(uintptr_t)) = allocation;
                }
                value.storage.heap = data;
                value.capacity = capacity;
                std::memcpy(reinterpret_cast<void*>(data), bytes, length);
                *reinterpret_cast<char*>(data + length) = 0;
            }
            value.size = length;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("Native reflection string construction fault");
            return false;
        }
    }

    inline bool invoke_string_getter_seh(uintptr_t getter_addr, void* getset, void* inst,
        NativeReflectionString& output)
    {
        __try
        {
            std::memset(&output, 0, sizeof(output));
            using Fn = void(__fastcall*)(void*, void*, void*);
            reinterpret_cast<Fn>(getter_addr)(getset, &output, inst);
            return true;
        }
        __except (native_getter_fault_filter(GetExceptionCode()))
        {
            REFL_DBG("Native string getter fault getter=0x%llX", (unsigned long long)getter_addr);
            return false;
        }
    }

    struct ReflectedStringResult
    {
        NativeReflectionString value{};
        bool owns_result = false;

        ReflectedStringResult() = default;
        ReflectedStringResult(const ReflectedStringResult&) = delete;
        ReflectedStringResult& operator=(const ReflectedStringResult&) = delete;

        bool release() noexcept
        {
            if (!owns_result) return true;
            owns_result = false;
            return destroy_reflected_string_result_seh(value);
        }

        ~ReflectedStringResult() { release(); }
    };

    inline bool push_native_string_result(lua_State* L, uintptr_t getter_addr,
        void* getset, void* inst)
    {
        ReflectedStringResult result;
        if (!invoke_string_getter_seh(getter_addr, getset, inst, result.value))
            return false;
        result.owns_result = true;
        const auto& value = result.value;
        const uintptr_t data = value.capacity < 16
            ? reinterpret_cast<uintptr_t>(value.storage.inlineBuffer) : value.storage.heap;
        if (value.size > value.capacity || value.size > MaximumReflectionStringLength ||
            (value.size && !can_read(data, value.size)))
            return false;

        const int top = lua_gettop(L);
        lua_pushlstring(L, value.size ? reinterpret_cast<const char*>(data) : "", value.size);
        if (!result.release())
        {
            if (lua_gettop(L) == top + 1)
                lua_settop(L, top);
            return false;
        }
        return true;
    }

    inline bool copy_shared_string_bytes_seh(uintptr_t source, char* destination, size_t size) noexcept
    {
        __try
        {
            std::memcpy(destination, reinterpret_cast<const void*>(source), size);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            REFL_DBG("SharedString payload copy fault source=0x%llX size=%zu",
                (unsigned long long)source, size);
            return false;
        }
    }

    inline bool copy_embedded_msvc_string_seh(uintptr_t string_object, std::string& output)
    {
        if (!string_object || !can_read(string_object, 0x20))
            return false;

        uintptr_t storage = 0;
        uint64_t size = 0;
        uint64_t capacity = 0;
        if (!read_value(string_object, storage) ||
            !read_value(string_object + 0x10, size) ||
            !read_value(string_object + 0x18, capacity))
            return false;

        if (size > MaximumReflectionStringLength ||
            capacity > MaximumReflectionStringLength ||
            capacity < size ||
            (capacity < 16 && capacity != 15 && !(size == 0 && capacity == 0)))
        {
            REFL_DBG("copy_embedded_msvc_string_seh invalid object=0x%llX size=%llu capacity=%llu",
                (unsigned long long)string_object,
                (unsigned long long)size,
                (unsigned long long)capacity);
            return false;
        }

        const uintptr_t data = capacity >= 16 ? storage : string_object;
        if (size != 0 && (!data || !can_read(data, static_cast<size_t>(size))))
            return false;

        try
        {
            output.resize(static_cast<size_t>(size));
            if (size != 0 && !copy_shared_string_bytes_seh(
                data, output.data(), static_cast<size_t>(size)))
            {
                output.clear();
                return false;
            }
            return true;
        }
        catch (...)
        {
            output.clear();
            return false;
        }
    }

    struct PrimitivePropertyValue
    {
        bool boolean = false;
        lua_Integer integer = 0;
        lua_Number number = 0;
        float vector[3]{};
        std::int16_t vector16[3]{};
        std::uint8_t color[3]{};
    };

    inline bool read_primitive_property_seh(void* getset, void* inst, uintptr_t getter_addr,
        int prop_type, PrimitivePropertyValue& value)
    {
        REFL_DBG("push_property_value_direct_impl type=%d getter=0x%llX", prop_type, (unsigned long long)getter_addr);
        if (!getset || !inst || !getter_addr ||
            !Checker::CheckExecutable(getter_addr))
            return false;

        __try
        {
            using BoolFn = bool(__fastcall*)(void*, void*);
            using IntFn = int(__fastcall*)(void*, void*);
            using FloatFn = float(__fastcall*)(void*, void*);
            using DoubleFn = double(__fastcall*)(void*, void*);
            using OutputFn = void(__fastcall*)(void*, void*, void*);
            switch (prop_type)
            {
            case static_cast<int>(Offsets::ReflectionValueType::Type_Bool):
            {
                value.boolean = reinterpret_cast<BoolFn>(getter_addr)(getset, inst);
                return true;
            }
            case static_cast<int>(Offsets::ReflectionValueType::Type_Int):
            {
                value.integer = static_cast<lua_Integer>(
                    reinterpret_cast<IntFn>(getter_addr)(getset, inst));
                return true;
            }
            case static_cast<int>(Offsets::ReflectionValueType::Type_SystemAddress):
            {
                std::uint64_t out = 0;
                reinterpret_cast<OutputFn>(getter_addr)(getset, &out, inst);
                value.integer = static_cast<lua_Integer>(
                    static_cast<std::uint32_t>(out));
                return true;
            }
            case static_cast<int>(Offsets::ReflectionValueType::Type_Float):
            {
                value.number = static_cast<lua_Number>(
                    reinterpret_cast<FloatFn>(getter_addr)(getset, inst));
                return true;
            }
            case static_cast<int>(Offsets::ReflectionValueType::Type_Double):
            {
                value.number = static_cast<lua_Number>(
                    reinterpret_cast<DoubleFn>(getter_addr)(getset, inst));
                return true;
            }
            case static_cast<int>(Offsets::ReflectionValueType::Type_Vector3):
                reinterpret_cast<OutputFn>(getter_addr)(getset, value.vector, inst);
                return true;
            case static_cast<int>(Offsets::ReflectionValueType::Type_Vector3Int16):
                reinterpret_cast<OutputFn>(getter_addr)(getset, value.vector16, inst);
                return true;
            case static_cast<int>(Offsets::ReflectionValueType::Type_Color3uint8):
                reinterpret_cast<OutputFn>(getter_addr)(getset, value.color, inst);
                return true;
            }
        }
        __except (native_getter_fault_filter(GetExceptionCode()))
        {
            REFL_DBG("push_property_value_direct_impl EXCEPTION type=%d getter=0x%llX", prop_type, (unsigned long long)getter_addr);
        }
        return false;
    }

    inline int construct_reflected_value(lua_State* L)
    {
        const char* type = luaL_checkstring(L, 1);
        lua_getglobal(L, type);
        lua_getfield(L, -1, "new");
        lua_remove(L, -2);
        lua_pushvalue(L, 2);
        lua_pushvalue(L, 3);
        lua_pushvalue(L, 4);
        lua_call(L, 3, 1);
        return 1;
    }

    inline void push_reflected_triplet(lua_State* L, const char* type,
        lua_Number x, lua_Number y, lua_Number z)
    {
        lua_pushcfunction(L, construct_reflected_value, "reflection_constructor");
        lua_pushstring(L, type);
        lua_pushnumber(L, x);
        lua_pushnumber(L, y);
        lua_pushnumber(L, z);
        if (lua_pcall(L, 4, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            lua_pushnil(L);
        }
    }

    inline bool push_property_value_direct_impl(lua_State* L, void* getset, void* inst,
        uintptr_t getter_addr, int prop_type)
    {
        PrimitivePropertyValue value;
        if (!L || !read_primitive_property_seh(getset, inst, getter_addr, prop_type, value))
            return false;

        switch (prop_type)
        {
        case static_cast<int>(Offsets::ReflectionValueType::Type_Bool):
            lua_pushboolean(L, value.boolean);
            break;
        case static_cast<int>(Offsets::ReflectionValueType::Type_Int):
        case static_cast<int>(Offsets::ReflectionValueType::Type_SystemAddress):
            lua_pushinteger(L, value.integer);
            break;
        case static_cast<int>(Offsets::ReflectionValueType::Type_Vector3):
#if LUA_VECTOR_SIZE == 4
            lua_pushvector(L, value.vector[0], value.vector[1], value.vector[2], 0);
#else
            lua_pushvector(L, value.vector[0], value.vector[1], value.vector[2]);
#endif
            break;
        case static_cast<int>(Offsets::ReflectionValueType::Type_Vector3Int16):
            push_reflected_triplet(L, "Vector3int16",
                value.vector16[0], value.vector16[1], value.vector16[2]);
            break;
        case static_cast<int>(Offsets::ReflectionValueType::Type_Color3uint8):
            push_reflected_triplet(L, "Color3", value.color[0] / 255.0f,
                value.color[1] / 255.0f, value.color[2] / 255.0f);
            break;
        default:
            lua_pushnumber(L, value.number);
            break;
        }
        return true;
    }

    inline bool read_native_string_view(uintptr_t object, uintptr_t& data, size_t& length)
    {
        size_t capacity = 0;
        data = 0;
        length = 0;
        if (!can_read(object, sizeof(NativeReflectionString)) ||
            !read_value(object + offsetof(NativeReflectionString, size), length) ||
            !read_value(object + offsetof(NativeReflectionString, capacity), capacity) ||
            length > capacity || length > MaximumReflectionStringLength)
            return false;
        data = capacity < 16 ? object : seh_read_ptr(object);
        return length == 0 || can_read(data, length);
    }

    inline bool get_shared_string_view(uintptr_t getter_addr, void* getset, void* inst,
        uintptr_t& handle, uintptr_t& data, size_t& length)
    {
        handle = 0;
        __try
        {
            using GetterFn = void(__fastcall*)(void*, void*, void*);
            reinterpret_cast<GetterFn>(getter_addr)(getset, &handle, inst);
            uintptr_t object = 0;
            return handle && checked_add(handle, Offsets::SharedString::Payload, object) &&
                read_native_string_view(object, data, length);
        }
        __except (native_getter_fault_filter(GetExceptionCode()))
        {
            return false;
        }
    }

    inline bool instance_has_class(uintptr_t instance, const char* expected)
    {
        const uintptr_t descriptor = seh_read_ptr(instance + Offsets::Instance::ClassDescriptor);
        if (!descriptor) return false;
        const uintptr_t name = seh_read_ptr(descriptor + sizeof(uintptr_t));
        std::string actual;
        return copy_embedded_msvc_string_seh(name, actual) && actual == expected;
    }

    inline bool push_property_value_direct(lua_State* L, uintptr_t instance, uintptr_t prop_desc)
    {
        REFL_DBG("push_property_value_direct ENTER inst=0x%llX prop=0x%llX", (unsigned long long)instance, (unsigned long long)prop_desc);
        uintptr_t getter_addr = get_property_getter(prop_desc);
        if (!getter_addr)
        {
            REFL_DBG("push_property_value_direct: no getter");
            return false;
        }

        int prop_type = get_property_type(prop_desc);
        if (prop_type < 0)
        {
            REFL_DBG("push_property_value_direct: bad type %d", prop_type);
            return false;
        }

        CrashHandler::DebugScope debug_scope("Reflection::DirectGetter");

        uintptr_t get_set_impl = seh_read_ptr(prop_desc + Offsets::Property::GetSet);
        if (!get_set_impl || !Checker::CheckPointer(get_set_impl))
        {
            REFL_DBG("push_property_value_direct: bad get_set_impl 0x%llX", (unsigned long long)get_set_impl);
            return false;
        }

        void* getset = reinterpret_cast<void*>(get_set_impl);
        void* inst = reinterpret_cast<void*>(instance);

        if (prop_type == static_cast<int>(Offsets::ReflectionValueType::String) ||
            prop_type == BinaryStringType)
        {
            return push_native_string_result(L, getter_addr, getset, inst);
        }

        if (prop_type == SharedStringType)
        {
            std::lock_guard<std::recursive_mutex> ref_lock(shared_string_ref_mutex);
            uintptr_t handle = 0;
            uintptr_t bytes = 0;
            size_t length = 0;
            if (!get_shared_string_view(getter_addr, getset, inst, handle, bytes, length))
            {
                REFL_DBG("push_property_value_direct: SharedString extraction failed");
                return false;
            }
            std::string payload(length, char{});
            const bool copied = length == 0 ||
                copy_shared_string_bytes_seh(bytes, payload.data(), length);
            if (!copied)
            {
                REFL_DBG("push_property_value_direct: SharedString copy failed");
                return false;
            }
            lua_pushlstring(L, payload.data(), payload.size());
            REFL_DBG("push_property_value_direct: SharedString extracted size=%zu", length);
            return true;
        }

        return push_property_value_direct_impl(L, getset, inst, getter_addr, prop_type);
    }

    inline std::string lowercase_ascii(std::string text)
    {
        std::transform(text.begin(), text.end(), text.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }

    inline bool push_write_only_alias_value(lua_State* L, uintptr_t instance, uintptr_t prop_desc,
        const ReflectedMemberTable& table)
    {
        const uintptr_t type_info = seh_read_ptr(prop_desc + Offsets::Property::TypeInfo);
        std::string requested;
        if (!table.entries || !type_info ||
            !copy_embedded_msvc_string_seh(seh_read_ptr(prop_desc + Offsets::Property::Name), requested))
            return false;

        const std::string requestedLower = lowercase_ascii(requested);
        std::vector<std::pair<size_t, uintptr_t>> candidates;

        for (std::uint32_t slot = 0; slot < table.count; ++slot)
        {
            const uintptr_t entry = table.entries + static_cast<uintptr_t>(slot) * Offsets::MemberMap::EntryStride;
            std::uint32_t kind = 0;
            if (!read_value(entry + sizeof(uintptr_t), kind) || (kind != 0 && kind != 4))
                continue;

            const uintptr_t candidate = seh_read_ptr(entry);
            if (!candidate || candidate == prop_desc || !is_valid_property_descriptor(candidate) ||
                seh_read_ptr(candidate + Offsets::Property::TypeInfo) != type_info)
                continue;

            std::string name;
            if (!copy_embedded_msvc_string_seh(seh_read_ptr(candidate + Offsets::Property::Name), name))
                continue;

            const std::string nameLower = lowercase_ascii(name);
            const bool related = nameLower.rfind(requestedLower, 0) == 0 ||
                requestedLower.rfind(nameLower, 0) == 0;
            if (!related)
                continue;

            const size_t distance = nameLower.size() > requestedLower.size()
                ? nameLower.size() - requestedLower.size()
                : requestedLower.size() - nameLower.size();
            candidates.emplace_back(distance, candidate);
        }

        std::sort(candidates.begin(), candidates.end());
        for (const auto& candidate : candidates)
        {
            if (push_property_value_direct(L, instance, candidate.second))
            {
                REFL_DBG("write-only alias: '%s' read through descriptor 0x%llX",
                    requested.c_str(), (unsigned long long)candidate.second);
                return true;
            }
        }
        return false;
    }

    inline bool invoke_reflected_setter_seh(uintptr_t setter_addr, void* getset,
        void* inst, void* input)
    {
        if (!setter_addr || !getset || !inst || !input ||
            !can_execute(setter_addr) ||
            !Checker::CheckPointer(reinterpret_cast<uintptr_t>(getset)) ||
            !Checker::CheckPointer(reinterpret_cast<uintptr_t>(inst)))
            return false;

        __try
        {
            using SetterFn = void(__fastcall*)(void*, void*, void*);
            reinterpret_cast<SetterFn>(setter_addr)(getset, inst, input);
            return true;
        }
        __except (native_getter_fault_filter(GetExceptionCode()))
        {
            REFL_DBG("reflected setter fault code=0x%08lX setter=0x%llX",
                GetExceptionCode(), (unsigned long long)setter_addr);
            return false;
        }
    }

    inline bool set_shared_string_property_direct_impl(lua_State* L, uintptr_t instance,
        uintptr_t prop_desc, int valueIndex)
    {
        if (!L || !instance || !is_valid_property_descriptor(prop_desc) ||
            !lua_isstring(L, valueIndex) || get_property_type(prop_desc) != SharedStringType)
            return false;

        const char* bytes = nullptr;
        size_t length = 0;
        bytes = lua_tolstring(L, valueIndex, &length);
        if (!bytes || length > MaximumReflectionStringLength)
            return false;

        const uintptr_t get_set_impl = seh_read_ptr(prop_desc + Offsets::Property::GetSet);
        const uintptr_t setter_addr = get_property_setter(prop_desc);
        if (!get_set_impl || !setter_addr)
            return false;

        uintptr_t wrapper = 0;
        bool called = false;
        bool native_initialized = false;
        __try
        {
            wrapper = allocate_reflection_memory_seh(0x48);
            if (wrapper && can_write(wrapper + Offsets::SharedString::Payload, sizeof(NativeReflectionString)))
            {
                auto* native = reinterpret_cast<NativeReflectionString*>(wrapper + Offsets::SharedString::Payload);
                *native = NativeReflectionString{};
                native_initialized = true;
                if (make_native_string_seh(bytes, length, *native))
                {
                    uintptr_t output_wrapper = wrapper;
                    called = invoke_reflected_setter_seh(
                        setter_addr, reinterpret_cast<void*>(get_set_impl),
                        reinterpret_cast<void*>(instance), &output_wrapper);

                    if (!called)
                    {
                        REFL_DBG("SharedString setter fault; ownership unknown, cleanup skipped");
                        return false;
                    }

                    if (output_wrapper != wrapper)
                    {
                        REFL_DBG("SharedString setter replaced wrapper; ownership unknown, cleanup skipped");
                        return false;
                    }
                }
            }

            if (wrapper)
            {
                if (native_initialized && can_read(wrapper + Offsets::SharedString::Payload, sizeof(NativeReflectionString)))
                {
                    auto* returned_native =
                        reinterpret_cast<NativeReflectionString*>(wrapper + Offsets::SharedString::Payload);
                    if (!destroy_native_string_seh(*returned_native, true))
                        return false;
                    if (!free_reflection_memory_seh(wrapper))
                        return false;
                }
                else if (!native_initialized)
                {
                    if (!free_reflection_memory_seh(wrapper))
                        return false;
                }
                else
                {
                    REFL_DBG("SharedString setter returned invalid wrapper 0x%llX; cleanup skipped",
                        (unsigned long long)wrapper);
                    called = false;
                }
                wrapper = 0;
            }
        }
        __except (native_memory_fault_filter(GetExceptionCode()))
        {
            REFL_DBG("SharedString setter wrapper fault wrapper=0x%llX",
                (unsigned long long)wrapper);
            called = false;
        }
        return called;
    }

    inline bool set_shared_string_property_direct(lua_State* L, uintptr_t instance,
        uintptr_t prop_desc, int valueIndex)
    {
        std::lock_guard<std::recursive_mutex> ref_lock(shared_string_ref_mutex);
        return set_shared_string_property_direct_impl(L, instance, prop_desc, valueIndex);
    }

    struct LocalReflectionString
    {
        NativeReflectionString value{};
        LocalReflectionString() = default;
        LocalReflectionString(const LocalReflectionString&) = delete;
        LocalReflectionString& operator=(const LocalReflectionString&) = delete;
        ~LocalReflectionString() { destroy_native_string_seh(value, true); }
    };

    inline bool set_primitive_property_direct(lua_State* L, uintptr_t instance,
        uintptr_t prop_desc, int valueIndex)
    {
        if (!L || !instance || !is_valid_property_descriptor(prop_desc))
            return false;

        const int prop_type = get_property_type(prop_desc);
        const uintptr_t get_set_impl = seh_read_ptr(prop_desc + Offsets::Property::GetSet);
        const uintptr_t setter_addr = get_property_setter(prop_desc);
        if (!get_set_impl || !setter_addr)
            return false;

        void* getset = reinterpret_cast<void*>(get_set_impl);
        void* inst = reinterpret_cast<void*>(instance);

        switch (prop_type)
        {
        case static_cast<int>(Offsets::ReflectionValueType::Type_Bool):
        {
            luaL_checktype(L, valueIndex, LUA_TBOOLEAN);
            bool value = lua_toboolean(L, valueIndex) != 0;
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &value);
        }
        case static_cast<int>(Offsets::ReflectionValueType::Type_Int):
        {
            int value = static_cast<int>(luaL_checkinteger(L, valueIndex));
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &value);
        }
        case static_cast<int>(Offsets::ReflectionValueType::Type_SystemAddress):
        {
            std::uint64_t value = static_cast<std::uint32_t>(
                static_cast<int>(luaL_checkinteger(L, valueIndex)));
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &value);
        }
        case static_cast<int>(Offsets::ReflectionValueType::Type_Float):
        {
            float value = static_cast<float>(luaL_checknumber(L, valueIndex));
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &value);
        }
        case static_cast<int>(Offsets::ReflectionValueType::Type_Double):
        {
            double value = static_cast<double>(luaL_checknumber(L, valueIndex));
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &value);
        }
        case static_cast<int>(Offsets::ReflectionValueType::String):
        case BinaryStringType:
        {
            size_t length = 0;
            const char* bytes = luaL_checklstring(L, valueIndex, &length);
            if (!bytes || length > MaximumReflectionStringLength) return false;
            const void* terminator = std::memchr(bytes, 0, length);
            if (terminator)
                length = static_cast<const char*>(terminator) - bytes;
            LocalReflectionString input;
            if (!make_native_string_seh(bytes, length, input.value))
                return false;
            return invoke_reflected_setter_seh(setter_addr, getset, inst, &input.value);
        }
        case SharedStringType:
            return false;
        default:
            return false;
        }
    }

    constexpr uint32_t StatIndexLimit = 0x40000;

    struct ScopedFlagGuard
    {
        uintptr_t prop_desc = 0;
        uintptr_t saved_name = 0;
        uintptr_t saved_type_info = 0;
        uint32_t saved_stat_index = 0;
        bool stat_index_patched = false;
        bool saved_scriptable = false;
        bool active = false;
        std::unique_lock<std::recursive_mutex> mutation_lock;

        void arm(uintptr_t prop, bool scriptable)
        {
            REFL_DBG("ScopedFlagGuard::arm prop=0x%llX", (unsigned long long)prop);
            mutation_lock = std::unique_lock<std::recursive_mutex>(descriptor_mutation_mutex);
            if (!is_valid_property_descriptor(prop) ||
                !can_write(prop + Offsets::Property::Flags, sizeof(uint32_t)))
            {
                REFL_DBG("ScopedFlagGuard::arm rejected descriptor/write");
                mutation_lock.unlock();
                return;
            }

            saved_name = seh_read_ptr(prop + Offsets::Property::Name);
            saved_type_info = seh_read_ptr(prop + Offsets::Property::TypeInfo);
            uint32_t current_flags = 0;
            if (!read_value(prop + Offsets::Property::Flags, current_flags))
            {
                REFL_DBG("ScopedFlagGuard::arm flag read failed");
                mutation_lock.unlock();
                return;
            }
            saved_scriptable = (current_flags & Offsets::Property::FlagScriptable) != 0;
            const uint32_t desired_flags =
                (current_flags & ~Offsets::Property::FlagScriptable) |
                (scriptable ? Offsets::Property::FlagScriptable : 0);
            if (!seh_write_u32(prop + Offsets::Property::Flags, desired_flags))
            {
                REFL_DBG("ScopedFlagGuard::arm write failed");
                mutation_lock.unlock();
                return;
            }
            const uint32_t stat_index = seh_read_u32(prop + Offsets::Property::StatIndex);
            if (stat_index >= StatIndexLimit && seh_write_u32(prop + Offsets::Property::StatIndex, 0))
            {
                saved_stat_index = stat_index;
                stat_index_patched = true;
            }

            prop_desc = prop;
            active = true;
            REFL_DBG("ScopedFlagGuard::arm OK saved_scriptable=%d statIndex=0x%X patched=%d",
                saved_scriptable ? 1 : 0, stat_index, stat_index_patched ? 1 : 0);
        }

        void disarm()
        {
            if (!active) return;
            REFL_DBG("ScopedFlagGuard::disarm prop=0x%llX restore_scriptable=%d", (unsigned long long)prop_desc, saved_scriptable ? 1 : 0);
            const bool identity_matches =
                is_valid_property_descriptor(prop_desc) &&
                seh_read_ptr(prop_desc + Offsets::Property::Name) == saved_name &&
                seh_read_ptr(prop_desc + Offsets::Property::TypeInfo) == saved_type_info;
            if (identity_matches &&
                can_read(prop_desc + Offsets::Property::Flags, sizeof(uint32_t)) &&
                can_write(prop_desc + Offsets::Property::Flags, sizeof(uint32_t)))
            {
                uint32_t current_flags = 0;
                if (read_value(prop_desc + Offsets::Property::Flags, current_flags))
                {
                    const uint32_t restored_flags =
                        (current_flags & ~Offsets::Property::FlagScriptable) |
                        (saved_scriptable ? Offsets::Property::FlagScriptable : 0);
                    seh_write_u32(prop_desc + Offsets::Property::Flags, restored_flags);
                }
                if (stat_index_patched)
                    seh_write_u32(prop_desc + Offsets::Property::StatIndex, saved_stat_index);
            }
            else
            {
                REFL_DBG("ScopedFlagGuard::disarm skipped stale descriptor restore");
            }
            active = false;
            stat_index_patched = false;
            if (mutation_lock.owns_lock())
                mutation_lock.unlock();
        }

        ~ScopedFlagGuard() { disarm(); }
    };

    inline bool TryGetScriptableOverride(lua_State* L, uintptr_t& descriptor,
        bool& scriptable)
    {
        descriptor = 0;
        if (!IsActiveState(L) || lua_type(L, 1) != LUA_TUSERDATA ||
            lua_userdatatag(L, 1) != reflection_instance_tag || !lua_isstring(L, 2))
            return false;
        const char* name = lua_tostring(L, 2);
        const uintptr_t userdata = reinterpret_cast<uintptr_t>(lua_touserdata(L, 1));
        if (!name || !userdata || !can_read(userdata))
            return false;
        const uintptr_t instance = seh_read_ptr(userdata);
        if (!instance)
            return false;
        uintptr_t entry = 0;
        uintptr_t cached_descriptor = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            const auto instance_it = scriptable_overrides.find(instance);
            if (instance_it == scriptable_overrides.end())
                return false;
            const auto property_it = instance_it->second.find(name);
            if (property_it == instance_it->second.end())
                return false;
            scriptable = property_it->second.enabled;
            entry = property_it->second.entry;
            cached_descriptor = property_it->second.descriptor;
        }
        const uintptr_t class_descriptor =
            seh_read_ptr(instance + Offsets::Instance::ClassDescriptor);
        if (!class_descriptor || !cached_descriptor ||
            !is_valid_property_descriptor(cached_descriptor))
            return false;
        descriptor = cached_descriptor;
        return true;
    }

    struct ScopedScriptableOverride
    {
        uintptr_t instance;
        std::string name;
        bool had_previous = false;
        ScriptableOverride previous{};
        uintptr_t entry = 0;
        uintptr_t descriptor = 0;

        ScopedScriptableOverride(uintptr_t target_instance, const char* property_name,
            bool requested, uintptr_t property_entry, uintptr_t property_descriptor)
            : instance(target_instance), name(property_name), entry(property_entry), descriptor(property_descriptor)
        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            auto& properties = scriptable_overrides[instance];
            const auto it = properties.find(name);
            if (it != properties.end())
            {
                had_previous = true;
                previous = it->second;
            }
            properties[name] = {requested, entry, descriptor};
        }

        void restore_descriptor_state(bool original)
        {
            had_previous = true;
            previous = {original, entry, previous.descriptor};
        }

        ~ScopedScriptableOverride() noexcept
        {
            std::lock_guard<std::recursive_mutex> lock(reflection_state_mutex);
            const auto instance_it = scriptable_overrides.find(instance);
            if (instance_it == scriptable_overrides.end())
                return;
            if (had_previous)
            {
                const auto property_it = instance_it->second.find(name);
                if (property_it != instance_it->second.end())
                    property_it->second = previous;
            }
            else
                instance_it->second.erase(name);
            if (instance_it->second.empty())
                scriptable_overrides.erase(instance_it);
        }
    };

    inline const char* readable_alias_for(const char* name)
    {
        if (!name)
            return nullptr;

        if (strcmp(name, "siz") == 0)
            return "Size";

        return nullptr;
    }

    inline bool push_protected_field(lua_State* L, int instanceIndex, const char* field)
    {
        lua_pushcfunction(L, protected_getfield, "gethiddenproperty_field");
        lua_pushvalue(L, instanceIndex);
        lua_pushstring(L, field);

        if (lua_pcall(L, 2, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return false;
        }

        if (lua_isnil(L, -1))
        {
            lua_pop(L, 1);
            return false;
        }

        return true;
    }

    inline bool push_alias_property(lua_State* L, int instanceIndex, const char* name)
    {
        if (!name || !*name)
            return false;

        std::string candidate;

        if (const char* known = readable_alias_for(name))
            candidate = known;
        else if (name[0] >= 'a' && name[0] <= 'z')
        {
            candidate = name;
            candidate[0] = static_cast<char>(name[0] - 'a' + 'A');
        }

        if (candidate.empty() || candidate == name)
            return false;

        return push_protected_field(L, instanceIndex, candidate.c_str());
    }

    inline bool push_getter_method(lua_State* L, int instanceIndex, const char* prop_name)
    {
        std::string getter = "Get";
        getter += prop_name;

        if (!push_protected_field(L, instanceIndex, getter.c_str()))
            return false;

        if (!lua_isfunction(L, -1))
        {
            lua_pop(L, 1);
            return false;
        }

        lua_pushvalue(L, instanceIndex);

        if (lua_pcall(L, 1, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return false;
        }

        REFL_DBG("push_getter_method '%s' result_type=%d", getter.c_str(), lua_type(L, -1));
        return true;
    }

    inline bool normalize_tags_result(lua_State* L, const char* prop_name)
    {
        if (!L || !prop_name || strcmp(prop_name, "Tags") != 0 || !lua_istable(L, -1))
            return false;

        const int table_index = lua_absindex(L, -1);
        const int length = lua_objlen(L, table_index);
        if (length < 0 || length > 0x10000)
            return false;

        std::string joined;
        joined.reserve(static_cast<size_t>(length) * 8u);
        for (int i = 1; i <= length; ++i)
        {
            lua_rawgeti(L, table_index, i);
            if (lua_isstring(L, -1))
            {
                size_t item_length = 0;
                const char* item = lua_tolstring(L, -1, &item_length);
                if (item && item_length <= 0x100000)
                {
                    if (!joined.empty())
                        joined.push_back(',');
                    joined.append(item, item_length);
                }
            }
            lua_pop(L, 1);
        }

        lua_pop(L, 1);
        lua_pushlstring(L, joined.data(), joined.size());
        REFL_DBG("normalize_tags_result converted %d entries to string length=%zu",
            length, joined.size());
        return true;
    }

    inline bool force_tags_string(lua_State* L, int instanceIndex, const char* prop_name)
    {
        if (!L || !prop_name || strcmp(prop_name, "Tags") != 0)
            return false;

        if (!push_getter_method(L, instanceIndex, prop_name))
        {
            REFL_DBG("force_tags_string: GetTags unavailable");
            lua_pushnil(L);
            return true;
        }

        if (lua_isstring(L, -1))
        {
            REFL_DBG("force_tags_string: GetTags returned string");
            return true;
        }

        if (normalize_tags_result(L, prop_name))
            return true;

        REFL_DBG("force_tags_string: unexpected GetTags result type=%d", lua_type(L, -1));
        lua_pop(L, 1);
        lua_pushnil(L);
        return true;
    }

    inline int gethiddenproperty_impl(lua_State* L)
    {
        CrashHandler::DebugScope debug_scope("Reflection::gethiddenproperty");
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checktype(L, 2, LUA_TSTRING);
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);

        uintptr_t inst, prop;
        ReflectedMemberTable members;
        if (!resolve_property(L, inst, prop, nullptr, &members)) {
            REFL_DBG("gethiddenproperty: resolve_property failed");
            lua_pushnil(L);
            lua_pushboolean(L, false);
            return 2;
        }

        if (!prop) {
            REFL_DBG("gethiddenproperty: prop=0");
            lua_pushnil(L);
            lua_pushboolean(L, false);
            return 2;
        }

        const char* prop_name = lua_tostring(L, 2);
        if (!prop_name) {
            lua_pushnil(L);
            lua_pushboolean(L, false);
            return 2;
        }

        bool wasScriptable = read_scriptable_flag(prop);
        // Hidden-ness reported to scripts comes from the original descriptor
        // state; the live flag may have been flipped class-wide by setscriptable.
        const bool wasHidden = !cached_scriptable_state(prop);
        REFL_DBG("gethiddenproperty: prop_name='%s' wasScriptable=%d", prop_name, wasScriptable);
        const int prop_type = get_property_type(prop);

        if (prop_type < 0)
        {
            REFL_DBG("gethiddenproperty: invalid type; refusing fallback");
            lua_pushnil(L);
            lua_pushboolean(L, false);
            return 2;
        }

        if (prop_type == BinaryStringType && strcmp(prop_name, "GridV3") == 0 &&
            instance_has_class(inst, "TerrainRegion"))
        {
            lua_pushnil(L);
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (strcmp(prop_name, "Tags") == 0 && force_tags_string(L, 1, prop_name))
        {
            REFL_DBG("gethiddenproperty: Tags normalized through GetTags");
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (wasScriptable)
        {
            lua_pushcfunction(L, protected_getfield, "gethiddenproperty");
            lua_pushvalue(L, 1);
            lua_pushstring(L, prop_name);
            if (lua_pcall(L, 2, 1, 0) != LUA_OK)
            {
                REFL_DBG("gethiddenproperty: scriptable read failed: %s", lua_tostring(L, -1));
                lua_pop(L, 1);
                lua_pushnil(L);
            }
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (push_property_value_direct(L, inst, prop))
        {
            REFL_DBG("gethiddenproperty: direct push OK");
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (push_write_only_alias_value(L, inst, prop, members))
        {
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (prop_type == SharedStringType || prop_type == BinaryStringType ||
            prop_type == LuaStringType ||
            prop_type == 1 || prop_type == 2 || prop_type == 4 ||
            prop_type == 5 || prop_type == 12 || prop_type == 14 ||
            prop_type == 18 || prop_type == 29)
        {
            REFL_DBG("gethiddenproperty: direct type=%d failed; no reinterpretation", prop_type);
            lua_pushnil(L);
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        REFL_DBG("gethiddenproperty: unsupported direct type, using protected field fallback");

        lua_pushcfunction(L, protected_getfield, "gethiddenproperty");
        lua_pushvalue(L, 1);
        lua_pushstring(L, prop_name);
        int fallback_status = LUA_OK;
        {
            ScopedFlagGuard temporary;
            temporary.arm(prop, true);
            if (!temporary.active)
            {
                lua_pop(L, 3);
                lua_pushnil(L);
                lua_pushboolean(L, wasHidden);
                return 2;
            }
            fallback_status = lua_pcall(L, 2, 1, 0);
            temporary.disarm();
        }

        if (fallback_status != LUA_OK)
        {
            REFL_DBG("gethiddenproperty: fallback pcall failed: %s", lua_tostring(L, -1));
            lua_pop(L, 1);
            lua_pushnil(L);
            lua_pushboolean(L, wasHidden);
            return 2;
        }

        if (lua_type(L, -1) == LUA_TSTRING)
        {
            constexpr char prefix[] = "Unable to get property ";
            size_t length = 0;
            const char* value = lua_tolstring(L, -1, &length);
            if (value && length >= sizeof(prefix) - 1 &&
                std::memcmp(value, prefix, sizeof(prefix) - 1) == 0)
            {
                lua_pop(L, 1);
                lua_pushnil(L);
            }
        }
        lua_pushboolean(L, wasHidden);
        return 2;
    }

    inline int gethiddenproperty(lua_State* L)
    {
		Shared::VmWorkLease vm_work;
		if (!vm_work) { lua_pushnil(L); lua_pushboolean(L, false); return 2; }
        luaL_checkstack(L, 8, "gethiddenproperty");
        const int entryTop = lua_gettop(L);
        const int results = gethiddenproperty_impl(L);
        const int actualTop = lua_gettop(L);
        if (results != 2 || actualTop != entryTop + 2 || !lua_isboolean(L, -1))
        {
            REFL_DBG("gethiddenproperty stack mismatch entry=%d exit=%d results=%d",
                entryTop, actualTop, results);
            lua_settop(L, entryTop);
            lua_pushnil(L);
            lua_pushboolean(L, false);
        }
        return 2;
    }

    inline int sethiddenproperty_impl(lua_State* L)
    {
        CrashHandler::DebugScope debug_scope("Reflection::sethiddenproperty");
        luaL_checktype(L, 1, LUA_TUSERDATA);
        luaL_checktype(L, 2, LUA_TSTRING);
        luaL_checkany(L, 3);
        std::lock_guard<std::recursive_mutex> call_lock(reflection_call_mutex);

        uintptr_t inst, prop;
        uintptr_t entry = 0;
        if (!resolve_property(L, inst, prop, &entry) || !prop) {
            REFL_DBG("sethiddenproperty: resolve_property failed");
            lua_pushboolean(L, false);
            return 1;
        }

        bool wasScriptable = read_scriptable_flag(prop);
        const bool wasHidden = !cached_scriptable_state(prop);
        const int property_type = get_property_type(prop);
        if (property_type < 0)
        {
            REFL_DBG("sethiddenproperty: invalid type; refusing fallback");
            lua_pushboolean(L, false);
            return 1;
        }
        const char* prop_name = lua_tostring(L, 2);
        bool didSet = false;

        REFL_DBG("sethiddenproperty: prop_name='%s' wasScriptable=%d type=%d",
            prop_name ? prop_name : "(null)", wasScriptable, property_type);

        didSet = set_primitive_property_direct(L, inst, prop, 3);

        const bool directType =
            property_type == BinaryStringType || property_type == LuaStringType ||
            property_type == 1 ||
            property_type == 2 || property_type == 4 || property_type == 5 ||
            property_type == 29;
        if (!didSet && !directType)
        {
            if (prop_name)
            {
                lua_pushcfunction(L, protected_setfield, "sethiddenproperty_set");
                lua_pushvalue(L, 1);
                lua_pushvalue(L, 2);
                lua_pushvalue(L, 3);
                int fallback_status = LUA_OK;
                {
                    ScopedFlagGuard temporary;
                    temporary.arm(prop, true);
                    if (!temporary.active)
                    {
                        lua_pop(L, 4);
                        lua_pushboolean(L, false);
                        return 1;
                    }
                    fallback_status = lua_pcall(L, 3, 0, 0);
                    temporary.disarm();
                }
                if (fallback_status != LUA_OK)
                {
                    REFL_DBG("sethiddenproperty: fallback pcall failed: %s",
                        lua_tostring(L, -1));
                    lua_pop(L, 1);
                }
                else
                    didSet = true;
            }
        }

        REFL_DBG("sethiddenproperty: didSet=%d", didSet);

        lua_pushboolean(L, didSet && wasHidden);
        return 1;
    }

    inline int sethiddenproperty(lua_State* L)
    {
		Shared::VmWorkLease vm_work;
		if (!vm_work) { lua_pushboolean(L, false); return 1; }
        luaL_checkstack(L, 8, "sethiddenproperty");
        const int entryTop = lua_gettop(L);
        const int results = sethiddenproperty_impl(L);
        const int actualTop = lua_gettop(L);
        if (results != 1 || actualTop != entryTop + 1 || !lua_isboolean(L, -1))
        {
            REFL_DBG("sethiddenproperty stack mismatch entry=%d exit=%d results=%d",
                entryTop, actualTop, results);
            lua_settop(L, entryTop);
            lua_pushboolean(L, false);
        }
        return 1;
    }

    inline bool IsActiveState(lua_State* L)
    {
        if (!L || !accepting_reflection_calls.load(std::memory_order_acquire))
            return false;
        std::lock_guard<std::recursive_mutex> lock(reflection_call_mutex);
        return accepting_reflection_calls.load(std::memory_order_relaxed) &&
            reflection_global && L->global == reflection_global;
    }

    inline void RegisterLibrary(lua_State* L)
    {
        if (!L) return;

        Utils::AddFunction(L, "isscriptable", isscriptable);
        Utils::AddFunction(L, "setscriptable", setscriptable);
        Utils::AddFunction(L, "gethiddenproperty", gethiddenproperty);
        Utils::AddFunction(L, "sethiddenproperty", sethiddenproperty);

        lua_getglobal(L, "game");
        const int instanceTag = lua_userdatatag(L, -1);
        lua_pop(L, 1);
        std::lock_guard<std::recursive_mutex> lock(reflection_call_mutex);
        reflection_global = L->global;
        reflection_instance_tag = instanceTag;
        accepting_reflection_calls.store(instanceTag >= 0, std::memory_order_release);
    }
}
