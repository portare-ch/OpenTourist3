// What the shared host sources ask of macOS itself (Mach and BSD calls kept
// apart from the Windows names of platform/linux/compat/windows.h).
#pragma once
#include <pthread.h>
#include <cstdint>
#include <string>

namespace macos_host {
// The running executable's file, links resolved.
std::string executable_path();
// The processor time a thread has used.
bool thread_cpu_nanoseconds(pthread_t thread, uint64_t *out);
// The process's virtual and resident sizes.
void memory_megabytes(unsigned long *virtualSize, unsigned long *resident);
// Waits for another process to end; false when it still runs after the time.
bool wait_for_exit(int pid, int milliseconds);
}
