// Drives Core/auth.cpp built with BYTE_AUTH_TEST against a local worker.
// No Roblox, no injection: just auth::init plus the heartbeat watchdog.
//
//   auth-test.exe [hold_ms]
//
// Prints "init <result>", then "live <0|1>" after hold_ms. The watchdog's
// fail_closed prints "fail_closed" and exits with code 2.

#include <Core/auth.hpp>

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    const unsigned long hold_ms =
        argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 0;

    const auth::result status = auth::init();
    std::printf("init %s\n", auth::to_string(status));
    std::fflush(stdout);

    if (status != auth::result::ok)
        return 1;

    Sleep(hold_ms);

    std::printf("live %d\n", auth::is_live() ? 1 : 0);
    std::fflush(stdout);

    auth::stop_watchdog();
    return 0;
}
