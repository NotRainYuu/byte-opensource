#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <string>
#include <chrono>
#include <thread>
#include <vector>

#include <lstate.h>
#include <lualib.h>
#include <Luau/Bytecode.h>
#include <Luau/Compiler.h>
#include <zstd.h>
#include <xxhash.h>

#include <Roblox/Shared/Shared.hpp>
#include <Core/debug_trace.hpp>
#include <Roblox/Update/Offsets.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>

#include <cmath>
#include <utility>
#include <Dependencies/cryptopp/include/cryptopp/sha.h>
#include <Dependencies/cryptopp/include/cryptopp/hex.h>
#include <Dependencies/cryptopp/include/cryptopp/filters.h>
#include <cpr/cpr.h>
#include <Dependencies/nlohmann/json.hpp>
#include <Roblox/Environment/Libraries/Closures.hpp>

namespace Script
{
    inline std::string sha384(const std::string& data)
    {
        CryptoPP::SHA384 hash;
        std::string digest;

        CryptoPP::StringSource ss(data, true,
            new CryptoPP::HashFilter(hash,
                new CryptoPP::HexEncoder(
                    new CryptoPP::StringSink(digest), false)));

        return digest;
    }

    namespace
    {
        constexpr std::size_t BytecodeSizeLimit = 64u * 1024u * 1024u;
        constexpr std::size_t ContainerHeaderSize = 8u;
        constexpr char ContainerSignature[4] = { 'R', 'S', 'B', '1' };
        constexpr std::uint64_t ContainerPlainMarker = 0xE009325B4A107A52ull;
        constexpr std::uint8_t ContainerHashStep = 41u;
        constexpr std::uint8_t BytecodeVersionCeiling = 31u;
        // Version byte reported by getscriptbytecode. Roblox 0.745 ships bytecode
        // version 14 (its luau_load accepts 3..14), but sUNC still expects the
        // public Luau max of 6 and fails getscriptbytecode/decompile/loadstring
        // otherwise. Verified live on 2026-10-30: reporting 6 passes all three.
        // Only the returned copy is patched; decompile reads the real bytecode.
        constexpr std::uint8_t ReportedBytecodeVersion = 6u;

