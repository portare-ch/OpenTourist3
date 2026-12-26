#pragma once
#if defined(__aarch64__)
#include <arm_acle.h>
// The x86 names the shared sources use, on arm64: the virtual counter stands
// in for the time-stamp counter, YIELD for PAUSE.
inline unsigned long long __rdtsc()
{
    return __arm_rsr64("CNTVCT_EL0");
}
inline void _mm_pause()
{
    __yield();
}
#else
#include <x86intrin.h>
#endif
// Clang has these built in where the Microsoft extensions are on.
#if !__has_builtin(_InterlockedCompareExchange64)
inline long long _InterlockedCompareExchange64(volatile long long *p, long long value, long long expected)
{
    __atomic_compare_exchange_n(p, &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
inline long long _InterlockedExchange64(volatile long long *p, long long value)
{
    return __atomic_exchange_n(p, value, __ATOMIC_SEQ_CST);
}
inline long long _InterlockedExchangeAdd64(volatile long long *p, long long value)
{
    return __atomic_fetch_add(p, value, __ATOMIC_SEQ_CST);
}
#endif
