#pragma once

#include <cstdint>
#include <cstddef>
#include <new>

#if defined(__APPLE__)
#include <mach/mach_time.h>
#endif

#if defined(__x86_64__) || defined(_M_X64)
#include <x86intrin.h>
#endif

// ============================================================================
// Hardware Cache Geometry
// Apple Silicon (M1/M2/M3/M4) uses 128-byte cache lines; x86_64 uses 64 bytes.
// ============================================================================
#if defined(__APPLE__) && defined(__aarch64__)
    constexpr size_t CACHE_LINE_SIZE = 128;
#elif defined(__cpp_lib_hardware_interference_size)
    constexpr size_t CACHE_LINE_SIZE = std::hardware_destructive_interference_size;
#else
    constexpr size_t CACHE_LINE_SIZE = 64;
#endif

// ============================================================================
// Microarchitecture Optimization Attributes & Macros
// ============================================================================
#define ALWAYS_INLINE inline __attribute__((always_inline))
#define RESTRICT __restrict__
#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

namespace epsilon::core {

/**
 * @brief Cycle-accurate / sub-nanosecond timestamp reader.
 * On x86_64: Reads TSC with pipeline serializing lfence barriers.
 * On ARM64 (Apple M2): Reads the virtual hardware counter (cntvct_el0).
 */
ALWAYS_INLINE uint64_t get_hardware_cycles() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
    uint32_t lo, hi;
    asm volatile("lfence\nrdtsc\nlfence" : "=a"(lo), "=d"(hi) : : "memory");
    return (static_cast<uint64_t>(hi) << 32) | lo;
#elif defined(__aarch64__)
    uint64_t virtual_timer;
    asm volatile("isb; mrs %0, cntvct_el0; isb" : "=r"(virtual_timer) : : "memory");
    return virtual_timer;
#else
    return 0;
#endif
}

/**
 * @brief High-resolution wall-clock nanoseconds timer for benchmark validation.
 */
ALWAYS_INLINE uint64_t get_nanoseconds() noexcept {
#if defined(__APPLE__)
    static mach_timebase_info_data_t timebase = []() {
        mach_timebase_info_data_t tb;
        mach_timebase_info(&tb);
        return tb;
    }();
    uint64_t mach_time = mach_absolute_time();
    return (mach_time * timebase.numer) / timebase.denom;
#else
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1'000'000'000ULL + ts.tv_nsec;
#endif
}

/**
 * @brief Busy-wait pause to prevent CPU pipeline thrashing in tight spin-loops.
 */
ALWAYS_INLINE void cpu_pause() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
    asm volatile("pause" ::: "memory");
#elif defined(__aarch64__)
    asm volatile("yield" ::: "memory");
#endif
}

/**
 * @brief Hardware prefetch hints.
 * Level 0 = L1 Cache (immediate access)
 * Level 1 = L2 Cache (moderate access)
 */
ALWAYS_INLINE void prefetch_l1(const void* ptr) noexcept {
    __builtin_prefetch(ptr, 0, 3); // Read, high temporal locality (L1)
}

ALWAYS_INLINE void prefetch_l2(const void* ptr) noexcept {
    __builtin_prefetch(ptr, 0, 2); // Read, moderate temporal locality (L2)
}

ALWAYS_INLINE void prefetch_write_l1(const void* ptr) noexcept {
    __builtin_prefetch(ptr, 1, 3); // Write, high temporal locality (L1)
}

} // namespace epsilon::core
