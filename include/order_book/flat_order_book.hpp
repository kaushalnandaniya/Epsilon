#pragma once

#include <cstdint>
#include <cstring>
#include "../core/cpu_sympathy.hpp"
#include "../core/branchless.hpp"
#include "../market_data/zero_copy_parser.hpp"

namespace epsilon::book {

// Compact 8-byte price level representation (fits 8 levels per 64-byte cache line)
struct alignas(8) PriceLevel {
    uint32_t volume{0};
    uint32_t order_count{0};
};

// Compact 24-byte tracked live order for fast cancellation lookups
struct alignas(8) TrackedOrder {
    uint64_t order_id{0};
    uint32_t price{0};
    uint32_t quantity{0};
    bool     is_buy{false};
    bool     is_active{false};
};

// Top-Of-Book snapshot representation (16 bytes - passes in two 64-bit registers)
struct alignas(16) BBO {
    uint32_t bid_price{0};
    uint32_t bid_volume{0};
    uint32_t ask_price{0};
    uint32_t ask_volume{0};

    [[nodiscard]] ALWAYS_INLINE uint32_t spread() const noexcept {
        return (ask_price > bid_price) ? (ask_price - bid_price) : 0;
    }

    [[nodiscard]] ALWAYS_INLINE uint32_t mid_price() const noexcept {
        return (bid_price + ask_price) >> 1;
    }

    [[nodiscard]] ALWAYS_INLINE bool is_valid() const noexcept {
        return (bid_volume > 0 && ask_volume > 0 && ask_price >= bid_price);
    }
};

/**
 * @brief L1-Cache Resident Contiguous Array Limit Order Book.
 *
 * Microarchitecture Design:
 * - 1,024 Bids and 1,024 Asks = 2,048 * 8 bytes = 16 KB.
 * - Fits completely inside L1 Data Cache (32KB on x86, 128KB on Apple M2).
 * - O(1) direct-mapped indexing via tick offset (Price - BasePrice).
 * - Zero pointer chasing, zero heap allocations, zero virtual calls.
 */
template <uint32_t MaxLevels = 1024, size_t MaxLiveOrders = 4096>
    requires ((MaxLiveOrders & (MaxLiveOrders - 1)) == 0) // Power of 2 for hash mask
class alignas(CACHE_LINE_SIZE) FlatOrderBook {
private:
    static constexpr size_t ORDER_MASK = MaxLiveOrders - 1;

    uint32_t m_basePrice{0};
    
    // Contiguous Level Arrays (L1 Cache Resident)
    alignas(CACHE_LINE_SIZE) PriceLevel m_bids[MaxLevels];
    alignas(CACHE_LINE_SIZE) PriceLevel m_asks[MaxLevels];

    // Static Flat Open-Addressing Hash Table for Order Tracking
    alignas(CACHE_LINE_SIZE) TrackedOrder m_orderTable[MaxLiveOrders];

    // Current Best Bid and Best Ask Array Indices
    uint32_t m_bestBidIdx{0};
    uint32_t m_bestAskIdx{MaxLevels - 1};

public:
    FlatOrderBook() noexcept {
        clear(10000); // Default base price $1.0000
    }

    ALWAYS_INLINE void clear(uint32_t basePrice) noexcept {
        m_basePrice = basePrice;
        std::memset(m_bids, 0, sizeof(m_bids));
        std::memset(m_asks, 0, sizeof(m_asks));
        std::memset(m_orderTable, 0, sizeof(m_orderTable));
        m_bestBidIdx = 0;
        m_bestAskIdx = MaxLevels - 1;
    }

