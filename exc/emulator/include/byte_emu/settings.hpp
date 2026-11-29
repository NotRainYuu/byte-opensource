#pragma once
#include <cstdint>
namespace byte_emu {
struct Settings {
    bool randomize_hardware = true;

    bool randomize_identity = false;
    bool close_without_tray = true;
    bool diagnostic_console = false;
    bool diagnostic_verbose = false;
    std::uint32_t diagnostic_summary_ms = 5000;
    bool load_extension = true;
    std::uint32_t extension_retry_window_ms = 2500;
    std::uint32_t extension_retry_tick_ms = 25;
    const wchar_t* extension_name = L"Module.dll";
};
inline constexpr Settings settings{};
}