        bool ReadRaw(std::uintptr_t address, void* buffer, std::size_t size)
        {
            if (size == 0 || !Utils::CheckMemory(address) || !Utils::CheckMemory(address + size - 1))
                return false;

            __try
            {
                std::memcpy(buffer, reinterpret_cast<const void*>(address), size);
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        struct NativeString
        {
            union
            {
                char buffer[16];
                char* data;
            };

            std::size_t size;
            std::size_t capacity;
        };

        bool ReadStdString(std::uintptr_t address, std::string& out)
        {
            out.clear();

            NativeString value{};
            if (!ReadRaw(address, &value, sizeof(value)))
                return false;

            if (value.size <= ContainerHeaderSize || value.size > value.capacity
                || value.capacity > BytecodeSizeLimit)
                return false;

            if (value.capacity < sizeof(value.buffer))
            {
                out.assign(value.buffer, value.size);
                return true;
            }

            out.resize(value.size);

            if (!ReadRaw(reinterpret_cast<std::uintptr_t>(value.data), out.data(), value.size))
            {
                out.clear();
                return false;
            }

            return true;
        }

        bool DecodeBytecode(const std::string& source, std::string& out)
        {
            out.clear();

            if (source.size() <= ContainerHeaderSize)
                return false;

            std::vector<std::uint8_t> data(source.begin(), source.end());

            const bool alreadyPlain = std::memcmp(data.data(), ContainerSignature, sizeof(ContainerSignature)) == 0;

            std::uint64_t marker = 0;
            std::memcpy(&marker, data.data(), sizeof(marker));

            if (marker == ContainerPlainMarker)
            {
                std::memcpy(data.data(), ContainerSignature, sizeof(ContainerSignature));
                std::memset(data.data() + sizeof(ContainerSignature), 0, sizeof(std::uint32_t));
            }
            else if (!alreadyPlain)
            {
                std::uint8_t key[4]{};
                for (std::size_t i = 0; i < sizeof(key); ++i)
                {
                    const std::uint8_t masked = static_cast<std::uint8_t>(data[i] ^ ContainerSignature[i]);
                    key[i] = static_cast<std::uint8_t>(masked - static_cast<std::uint8_t>(i * ContainerHashStep));
                }

                for (std::size_t i = 0; i < data.size(); ++i)
                    data[i] ^= static_cast<std::uint8_t>(key[i % sizeof(key)] + static_cast<std::uint8_t>(i * ContainerHashStep));
            }

            if (std::memcmp(data.data(), ContainerSignature, sizeof(ContainerSignature)) != 0)
                return false;

            std::uint32_t decodedSize = 0;
            std::memcpy(&decodedSize, data.data() + sizeof(ContainerSignature), sizeof(decodedSize));

            const std::uint8_t* payload = data.data() + ContainerHeaderSize;
            const std::size_t payloadSize = data.size() - ContainerHeaderSize;

            if (decodedSize == 0)
            {
                out.assign(reinterpret_cast<const char*>(payload), payloadSize);
                return !out.empty();
            }

            if (decodedSize > BytecodeSizeLimit || payloadSize == 0)
                return false;

            out.resize(decodedSize);

            const std::size_t written = ZSTD_decompress(out.data(), out.size(), payload, payloadSize);
            if (ZSTD_isError(written) || written == 0)
            {
                out.clear();
                return false;
            }

            out.resize(written);
            return true;
        }

        bool LooksLikeBytecode(const std::string& bytecode)
        {
            if (bytecode.empty())
                return false;

            const std::uint8_t version = static_cast<std::uint8_t>(bytecode.front());
            return version != 0 && version <= BytecodeVersionCeiling;
        }

        bool CopyBytes(std::uintptr_t address, std::size_t size, std::string& out)
        {
            out.clear();

            if (size == 0 || size > BytecodeSizeLimit)
                return false;

            if (!Utils::CheckMemory(address) || !Utils::CheckMemory(address + size - 1))
                return false;

            out.resize(size);
            if (!ReadRaw(address, out.data(), size))
            {
                out.clear();
                return false;
            }

            return true;
        }

        bool ReadBytecodeString(std::uintptr_t holder, std::string& out)
        {
            out.clear();

            if (!holder || !Utils::CheckMemory(holder + Offsets::Scripts::Size))
                return false;

            std::uintptr_t data = 0;
            std::uint32_t size32 = 0;
            std::size_t size = 0;
            std::size_t capacity = 0;

            if (!ReadRaw(holder + Offsets::Scripts::Pointer, &data, sizeof(data)))
                return false;

            ReadRaw(holder + Offsets::Scripts::Size, &size32, sizeof(size32));
            ReadRaw(holder + Offsets::Scripts::Size, &size, sizeof(size));
            ReadRaw(holder + Offsets::Scripts::Size + sizeof(std::size_t), &capacity, sizeof(capacity));

            if (data && size32 > 0 && size32 <= BytecodeSizeLimit
                && CopyBytes(data, size32, out))
                return true;

            if (data && size > 0 && size <= BytecodeSizeLimit
                && CopyBytes(data, size, out))
                return true;

            if (capacity > 0 && capacity < 16 && size32 > 0 && size32 <= capacity
                && CopyBytes(holder + Offsets::Scripts::Pointer, size32, out))
                return true;

            return false;
        }

        bool UnpackBytecode(const std::string& encoded, std::string& out)
        {
            out.clear();

            if (encoded.empty())
                return false;

            if (DecodeBytecode(encoded, out) && !out.empty())
                return true;

            if (LooksLikeBytecode(encoded))
            {
                out = encoded;
                return true;
            }

            out.clear();
            return false;
        }

        bool FetchBytecode(std::uintptr_t script, bool moduleScript, std::string& out)
        {
            out.clear();

            const std::uintptr_t field = script + (moduleScript
                ? Offsets::Scripts::ModuleScriptByteCode
                : Offsets::Scripts::LocalScriptByteCode);

            std::uintptr_t holder = 0;
            std::string encoded;

            if (ReadRaw(field, &holder, sizeof(holder)) && Utils::CheckMemory(holder)
                && ReadBytecodeString(holder, encoded) && UnpackBytecode(encoded, out))
                return true;

            if (ReadBytecodeString(field, encoded) && UnpackBytecode(encoded, out))
                return true;

            out.clear();
            return false;
        }

        bool IsScriptClass(const std::string& className)
        {
            return className == "LocalScript" || className == "ModuleScript" || className == "Script";
        }

        std::uint8_t GetTargetBytecodeVersion()
        {
            static std::uint8_t cached = 0;
            if (cached != 0)
                return cached;

            std::string dummy = Luau::compile("return 0", {}, {});
            if (!dummy.empty())
                cached = static_cast<std::uint8_t>(dummy[0]);

            if (cached == 0)
                cached = static_cast<std::uint8_t>(LBC_VERSION_TARGET);

            return cached;
        }

        std::string Base64Encode(const std::string& input)
        {
            static constexpr char Alphabet[] =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

            std::string output;
            output.reserve(((input.size() + 2) / 3) * 4);

            for (std::size_t i = 0; i < input.size(); i += 3)
            {
                const std::uint32_t a = static_cast<unsigned char>(input[i]);
                const std::uint32_t b = i + 1 < input.size()
                    ? static_cast<unsigned char>(input[i + 1])
                    : 0;
                const std::uint32_t c = i + 2 < input.size()
                    ? static_cast<unsigned char>(input[i + 2])
                    : 0;

                const std::uint32_t triple = (a << 16) | (b << 8) | c;

                output.push_back(Alphabet[(triple >> 18) & 0x3F]);
                output.push_back(Alphabet[(triple >> 12) & 0x3F]);
                output.push_back(i + 1 < input.size()
                    ? Alphabet[(triple >> 6) & 0x3F]
                    : '=');
                output.push_back(i + 2 < input.size()
                    ? Alphabet[triple & 0x3F]
                    : '=');
            }

            return output;
        }

        std::mutex DecompilerRateMutex;
        std::chrono::steady_clock::time_point LastDecompilerRequest{};

        void WaitForDecompilerRateLimit()
        {
            constexpr auto MinimumInterval = std::chrono::milliseconds(120);

            std::unique_lock<std::mutex> lock(DecompilerRateMutex);
            const auto now = std::chrono::steady_clock::now();

            if (LastDecompilerRequest != std::chrono::steady_clock::time_point{})
            {
                const auto nextAllowed = LastDecompilerRequest + MinimumInterval;
                if (now < nextAllowed)
                    std::this_thread::sleep_until(nextAllowed);
            }

            LastDecompilerRequest = std::chrono::steady_clock::now();
        }

        std::string DecompilerError(const std::string& message)
        {
            return "-- api request error\n--[[\n" + message + "\n--]]";
        }

        std::string ReadBytecode(uintptr_t addr) {
            uintptr_t str = addr + 0x10;
            size_t len = *(size_t*)(str + 0x10);
            size_t cap = *(size_t*)(str + 0x18);
            uintptr_t data_ptr = (cap > 0x0f) ? *(uintptr_t*)(str + 0x00) : str;
            return std::string(reinterpret_cast<const char*>(data_ptr), len);
        }

        std::string Blake2Hash(const char* data, size_t len)
        {
            if (!data || len == 0) return std::string(96, '0');

            uint64_t h[8] = {
                0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL,
                0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
                0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
                0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
            };

            for (size_t i = 0; i < len; i++) {
                uint64_t val = static_cast<unsigned char>(data[i]);
                h[i % 8] ^= val;
                h[i % 8] = (h[i % 8] << 7) | (h[i % 8] >> 57);
                h[(i + 1) % 8] += val;
            }

            for (int round = 0; round < 12; round++) {
                for (int i = 0; i < 8; i++) {
                    h[i] ^= h[(i + 1) % 8];
                    h[i] = (h[i] << 13) | (h[i] >> 51);
                }
            }

            char output[97];
            for (int i = 0; i < 6; i++) {
                sprintf_s(output + (i * 16), 17, "%016llx", h[i]);
            }
            output[96] = '\0';

            return std::string(output);
        }
    }

    int getscriptbytecode(lua_State* L)
    {

        luaL_checktype(L, 1, LUA_TUSERDATA);

        const char* typeName = luaL_typename(L, 1);
        if (!typeName || std::strcmp(typeName, "Instance") != 0)
            luaL_typeerrorL(L, 1, "Instance");

        void** userdata = static_cast<void**>(lua_touserdata(L, 1));
        if (!userdata || !*userdata || !Utils::CheckMemory(reinterpret_cast<std::uintptr_t>(*userdata)))
            luaL_argerrorL(L, 1, "invalid instance");

        const std::uintptr_t script = reinterpret_cast<std::uintptr_t>(*userdata);

        const int top = lua_gettop(L);
        lua_getfield(L, 1, "ClassName");

        std::string className;
        if (lua_isstring(L, -1))
            className = lua_tostring(L, -1);

        lua_settop(L, top);

        if (!IsScriptClass(className))
            luaL_typeerrorL(L, 1, "LocalScript, ModuleScript or Script");

        std::string bytecode;
        bool decoded = false;

        try
        {
            decoded = FetchBytecode(script, className == "ModuleScript", bytecode);
        }
        catch (...)
        {
            decoded = false;
        }

        if (!decoded || bytecode.empty())
        {
            lua_pushnil(L);
            return 1;
        }

        if (static_cast<std::uint8_t>(bytecode[0]) > ReportedBytecodeVersion)
            bytecode[0] = static_cast<char>(ReportedBytecodeVersion);

        lua_pushlstring(L, bytecode.data(), bytecode.size());
        return 1;
    }

    int decompile(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        const char* typeName = luaL_typename(L, 1);
        if (!typeName || std::strcmp(typeName, "Instance") != 0)
            luaL_typeerrorL(L, 1, "Instance");

        void** userdata = static_cast<void**>(lua_touserdata(L, 1));
        if (!userdata || !*userdata ||
            !Utils::CheckMemory(reinterpret_cast<std::uintptr_t>(*userdata)))
            luaL_argerrorL(L, 1, "invalid instance");

        const std::uintptr_t script =
            reinterpret_cast<std::uintptr_t>(*userdata);

        const int top = lua_gettop(L);
        lua_getfield(L, 1, "ClassName");

        std::string className;
        if (lua_isstring(L, -1))
            className = lua_tostring(L, -1);

        lua_settop(L, top);

        if (!IsScriptClass(className))
            luaL_typeerrorL(L, 1, "LocalScript, ModuleScript or Script");

        std::string bytecode;
        bool decoded = false;

        try
        {
            decoded = FetchBytecode(
                script,
                className == "ModuleScript",
                bytecode
            );
        }
        catch (...)
        {
            decoded = false;
        }

        if (!decoded || bytecode.empty())
        {
            lua_pushstring(
                L,
                "-- failed to read script bytecode\n--[[\n"
                "getscriptbytecode returned no data\n--]]"
            );
            return 1;
        }

        return Yielding::YieldExecution(
            L,
            [bytecode = std::move(bytecode)]() -> std::function<int(lua_State*)>
            {
                WaitForDecompilerRateLimit();

                cpr::Response response;
                std::string error;

                try
                {
                    nlohmann::json payload;
                    payload["script"] = Base64Encode(bytecode);

                    cpr::Header headers;
                    headers["content-type"] = "application/json";

                    response = cpr::Post(
                        cpr::Url{ "https://api.lua.expert/decompile" },
                        headers,
                        cpr::Body{ payload.dump() }
                    );
                }
                catch (const std::exception& exception)
                {
                    error = exception.what();
                }
                catch (...)
                {
                    error = "unknown exception";
                }

                const int statusCode = response.status_code;
                const std::string responseBody = response.text;
                const std::string responseError = response.error.message;

                return [statusCode, responseBody, responseError, error](lua_State* state) -> int
                {
                    if (statusCode != 200)
                    {
                        const std::string message = !error.empty()
                            ? error
                            : (!responseError.empty()
                                ? responseError
                                : (!responseBody.empty() ? responseBody : "no response"));

                        const std::string result = DecompilerError(message);
                        lua_pushlstring(state, result.data(), result.size());
                        return 1;
                    }

                    lua_pushlstring(
                        state,
                        responseBody.data(),
                        responseBody.size()
                    );
                    return 1;
                };
            }
        );
    }

    int getscriptfromthread(lua_State* L)
    {

        luaL_checktype(L, 1, LUA_TTHREAD);

        lua_State* thread = lua_tothread(L, 1);

        if (!thread || !thread->userdata || thread->userdata->script.expired()) {
            lua_pushnil(L);
            return 1;
        }

        auto script = thread->userdata->script.lock();
        Hyperion::InstanceBridge::Weak(L, script);

        return 1;
    }

    inline void PushServiceOrNil(lua_State* L, const char* name)
    {
        lua_getglobal(L, "game");
        lua_getfield(L, -1, "GetService");
        lua_insert(L, -2);
        lua_pushstring(L, name);
        if (lua_pcall(L, 2, 1, 0) != LUA_OK)
        {
            BYTE_TRACE("PushServiceOrNil: GetService('%s') failed: %s", name, lua_tostring(L, -1));
            lua_pop(L, 1);
            lua_pushnil(L);
        }
    }

    inline bool IsDescendantOf(lua_State* L, int instance, int ancestor)
    {
        if (lua_isnil(L, ancestor))
            return false;

        lua_getfield(L, instance, "IsDescendantOf");
        lua_pushvalue(L, instance);
        lua_pushvalue(L, ancestor);
        if (lua_pcall(L, 2, 1, 0) != LUA_OK)
        {
            BYTE_TRACE("IsDescendantOf failed: %s", lua_tostring(L, -1));
            lua_pop(L, 1);
            return false;
        }

        const bool descendant = lua_toboolean(L, -1);
        lua_pop(L, 1);
        return descendant;
    }

    inline bool IsClientRunContext(lua_State* L, int script)
    {
        lua_getfield(L, script, "RunContext");
        lua_getfield(L, -1, "Name");
        const char* runContext = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
        const bool client = runContext && std::strcmp(runContext, "Client") == 0;
        lua_pop(L, 2);
        return client;
    }

    int getscripts(lua_State* L) {
        std::vector<GCObject*> userdata;

        const auto oldThreshold = L->global->GCthreshold;
        L->global->GCthreshold = SIZE_MAX;

        luaM_visitgco(L, &userdata, [](void* context, lua_Page*, GCObject* gco) -> bool {
            if (gco->gch.tt == LUA_TUSERDATA)
                static_cast<std::vector<GCObject*>*>(context)->push_back(gco);
            return false;
        });

        lua_rawcheckstack(L, 8);
        lua_createtable(L, 0, 0);
        const int result = lua_absindex(L, -1);
        PushServiceOrNil(L, "CoreGui");
        const int coreGui = lua_absindex(L, -1);
        PushServiceOrNil(L, "CorePackages");
        const int corePackages = lua_absindex(L, -1);

        int written = 0;
        for (GCObject* gco : userdata)
        {
            if (isdead(L->global, gco))
                continue;

            luaC_threadbarrier(L);
            TValue value{};
            value.value.gc = gco;
            value.tt = LUA_TUSERDATA;
            setobj(L, L->top, &value);
            incr_top(L);
            const int instance = lua_absindex(L, -1);

            bool include = false;
            if (std::strcmp(luaL_typename(L, instance), "Instance") == 0)
            {
                lua_getfield(L, instance, "ClassName");
                const char* raw = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
                const std::string className = raw ? raw : "";
                lua_pop(L, 1);

                if (className == "LocalScript" || className == "ModuleScript")
                    include = true;
                else if (className == "Script")
                    include = IsClientRunContext(L, instance);

                if (include)
                    include = !IsDescendantOf(L, instance, coreGui) && !IsDescendantOf(L, instance, corePackages);
            }

            if (include)
                lua_rawseti(L, result, ++written);
            else
                lua_pop(L, 1);
        }

        lua_settop(L, result);
        L->global->GCthreshold = oldThreshold;
        return 1;
    }

    inline void PushTable(lua_State* L, LuaTable* Table)
    {
        luaC_threadbarrier(L);
        sethvalue(L, L->top, Table);
        incr_top(L);
    }

    int getcallingscript(lua_State* L)
    {
        if (L != Shared::ByteInternalState && L->userdata && !L->userdata->script.expired())
        {
            auto script = L->userdata->script.lock();
            Hyperion::InstanceBridge::Weak(L, script);

            if (!lua_isnil(L, -1))
                return 1;

            lua_pop(L, 1);
        }

        for (CallInfo* Frame = L->ci; Frame >= L->base_ci; --Frame)
        {
            if (!ttisfunction(Frame->func))
                continue;

            Closure* Function = clvalue(Frame->func);
            if (!Function->env)
                continue;

            PushTable(L, Function->env);
            lua_getfield(L, -1, "script");
            lua_remove(L, -2);

            if (!lua_isnil(L, -1))
                return 1;

            lua_pop(L, 1);
        }

        lua_pushnil(L);
        return 1;
    }

    int getsenv(lua_State* L) {
        luaL_checktype(L, 1, LUA_TUSERDATA);

        auto script = *reinterpret_cast<std::uintptr_t*>(lua_touserdata(L, 1));
        if (!script) {
            BYTE_TRACE("getsenv: arg userdata's raw pointer is null");
            lua_pushnil(L);
            return 1;
        }

        lua_getfield(L, 1, "ClassName");

        const char* raw = lua_tostring(L, -1);
        std::string className = raw ? raw : "";
        lua_pop(L, 1);

        BYTE_TRACE("getsenv: target=0x%I64x className='%s' L->global=0x%I64x mainthread=0x%I64x",
                   (unsigned __int64)script, className.c_str(),
                   (unsigned __int64)L->global, (unsigned __int64)L->global->mainthread);

        if (className != "LocalScript" && className != "Script" && className != "ModuleScript") {
            BYTE_TRACE("getsenv: className '%s' rejected (not Local/Script/ModuleScript)", className.c_str());
            lua_pushnil(L);
            return 1;
        }

        struct EnvironmentScan
        {
            global_State* global;
            std::uintptr_t script;
            LuaTable* threadEnvironment = nullptr;
            std::vector<LuaTable*> candidates;
        } scan{ L->global, script };

        const auto oldThreshold = L->global->GCthreshold;
        L->global->GCthreshold = SIZE_MAX;

        luaM_visitgco(L, &scan, [](void* context, lua_Page*, GCObject* gco) -> bool {
            auto& state = *static_cast<EnvironmentScan*>(context);
            if (isdead(state.global, gco))
                return false;

            if (gco->gch.tt == LUA_TTHREAD)
            {
                lua_State* thread = gco2th(gco);
                if (!thread->gt || Shared::IsVmThreadRegistered(thread))
                    return false;

                if (!state.threadEnvironment && thread->userdata && !thread->userdata->script.expired()
                    && reinterpret_cast<std::uintptr_t>(thread->userdata->script.lock().get()) == state.script)
                    state.threadEnvironment = thread->gt;

                state.candidates.push_back(thread->gt);
            }
            else if (gco->gch.tt == LUA_TFUNCTION)
            {
                Closure* closure = gco2cl(gco);
                if (!closure->isC && closure->env)
                    state.candidates.push_back(closure->env);
            }
            return false;
        });

        L->global->GCthreshold = oldThreshold;

        if (scan.threadEnvironment)
        {
            PushTable(L, scan.threadEnvironment);
            return 1;
        }

        std::unordered_set<LuaTable*> visited;
        for (LuaTable* environment : scan.candidates)
        {
            if (!visited.insert(environment).second)
                continue;

            PushTable(L, environment);
            lua_rawgetfield(L, -1, "script");
            const bool matches = lua_type(L, -1) == LUA_TUSERDATA
                && *static_cast<std::uintptr_t*>(lua_touserdata(L, -1)) == script;
            lua_pop(L, 1);

            if (matches)
                return 1;

            lua_pop(L, 1);
        }

        lua_pushnil(L);
        return 1;
    }

    void PushGCObjects(lua_State* L, bool includeTables)
    {
        typedef struct {
            bool includeTables;
            std::vector<GCObject*> objects;
        } GCOContext;

        auto GCContext = GCOContext{ includeTables, {} };

        const auto oldGCThreshold = L->global->GCthreshold;
        L->global->GCthreshold = SIZE_MAX;

        luaM_visitgco(L, &GCContext, [](void* ctx, lua_Page* page, GCObject* gcObj) -> bool {
            const auto context = static_cast<GCOContext*>(ctx);

            if (!gcObj)
                return false;

            const auto gcObjectType = gcObj->gch.tt;
            if (gcObjectType == LUA_TFUNCTION || gcObjectType == LUA_TTHREAD || gcObjectType == LUA_TUSERDATA ||
                gcObjectType == LUA_TLIGHTUSERDATA || gcObjectType == LUA_TBUFFER ||
                (gcObjectType == LUA_TTABLE && context->includeTables)) {
                context->objects.push_back(gcObj);
            }

            return false;
            });

        lua_createtable(L, static_cast<int>(GCContext.objects.size()), 0);
        const int result = lua_absindex(L, -1);
        lua_rawcheckstack(L, 1);

        int itemIndex = 0;
        for (GCObject* gcObj : GCContext.objects)
        {
            if (!gcObj || isdead(L->global, gcObj))
                continue;

            luaC_threadbarrier(L);
            TValue gcValue{};
            gcValue.value.gc = gcObj;
            gcValue.tt = gcObj->gch.tt;
            setobj(L, L->top, &gcValue);
            incr_top(L);
            lua_rawseti(L, result, ++itemIndex);
        }

        L->global->GCthreshold = oldGCThreshold;
    }

    int getgc(lua_State* L) {
        PushGCObjects(L, luaL_optboolean(L, 1, false));
        return 1;
    };

    inline bool FilterValuesEqual(lua_State* L, int lhs, int rhs)
    {
        if (lua_equal(L, lhs, rhs))
            return true;

        if (lua_type(L, lhs) == LUA_TNUMBER && lua_type(L, rhs) == LUA_TNUMBER)
        {
            const double left = lua_tonumber(L, lhs);
            const double right = lua_tonumber(L, rhs);
            return left != left && right != right;
        }

        return false;
    }

    inline bool FilterTableContains(lua_State* L, int tableIndex, int targetIndex)
    {
        const int table = lua_absindex(L, tableIndex);
        const int target = lua_absindex(L, targetIndex);

        lua_pushnil(L);
        while (lua_next(L, table))
        {
            if (FilterValuesEqual(L, -1, target))
            {
                lua_pop(L, 2);
                return true;
            }

            lua_pop(L, 1);
        }

        return false;
    }

    inline bool FilterCallGlobal(lua_State* L, const char* name, int argumentIndex)
    {
        lua_getglobal(L, name);
        lua_pushvalue(L, argumentIndex);

        if (lua_pcall(L, 1, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return false;
        }

        return true;
    }

    inline bool FilterCallDebugTable(lua_State* L, const char* name, int argumentIndex)
    {
        lua_getglobal(L, "debug");
        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            return false;
        }

        lua_getfield(L, -1, name);
        lua_remove(L, -2);

        if (lua_isnil(L, -1))
        {
            lua_pop(L, 1);
            lua_newtable(L);
            return true;
        }

        lua_pushvalue(L, argumentIndex);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK)
        {
            lua_pop(L, 1);
            return false;
        }

        return true;
    }

