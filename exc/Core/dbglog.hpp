#pragma once
#include <windows.h>
#include <intrin.h>
#include <memory>
#include <string>
#include <string_view>
#include <mutex>
#include <format>
#include <chrono>

#pragma region structs

typedef struct _RTL_USER_PROCESS_PARAMETERS {
    BYTE padding_0010[0x10];
    PVOID ConsoleHandle;
    UINT32 ConsoleFlags;
    PVOID StandardInput;
    PVOID StandardOutput;
    PVOID StandardError;
} RTL_USER_PROCESS_PARAMETERS, * PRTL_USER_PROCESS_PARAMETERS;

typedef struct _PEB {
    BYTE padding_0020[0x20];
    PRTL_USER_PROCESS_PARAMETERS ProcessParameters;
} PEB, * PPEB;

typedef struct _TEB {
    BYTE padding[0x60];
    PPEB ProcessEnvironmentBlock;
} TEB, * PTEB;

#pragma endregion

namespace dbglog {
    enum log_level {
        debug, info, print,
        warn, error,
    };

    class logger_t {
    private:
        PTEB teb = nullptr;
        PPEB peb = nullptr;
        PRTL_USER_PROCESS_PARAMETERS parameters = nullptr;

        PVOID null_handle = nullptr;
        PVOID console_handle = nullptr;

        PVOID standard_input = nullptr;
        PVOID standard_output = nullptr;
        PVOID standard_error = nullptr;

        log_level _level = log_level::debug;
        std::string _pattern = "[%T] [%l] %v";
        std::mutex _mtx = std::mutex();
        bool _is_open = false;

        std::string format_pattern(const std::string& lvl_str, const std::string& msg_str, const log_level& level) {
            auto now = std::chrono::system_clock::now();
            auto time_t_now = std::chrono::system_clock::to_time_t(now);

            struct tm local_tm;
            localtime_s(&local_tm, &time_t_now);

            std::string reset = "\x1B[0m";
            std::string lvl_color = reset;

            switch (level) {
            case log_level::debug: lvl_color = reset; break;
            case log_level::info: lvl_color = "\x1B[34m"; break;
            case log_level::print: lvl_color = "\x1B[97m"; break;
            case log_level::warn: lvl_color = "\x1B[33m"; break;
            case log_level::error: lvl_color = "\x1B[31m"; break;
            }

            std::string formatted_lvl = lvl_color + lvl_str + reset;
            std::string result = _pattern + "\n";

            size_t pos;

            while ((pos = result.find("%T")) != std::string::npos) {
                char time_buf[64];
                strftime(time_buf, sizeof(time_buf), "%H:%M:%S", &local_tm);
                result.replace(pos, 2, time_buf);
            }

            while ((pos = result.find("%e")) != std::string::npos) {
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
                char ms_buf[16];
                snprintf(ms_buf, sizeof(ms_buf), "%03lld", ms.count());
                result.replace(pos, 2, ms_buf);
            }

            while ((pos = result.find("%D")) != std::string::npos) {
                char date_buf[64];
                strftime(date_buf, sizeof(date_buf), "%d-%m-%y", &local_tm);
                result.replace(pos, 2, date_buf);
            }

            while ((pos = result.find("%l")) != std::string::npos) {
                result.replace(pos, 2, formatted_lvl);
            }

            while ((pos = result.find("%v")) != std::string::npos) {
                result.replace(pos, 2, msg_str);
            }

            return result;
        }
    public:
        void initialize() {
            std::lock_guard<std::mutex> lock(_mtx);

            teb = (PTEB)(__readgsqword(0x30));
            peb = teb->ProcessEnvironmentBlock;
            parameters = peb->ProcessParameters;
            null_handle = parameters->ConsoleHandle;
        }

        bool open() {
            std::lock_guard<std::mutex> lock(_mtx);
            if (_is_open) return true;

            if (!AllocConsole()) return false;

            DWORD mode;
            if (GetConsoleMode(parameters->StandardOutput, &mode)) {
                mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
                SetConsoleMode(parameters->StandardOutput, mode);
            }

            if (GetConsoleMode(parameters->StandardError, &mode)) {
                mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
                SetConsoleMode(parameters->StandardError, mode);
            }

            standard_input = parameters->StandardInput;
            standard_output = parameters->StandardOutput;
            standard_error = parameters->StandardError;
            console_handle = parameters->ConsoleHandle;

            parameters->ConsoleHandle = null_handle;
            _is_open = true;
            return true;
        }

