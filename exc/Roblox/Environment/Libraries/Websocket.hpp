#pragma once
#include <memory>
#include <new>
#include <lstate.h>
#include <lapi.h>
#include <lualib.h>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Hyperion/Execution/Execution.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Roblox/Environment/WebSocket/Transport.hpp>

namespace Websocket {
struct Token { std::shared_ptr<WebSocketTransport::Connection> connection; };
inline constexpr const char* TokenMetatable = "ByteInternal.WebSocket.Transport.v2";
inline void DestroyToken(lua_State* L, void* value) {
    auto* token = static_cast<Token*>(value);
    token->connection->Close();
    token->~Token();
}
inline Token* CheckToken(lua_State* L) {
    luaL_checktype(L, 1, LUA_TUSERDATA);
    bool valid = false;
    if (lua_getmetatable(L, 1)) {
        luaL_getmetatable(L, TokenMetatable);
        valid = lua_rawequal(L, -1, -2);
        lua_pop(L, 2);
    }
    luaL_argcheck(L, valid && lua_objlen(L, 1) >= sizeof(Token), 1, "WebSocket transport expected");
    return static_cast<Token*>(lua_touserdata(L, 1));
}
inline int Open(lua_State* L) {
    size_t length = 0;
    const char* text = luaL_checklstring(L, 1, &length);
    WebSocketTransport::Url parsed;
    const std::string url(text, length);
    if (!WebSocketTransport::ParseUrl(url, parsed)) {
        lua_pushnil(L);
        lua_pushliteral(L, "WebSocket/url: invalid ws:// or wss:// URL");
        return 2;
    }
    auto connection = WebSocketTransport::Connection::Start(url);
    if (!connection || !connection->WaitConnected()) {
        const std::string why = connection ? connection->Poll().error : "WebSocket/connect: could not start";
        lua_pushnil(L);
        lua_pushlstring(L, why.data(), why.size());
        return 2;
    }
    auto* token = static_cast<Token*>(lua_newuserdatadtor(L, sizeof(Token), DestroyToken));
    new (token) Token{std::move(connection)};
    luaL_newmetatable(L, TokenMetatable);
    lua_setmetatable(L, -2);
    return 1;
}
inline int Send(lua_State* L) {
    auto* token = CheckToken(L);
    size_t length = 0; const char* text = luaL_checklstring(L, 2, &length);
    if (length > 16 * 1024 * 1024) {
        lua_pushboolean(L, false);
        lua_pushliteral(L, "WebSocket/send: message exceeds 16 MiB");
        return 2;
    }
    bool binary = luaL_optboolean(L, 3, false);

    if (!binary && length && (length > INT_MAX || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, int(length), nullptr, 0))) binary = true;
    std::string why;
    bool ok = token->connection->Send(std::string(text, length), binary, why);
    lua_pushboolean(L, ok);
    if (ok) return 1;
    lua_pushlstring(L, why.data(), why.size()); return 2;
}
inline int Close(lua_State* L) { CheckToken(L)->connection->Close(); return 0; }
inline int Poll(lua_State* L) {
    auto snapshot = CheckToken(L)->connection->Poll();
    const char* phase = snapshot.phase == WebSocketTransport::Phase::Open ? "open" : snapshot.phase == WebSocketTransport::Phase::Connecting ? "connecting" : snapshot.phase == WebSocketTransport::Phase::Failed ? "failed" : "closed";
    lua_pushstring(L, phase);
    if (snapshot.error.empty()) lua_pushnil(L); else lua_pushlstring(L, snapshot.error.data(), snapshot.error.size());
    lua_createtable(L, int(snapshot.messages.size()), 0);
    int index = 1;
    for (const auto& message : snapshot.messages) {
        lua_createtable(L, 2, 0);
        lua_pushlstring(L, message.data.data(), message.data.size()); lua_rawseti(L, -2, 1);
        lua_pushboolean(L, message.binary); lua_rawseti(L, -2, 2);
        lua_rawseti(L, -2, index++);
    }
    return 3;
}