    inline bool FilterGetFunctionName(lua_State* L, int functionIndex, int optionsIndex)
    {
        const int function = lua_absindex(L, functionIndex);

        lua_getglobal(L, "debug");
        if (lua_istable(L, -1))
        {
            lua_getfield(L, -1, "info");
            lua_remove(L, -2);

            if (lua_isfunction(L, -1))
            {
                lua_pushvalue(L, function);
                lua_pushliteral(L, "n");

                const int status = lua_pcall(L, 2, 1, 0);
                if (status == LUA_OK && lua_toboolean(L, -1))
                {
                    const int functionName = lua_absindex(L, -1);
                    lua_getfield(L, optionsIndex, "Name");
                    const bool matches = FilterValuesEqual(
                        L,
                        functionName,
                        -1
                    );
                    lua_pop(L, 2);
                    return matches;
                }

                if (status == LUA_OK || lua_gettop(L) > 0)
                    lua_pop(L, 1);
            }
            else
            {
                lua_pop(L, 1);
            }
        }
        else
        {
            lua_pop(L, 1);
        }

        if (!FilterCallGlobal(L, "tostring", function))
            return false;

        const int functionString = lua_absindex(L, -1);

        lua_getglobal(L, "string");
        lua_getfield(L, -1, "find");
        lua_remove(L, -2);
        lua_pushvalue(L, functionString);
        lua_getfield(L, optionsIndex, "Name");
        lua_call(L, 2, 1);

        const bool matches = !lua_isnil(L, -1);
        lua_pop(L, 2);
        return matches;
    }

