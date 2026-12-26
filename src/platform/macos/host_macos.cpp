#include "platform/macos/host_macos.h"

#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <mach-o/dyld.h>
#include <sys/event.h>
#include <unistd.h>

#include <climits>
#include <clocale>
#include <cstdlib>

namespace macos_host {
namespace {
// The BSD wide printf and the wide character classes work through the
// locale's character encoding, and the default "C" one stops at ASCII. The
// Linux C library needs no locale for either. Numbers keep the "C" format.
const char *const characterEncoding = setlocale(LC_CTYPE, "UTF-8");
}
std::string executable_path()
{
    char buffer[PATH_MAX];
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) != 0)
        return {};
    char resolved[PATH_MAX];
    return realpath(buffer, resolved) ? resolved : buffer;
}

bool thread_cpu_nanoseconds(pthread_t thread, uint64_t *out)
{
    thread_basic_info_data_t info;
    mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;
    if (thread_info(pthread_mach_thread_np(thread), THREAD_BASIC_INFO, (thread_info_t)&info, &count) != KERN_SUCCESS)
        return false;
    *out = (uint64_t)(info.user_time.seconds + info.system_time.seconds) * 1000000000 +
           (uint64_t)(info.user_time.microseconds + info.system_time.microseconds) * 1000;
    return true;
}

void memory_megabytes(unsigned long *virtualSize, unsigned long *resident)
{
    *virtualSize = *resident = 0;
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS)
        return;
    *virtualSize = (unsigned long)(info.virtual_size >> 20);
    *resident = (unsigned long)(info.resident_size >> 20);
}

std::vector<std::string> preferred_languages()
{
    std::vector<std::string> codes;
    CFArrayRef languages = CFLocaleCopyPreferredLanguages();
    if (!languages)
        return codes;
    for (CFIndex i = 0; i < CFArrayGetCount(languages); ++i) {
        char code[64];
        auto language = static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages, i));
        if (CFStringGetCString(language, code, sizeof(code), kCFStringEncodingUTF8))
            codes.emplace_back(code);
    }
    CFRelease(languages);
    return codes;
}

bool precise_thread(double work)
{
    mach_timebase_info_data_t timebase;
    if (mach_timebase_info(&timebase) != KERN_SUCCESS || timebase.numer == 0)
        return false;
    const auto ticks = [&](double seconds) {
        return static_cast<uint32_t>(seconds * 1e9 * timebase.denom / timebase.numer);
    };
    // No fixed period: the next event's time differs from wake-up to wake-up.
    thread_time_constraint_policy_data_t policy{0, ticks(work), ticks(2 * work), TRUE};
    const mach_port_t self = mach_thread_self();
    const kern_return_t result = thread_policy_set(self, THREAD_TIME_CONSTRAINT_POLICY,
                                                   reinterpret_cast<thread_policy_t>(&policy),
                                                   THREAD_TIME_CONSTRAINT_POLICY_COUNT);
    mach_port_deallocate(mach_task_self(), self);
    return result == KERN_SUCCESS;
}

bool wait_for_exit(int pid, int milliseconds)
{
    int queue = kqueue();
    if (queue < 0)
        return false;
    struct kevent change;
    EV_SET(&change, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, nullptr);
    struct kevent event;
    timespec limit{milliseconds / 1000, (long)(milliseconds % 1000) * 1000000};
    // A process that has already ended cannot be watched: ESRCH.
    int count = kevent(queue, &change, 1, &event, 1, &limit);
    close(queue);
    return count != 0;
}
}
