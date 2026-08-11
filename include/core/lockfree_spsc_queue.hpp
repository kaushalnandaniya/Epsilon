#pragma once

#include <atomic>
#include <cstddef>
#include <concepts>
#include <utility>
#include "cpu_sympathy.hpp"

namespace epsilon::core {

/**
 * @brief Ultra-Low Latency Lock-Free Single Producer Single Consumer (SPSC) Ring Buffer.
 *
 * Microarchitecture Design:
 * 1. Head and Tail cursors are aligned to CACHE_LINE_SIZE (128B Apple / 64B x86) to eliminate false sharing.
 * 2. Cached cursors (m_cachedTail, m_cachedHead) drastically reduce atomic cross-core cache coherence snooping.
 * 3. Power-of-2 capacity enables single-cycle bitwise AND indexing instead of integer division.
 * 4. Zero heap allocation: all storage is flat, contiguous, and cache-line aligned.
 */
template <typename T, size_t Capacity = 1024>
    requires (Capacity >= 2 && ((Capacity & (Capacity - 1)) == 0))
class SPSCQueue {
private:
    static constexpr size_t MASK = Capacity - 1;

    // Fixed-size contiguous circular storage aligned to cache line boundary
    alignas(CACHE_LINE_SIZE) T m_buffer[Capacity];

    // ========================================================================
    // Producer State (Written only by Producer Thread)
    // ========================================================================
    alignas(CACHE_LINE_SIZE) std::atomic<size_t> m_head{0};
    size_t m_cachedTail{0}; // Producer's local view of the consumer's tail

    // Padding to ensure total isolation from consumer cache line
    uint8_t m_padProducer[CACHE_LINE_SIZE - sizeof(std::atomic<size_t>) - sizeof(size_t)];

    // ========================================================================
    // Consumer State (Written only by Consumer Thread)
    // ========================================================================
    alignas(CACHE_LINE_SIZE) std::atomic<size_t> m_tail{0};
    size_t m_cachedHead{0}; // Consumer's local view of the producer's head

    // Padding to ensure total isolation from subsequent data
    uint8_t m_padConsumer[CACHE_LINE_SIZE - sizeof(std::atomic<size_t>) - sizeof(size_t)];

public:
    constexpr SPSCQueue() noexcept : m_buffer{}, m_padProducer{}, m_padConsumer{} {}

    // Disable copying/moving to preserve thread-safety invariants
    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;
    SPSCQueue(SPSCQueue&&) = delete;
    SPSCQueue& operator=(SPSCQueue&&) = delete;

    /**
     * @brief Producer: Emplace an element into the queue.
     * @return true if successful, false if the queue is full.
     */
    template <typename... Args>
    ALWAYS_INLINE bool try_emplace(Args&&... args) noexcept {
        const size_t currentHead = m_head.load(std::memory_order_relaxed);

        // Check if queue might be full using local cached tail
        if (currentHead - m_cachedTail >= Capacity) {
            // Refresh cached tail with acquire barrier to observe consumer's pops
            m_cachedTail = m_tail.load(std::memory_order_acquire);
            if (currentHead - m_cachedTail >= Capacity) {
                return false; // Queue is genuinely full
            }
        }

        // Construct directly in-place in ring buffer (Zero Copy)
        m_buffer[currentHead & MASK] = T(std::forward<Args>(args)...);

        // Release barrier publishes the new element to the consumer
        m_head.store(currentHead + 1, std::memory_order_release);
        return true;
    }

    /**
     * @brief Producer: Push an element into the queue.
     */
    ALWAYS_INLINE bool try_push(const T& item) noexcept {
        return try_emplace(item);
    }

    /**
     * @brief Producer: Move an element into the queue.
     */
    ALWAYS_INLINE bool try_push(T&& item) noexcept {
        return try_emplace(std::move(item));
    }

    /**
     * @brief Consumer: Pop an element from the queue.
     * @return true if an element was popped, false if the queue is empty.
     */
    ALWAYS_INLINE bool try_pop(T& item) noexcept {
        const size_t currentTail = m_tail.load(std::memory_order_relaxed);

        // Check if queue might be empty using local cached head
        if (currentTail == m_cachedHead) {
            // Refresh cached head with acquire barrier to observe producer's pushes
            m_cachedHead = m_head.load(std::memory_order_acquire);
            if (currentTail == m_cachedHead) {
                return false; // Queue is genuinely empty
            }
        }

        // Move element out of buffer
        item = std::move(m_buffer[currentTail & MASK]);

        // Release barrier publishes the consumed slot to the producer
        m_tail.store(currentTail + 1, std::memory_order_release);
        return true;
    }

    /**
     * @brief Check approximate size (for diagnostics).
     */
    [[nodiscard]] ALWAYS_INLINE size_t size_approx() const noexcept {
        const size_t head = m_head.load(std::memory_order_relaxed);
        const size_t tail = m_tail.load(std::memory_order_relaxed);
        return (head >= tail) ? (head - tail) : 0;
    }

    [[nodiscard]] ALWAYS_INLINE bool empty_approx() const noexcept {
        return m_head.load(std::memory_order_relaxed) == m_tail.load(std::memory_order_relaxed);
    }

    [[nodiscard]] static constexpr size_t capacity() noexcept {
        return Capacity;
    }
};

} // namespace epsilon::core
