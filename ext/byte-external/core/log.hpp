#pragma once
#include <Windows.h>
#include <cstdio>
#include <cstdint>

namespace Log {

inline constexpr auto RESET  = "\033[0m";
inline constexpr auto BOLD   = "\033[1m";
inline constexpr auto DIM    = "\033[2m";
inline constexpr auto PURPLE = "\033[38;2;160;100;255m";
inline constexpr auto VIOLET = "\033[38;2;200;130;255m";
inline constexpr auto GREEN  = "\033[38;2;100;255;150m";
inline constexpr auto RED    = "\033[38;2;255;80;80m";
inline constexpr auto YELLOW = "\033[38;2;255;220;100m";
inline constexpr auto CYAN   = "\033[38;2;100;220;255m";
inline constexpr auto WHITE  = "\033[38;2;230;230;240m";
inline constexpr auto GRAY   = "\033[38;2;110;110;130m";
inline constexpr auto DGRAY  = "\033[38;2;60;60;75m";

inline void setup() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(h, &mode);
    SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

inline void banner() {
    printf("\n %s%s  byte%s  %s%s|%s  %s%sroblox external%s  %s%s|%s  %s%sdx11 overlay%s\n",
        PURPLE, BOLD, RESET, DGRAY, DIM, RESET, GRAY, DIM, RESET, DGRAY, DIM, RESET, GRAY, DIM, RESET);

    SYSTEMTIME st;
    GetLocalTime(&st);
    printf(" %sBuild : %s%s%02d/%02d/%04d %02d:%02d:%02d%s\n",
        GRAY, RESET, WHITE, st.wMonth, st.wDay, st.wYear, st.wHour, st.wMinute, st.wSecond, RESET);

    printf(" %s", DGRAY);
    for (int i = 0; i < 52; i++) printf("-");
    printf("%s\n\n", RESET);
}

inline void ok(const char* msg) {
    printf(" %s%s[+]%s %s%s%s\n", GREEN, BOLD, RESET, WHITE, msg, RESET);
}

inline void ok(const char* tag, const char* msg) {
    printf(" %s%s[+]%s %s%s[%s]%s %s%s%s\n", GREEN, BOLD, RESET, PURPLE, BOLD, tag, RESET, WHITE, msg, RESET);
}

inline void err(const char* tag, const char* msg) {
    printf(" %s%s[!]%s %s%s[%s]%s %s%s%s\n", RED, BOLD, RESET, RED, BOLD, tag, RESET, WHITE, msg, RESET);
}

inline void info(const char* msg) {
    printf(" %s%s[*]%s %s%s%s\n", CYAN, BOLD, RESET, WHITE, msg, RESET);
}

inline void warn(const char* msg) {
    printf(" %s%s[!]%s %s%s%s\n", YELLOW, BOLD, RESET, YELLOW, msg, RESET);
}

inline void wait(const char* msg) {
    printf(" %s%s[+]%s %s%s%s\n", VIOLET, BOLD, RESET, GRAY, msg, RESET);
}

inline void val(const char* label, const char* value) {
    printf(" %s%s[+]%s %s%s : %s%s%s\n", GREEN, BOLD, RESET, WHITE, label, VIOLET, value, RESET);
}

inline void val(const char* label, uintptr_t value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(value));
    val(label, buf);
}

inline void val(const char* label, int value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", value);
    val(label, buf);
}

inline void line() {
    printf("\n");
}

}