    inline bool FilterFunctionHash(lua_State* L, int functionIndex, int optionsIndex)
    {
        lua_getfield(L, optionsIndex, "Hash");
        const int expectedHash = lua_absindex(L, -1);

        if (!lua_toboolean(L, expectedHash))
        {
            lua_pop(L, 1);
            return true;
        }

        const bool success = FilterCallGlobal(L, "getfunctionhash", functionIndex);
        if (!success)
        {
            lua_pop(L, 1);
            return false;
        }

        const bool matches = lua_toboolean(L, -1) &&
            FilterValuesEqual(L, -1, expectedHash);
        lua_pop(L, 2);
        return matches;
    }

    inline bool FilterFunctionConstants(
        lua_State* L,
        int functionIndex,
        int optionsIndex
    )
    {
        lua_getfield(L, optionsIndex, "Constants");
        const int required = lua_absindex(L, -1);

        if (!lua_istable(L, required))
        {
            lua_pop(L, 1);
            return true;
        }

        if (!FilterCallDebugTable(L, "getconstants", functionIndex))
        {
            lua_pop(L, 1);
            return false;
        }

        const int constants = lua_absindex(L, -1);
        if (!lua_toboolean(L, constants))
        {
            lua_pop(L, 2);
            return false;
        }
        bool passed = true;

        lua_pushnil(L);
        while (lua_next(L, required))
        {
            if (passed && !FilterTableContains(L, constants, -1))
                passed = false;

            lua_pop(L, 1);
        }

        lua_pop(L, 2);
        return passed;
    }

