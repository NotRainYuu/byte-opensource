#include "byte_emu/runtime.hpp"
#include "byte_emu/profiles/update.hpp"
#include <bit>
#include <cstdio>
#include <cstring>

namespace byte_emu::win {
namespace {
enum class Level { info,ok,warn,error,trace };
constinit SRWLOCK output_lock=SRWLOCK_INIT;
HANDLE console_output{};
std::array<std::array<char,1024>,64> startup_lines{};
std::size_t line_count{};
constinit std::atomic<bool> monitor_started{};
constinit std::atomic<std::uint64_t> session_started{},dropped_lines{};
struct PreserveError {
    DWORD value=GetLastError();
    ~PreserveError() { SetLastError(value); }
};
void write_line(const char* message,Level level=Level::info) noexcept {
    if (!console_output) return;
    (void)level;
    DWORD written{};
    (void)WriteFile(console_output,message,static_cast<DWORD>(std::strlen(message)),&written,nullptr);
}
void emit(Level level,const char* area,const char* message) noexcept {
    PreserveError preserved;
    if (!settings.diagnostic_console || !message) return;
    const auto now=GetTickCount64();
    std::uint64_t zero{};
    (void)session_started.compare_exchange_strong(zero,now,std::memory_order_relaxed);
    const auto started=session_started.load(std::memory_order_relaxed);
    const auto elapsed=now>=started ? now-started : 0;
    char text[1024]{};
    const bool detail=std::strcmp(area,"ARGS")==0 || std::strcmp(area,"RESULT")==0 || std::strcmp(area,"HEALTH")==0;
    if (detail) std::snprintf(text,sizeof(text),"    %s\n",message);
    else std::snprintf(text,sizeof(text),"%.2fs  %s%s\n",static_cast<double>(elapsed)/1000.0,
        level==Level::error ? "error: " : "",message);
    if (!TryAcquireSRWLockExclusive(&output_lock)) {
        dropped_lines.fetch_add(1,std::memory_order_relaxed); return;
    }
    if (console_output) write_line(text,level);
    else {
        const auto slot=line_count++%startup_lines.size();
        std::snprintf(startup_lines[slot].data(),startup_lines[slot].size(),"%s",text);
    }
    ReleaseSRWLockExclusive(&output_lock);
}
BOOL WINAPI console_control(DWORD event) noexcept { return event==CTRL_C_EVENT || event==CTRL_BREAK_EVENT; }
const char* service_name(Service kind) noexcept {
    switch (family_of(kind)) {
    case ServiceFamily::acknowledge: return "acknowledge";
    case ServiceFamily::timing:      return "timing";
    case ServiceFamily::notice:      return "notice";
    case ServiceFamily::challenge:   return "challenge";
    case ServiceFamily::callbacks:   return "callbacks";
    case ServiceFamily::records:     return "records";
    }
    return "unknown";
}
const char* state_name(State state) noexcept {
    switch (state) {
    case State::dormant: return "dormant";
    case State::armed: return "armed";
    case State::preparing: return "preparing";
    case State::ready: return "ready";
    case State::failed: return "failed";
    case State::recovery_failed: return "recovery_failed";
    }
    return "unknown";
}
void print_event(const ServiceEvent& event,LONGLONG frequency) noexcept {
    const Rule* rule{};
    for (const auto& item:profile::rules) if (item.origin_rva==event.site) { rule=&item; break; }
    const auto level=event.unmapped || event.signature_mismatch || !event.success ? Level::error : Level::ok;
    const auto started=session_started.load(std::memory_order_relaxed);
    const auto elapsed=event.elapsed_ms>=started ? event.elapsed_ms-started : 0;
    char line[768]{};
    const auto micros=frequency>0 ? static_cast<double>(event.duration_ticks)*1000000.0/static_cast<double>(frequency) : -1.0;
    if (event.unmapped || event.signature_mismatch) {
        std::snprintf(line,sizeof(line),"%s at 0x%08x: %s (thread %u, captured %.3fs, sentinel %lld)",
            event.unmapped ? "unknown service" : "signature mismatch",event.site,event.details.operation,event.thread,
            static_cast<double>(elapsed)/1000.0,static_cast<long long>(std::bit_cast<std::int64_t>(event.result)));
    } else {
        std::snprintf(line,sizeof(line),"%s %s",rule ? service_name(rule->service) : "unknown",event.success ? "ok" : "failed");
    }
    emit(level,"CALL",line);
    if (!event.unmapped && !event.signature_mismatch) {
        std::snprintf(line,sizeof(line),"site 0x%08x, thread %u, called %.3fs, sentinel %d, %.2fus, return 0x%llx",
            event.site,event.thread,static_cast<double>(elapsed)/1000.0,rule ? static_cast<int>(rule->sentinel) : 0,
            micros,static_cast<unsigned long long>(event.result));
        emit(Level::trace,"ARGS",line);
    }
    std::snprintf(line,sizeof(line),"rcx=0x%llx rdx=0x%llx r8=0x%llx r9=0x%llx",
        static_cast<unsigned long long>(event.rcx),static_cast<unsigned long long>(event.rdx),
        static_cast<unsigned long long>(event.r8),static_cast<unsigned long long>(event.r9));
    emit(Level::trace,"ARGS",line);
    if (!event.unmapped && !event.signature_mismatch) {
        char capacity[64]{};
        if (event.details.capacity_known) std::snprintf(capacity,sizeof(capacity)," capacity=%u",event.details.capacity);
        std::snprintf(line,sizeof(line),"%s; wrote %u bytes%s",
            event.details.operation,event.details.bytes_written,capacity);
        emit(level,"RESULT",line);
    }
}
DWORD WINAPI monitor(void*) noexcept {
    LARGE_INTEGER frequency{};
    (void)QueryPerformanceFrequency(&frequency);
    std::uint64_t previous_handled{},previous_failures{},previous_unknown{},previous_drops{},previous_log_drops{},next_summary{};
    State previous_state=State::dormant;
    for (;;) {
        Sleep(500);
        const auto now=GetTickCount64();
        const auto state=lifecycle.load(std::memory_order_acquire);
        auto* runtime=active_runtime.load(std::memory_order_acquire);
        std::size_t observed{};
        if (runtime) {
            std::array<ServiceEvent,128> batch{};
            std::size_t count{};
            if (TryAcquireSRWLockExclusive(&runtime->event_lock)) {
                count=runtime->event_count;
                for (std::size_t i=0;i<count;++i) batch[i]=runtime->events[(runtime->event_head+i)%runtime->events.size()];
                runtime->event_head=(runtime->event_head+count)%runtime->events.size();
                runtime->event_count=0;
                ReleaseSRWLockExclusive(&runtime->event_lock);
            }
            for (std::size_t i=0;i<count;++i) print_event(batch[i],frequency.QuadPart);
            for (std::size_t i=0;i<profile::rules.size();++i) {
                if (runtime->observations[i].calls.load(std::memory_order_relaxed)) ++observed;
            }
        }
        if (now>=next_summary || state!=previous_state) {
            const auto handled=runtime ? runtime->handled.load(std::memory_order_relaxed) : 0;
            const auto failed=runtime ? runtime->service_failures.load(std::memory_order_relaxed) : 0;
            const auto unknown=runtime ? runtime->unknown_services.load(std::memory_order_relaxed) : 0;
            const auto drops=runtime ? runtime->dropped_events.load(std::memory_order_relaxed) : 0;
            const auto log_drops=dropped_lines.load(std::memory_order_relaxed);
            const bool changed=state!=previous_state || handled!=previous_handled || failed!=previous_failures ||
                unknown!=previous_unknown || drops!=previous_drops || log_drops!=previous_log_drops;
            char line[768]{};
            if (changed) {
                std::snprintf(line,sizeof(line),"%s. %llu calls, %zu/%zu sites seen, %llu failed, %llu unmapped.",
                    state_name(state),static_cast<unsigned long long>(handled),observed,profile::rules.size(),
                    static_cast<unsigned long long>(failed),static_cast<unsigned long long>(unknown));
                emit(failed || unknown || state==State::failed || state==State::recovery_failed ? Level::error : Level::info,"SESSION",line);
                if (runtime) {
                    for (std::size_t index=0;index<profile::rules.size();++index) {
                        const auto& site=runtime->observations[index];
                        const auto calls=site.calls.load(std::memory_order_relaxed);
                        if (!calls) continue;
                        const auto failures=site.failures.load(std::memory_order_relaxed);
                        const auto ticks=site.duration_ticks.load(std::memory_order_relaxed);
                        const auto average=frequency.QuadPart>0 ? static_cast<double>(ticks)*1000000.0/
                            static_cast<double>(frequency.QuadPart)/static_cast<double>(calls) : -1.0;
                        std::snprintf(line,sizeof(line),"site 0x%08x: %llu calls, %llu failed, average handler %.2fus",
                            profile::rules[index].origin_rva,static_cast<unsigned long long>(calls),
                            static_cast<unsigned long long>(failures),average);
                        emit(failures ? Level::error : Level::info,"SITE",line);
                    }
                    const auto pages=runtime->memory.counters();
                    std::snprintf(line,sizeof(line),"page snapshots %llu queries, protection changes %llu, code-cache flushes %llu",
                        static_cast<unsigned long long>(pages.snapshot_queries),
                        static_cast<unsigned long long>(pages.protection_changes),
                        static_cast<unsigned long long>(pages.cache_flushes));
                    emit(Level::info,"PAGES",line);
                }
            }
            std::snprintf(line,sizeof(line),"ignored access violations %llu, dropped calls %llu, dropped log lines %llu; error %u, Windows %u, address 0x%llx",
                static_cast<unsigned long long>(runtime ? runtime->rejected.load(std::memory_order_relaxed) : 0),
                static_cast<unsigned long long>(runtime ? runtime->dropped_events.load(std::memory_order_relaxed) : 0),
                static_cast<unsigned long long>(dropped_lines.load(std::memory_order_relaxed)),error_code.load(std::memory_order_acquire),
                native_error.load(std::memory_order_relaxed),static_cast<unsigned long long>(error_address.load(std::memory_order_relaxed)));
            if (changed && (drops || log_drops || error_code.load(std::memory_order_relaxed) ||
                           (runtime && runtime->rejected.load(std::memory_order_relaxed)))) emit(Level::trace,"HEALTH",line);
            previous_handled=handled; previous_failures=failed; previous_unknown=unknown;
            previous_drops=drops; previous_log_drops=log_drops; previous_state=state;
            next_summary=now+(settings.diagnostic_summary_ms>=500 ? settings.diagnostic_summary_ms : 500U);
        }
        if (state==State::failed || state==State::recovery_failed) return 0;
    }
}
}
void observe_service(Runtime& runtime,const ServiceEvent& event) noexcept {
    if (!settings.diagnostic_console) return;
    if (!TryAcquireSRWLockExclusive(&runtime.event_lock)) { runtime.dropped_events.fetch_add(1,std::memory_order_relaxed); return; }
    if (runtime.event_count==runtime.events.size()) runtime.dropped_events.fetch_add(1,std::memory_order_relaxed);
    else {
        runtime.events[(runtime.event_head+runtime.event_count)%runtime.events.size()]=event;
        ++runtime.event_count;
    }
    ReleaseSRWLockExclusive(&runtime.event_lock);
}
void diagnostic_log(const char* message) noexcept { emit(Level::info,"RUNTIME",message); }
void diagnostic_stage(const char* stage,std::uint32_t error,std::uint32_t native,std::uintptr_t address) noexcept {
    if (std::strncmp(stage,"build=",6)==0) return;
    const char* text=stage;
    if (std::strcmp(stage,"restored_start")==0) text="starting";
    else if (std::strcmp(stage,"inspect host")==0) text="checking client";
    else if (std::strcmp(stage,"unpack payload")==0) text="unpacking client code";
    else if (std::strcmp(stage,"validate payload")==0) text="checking payload";
    else if (std::strcmp(stage,"resolve imports")==0) text="loading imports";
    else if (std::strcmp(stage,"restore image")==0) text="restoring client code";
    else if (std::strcmp(stage,"repair headers and imports")==0) text="repairing imports";
    else if (std::strcmp(stage,"register unwind and handlers")==0) text="registering handlers";
    else if (std::strcmp(stage,"invoke TLS")==0) text="initializing TLS";
    else if (std::strcmp(stage,"invoke restored entry")==0) text="starting Roblox";
    else if (std::strcmp(stage,"attach")==0) text="bootstrap ok";
    char line[768]{};
    if (error) std::snprintf(line,sizeof(line),"%s failed (error %u, Windows %u, address 0x%llx)",text,error,native,static_cast<unsigned long long>(address));
    else if (std::strcmp(stage,"loader references rewritten")==0)
        std::snprintf(line,sizeof(line),"startup references updated (%u, stack 0x%llx)",native,static_cast<unsigned long long>(address));
    else if (std::strncmp(stage,"ready:",6)==0)
        std::snprintf(line,sizeof(line),"ok, ready (%zu imports, %zu service sites)",profile::imports.size(),profile::rules.size());
    else if (std::strcmp(stage,"restored entry returned")==0)
        std::snprintf(line,sizeof(line),"Roblox entry returned (exit code %u)",native);
    else if (address) std::snprintf(line,sizeof(line),"%s (0x%llx)",text,static_cast<unsigned long long>(address));
    else if (native) std::snprintf(line,sizeof(line),"%s (Windows %u)",text,native);
    else std::snprintf(line,sizeof(line),"%s",text);
    emit(error ? Level::error : Level::info,"STARTUP",line);
}
void start_diagnostics() noexcept {
    PreserveError preserved;
    if (!settings.diagnostic_console || monitor_started.exchange(true,std::memory_order_acq_rel)) return;
    const bool owned=AllocConsole()!=FALSE;
    auto output=CreateFileW(L"CONOUT$",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    if (output==INVALID_HANDLE_VALUE) { startup_log(self_module,"diagnostic console unavailable",0,GetLastError()); return; }
    if (owned) {
        (void)SetConsoleTitleW(L"byte-emu diagnostics");
        (void)SetConsoleCtrlHandler(console_control,TRUE);
        if (const auto window=GetConsoleWindow()) if (const auto menu=GetSystemMenu(window,FALSE)) {
            (void)DeleteMenu(menu,SC_CLOSE,MF_BYCOMMAND); (void)DrawMenuBar(window);
        }
    }
    AcquireSRWLockExclusive(&output_lock);
    console_output=output;
    write_line("byte-emu diagnostics\n");
    char line[512]{};
    std::snprintf(line,sizeof(line),"client %.*s, process %u\nexe 0x%llx, dll 0x%llx\n\n",
        static_cast<int>(profile::client_build.size()),profile::client_build.data(),GetCurrentProcessId(),
        static_cast<unsigned long long>(host_base),static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(self_module)));
    write_line(line);
    write_line(settings.diagnostic_verbose ? "logging every service call\n" : "logging first calls and failures; periodic site summaries enabled\n");
    if constexpr (!profile::challenge_constants_verified || !profile::service_success_values_verified || !profile::tls_callback_order_verified)
        write_line("profile note: challenge constants, success values or TLS callback order remain unverified\n");
    const auto first=line_count>startup_lines.size() ? line_count-startup_lines.size() : 0;
    for (auto i=first;i<line_count;++i) write_line(startup_lines[i%startup_lines.size()].data());
    ReleaseSRWLockExclusive(&output_lock);
    const auto thread=CreateThread(nullptr,0,monitor,nullptr,0,nullptr);
    if (!thread) startup_log(self_module,"diagnostic monitor unavailable",0,GetLastError());
    else CloseHandle(thread);
}
}
