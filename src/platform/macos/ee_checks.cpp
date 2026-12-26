/* ee_checks.cpp - the reporter of a diagnostic build (cmake
 * -DGT3PC_EE_CHECKS=ON; tools/ee_address/ee_address.cpp).
 *
 * The pass calls these before the operations that can go wrong without a
 * fault on arm64 macOS.  Each place is reported once, on stderr, with its
 * address in the image for atos:
 *
 *   word      a native address stored in a four-byte EE address word that
 *             cannot hold it: the word loses the address.
 *   integer   a native address cut to a 32-bit integer that cannot hold it.
 *             Harmless where only the low bits are wanted (an alignment).
 *   unsigned  a float converted to an integer outside the type's range,
 *   signed    where x86-64 and arm64 give different integers.  x86-64 answers
 *             every such value with the most negative integer; arm64 holds
 *             it at the nearer end of the range, as the EE does, and turns
 *             NaN into 0.  A value below the range is the same on both.
 *   divisor   an integer division by zero: a trap on x86-64, 0 on arm64.
 *
 * Built without the pass: nothing here reports itself. */
#include "platform/ee_address.h"

#include <dlfcn.h>
#include <execinfo.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

#include <mutex>
#include <unordered_set>

namespace {

thread_local bool tl_reporting;
std::mutex g_mutex;
std::unordered_set<const void *> g_places;

bool first_time(const void *place)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_places.size() < 4096 && g_places.insert(place).second;
}

void report(const void *place, const char *format, ...)
{
    if (tl_reporting)
        return;
    tl_reporting = true;
    if (first_time(place)) {
        char text[256];
        va_list arguments;
        va_start(arguments, format);
        vsnprintf(text, sizeof(text), format, arguments);
        va_end(arguments);
        Dl_info image = {};
        dladdr(place, &image);
        fprintf(stderr, "ee check: %s at %s+0x%zx (image+0x%zx)\n", text, image.dli_sname ? image.dli_sname : "?",
                image.dli_saddr ? (size_t)((const char *)place - (const char *)image.dli_saddr) : 0,
                image.dli_fbase ? (size_t)((const char *)place - (const char *)image.dli_fbase) : 0);
        /* (who asked: the frames above the reporter's own two and the place) */
        void *frames[8];
        const int count = backtrace(frames, 8);
        for (int i = 3; i < count; i++) {
            Dl_info caller = {};
            dladdr(frames[i], &caller);
            fprintf(stderr, "ee check:     from %s (image+0x%zx)\n", caller.dli_sname ? caller.dli_sname : "?",
                    caller.dli_fbase ? (size_t)((const char *)frames[i] - (const char *)caller.dli_fbase) : 0);
        }
    }
    tl_reporting = false;
}

} // namespace

extern "C" {

/* An address below the base is a word already (a null field moved by a
 * loader's delta, an offset): cutting it loses nothing.  From twice the base
 * up, the high half is gone for good. */
static bool lost(const void *address)
{
    return reinterpret_cast<uintptr_t>(address) >= 2 * ee_address::kBase;
}

void gt3_ee_check_word(const void *address)
{
    if (lost(address))
        report(__builtin_return_address(0), "word loses the address %p", address);
}

void gt3_ee_check_integer(const void *address)
{
    if (lost(address))
        report(__builtin_return_address(0), "integer loses the address %p", address);
}

/* A type narrower than int is cut from a signed 32-bit conversion on both
 * (the pass writes that out for arm64): the results differ from 2^31 up.  A
 * 32-bit unsigned integer comes from a 64-bit signed conversion on x86-64,
 * which wraps a negative value and one from 2^32 up, where arm64 gives 0 and
 * the largest integer. */
void gt3_ee_check_unsigned(double value, int bits)
{
    if (bits < 32 ? value >= 2147483648.0 : value <= -1.0 || value >= ldexp(1.0, bits))
        report(__builtin_return_address(0), "unsigned %d-bit integer from %g", bits, value);
}

void gt3_ee_check_signed(double value, int bits)
{
    if (value >= ldexp(1.0, (bits > 32 ? bits : 32) - 1) || (bits >= 32 && isnan(value)))
        report(__builtin_return_address(0), "signed %d-bit integer from %g", bits, value);
}

void gt3_ee_check_divisor(unsigned long long divisor)
{
    if (divisor == 0)
        report(__builtin_return_address(0), "integer division by zero");
}

} // extern "C"