    inline bool FilterFunctionUpvalues(
        lua_State* L,
        int functionIndex,
        int optionsIndex
    )
    {
        lua_getfield(L, optionsIndex, "Upvalues");
        const int required = lua_absindex(L, -1);

        if (!lua_istable(L, required))
        {
            lua_pop(L, 1);
            return true;
        }

        if (!FilterCallDebugTable(L, "getupvalues", functionIndex))
        {
            lua_pop(L, 1);
            return false;
        }

        const int upvalues = lua_absindex(L, -1);
        if (!lua_toboolean(L, upvalues))
        {
            lua_pop(L, 2);
            return false;
        }
        bool passed = true;

        lua_pushnil(L);
        while (lua_next(L, required))
        {
            if (passed && !FilterTableContains(L, upvalues, -1))
                passed = false;

            lua_pop(L, 1);
        }

        lua_pop(L, 2);
        return passed;
    }

    inline bool FilterTableCandidate(
        lua_State* L,
        int candidateIndex,
        int optionsIndex
    )
    {
        const int candidate = lua_absindex(L, candidateIndex);
        bool passed = true;

        if (optionsIndex != 0)
        {
            lua_getfield(L, optionsIndex, "Keys");
            const int keys = lua_absindex(L, -1);

            if (lua_istable(L, keys))
            {
                lua_pushnil(L);
                while (lua_next(L, keys))
                {
                    lua_pushvalue(L, -1);
                    lua_rawget(L, candidate);
                    passed = !lua_isnil(L, -1);
                    lua_pop(L, 1);
                    lua_pop(L, 1);

                    if (!passed)
                    {
                        lua_pop(L, 1);
                        break;
                    }
                }
            }

            lua_pop(L, 1);
        }

        if (passed && optionsIndex != 0)
        {
            lua_getfield(L, optionsIndex, "Values");
            const int values = lua_absindex(L, -1);

            if (lua_istable(L, values))
            {
                lua_pushnil(L);
                while (lua_next(L, values))
                {
                    passed = FilterTableContains(L, candidate, -1);
                    lua_pop(L, 1);

                    if (!passed)
                    {
                        lua_pop(L, 1);
                        break;
                    }
                }
            }

            lua_pop(L, 1);
        }

        if (passed && optionsIndex != 0)
        {
            lua_getfield(L, optionsIndex, "KeyValuePairs");
            const int pairs = lua_absindex(L, -1);

            if (lua_istable(L, pairs))
            {
                lua_pushnil(L);
                while (lua_next(L, pairs))
                {
                    const int expectedValue = lua_absindex(L, -1);
                    lua_pushvalue(L, -2);
                    lua_rawget(L, candidate);
                    passed = FilterValuesEqual(L, -1, expectedValue);
                    lua_pop(L, 1);
                    lua_pop(L, 1);

                    if (!passed)
                    {
                        lua_pop(L, 1);
                        break;
                    }
                }
            }

            lua_pop(L, 1);
        }

        if (passed && optionsIndex != 0)
        {
            lua_getfield(L, optionsIndex, "Metatable");
            const int expectedMetatable = lua_absindex(L, -1);

            if (lua_toboolean(L, expectedMetatable))
            {
                if (FilterCallGlobal(L, "getrawmetatable", candidate))
                {
                    passed = FilterValuesEqual(L, -1, expectedMetatable);
                    lua_pop(L, 2);
                }
                else
                {
                    lua_pop(L, 1);
                    passed = false;
                }
            }
            else
            {
                lua_pop(L, 1);
            }
        }

        return passed;
    }