inline constexpr const char* FacadeSource = R"LUAU(
return function(nativeOpen, nativePoll, nativeSend, nativeClose, heartbeat, newInstance, report, traceback)
    local function connect(url)
        local token, problem = nativeOpen(url)
        if not token then return nil, problem end
        local messageEvent, closeEvent
        local ok, problem = pcall(function()
            messageEvent = newInstance('BindableEvent')
            closeEvent = newInstance('BindableEvent')
        end)
        if not ok then
            nativeClose(token)
            if messageEvent then messageEvent:Destroy() end
            return nil, '[WebSocket/events] ' .. tostring(problem)
        end
        local socket = {OnMessage = messageEvent.Event, OnClose = closeEvent.Event}
        socket.onMessage, socket.onClose = socket.OnMessage, socket.OnClose
        local weakSocket = setmetatable({socket}, {__mode = 'v'})
        local pumpConnection, finished = nil, false
        local function finish(reason, notify)
            if finished then return end
            finished = true
            nativeClose(token)
            if pumpConnection then pumpConnection:Disconnect() end
            if notify then closeEvent:Fire(reason) end
            -- Leave time for Deferred engine events to reach their listeners.
            local cleanup, frames = nil, 0
            cleanup = heartbeat:Connect(function()
                frames += 1
                if frames < 2 then return end
                cleanup:Disconnect()
                messageEvent:Destroy()
                closeEvent:Destroy()
            end)
        end
        function socket.Send(first, second, third)
            local data, binary
            if first == socket then data, binary = second, third else data, binary = first, second end
            return nativeSend(token, data, binary)
        end
        function socket.Close() finish(nil, true) end
        socket.send, socket.close = socket.Send, socket.Close
        local function pump()
            if weakSocket[1] == nil then finish(nil, false); return end
            local phase, reason, messages = nativePoll(token)
            for _, message in ipairs(messages) do
                if finished then break end
                messageEvent:Fire(message[1], message[2])
            end
            if not finished and (phase == 'closed' or phase == 'failed') then finish(reason, true) end
        end
        local ok, problem = pcall(function()
            pumpConnection = heartbeat:Connect(function()
                if finished then return end
                local ok, problem = xpcall(pump, function(value)
                    return '[WebSocket/pump] ' .. tostring(value) .. '\n' .. traceback()
                end)
                if not ok then
                    report(problem)
                    finish(problem, true)
                end
            end)
        end)
        if not ok then
            nativeClose(token)
            messageEvent:Destroy(); closeEvent:Destroy()
            return nil, '[WebSocket/heartbeat] ' .. tostring(problem)
        end
        return socket
    end
    return {connect = connect, Connect = connect, new = connect, New = connect, Version = '2.0-rewrite'}
end
)LUAU";

inline int Connect(lua_State* L) {
    const int argumentCount = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);

    if (lua_pcall(L, argumentCount, LUA_MULTRET, 0) != LUA_OK) {
        const char* reason = lua_tostring(L, -1);
        luaL_error(L, "%s", reason ? reason : "WebSocket/connect failed");
    }

    if (lua_isnil(L, 1))
        luaL_error(L, "%s", luaL_optstring(L, 2, "WebSocket/connect failed"));

    return lua_gettop(L);
}

inline void RegisterLibrary(lua_State* L) {
    const std::string bytecode = Execution::CompileScript(FacadeSource);
    if (luau_load(L, "=ByteInternal", bytecode.data(), bytecode.size(), 0) != LUA_OK) lua_error(L);
    TaskScheduler::SetProtoCapabilities(clvalue(luaA_toobject(L, -1))->l.p, &MaxCapabilities);
    lua_call(L, 0, 1);
    lua_pushcfunction(L, Open, "WebSocket.open");
    lua_pushcfunction(L, Poll, "WebSocket.poll");
    lua_pushcfunction(L, Send, "WebSocket.send");
    lua_pushcfunction(L, Close, "WebSocket.close");

    lua_getglobal(L, "game");
    lua_getfield(L, -1, "GetService"); lua_insert(L, -2);
    lua_pushliteral(L, "RunService"); lua_call(L, 2, 1);
    lua_getfield(L, -1, "Heartbeat"); lua_remove(L, -2);
    lua_getglobal(L, "Instance"); lua_getfield(L, -1, "new"); lua_remove(L, -2);
    lua_getglobal(L, "warn");
    lua_getglobal(L, "debug"); lua_getfield(L, -1, "traceback"); lua_remove(L, -2);
    lua_call(L, 8, 1);

    lua_getfield(L, -1, "connect");
    lua_pushcclosure(L, Connect, "WebSocket.connect", 1);
    lua_pushvalue(L, -1); lua_setfield(L, -3, "Connect");
    lua_pushvalue(L, -1); lua_setfield(L, -3, "new");
    lua_pushvalue(L, -1); lua_setfield(L, -3, "New");
    lua_setfield(L, -2, "connect");

    lua_pushvalue(L, -1); lua_setglobal(L, "WebSocket"); lua_setglobal(L, "websocket");
}
}