        void close() {
            std::lock_guard<std::mutex> lock(_mtx);
            if (!_is_open) return;

            parameters->ConsoleHandle = console_handle;

            FreeConsole();

            standard_input = nullptr;
            standard_output = nullptr;
            standard_error = nullptr;
            console_handle = nullptr;

            parameters->ConsoleHandle = null_handle;
            _is_open = false;
        }

        template <typename ... args>
        void log(const log_level& level, std::format_string<args ...> message, args&& ... arguments) {
            log_level curr_lvl;
            bool curr_open;

            {
                std::lock_guard<std::mutex> lock(_mtx);
                curr_open = _is_open;
                curr_lvl = _level;
            }

            if (!curr_open || level < curr_lvl) return;

            auto fmt_msg = std::vformat(message.get(), std::make_format_args(arguments...));

            std::string lvl = "unknown";
            PVOID stream = nullptr;
            PVOID target_console = nullptr;

            {
                std::lock_guard<std::mutex> lock(_mtx);
                stream = standard_output;
                target_console = console_handle;

                switch (level) {
                case log_level::debug: lvl = "debug"; break;
                case log_level::info: lvl = "info"; break;
                case log_level::print: lvl = "log"; break;
                case log_level::warn: lvl = "warn"; break;
                case log_level::error: lvl = "error"; stream = standard_error; break;
                }
            }

            if (!stream || !target_console) return;

            std::string final;

            {
                std::lock_guard<std::mutex> lock(_mtx);
                final = format_pattern(lvl, fmt_msg, level);
            }

            {
                std::lock_guard<std::mutex> lock(_mtx);
                parameters->ConsoleHandle = target_console;
                DWORD bytes_written;
                WriteFile(stream, final.data(), (DWORD)(final.length()), &bytes_written, 0);
                parameters->ConsoleHandle = null_handle;
            }
        }

        template <typename ... args>
        void debug(std::format_string<args ...> message, args&& ... arguments) {
            if (log_level::debug < _level) return;
            this->log(log_level::debug, message, std::forward<args>(arguments)...);
        }

        template <typename ... args>
        void info(std::format_string<args ...> message, args&& ... arguments) {
            if (log_level::info < _level) return;
            this->log(log_level::info, message, std::forward<args>(arguments)...);
        }

        template <typename ... args>
        void print(std::format_string<args ...> message, args&& ... arguments) {
            if (log_level::print < _level) return;
            this->log(log_level::print, message, std::forward<args>(arguments)...);
        }

        template <typename ... args>
        void warn(std::format_string<args ...> message, args&& ... arguments) {
            if (log_level::warn < _level) return;
            this->log(log_level::warn, message, std::forward<args>(arguments)...);
        }

        template <typename ... args>
        void error(std::format_string<args ...> message, args&& ... arguments) {
            if (log_level::error < _level) return;
            this->log(log_level::error, message, std::forward<args>(arguments)...);
        }

        std::string input(std::string_view prompt = "") {
            PVOID local_input = nullptr;
            PVOID local_output = nullptr;
            PVOID local_console = nullptr;

            {
                std::lock_guard<std::mutex> lock(_mtx);
                if (!_is_open || !standard_input) return "";
                local_input = standard_input;
                local_output = standard_output;
                local_console = console_handle;
            }

            if (!prompt.empty() && local_output && local_console) {
                std::lock_guard<std::mutex> lock(_mtx);
                parameters->ConsoleHandle = local_console;
                DWORD bytes_written;
                WriteFile(local_output, prompt.data(), (DWORD)prompt.length(), &bytes_written, 0);
                parameters->ConsoleHandle = null_handle;
            }

            char buffer[1024];
            DWORD bytes_read = 0;
            BOOL success = FALSE;

            if (local_input && local_console) {
                {
                    std::lock_guard<std::mutex> lock(_mtx);
                    parameters->ConsoleHandle = local_console;
                }

                success = ReadFile(local_input, buffer, sizeof(buffer) - 1, &bytes_read, 0);

                {
                    std::lock_guard<std::mutex> lock(_mtx);
                    parameters->ConsoleHandle = null_handle;
                }
            }

            if (success && bytes_read > 0) {
                std::string result(buffer, bytes_read);

                while (!result.empty() &&
                    (result.back() == '\n' || result.back() == '\r'))
                    result.pop_back();

                return result;
            }

            return "";
        }

        void set_pattern(std::string_view pattern) {
            std::lock_guard<std::mutex> lock(_mtx);
            _pattern = pattern;
        }

        void set_level(const log_level& level) {
            std::lock_guard<std::mutex> lock(_mtx);
            _level = level;
        }

        bool is_open() {
            std::lock_guard<std::mutex> lock(_mtx);
            return _is_open;
        }
    };

    inline auto logger = std::make_unique<logger_t>();
}
