#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <string>

namespace auth
{
    enum class result
    {
        ok,
        missing_key,
        invalid_key,
        wrong_hwid,
        disabled,
        expired,
        network_error,
        storage_error,
        hwid_error,
        configuration_error,
        server_error,
        session_error
    };

    result init(const std::string& first_run_key = {});

    bool has_saved_auth();
    bool is_live();
    void require_live();
    void stop_watchdog();

    const char* to_string(result value);

    namespace detail
    {
        inline constexpr std::uint64_t guard_relation =
            0xD6E8FEB86659FD93ull;

        extern std::atomic<bool> live;
        extern std::atomic<bool> watchdog_started;
        extern std::atomic<std::uint64_t> last_success;
        extern std::atomic<std::uint64_t> guard_a;
        extern std::atomic<std::uint64_t> guard_b;

        constexpr __forceinline std::uint64_t rotl64(
            std::uint64_t value,
            unsigned int count)
        {
            count &= 63u;

            return count == 0
                ? value
                : (value << count) |
                (value >> (64u - count));
        }

        template <std::uint32_t Seed>
        __forceinline void checkpoint()
        {
            constexpr unsigned int rotation =
                (Seed % 61u) + 1u;

            constexpr std::uint64_t expected =
                rotl64(
                    guard_relation,
                    rotation);

            constexpr std::uint64_t max_age =
                27000ull +
                (Seed % 2000u);

            const std::uint64_t now =
                GetTickCount64();

            const std::uint64_t last =
                last_success.load(
                    std::memory_order_acquire);

            const std::uint64_t a =
                guard_a.load(
                    std::memory_order_acquire);

            const std::uint64_t b =
                guard_b.load(
                    std::memory_order_acquire);

            const bool relation_ok =
                (rotl64(a, rotation) ^
                    rotl64(b, rotation)) ==
                expected;

            bool state_ok = false;

            if constexpr ((Seed & 1u) != 0)
            {
                state_ok =
                    watchdog_started.load(
                        std::memory_order_acquire) &&
                    live.load(
                        std::memory_order_acquire);
            }
            else
            {
                state_ok =
                    live.load(
                        std::memory_order_acquire) &&
                    watchdog_started.load(
                        std::memory_order_acquire);
            }

            const bool time_ok =
                last != 0 &&
                now >= last &&
                (now - last) < max_age;

            if (!state_ok ||
                !time_ok ||
                !relation_ok)
            {
                MessageBoxA(
                    nullptr,
                    ("Failed to authenticate"),
                    ("ByteInternal"),
                    MB_OK | MB_ICONERROR);

                ExitProcess(0);
            }
        }
    }

    __forceinline void r7a3() { detail::checkpoint<0x71A3u>(); }
    __forceinline void k2f9() { detail::checkpoint<0xC2F9u>(); }
    __forceinline void m8d1() { detail::checkpoint<0x58D1u>(); }
    __forceinline void q4b7() { detail::checkpoint<0x94B7u>(); }
    __forceinline void x6c2() { detail::checkpoint<0xE6C2u>(); }
    __forceinline void p1e8() { detail::checkpoint<0x31E8u>(); }
    __forceinline void v9a4() { detail::checkpoint<0xB9A4u>(); }
    __forceinline void n5f6() { detail::checkpoint<0x65F6u>(); }
    __forceinline void z3d8() { detail::checkpoint<0xD3D8u>(); }
    __forceinline void h7c1() { detail::checkpoint<0xA7C1u>(); }
    __forceinline void t2a5() { detail::checkpoint<0x42A5u>(); }
    __forceinline void y8e3() { detail::checkpoint<0xF8E3u>(); }
}

#define ByteInternal_AUTH_GUARD() \
    ::auth::detail::checkpoint< \
        static_cast<std::uint32_t>( \
            0x9E3779B9u ^ \
            (static_cast<std::uint32_t>(__LINE__) * 0x45D9F3Bu) ^ \
            static_cast<std::uint32_t>(__COUNTER__))>()