    /**
     * @brief Process an Add Order message in single-digit nanoseconds.
     */
    ALWAYS_INLINE bool add_order(uint64_t orderId, bool isBuy, uint32_t price, uint32_t qty) noexcept {
        if (UNLIKELY(price < m_basePrice)) return false;
        const uint32_t idx = price - m_basePrice;
        if (UNLIKELY(idx >= MaxLevels)) return false;

        // 1. Update Aggregate Price Level in L1 Cache
        PriceLevel* RESTRICT levels = isBuy ? m_bids : m_asks;
        levels[idx].volume += qty;
        levels[idx].order_count++;

        // 2. Store Order for later Cancel/Execute tracking (Open Addressing with linear probe)
        size_t slot = orderId & ORDER_MASK;
        while (m_orderTable[slot].is_active) {
            slot = (slot + 1) & ORDER_MASK;
        }
        m_orderTable[slot] = TrackedOrder{orderId, price, qty, isBuy, true};

        // 3. Update Best Bid / Best Ask
        if (isBuy) {
            m_bestBidIdx = core::branchless_max(m_bestBidIdx, idx);
        } else {
            m_bestAskIdx = core::branchless_min(m_bestAskIdx, idx);
        }

        return true;
    }

    /**
     * @brief Process an Order Executed or Cancel message.
     */
    ALWAYS_INLINE bool reduce_order(uint64_t orderId, uint32_t qty) noexcept {
        // Fast hash table lookup
        size_t slot = orderId & ORDER_MASK;
        const size_t startSlot = slot;

        while (m_orderTable[slot].is_active) {
            if (m_orderTable[slot].order_id == orderId) {
                TrackedOrder& order = m_orderTable[slot];
                const uint32_t reduceQty = core::branchless_min(qty, order.quantity);
                const uint32_t idx = order.price - m_basePrice;

                if (LIKELY(idx < MaxLevels)) {
                    PriceLevel* RESTRICT levels = order.is_buy ? m_bids : m_asks;
                    levels[idx].volume -= reduceQty;
                    
                    if (reduceQty >= order.quantity) {
                        levels[idx].order_count--;
                        order.is_active = false; // Order fully removed
                        
                        // If BBO level was exhausted, recalculate
                        if (levels[idx].volume == 0) {
                            if (order.is_buy && idx == m_bestBidIdx) {
                                recalculate_best_bid();
                            } else if (!order.is_buy && idx == m_bestAskIdx) {
                                recalculate_best_ask();
                            }
                        }
                    } else {
                        order.quantity -= reduceQty;
                    }
                }
                return true;
            }
            slot = (slot + 1) & ORDER_MASK;
            if (slot == startSlot) break; // Not found
        }
        return false;
    }

    /**
     * @brief Process a normalized market data update.
     */
    ALWAYS_INLINE void process_update(const md::MarketDataUpdate& update) noexcept {
        switch (update.msg_type) {
            case 'A':
                add_order(update.order_id, update.is_buy, update.price, update.quantity);
                break;
            case 'E':
            case 'X':
                reduce_order(update.order_id, update.quantity);
                break;
            case 'D':
                reduce_order(update.order_id, UINT32_MAX);
                break;
            default:
                break;
        }
    }

    /**
     * @brief Get instantaneous Best-Bid-Offer (BBO) snapshot.
     */
    [[nodiscard]] ALWAYS_INLINE BBO get_bbo() const noexcept {
        return BBO{
            .bid_price  = m_basePrice + m_bestBidIdx,
            .bid_volume = m_bids[m_bestBidIdx].volume,
            .ask_price  = m_basePrice + m_bestAskIdx,
            .ask_volume = m_asks[m_bestAskIdx].volume
        };
    }

private:
    ALWAYS_INLINE void recalculate_best_bid() noexcept {
        for (int32_t i = static_cast<int32_t>(m_bestBidIdx); i >= 0; --i) {
            if (m_bids[i].volume > 0) {
                m_bestBidIdx = static_cast<uint32_t>(i);
                return;
            }
        }
        m_bestBidIdx = 0;
    }

    ALWAYS_INLINE void recalculate_best_ask() noexcept {
        for (uint32_t i = m_bestAskIdx; i < MaxLevels; ++i) {
            if (m_asks[i].volume > 0) {
                m_bestAskIdx = i;
                return;
            }
        }
        m_bestAskIdx = MaxLevels - 1;
    }
};

} // namespace epsilon::book