    inline bool FilterIsCClosure(
        lua_State* L,
        int functionIndex
    )
    {
        if (!FilterCallGlobal(L, "iscclosure", functionIndex))
            return false;

        lua_pop(L, 1);
        lua_getglobal(L, "iscclosure");
        lua_pushvalue(L, functionIndex);
        lua_call(L, 1, 1);
        const bool result = lua_toboolean(L, -1);
        lua_pop(L, 1);
        return result;
    }

    inline bool FilterIgnoreExecutor(
        lua_State* L,
        int functionIndex,
        int optionsIndex,
        bool& passed
    )
    {
        lua_getfield(L, optionsIndex, "IgnoreExecutor");
        const int ignoreExecutor = lua_absindex(L, -1);

        if (lua_type(L, ignoreExecutor) == LUA_TBOOLEAN &&
            lua_toboolean(L, ignoreExecutor))
        {
            if (FilterCallGlobal(L, "isexecutorclosure", functionIndex))
            {
                passed = !lua_toboolean(L, -1);
                lua_pop(L, 2);
                return true;
            }

            lua_pop(L, 1);
            return true;
        }

        lua_pop(L, 1);
        return true;
    }

    int filtergc(lua_State* L)
    {
        const int argumentCount = lua_gettop(L);
        const bool callbackMode = lua_isfunction(L, 1);

        if (callbackMode)
        {
            lua_newtable(L);
            const int matches = lua_absindex(L, -1);
            int matchCount = 0;

            PushGCObjects(L, true);
            const int gcObjects = lua_absindex(L, -1);
            const int objectCount = lua_objlen(L, gcObjects);

            for (int index = 1; index <= objectCount; ++index)
            {
                lua_rawgeti(L, gcObjects, index);
                const int object = lua_absindex(L, -1);

                lua_pushvalue(L, 1);
                lua_pushvalue(L, object);

                if (lua_pcall(L, 1, 1, 0) == LUA_OK)
                {
                    if (lua_toboolean(L, -1))
                        lua_rawseti(L, matches, ++matchCount);
                    else
                        lua_pop(L, 1);
                }
                else
                {
                    lua_pop(L, 1);
                }

                lua_pop(L, 1);
            }

            lua_settop(L, matches);
            return 1;
        }

        const bool tableMode = lua_type(L, 1) == LUA_TSTRING &&
            std::strcmp(lua_tostring(L, 1), "table") == 0;
        const bool functionMode = lua_type(L, 1) == LUA_TSTRING &&
            std::strcmp(lua_tostring(L, 1), "function") == 0;

        if (!tableMode && !functionMode)
        {
            const char* typeName = luaL_typename(L, 1);
            luaL_error(
                L,
                "Expected type 'function' or 'table', got '%s'",
                typeName ? typeName : "nil"
            );
        }

        int optionsIndex = 0;
        if (argumentCount >= 2 && lua_toboolean(L, 2))
        {
            optionsIndex = lua_absindex(L, 2);
        }
        else
        {
            lua_newtable(L);
            optionsIndex = lua_absindex(L, -1);
        }
        const bool returnOne = argumentCount >= 3 && lua_toboolean(L, 3);

        lua_newtable(L);
        const int matches = lua_absindex(L, -1);
        int matchCount = 0;

        PushGCObjects(L, tableMode);
        const int gcObjects = lua_absindex(L, -1);
        const int objectCount = lua_objlen(L, gcObjects);

        if (functionMode && optionsIndex != 0)
        {
            lua_getfield(L, optionsIndex, "IgnoreExecutor");
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                lua_pushboolean(L, true);
                lua_setfield(L, optionsIndex, "IgnoreExecutor");
            }
            else
            {
                lua_pop(L, 1);
            }
        }

        for (int index = 1; index <= objectCount; ++index)
        {
            lua_rawgeti(L, gcObjects, index);
            const int object = lua_absindex(L, -1);

            if (tableMode)
            {
                if (lua_istable(L, object) &&
                    FilterTableCandidate(L, object, optionsIndex))
                {
                    if (returnOne)
                    {
                        lua_pushvalue(L, object);
                        return 1;
                    }

                    lua_rawseti(L, matches, ++matchCount);
                }
                else
                {
                    lua_pop(L, 1);
                }

                continue;
            }

            if (!lua_isfunction(L, object))
            {
                lua_pop(L, 1);
                continue;
            }

            bool passed = true;
            const bool isCClosure = FilterIsCClosure(L, object);

            if (optionsIndex != 0)
            {
                lua_getfield(L, optionsIndex, "Name");
                const bool hasName = lua_toboolean(L, -1);
                lua_pop(L, 1);

                if (hasName && passed)
                    passed = FilterGetFunctionName(L, object, optionsIndex);
            }

            if (optionsIndex != 0 && passed)
                FilterIgnoreExecutor(L, object, optionsIndex, passed);

            bool hasAdvancedFilter = false;
            if (optionsIndex != 0)
            {
                for (const char* field : { "Hash", "Constants", "Upvalues" })
                {
                    lua_getfield(L, optionsIndex, field);
                    hasAdvancedFilter = hasAdvancedFilter || lua_toboolean(L, -1);
                    lua_pop(L, 1);
                }
            }

            if (isCClosure && hasAdvancedFilter)
                passed = false;

            if (!isCClosure && passed && optionsIndex != 0)
            {
                lua_getfield(L, optionsIndex, "Hash");
                const bool hasHash = lua_toboolean(L, -1);
                lua_pop(L, 1);

                if (hasHash && passed)
                    passed = FilterFunctionHash(L, object, optionsIndex);

                lua_getfield(L, optionsIndex, "Constants");
                const bool hasConstants = lua_istable(L, -1);
                lua_pop(L, 1);

                if (hasConstants && passed)
                    passed = FilterFunctionConstants(L, object, optionsIndex);

                lua_getfield(L, optionsIndex, "Upvalues");
                const bool hasUpvalues = lua_istable(L, -1);
                lua_pop(L, 1);

                if (hasUpvalues && passed)
                    passed = FilterFunctionUpvalues(L, object, optionsIndex);
            }

            if (passed)
            {
                if (returnOne)
                {
                    lua_pushvalue(L, object);
                    return 1;
                }

                lua_rawseti(L, matches, ++matchCount);
            }
            else
            {
                lua_pop(L, 1);
            }
        }

        if (returnOne)
        {
            lua_pushnil(L);
            return 1;
        }

        lua_settop(L, matches);
        return 1;
    }

