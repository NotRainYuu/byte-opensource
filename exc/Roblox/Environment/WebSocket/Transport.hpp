#pragma once
#include <Windows.h>
#include <winhttp.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#pragma comment(lib, "winhttp.lib")

namespace WebSocketTransport {
using Clock = std::chrono::steady_clock;
struct Url { std::wstring host, path; INTERNET_PORT port = 0; bool secure = false; };
inline std::wstring Wide(const std::string& value) {
    if (value.empty() || value.size() > 32768) return {};
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0);
    if (!size) return {};
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), result.data(), size);
    return result;
}
inline bool ParseUrl(const std::string& text, Url& url) {
    if (text.size() > 32768) return false;
    for (unsigned char ch : text) if (ch <= 32 || ch == 127 || ch == '#' || ch == '\\') return false;
    size_t start;
    if (text.starts_with("wss://")) { start = 6; url.secure = true; }
    else if (text.starts_with("ws://")) { start = 5; url.secure = false; }
    else return false;
    auto end = text.find_first_of("/?", start);
    auto authority = text.substr(start, end == std::string::npos ? end : end - start);
    if (authority.empty() || authority.find('@') != std::string::npos) return false;
    std::string host, port;
    bool explicitPort = false;
    if (authority[0] == '[') {
        auto bracket = authority.find(']');
        if (bracket == std::string::npos || bracket <= 1) return false;
        host = authority.substr(1, bracket - 1);
        if (host.find(':') == std::string::npos) return false;
        if (bracket + 1 < authority.size()) {
            if (authority[bracket + 1] != ':') return false;
            explicitPort = true; port = authority.substr(bracket + 2);
        }
    } else {
        auto colon = authority.find(':');
        host = authority.substr(0, colon);
        if (colon != std::string::npos) { explicitPort = true; port = authority.substr(colon + 1); }
        if (host.find_first_of("[]") != std::string::npos) return false;
    }
    url.port = url.secure ? 443 : 80;
    if (explicitPort) {
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos) return false;
        unsigned value = 0; for (char ch : port) value = value * 10 + ch - '0';
        if (!value || value > 65535) return false;
        url.port = INTERNET_PORT(value);
    }
    auto path = end == std::string::npos ? std::string("/") : text.substr(end);
    if (path[0] == '?') path.insert(0, "/");
    url.host = Wide(host); url.path = Wide(path);
    return !url.host.empty() && !url.path.empty();
}
struct Message { std::string data; bool binary = false; };
enum class Phase { Connecting, Open, Closed, Failed };
struct Snapshot { Phase phase; std::string error; std::vector<Message> messages; };
class Connection : public std::enable_shared_from_this<Connection> {
    static constexpr size_t MessageLimit = 16 * 1024 * 1024;
    static constexpr size_t QueueLimit = 32 * 1024 * 1024;
    static constexpr size_t QueueCountLimit = 4096;
    enum : unsigned { SentRequest = 1, Headers = 2, Read = 4, Written = 8, Shutdown = 16, Error = 32 };
    struct Context { std::shared_ptr<Connection> owner; };
    struct Handle {
        HINTERNET value = nullptr;
        Handle() = default;
        explicit Handle(HINTERNET value) : value(value) {}
        ~Handle() { if (value) WinHttpCloseHandle(value); }
        Handle(const Handle&) = delete;
        Handle& operator=(const Handle&) = delete;
    };
    std::mutex mutex;
    std::condition_variable changed;
    Phase phase = Phase::Connecting;
    bool everOpened = false;
    std::string error;
    bool stopping = false;
    unsigned completed = 0;
    DWORD asyncError = 0, readBytes = 0;
    WINHTTP_WEB_SOCKET_BUFFER_TYPE readType = WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
    std::deque<Message> incoming, outgoing;
    size_t incomingBytes = 0, outgoingBytes = 0;

    std::array<char, 16384> receiveBuffer{};
    std::string sendingBuffer;

