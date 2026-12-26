/* ee_address.h - EE address words and native addresses.
 *
 * The game's records keep 32-bit EE addresses (types.h EE_PTR) and the
 * decompiled code carries addresses in 32-bit integers.  What such a word can
 * name - the game image, the heap arena, the game threads' stacks - must lie
 * where a word reaches:
 *
 *   Linux x86-64   below 4 GiB (a non-PIE image, MAP_32BIT mappings): the
 *                  word zero-extended is the native address.
 *   arm64 macOS    the kernel keeps the low 4 GiB of every process unmapped
 *                  and loads the image just above it.  The word is the low
 *                  half of a native address in [4 GiB, 6 GiB): the image,
 *                  which carries a zero-fill region for the arena and the
 *                  game stacks (macos/ee_address.cpp), all below the main
 *                  thread's stack and the shared cache at 6 GiB.  The game
 *                  and engine sources are compiled with a pass that adds the
 *                  base where a word becomes a pointer (tools/ee_address);
 *                  native code converts with ee_address::native.
 *
 * The decompiled code is not proven for words with the top bit set, so both
 * layouts keep them below 2 GiB. */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ee_address {

#if defined(__APPLE__) && defined(__aarch64__)
#define GT3PC_EE_ADDRESS_BASE 1
inline constexpr uintptr_t kBase = uintptr_t{1} << 32;
#else
inline constexpr uintptr_t kBase = 0;
#endif
/* Smaller words are no addresses: null and the small integers kept in pointers. */
inline constexpr uint32_t kLowestWord = 0x10000;
inline constexpr uint32_t kWordLimit = 0x80000000u;

/* The native address of an EE address word. */
inline uintptr_t native(uint32_t word)
{
    return kBase != 0 && word >= kLowestWord ? kBase | word : word;
}
template <class T = void> inline T *pointer(uint32_t word)
{
    return reinterpret_cast<T *>(native(word));
}

/* Whether an EE address word can hold p: the word and native() give p back. */
inline bool in_reach(const void *p)
{
    const uintptr_t offset = reinterpret_cast<uintptr_t>(p) - kBase;
    return offset <= UINT32_MAX && (kBase == 0 || offset >= kLowestWord);
}

/* Whether EE address words below 2 GiB can name [p, p + bytes): where the
 * game's own memory must lie. */
inline bool representable(const void *p, size_t bytes)
{
    const uintptr_t first = reinterpret_cast<uintptr_t>(p);
    return first >= kBase + kLowestWord && first < kBase + kWordLimit && bytes <= kBase + kWordLimit - first;
}

#if defined(GT3PC_EE_ADDRESS_BASE)
/* Whether the image's region for the arena and the game stacks lies within
 * the words' reach, as the kernel has always placed it. */
bool reserve();
/* Zeroed read/write memory within the words' reach, whole pages; nullptr
 * when the region has no room. */
void *map(size_t bytes);
/* The same below one inaccessible guard page (a stack). */
void *map_guarded(size_t bytes);
void unmap(void *memory, size_t bytes);
void unmap_guarded(void *memory, size_t bytes);
#endif

} // namespace ee_address