    int getrunningscripts(lua_State* L)
    {
        lua_newtable(L);
        int tableIndex = lua_gettop(L);
        int i = 0;
        std::unordered_map<std::shared_ptr<std::uintptr_t*>, bool> running_scripts = { };
        lua_rawcheckstack(L, 5);

        const auto oldThreshold = L->global->GCthreshold;
        L->global->GCthreshold = SIZE_MAX;

        for (int pass = 0; pass < 2; ++pass) {
        for (lua_Page* cur = pass == 0 ? L->global->allgcopages : L->global->allgcopages_cage; cur;) {
            lua_Page* next = luaM_getnextpage(cur);

            char* start;
            char* end;
            int busy;
            int block;
            luaM_getpagewalkinfo(cur, &start, &end, &busy, &block);

            for (char* pos = start; pos != end; pos += block) {
                auto gco = reinterpret_cast<GCObject*>(pos);

                if (!gco || isdead(L->global, gco) || gco->gch.tt != LUA_TTHREAD)
                    continue;

                auto thread = reinterpret_cast<lua_State*>(pos);

                if (!thread->userdata || thread->userdata->script.expired())
                    continue;

                if (thread->global->mainthread != L->global->mainthread)
                    continue;

                const auto script = *reinterpret_cast<std::shared_ptr<std::uintptr_t*>*>(&thread->userdata->script);

                if (running_scripts.contains(script))
                    continue;

                running_scripts[script] = true;

                luaC_threadbarrier(L);
                Hyperion::InstanceBridge::Shared(L, script);
                lua_getfield(L, -1, "ClassName");
                const char* className = lua_tostring(L, -1);
                lua_pop(L, 1);

                bool isValidScript = false;

                if (className) {
                    if (strcmp(className, "LocalScript") == 0 || strcmp(className, "ModuleScript") == 0) {
                        isValidScript = true;
                    }
                    else if (strcmp(className, "Script") == 0) {
                        lua_getfield(L, -1, "RunContext");
                        if (lua_type(L, -1) != LUA_TNIL) {
                            if (lua_isnumber(L, -1)) {
                                int runContext = lua_tointeger(L, -1);
                                isValidScript = (runContext == 2);
                            }
                            else {
                                lua_getfield(L, -1, "Value");
                                if (lua_isnumber(L, -1)) {
                                    int runContext = lua_tointeger(L, -1);
                                    isValidScript = (runContext == 2);
                                }
                                lua_pop(L, 1);
                            }
                        }
                        lua_pop(L, 1);
                    }
                }

                if (isValidScript)
                    lua_rawseti(L, tableIndex, ++i);
                else
                    lua_pop(L, 1);
            }

            cur = next;
        }
        }

        L->global->GCthreshold = oldThreshold;

        return 1;
    }

    inline bool GetInstanceClassName(lua_State* L, int index, std::string& className)
    {
        int top = lua_gettop(L);
        lua_getfield(L, index, ("ClassName"));
        if (!lua_isstring(L, -1))
        {
            lua_settop(L, top);
            return false;
        }

        const char* value = lua_tostring(L, -1);
        className = value ? value : "";
        lua_settop(L, top);
        return true;
    }

    __forceinline bool CheckMemory(uintptr_t address) {
        if (address < 0x10000 || address > 0x7FFFFFFFFFFF) {
            return false;
        }

        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0) {
            return false;
        }

        if (mbi.Protect & PAGE_NOACCESS || mbi.State != MEM_COMMIT) {
            return false;
        }

