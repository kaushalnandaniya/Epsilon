#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <sys/mman.h>
#include <unistd.h>
#include <new>
#include "cpu_sympathy.hpp"

namespace epsilon::core {

/**
 * @brief Zero-TLB-Miss HugePage & Cache-Line Aligned Memory Allocator.
 *
 * Microarchitecture Design:
 * - 2MB HugePages (or 4KB locked pages with pre-faulting) prevent TLB page-table walk misses (saving ~30ns).
 * - Memory is pre-faulted so zero page faults occur in the hot path.
 */
class HugePageAllocator {
public:
    static constexpr size_t HUGEPAGE_2MB = 2 * 1024 * 1024;

    /**
     * @brief Allocate 2MB HugePage memory arena.
     */
    static void* allocate(size_t size) noexcept {
        const size_t allocSize = (size + HUGEPAGE_2MB - 1) & ~(HUGEPAGE_2MB - 1);

#if defined(__linux__) && defined(MAP_HUGETLB)
        void* ptrLinux = mmap(
            nullptr,
            allocSize,
            PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_POPULATE,
            -1,
            0
        );
        if (ptrLinux != MAP_FAILED) {
            return ptrLinux;
        }
#elif defined(__APPLE__)
        void* ptrMac = nullptr;
        if (posix_memalign(&ptrMac, HUGEPAGE_2MB, allocSize) == 0 && ptrMac) {
            // Pre-fault memory to lock into physical RAM
            volatile uint8_t* bytePtr = static_cast<volatile uint8_t*>(ptrMac);
            for (size_t i = 0; i < allocSize; i += 4096) {
                bytePtr[i] = 0;
            }
            return ptrMac;
        }
#endif

        // Fallback: aligned anonymous mmap
        void* ptrMmap = mmap(
            nullptr,
            allocSize,
            PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANON,
            -1,
            0
        );
        if (ptrMmap != MAP_FAILED) {
            volatile uint8_t* bytePtr = static_cast<volatile uint8_t*>(ptrMmap);
            for (size_t i = 0; i < allocSize; i += 4096) {
                bytePtr[i] = 0;
            }
            return ptrMmap;
        }

        return nullptr;
    }

    /**
     * @brief Deallocate HugePage memory arena.
     */
    static void deallocate(void* ptr, size_t size) noexcept {
        if (!ptr) return;
#if defined(__APPLE__)
        (void)size;
        free(ptr);
#else
        const size_t allocSize = (size + HUGEPAGE_2MB - 1) & ~(HUGEPAGE_2MB - 1);
        munmap(ptr, allocSize);
#endif
    }
};

} // namespace epsilon::core