    static void CALLBACK Callback(HINTERNET, DWORD_PTR context, DWORD status, void* information, DWORD size) noexcept {
        auto* token = reinterpret_cast<Context*>(context);
        if (!token) return;
        if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) { delete token; return; }
        auto& self = *token->owner;
        {
            std::lock_guard lock(self.mutex);
            switch (status) {
            case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE: self.completed |= SentRequest; break;
            case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: self.completed |= Headers; break;
            case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
                if (size >= sizeof(WINHTTP_WEB_SOCKET_STATUS)) {
                    auto* read = static_cast<WINHTTP_WEB_SOCKET_STATUS*>(information);
                    self.readBytes = read->dwBytesTransferred; self.readType = read->eBufferType;
                    self.completed |= Read;
                } else { self.asyncError = ERROR_INVALID_DATA; self.completed |= Error; }
                break;
            case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE: self.completed |= Written; break;
            case WINHTTP_CALLBACK_STATUS_SHUTDOWN_COMPLETE: self.completed |= Shutdown; break;
            case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
                self.asyncError = size >= sizeof(WINHTTP_ASYNC_RESULT) ? static_cast<WINHTTP_ASYNC_RESULT*>(information)->dwError : ERROR_INVALID_DATA;
                self.completed |= Error; break;
            }
        }
        self.changed.notify_all();
    }
    bool Attach(HINTERNET handle) {
        auto token = std::make_unique<Context>(); token->owner = shared_from_this();
        DWORD_PTR context = reinterpret_cast<DWORD_PTR>(token.get());
        if (!WinHttpSetOption(handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) return false;
        if (WinHttpSetStatusCallback(handle, Callback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0) == WINHTTP_INVALID_STATUS_CALLBACK) {
            context = 0; WinHttpSetOption(handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)); return false;
        }
        token.release();
        return true;
    }
    void Fail(const std::string& stage, DWORD code = 0) {
        std::lock_guard lock(mutex);
        if (phase == Phase::Failed) return;
        if (code == ERROR_WINHTTP_NAME_NOT_RESOLVED) {
            error = "Host name not found";
            phase = Phase::Failed; stopping = true; changed.notify_all();
            return;
        }
        error = "WebSocket/" + stage;
        if (code == ERROR_WINHTTP_TIMEOUT)
            error += ": timed out";
        else if (code)
            error += ": " + std::system_category().message(code);
        phase = Phase::Failed; stopping = true; changed.notify_all();
    }
    bool Wait(unsigned wanted, Clock::time_point deadline, const char* stage) {
        std::unique_lock lock(mutex);
        if (!changed.wait_until(lock, deadline, [&] { return stopping || (completed & (wanted | Error)); })) {
            lock.unlock(); Fail(stage, ERROR_WINHTTP_TIMEOUT); return false;
        }
        if (stopping) return false;
        if (completed & Error) { DWORD code = asyncError; lock.unlock(); Fail(stage, code); return false; }
        completed &= ~wanted; return true;
    }
    bool IsStopping() { std::lock_guard lock(mutex); return stopping; }
    void Run(const Url& url, int timeoutMs) noexcept {
        try { RunImpl(url, timeoutMs); }
        catch (const std::exception& e) { Fail(std::string("worker: ") + e.what()); }
        catch (...) { Fail("worker: unknown exception"); }
        std::lock_guard lock(mutex);
        if (phase != Phase::Failed) phase = Phase::Closed;
        changed.notify_all();
    }
    void RunImpl(const Url& url, int timeoutMs) {
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
        Handle session(WinHttpOpen(L"ByteInternal-WebSocket/2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC));
        if (!session.value) { Fail("session", GetLastError()); return; }
        if (!WinHttpSetTimeouts(session.value, timeoutMs, timeoutMs, timeoutMs, timeoutMs)) { Fail("timeouts", GetLastError()); return; }
        Handle connection(WinHttpConnect(session.value, url.host.c_str(), url.port, 0));
        if (!connection.value) { Fail("connect", GetLastError()); return; }
        Handle request(WinHttpOpenRequest(connection.value, L"GET", url.path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, url.secure ? WINHTTP_FLAG_SECURE : 0));
        if (!request.value || !Attach(request.value)) { Fail("request", GetLastError()); return; }
        if (!WinHttpSetOption(request.value, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) { Fail("upgrade-option", GetLastError()); return; }

        DWORD_PTR context = 0; DWORD contextSize = sizeof(context);
        if (!WinHttpQueryOption(request.value, WINHTTP_OPTION_CONTEXT_VALUE, &context, &contextSize)) { Fail("context", GetLastError()); return; }
        if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, context)) { Fail("handshake-send", GetLastError()); return; }
        if (!Wait(SentRequest, deadline, "handshake-send")) return;
        if (!WinHttpReceiveResponse(request.value, nullptr)) { Fail("handshake-response", GetLastError()); return; }
        if (!Wait(Headers, deadline, "handshake-response")) return;
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) { Fail("handshake-status", GetLastError()); return; }
        if (status != 101) { Fail("handshake: HTTP " + std::to_string(status) + " (expected 101)"); return; }

        Handle socket(WinHttpWebSocketCompleteUpgrade(request.value, 0));
        if (!socket.value || !Attach(socket.value)) { Fail("upgrade", GetLastError()); return; }
        {
            std::lock_guard lock(mutex);
            if (stopping) return;
            phase = Phase::Open; everOpened = true; changed.notify_all();
        }
        bool reading = false, writing = false;
        std::string assembled;
        while (!IsStopping()) {
            unsigned done; DWORD bytes, failure; WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            {
                std::lock_guard lock(mutex);
                done = completed; completed = 0; bytes = readBytes; type = readType; failure = asyncError;
            }
            if (done & Error) { Fail("io", failure); break; }
            if (done & Written) { writing = false; sendingBuffer.clear(); }
            if (done & Read) {
                reading = false;
                if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
                if (bytes > receiveBuffer.size() || assembled.size() + bytes > MessageLimit) { Fail("receive: message exceeds 16 MiB"); break; }
                assembled.append(receiveBuffer.data(), bytes);
                if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
                    std::lock_guard lock(mutex);
                    if (incomingBytes + assembled.size() > QueueLimit || incoming.size() >= QueueCountLimit) {
                        error = "WebSocket/receive: queue limit exceeded"; phase = Phase::Failed; stopping = true; break;
                    }
                    incomingBytes += assembled.size();
                    incoming.push_back({std::move(assembled), type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE});
                    assembled.clear();
                }
            }
            if (!reading) {
                DWORD result = WinHttpWebSocketReceive(socket.value, receiveBuffer.data(), DWORD(receiveBuffer.size()), nullptr, nullptr);
                if (result != NO_ERROR && result != ERROR_IO_PENDING) { Fail("receive", result); break; }
                reading = true;
            }
            if (!writing) {
                Message next; bool available = false;
                {
                    std::lock_guard lock(mutex);
                    if (!outgoing.empty()) { next = std::move(outgoing.front()); outgoing.pop_front(); outgoingBytes -= next.data.size(); available = true; }
                }
                if (available) {
                    sendingBuffer = std::move(next.data);
                    DWORD result = WinHttpWebSocketSend(socket.value, next.binary ? WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                        sendingBuffer.empty() ? nullptr : sendingBuffer.data(), DWORD(sendingBuffer.size()));
                    if (result != NO_ERROR && result != ERROR_IO_PENDING) { Fail("send", result); break; }
                    writing = true;
                }
            }
            std::unique_lock lock(mutex);
            changed.wait_for(lock, std::chrono::milliseconds(100), [&] { return stopping || completed || (!writing && !outgoing.empty()); });
        }

    }
