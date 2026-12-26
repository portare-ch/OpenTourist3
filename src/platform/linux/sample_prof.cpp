#include "platform/sample_prof.h"
#include "platform/log.h"
#include <pthread.h>
#include <atomic>
#include <cstdlib>
#include <string>
namespace sample_prof {
void register_thread(const char *name)
{
#if defined(__APPLE__)
    pthread_setname_np(name);
#else
    pthread_setname_np(pthread_self(),std::string(name).substr(0,15).c_str());
#endif
    static std::atomic<bool> announced{false};
    if(getenv("GT3PC_SAMPLE") && !announced.exchange(true))
#if defined(__APPLE__)
        pclog::write("sampling: thread names registered; use Instruments or sample(1) on the process");
#else
        pclog::write("sampling: Linux thread names registered; use perf record -g to sample the process");
#endif
}
}
