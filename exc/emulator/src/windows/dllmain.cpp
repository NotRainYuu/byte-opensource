#include "byte_emu/windows.hpp"
#include <intrin.h>
using namespace byte_emu::win;
extern "C" __declspec(dllexport) int run() noexcept { return 1; }
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason==DLL_PROCESS_ATTACH) {
        self_module=instance;
        (void)DisableThreadLibraryCalls(instance);
        host_base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
#if BYTE_EMU_AUTO_BOOTSTRAP
        startup_log(instance,OBF("build=byte-emu"));
        const auto armed=arm_bootstrap(instance,host_base,reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress()));
        if (!armed) {
            startup_log(instance,OBF("attach"),static_cast<std::uint32_t>(armed.error().code),armed.error().native_code,armed.error().address);
            error_code.store(static_cast<std::uint32_t>(armed.error().code),std::memory_order_relaxed);
            native_error.store(armed.error().native_code,std::memory_order_relaxed);
            error_address.store(armed.error().address,std::memory_order_relaxed);
            lifecycle.store(State::failed,std::memory_order_release);
            return FALSE;
        }
        lifecycle.store(State::armed,std::memory_order_release);
        startup_log(instance,OBF("attach"),0,0,*armed);
        // antiDumpStartWatch();
        // antiDumpWipeSelf();
#endif
    }

    return TRUE;
}
