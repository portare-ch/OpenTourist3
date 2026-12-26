/* ee_address.cpp - the memory EE address words reach on arm64 macOS
 * (platform/ee_address.h). */
#include "platform/ee_address.h"

#if defined(GT3PC_EE_ADDRESS_BASE)
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <mutex>
#include <vector>

namespace ee_address {
namespace {

/* The region: 1 GiB for the 768 MiB arena (heap_arena.cpp) and the game
 * threads' stacks, a zero-fill part of the image.  The kernel maps it with
 * the image, a small random distance above 4 GiB and below the main thread's
 * stack near 5.6 GiB.  A mapping made at run time has no such place for
 * certain: the C library's allocator has put its first pages somewhere
 * between 4.7 and 5.3 GiB before main runs. */
constexpr size_t kRegionBytes = size_t{1} << 30;
constexpr size_t kPage = 16384;
alignas(kPage) char g_region[kRegionBytes];

struct Range {
    uintptr_t start;
    size_t bytes;
};
std::mutex g_mutex;
bool g_started;
std::vector<Range> g_free;      /* by address, neighbours merged */

size_t page_round(size_t bytes)
{
    return (bytes + kPage - 1) / kPage * kPage;
}

} // namespace

bool reserve()
{
    if (!representable(g_region, kRegionBytes) || (size_t)getpagesize() > kPage)
        return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started) {
        g_started = true;
        g_free.push_back({reinterpret_cast<uintptr_t>(g_region), kRegionBytes});
    }
    return true;
}

void *map(size_t bytes)
{
    bytes = page_round(bytes);
    if (!bytes || !reserve())
        return nullptr;
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto it = g_free.begin(); it != g_free.end(); ++it) {
        if (it->bytes < bytes)
            continue;
        void *memory = reinterpret_cast<void *>(it->start);
        it->start += bytes;
        it->bytes -= bytes;
        if (!it->bytes)
            g_free.erase(it);
        return memory;
    }
    return nullptr;
}

void unmap(void *memory, size_t bytes)
{
    bytes = page_round(bytes);
    if (!memory || !bytes)
        return;
    /* Fresh zero pages for the next map, and none kept for this one. */
    if (mmap(memory, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) == MAP_FAILED)
        return;
    std::lock_guard<std::mutex> lock(g_mutex);
    const Range range{reinterpret_cast<uintptr_t>(memory), bytes};
    auto next = std::lower_bound(g_free.begin(), g_free.end(), range,
                                 [](const Range &a, const Range &b) { return a.start < b.start; });
    next = g_free.insert(next, range);
    if (next + 1 != g_free.end() && next->start + next->bytes == (next + 1)->start) {
        next->bytes += (next + 1)->bytes;
        g_free.erase(next + 1);
    }
    if (next != g_free.begin() && (next - 1)->start + (next - 1)->bytes == next->start) {
        (next - 1)->bytes += next->bytes;
        g_free.erase(next);
    }
}

void *map_guarded(size_t bytes)
{
    bytes = page_round(bytes);
    char *memory = static_cast<char *>(map(kPage + bytes));
    if (!memory)
        return nullptr;
    mprotect(memory, kPage, PROT_NONE);
    return memory + kPage;
}

void unmap_guarded(void *memory, size_t bytes)
{
    if (memory)
        unmap(static_cast<char *>(memory) - kPage, kPage + page_round(bytes));
}

} // namespace ee_address
#endif
