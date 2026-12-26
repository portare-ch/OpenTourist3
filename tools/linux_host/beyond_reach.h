// Memory no EE address word can name, for the fixtures that exercise it.
// On x64 Linux the ordinary stack and heap already lie above 4 GiB. arm64
// macOS keeps its stacks and small allocations within a word's reach of the
// 4 GiB base (platform/ee_address.h), so the fixture maps pages far above it.
#pragma once
#include "platform/ee_address.h"
#include <cstddef>
#if defined(GT3PC_EE_ADDRESS_BASE)
#include <sys/mman.h>
#endif

namespace beyond_reach {
#if defined(GT3PC_EE_ADDRESS_BASE)
inline void *allocate(size_t bytes)
{
    void *memory = mmap(reinterpret_cast<void *>(uintptr_t{1} << 36), bytes, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANON, -1, 0);
    return memory == MAP_FAILED || ee_address::in_reach(memory) ? nullptr : memory;
}
#endif

// Storage for one T: the caller's own where that is already out of reach.
template <class T> struct Storage {
#if defined(GT3PC_EE_ADDRESS_BASE)
    T *object = static_cast<T *>(allocate(sizeof(T)));
#else
    alignas(T) unsigned char bytes[sizeof(T)];
    T *object = reinterpret_cast<T *>(bytes);
#endif
};
} // namespace beyond_reach
