#include "platform/crash.h"
#include "platform/log.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <exception>
#include <initializer_list>
#include <unistd.h>

#if defined(__APPLE__)
#include "platform/ee_address.h"
#include <execinfo.h>
#include <cstring>
#include <sys/ucontext.h>
#endif

namespace crash {
namespace {
#if defined(__APPLE__)
// macOS writes no core file by default: the log gets the fault itself. A
// crashing process may not format or log text safely, but it is about to end.
void line(const char *text)
{
    pclog::write("%s", text);
}
void fault_handler(int signal, siginfo_t *info, void *context)
{
    static volatile sig_atomic_t entered;
    if (entered) {
        ::signal(signal, SIG_DFL);
        raise(signal);
        return;
    }
    entered = 1;
    char text[512], where[256];
    const auto address = reinterpret_cast<uintptr_t>(info->si_addr);
    snprintf(text, sizeof(text), "gt3pc: fatal signal %d (%s) at address %p\n", signal, strsignal(signal), info->si_addr);
    line(text);
#if defined(GT3PC_EE_ADDRESS_BASE)
    if ((signal == SIGSEGV || signal == SIGBUS) && address >= ee_address::kLowestWord && address < ee_address::kBase)
        line("gt3pc: the address is an EE address word without its native base (platform/ee_address.h)\n");
#endif
    void *frames[64];
    int count = 0;
    if (auto *machine = static_cast<ucontext_t *>(context)->uc_mcontext) {
#if defined(__aarch64__)
        frames[count++] = reinterpret_cast<void *>(__darwin_arm_thread_state64_get_pc(machine->__ss));
        frames[count++] = reinterpret_cast<void *>(__darwin_arm_thread_state64_get_lr(machine->__ss));
        for (int i = 0; i < 29; i += 4) {
            snprintf(text, sizeof(text), "  x%-2d %016llx  x%-2d %016llx  x%-2d %016llx  x%-2d %016llx\n",
                     i, machine->__ss.__x[i], i + 1, machine->__ss.__x[i + 1],
                     i + 2, i + 2 < 29 ? machine->__ss.__x[i + 2] : 0ull, i + 3, i + 3 < 29 ? machine->__ss.__x[i + 3] : 0ull);
            line(text);
        }
#endif
    }
    const int first = count;
    count += backtrace(frames + count, 64 - count);
    for (int i = 0; i < count; ++i) {
        Dl_info image = {};
        dladdr(frames[i], &image);
        describe_address(frames[i], where, sizeof(where));
        const char *file = image.dli_fname ? strrchr(image.dli_fname, '/') : nullptr;
        snprintf(text, sizeof(text), "  %s%p %s (%s+0x%zx)\n", i < first ? (i ? "lr " : "pc ") : "   ", frames[i], where,
                 file ? file + 1 : "?", image.dli_fbase ? (size_t)((char *)frames[i] - (char *)image.dli_fbase) : 0);
        line(text);
    }
    ::signal(signal, SIG_DFL);
    raise(signal);
}
#endif
void signal_handler(int signal)
{
    // Only async-signal-safe calls here. Restore the default disposition
    // and deliver the signal again so Linux can write its normal core dump.
    static constexpr char message[] = "gt3pc: fatal signal; inspect the system core dump\n";
    const auto ignored = ::write(STDERR_FILENO, message, sizeof(message) - 1);
    (void)ignored;
    raise(signal);
}
}
void install()
{
    struct sigaction action = {};
    action.sa_handler = signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
#if defined(__APPLE__)
    // A game thread's stack may be the very thing that overflowed.
    static char alternate[256 * 1024];
    stack_t stack = {};
    stack.ss_sp = alternate;
    stack.ss_size = sizeof(alternate);
    sigaltstack(&stack, nullptr);
    action.sa_sigaction = fault_handler;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
#endif
    for (int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT})
        sigaction(signal, &action, nullptr);
    std::set_terminate([] {
        try {
            if (auto e = std::current_exception())
                std::rethrow_exception(e);
        } catch (const std::exception &e) {
            pclog::write("unhandled exception: %s", e.what());
        } catch (...) {
            pclog::write("unhandled non-standard exception");
        }
        std::abort();
    });
}
void describe_address(const void *address, char *out, unsigned size)
{
    Dl_info info = {};
    if (dladdr(address, &info) && info.dli_sname)
        snprintf(out, size, "%s+0x%zx", info.dli_sname,
                 (size_t)((const char *)address - (const char *)info.dli_saddr));
    else
        snprintf(out, size, "%p", address);
}
void log_stack(void *, const char *) {}
}