public:
    static std::shared_ptr<Connection> Start(const std::string& text, int timeoutMs = 10000) {
        Url url; if (!ParseUrl(text, url)) return {};
        auto self = std::make_shared<Connection>();
        try { std::thread([self, url, timeoutMs] { self->Run(url, timeoutMs); }).detach(); }
        catch (const std::exception& e) { self->Fail(std::string("start: ") + e.what()); }
        return self;
    }
    bool WaitConnected(int timeoutMs = 11000) {
        std::unique_lock lock(mutex);
        if (!changed.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return phase != Phase::Connecting; })) {
            error = "WebSocket/connect: timed out"; phase = Phase::Failed; stopping = true; changed.notify_all();
        }
        return everOpened;
    }
    bool Send(std::string data, bool binary, std::string& why) {
        std::lock_guard lock(mutex);
        if (phase != Phase::Open || stopping) { why = "WebSocket/send: connection is closed"; return false; }
        if (data.size() > MessageLimit || outgoingBytes + data.size() > QueueLimit || outgoing.size() >= QueueCountLimit) {
            why = "WebSocket/send: queue or message limit exceeded"; return false;
        }
        outgoingBytes += data.size(); outgoing.push_back({std::move(data), binary}); changed.notify_all(); return true;
    }
    Snapshot Poll() {
        std::lock_guard lock(mutex);
        Snapshot snapshot{phase, error, {}};
        size_t bytes = 0;
        while (!incoming.empty() && snapshot.messages.size() < 64 && bytes < 1024 * 1024) {
            bytes += incoming.front().data.size(); incomingBytes -= incoming.front().data.size();
            snapshot.messages.push_back(std::move(incoming.front())); incoming.pop_front();
        }

        if (!incoming.empty() && (phase == Phase::Closed || phase == Phase::Failed)) snapshot.phase = Phase::Open;
        return snapshot;
    }
    void Close() { std::lock_guard lock(mutex); stopping = true; changed.notify_all(); }
};
}
