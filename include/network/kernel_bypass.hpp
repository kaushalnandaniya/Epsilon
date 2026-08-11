#pragma once

#include <cstdint>
#include <cstring>
#include <atomic>
#include "../core/cpu_sympathy.hpp"
#include "../core/hugepage_allocator.hpp"

namespace epsilon::network {

// Maximum packet buffer payload size (MTU)
constexpr size_t PACKET_BUFFER_SIZE = 1518;

// Descriptor for hardware PCIe DMA ring
struct alignas(CACHE_LINE_SIZE) PacketDescriptor {
    uint8_t  payload[PACKET_BUFFER_SIZE];
    uint16_t length{0};
    uint8_t  ready{0};
    uint8_t  pad[CACHE_LINE_SIZE - (PACKET_BUFFER_SIZE % CACHE_LINE_SIZE) - sizeof(uint16_t) - sizeof(uint8_t)];
};

/**
 * @brief Zero-Copy Kernel Bypass Network Ring (Solarflare EF_VI / DPDK Simulation).
 *
 * Microarchitecture Design:
 * 1. User-space memory-mapped ring allocated in HugePage memory.
 * 2. NIC writes packet payload directly into CPU L3 Cache via Intel DDIO.
 * 3. CPU Core polls descriptor status bit in L1/L3 without kernel syscalls or context switches.
 */
template <size_t RingSize = 512>
    requires ((RingSize & (RingSize - 1)) == 0) // Power of 2
class KernelBypassRing {
private:
    static constexpr size_t RING_MASK = RingSize - 1;

    PacketDescriptor* m_rxRing{nullptr};
    PacketDescriptor* m_txRing{nullptr};

    size_t m_rxHead{0};
    size_t m_txHead{0};

public:
    KernelBypassRing() noexcept {
        // Allocate aligned ring buffers
        m_rxRing = static_cast<PacketDescriptor*>(
            core::HugePageAllocator::allocate(sizeof(PacketDescriptor) * RingSize)
        );
        m_txRing = static_cast<PacketDescriptor*>(
            core::HugePageAllocator::allocate(sizeof(PacketDescriptor) * RingSize)
        );

        std::memset(m_rxRing, 0, sizeof(PacketDescriptor) * RingSize);
        std::memset(m_txRing, 0, sizeof(PacketDescriptor) * RingSize);
    }

    ~KernelBypassRing() noexcept {
        core::HugePageAllocator::deallocate(m_rxRing, sizeof(PacketDescriptor) * RingSize);
        core::HugePageAllocator::deallocate(m_txRing, sizeof(PacketDescriptor) * RingSize);
    }

    /**
     * @brief Poll for incoming network packet in sub-nanosecond user-space loop.
     */
    ALWAYS_INLINE const uint8_t* poll_rx(uint16_t& RESTRICT outLen) noexcept {
        PacketDescriptor& desc = m_rxRing[m_rxHead & RING_MASK];
        if (desc.ready == 1) {
            outLen = desc.length;
            desc.ready = 0; // Consume slot
            m_rxHead++;
            return desc.payload;
        }
        return nullptr;
    }

    /**
     * @brief Acquire direct write pointer to outbound NIC TX ring.
     */
    ALWAYS_INLINE uint8_t* get_tx_slot() noexcept {
        PacketDescriptor& desc = m_txRing[m_txHead & RING_MASK];
        return desc.payload;
    }

    /**
     * @brief Trigger zero-copy network PCIe transmission.
     */
    ALWAYS_INLINE void commit_tx(uint16_t length) noexcept {
        PacketDescriptor& desc = m_txRing[m_txHead & RING_MASK];
        desc.length = length;
        desc.ready = 1;
        m_txHead++;
    }

    // Helper for synthetic simulation inject
    ALWAYS_INLINE void inject_rx_packet(const void* data, uint16_t len) noexcept {
        PacketDescriptor& desc = m_rxRing[m_rxHead & RING_MASK];
        std::memcpy(desc.payload, data, len);
        desc.length = len;
        desc.ready = 1;
    }
};

} // namespace epsilon::network
