// What the shared host sources ask of macOS itself (Mach and BSD calls kept
// apart from the Windows names of platform/linux/compat/windows.h).
#pragma once
#include <pthread.h>
#include <cstdint>
#include <string>
#include <vector>

namespace macos_host {
// The running executable's file, links resolved.
std::string executable_path();
// The processor time a thread has used.
bool thread_cpu_nanoseconds(pthread_t thread, uint64_t *out);
// The process's virtual and resident sizes.
void memory_megabytes(unsigned long *virtualSize, unsigned long *resident);
// Waits for another process to end; false when it still runs after the time.
bool wait_for_exit(int pid, int milliseconds);
// The user's languages as the system lists them, the preferred first: "de-CH", "en-US".
std::vector<std::string> preferred_languages();
// Makes the calling thread one that wakes on time. macOS coalesces the timers
// of ordinary threads: on an M4 Pro a timed wait of a few milliseconds ended
// 1.6 ms late at the median and 2.7 ms at worst, at any quality-of-service
// class, and within 0.015 ms under the time-constraint policy this asks for,
// as the system's own audio threads do. `work`: the processor time one
// wake-up needs at most, in seconds; the kernel may hold a thread that takes
// far longer back to an ordinary one.
bool precise_thread(double work);
}