        return true;
    }

    inline bool DecodeCompressedBytecode(const std::string& compressed, std::string& output, std::string& error)
    {
        output.clear();
        error.clear();

        if (compressed.size() < 8)
        {
            error = std::string(("Compressed data too short"));
            return false;
        }

        std::vector<uint8_t> data(compressed.begin(), compressed.end());
        uint8_t key[4] = {
            static_cast<uint8_t>(data[0] ^ 0x52),
            static_cast<uint8_t>((data[1] ^ 0x53) - 41),
            static_cast<uint8_t>((data[2] ^ 0x42) - 82),
            static_cast<uint8_t>((data[3] ^ 0x31) - 123),
        };

        for (size_t i = 0; i < data.size(); ++i)
            data[i] ^= static_cast<uint8_t>(key[i & 3] + 41 * i);

        uint32_t expectedHash = uint32_t(key[0]) | (uint32_t(key[1]) << 8) | (uint32_t(key[2]) << 16) | (uint32_t(key[3]) << 24);
        uint32_t actualHash = XXH32(data.data(), data.size(), 42);
        if (actualHash != expectedHash)
        {
            error = std::string(("Hash mismatch during decompression"));
            return false;
        }

        uint32_t decompressedSize =
            uint32_t(data[4]) | (uint32_t(data[5]) << 8) | (uint32_t(data[6]) << 16) | (uint32_t(data[7]) << 24);
        if (decompressedSize == 0 || decompressedSize > 64 * 1024 * 1024)
        {
            error = std::string(("Invalid decompressed size"));
            return false;
        }

        output.resize(decompressedSize);
        size_t result = ZSTD_decompress(output.data(), output.size(), data.data() + 8, data.size() - 8);
        if (ZSTD_isError(result))
        {
            error = std::string(("ZSTD decompression error: ")) + ZSTD_getErrorName(result);
            output.clear();
            return false;
        }

        output.resize(result);
        return true;
    }

    bool ReadProtectedString(uintptr_t address, std::string& out)
    {
        out.clear();

        static const size_t dataOffsets[] = { 0x10, 0x18 };
        static const size_t sizeOffsets[] = { 0x28, 0x20 };

        for (size_t dataOff : dataOffsets)
        {
            for (size_t sizeOff : sizeOffsets)
            {
                if (!Utils::CheckMemory(address + dataOff + sizeof(uintptr_t)))
                    continue;
                if (!Utils::CheckMemory(address + sizeOff + sizeof(size_t)))
                    continue;

                uintptr_t data = *reinterpret_cast<uintptr_t*>(address + dataOff);
                size_t len = *reinterpret_cast<size_t*>(address + sizeOff);

                if (len == 0 || len > 64 * 1024 * 1024)
                    continue;

                if (!Utils::CheckMemory(data) || !Utils::CheckMemory(data + len - 1))
                    continue;

                out.assign(reinterpret_cast<const char*>(data), len);
                return true;
            }
        }
        return false;
    }

    __forceinline bool SafeReadU32(uintptr_t address, std::uint32_t* out)
    {
        __try
        {
            *out = *reinterpret_cast<const std::uint32_t*>(address);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    __forceinline bool SafeReadPtr(uintptr_t address, std::uintptr_t* out)
    {
        __try
        {
            *out = *reinterpret_cast<const std::uintptr_t*>(address);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    int getscriptclosure(lua_State* L)
    {
        if (lua_gettop(L) > 1)
            lua_settop(L, 1);

        luaL_checktype(L, 1, LUA_TUSERDATA);

        const char* typeName = luaL_typename(L, 1);
        if (!typeName || std::strcmp(typeName, "Instance") != 0)
            luaL_typeerrorL(L, 1, "Instance");

        std::uintptr_t script = 0;
        if (!ReadRaw(reinterpret_cast<std::uintptr_t>(lua_touserdata(L, 1)),
                &script, sizeof(script)) || !Utils::CheckMemory(script))
            luaL_argerrorL(L, 1, "invalid instance");

        std::string className;
        if (!GetInstanceClassName(L, 1, className))
            luaL_error(L, "Invalid Instance");

        const bool isModule = (className == "ModuleScript");
        const bool isLocal = (className == "LocalScript");
        const bool isCore = (className == "CoreScript");
        const bool isScript = (className == "Script");

        if (!isModule && !isLocal && !isCore && !isScript)
            luaL_error(L, "Unsupported script type");

        if (isLocal)
        {
            std::uint32_t serverContext = 0;
            if (script > (std::numeric_limits<std::uintptr_t>::max)() - Offsets::Scripts::ServerContextFlag
                || !ReadRaw(script + Offsets::Scripts::ServerContextFlag,
                    &serverContext, sizeof(serverContext)))
            {
                lua_pushnil(L);
                return 1;
            }
            if (serverContext == 1)
                luaL_error(L, "Script running on server context");
        }

        const std::uintptr_t holderOffset = isModule
            ? Offsets::Scripts::ModuleScriptByteCode
            : Offsets::Scripts::LocalScriptByteCode;

        std::uintptr_t holder = 0;
        if (script > (std::numeric_limits<std::uintptr_t>::max)() - holderOffset
            || !ReadRaw(script + holderOffset, &holder, sizeof(holder))
            || holder > (std::numeric_limits<std::uintptr_t>::max)() - Offsets::Scripts::BytecodeStringOffset)
        {
            lua_pushnil(L);
            return 1;
        }
        if (!holder)
        {
            lua_pushnil(L);
            return 1;
        }

        std::string bytecode;
        if (!ReadStdString(holder + Offsets::Scripts::BytecodeStringOffset, bytecode)
            || bytecode.empty())
        {
            lua_pushnil(L);
            return 1;
        }

        if (!lua_checkstack(L, 4))
            luaL_error(L, "Not enough stack space for script closure");

        lua_State* thread = lua_newthread(L);
        if (!thread)
            luaL_error(L, "Failed to create thread");

        Shared::RegisterVmThread(thread);

        const int threadIndex = lua_gettop(L);

        if (!lua_checkstack(thread, 4))
        {
            lua_remove(L, threadIndex);
            lua_pushnil(L);
            return 1;
        }

        luaL_sandboxthread(thread);
        TaskScheduler::SetIdentity(thread, 8);

        lua_pushvalue(L, 1);
        lua_xmove(L, thread, 1);
        lua_setglobal(thread, "script");

        const int loadResult = Hyperion::LuaVM_Load(thread, &bytecode, "@", 0);

        if (loadResult != LUA_OK)
        {
            lua_settop(thread, 0);
            lua_remove(L, threadIndex);
            lua_pushnil(L);
            return 1;
        }

        if (!lua_isfunction(thread, -1))
        {
            lua_settop(thread, 0);
            lua_remove(L, threadIndex);
            lua_pushnil(L);
            return 1;
        }

        Closure* closure = clvalue(luaA_toobject(thread, -1));
        if (!closure || closure->isC || !closure->l.p)
        {
            lua_settop(thread, 0);
            lua_remove(L, threadIndex);
            lua_pushnil(L);
            return 1;
        }

        TaskScheduler::SetProtoCapabilities(closure->l.p, &MaxCapabilities);

        closure->env = L->global->mainthread->gt;
        luaC_objbarrier(thread, closure, closure->env);

        lua_xmove(thread, L, 1);
        lua_remove(L, threadIndex);
        return 1;
    }

    int getloadedmodules(lua_State* L)
    {
        lua_newtable(L);
        const int result = lua_absindex(L, -1);

        std::unordered_set<const void*> visited;
        std::map<uintptr_t, bool> seen;
        int written = 0;

        const auto ullOldThreshold = L->global->GCthreshold;
        L->global->GCthreshold = SIZE_MAX;

        for (int pass = 0; pass < 2; ++pass) {
        for (lua_Page* page = pass == 0 ? L->global->allgcopages : L->global->allgcopages_cage; page; page = luaM_getnextpage(page))
        {
            char* start = nullptr;
            char* end = nullptr;
            int busy = 0;
            int block = 0;
            luaM_getpagewalkinfo(page, &start, &end, &busy, &block);

            for (char* pos = start; pos != end; pos += block)
            {
                auto* gco = reinterpret_cast<GCObject*>(pos);
                if (!gco || isdead(L->global, gco) || gco->gch.tt != LUA_TFUNCTION)
                    continue;

                Closure* closure = gco2cl(gco);

                if (closure->isC || !closure->env || !visited.insert(closure->env).second)
                    continue;

                lua_rawcheckstack(L, 4);
                luaC_threadbarrier(L);
                setclvalue(L, L->top, closure);
                L->top++;

                lua_getfenv(L, -1);
                if (!lua_istable(L, -1)) {
                    lua_pop(L, 2);
                    continue;
                }

                lua_getfield(L, -1, "script");
                if (!lua_isuserdata(L, -1)) {
                    lua_pop(L, 3);
                    continue;
                }

                uintptr_t script_addr = *static_cast<uintptr_t*>(lua_touserdata(L, -1));
                lua_getfield(L, -1, "ClassName");
                const char* class_name = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
                const bool is_module = class_name && strcmp(class_name, "ModuleScript") == 0;
                lua_pop(L, 1);

                if (script_addr && is_module && seen.find(script_addr) == seen.end()) {
                    seen[script_addr] = true;
                    lua_rawseti(L, result, ++written);
                    lua_pop(L, 2);
                }
                else {
                    lua_pop(L, 3);
                }
            }
        }
        }

        L->global->GCthreshold = ullOldThreshold;

        return 1;
    }

    void RegisterLibrary(lua_State* L)
    {

        Utils::AddFunction(L, "getscriptbytecode", getscriptbytecode);
        Utils::AddFunction(L, "dumpstring", getscriptbytecode);
        Utils::AddFunction(L, "decompile", decompile);
        Utils::AddFunction(L, "getscriptfromthread", getscriptfromthread);
        Utils::AddFunction(L, "getscripts", getscripts);
        Utils::AddFunction(L, "getcallingscript", getcallingscript);
        Utils::AddFunction(L, "getsenv", getsenv);
        Utils::AddFunction(L, "getscriptenv", getsenv);
        Utils::AddFunction(L, "getgc", getgc);
        Utils::AddFunction(L, "filtergc", filtergc);
        Utils::AddFunction(L, "getrunningscripts", getrunningscripts);
        Utils::AddFunction(L, "getscriptfunction", getscriptclosure);
        Utils::AddFunction(L, "getscriptclosure", getscriptclosure);
        Utils::AddFunction(L, "getloadedmodules", getloadedmodules);
    }
}
