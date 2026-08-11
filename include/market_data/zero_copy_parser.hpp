#pragma once

#include <cstdint>
#include <cstring>
#include "itch50_protocol.hpp"
#include "../core/cpu_sympathy.hpp"

namespace epsilon::md {

// Standardized normalized event for internal consumption
struct alignas(32) MarketDataUpdate {
    uint64_t timestamp_ns;
    uint64_t order_id;
    uint32_t price;      // Fixed point (4 decimal places)
    uint32_t quantity;
    uint16_t stock_locate;
    char     msg_type;   // 'A', 'E', 'X', 'D'
    bool     is_buy;     // true = Buy, false = Sell
};

class ZeroCopyItchParser {
public:
    // Fast single-cycle endian converters
    ALWAYS_INLINE static uint16_t swap16(uint16_t val) noexcept {
        return __builtin_bswap16(val);
    }

    ALWAYS_INLINE static uint32_t swap32(uint32_t val) noexcept {
        return __builtin_bswap32(val);
    }

    ALWAYS_INLINE static uint64_t swap64(uint64_t val) noexcept {
        return __builtin_bswap64(val);
    }

    /**
     * @brief Decode 48-bit big-endian timestamp to 64-bit nanoseconds integer.
     */
    ALWAYS_INLINE static uint64_t decode_timestamp_48(const uint8_t ts[6]) noexcept {
        return (static_cast<uint64_t>(ts[0]) << 40) |
               (static_cast<uint64_t>(ts[1]) << 32) |
               (static_cast<uint64_t>(ts[2]) << 24) |
               (static_cast<uint64_t>(ts[3]) << 16) |
               (static_cast<uint64_t>(ts[4]) << 8)  |
               (static_cast<uint64_t>(ts[5]));
    }

    /**
     * @brief Zero-copy parse of raw byte buffer into normalized MarketDataUpdate.
     * Operates purely in CPU registers and L1 cache with zero memory allocations.
     */
    ALWAYS_INLINE static bool parse(const uint8_t* RESTRICT raw_msg, MarketDataUpdate& RESTRICT out) noexcept {
        const char msg_type = static_cast<char>(raw_msg[0]);
        out.msg_type = msg_type;

        switch (msg_type) {
            case 'A': { // Add Order
                const auto* msg = reinterpret_cast<const ItchAddOrderMsg*>(raw_msg);
                out.stock_locate  = swap16(msg->stock_locate);
                out.timestamp_ns  = decode_timestamp_48(msg->timestamp);
                out.order_id      = swap64(msg->order_ref_num);
                out.is_buy        = (msg->buy_sell_indicator == 'B');
                out.quantity      = swap32(msg->shares);
                out.price         = swap32(msg->price);
                return true;
            }
            case 'E': { // Order Executed
                const auto* msg = reinterpret_cast<const ItchOrderExecutedMsg*>(raw_msg);
                out.stock_locate  = swap16(msg->stock_locate);
                out.timestamp_ns  = decode_timestamp_48(msg->timestamp);
                out.order_id      = swap64(msg->order_ref_num);
                out.quantity      = swap32(msg->executed_shares);
                out.price         = 0;
                out.is_buy        = false;
                return true;
            }
            case 'X': { // Order Cancel
                const auto* msg = reinterpret_cast<const ItchOrderCancelMsg*>(raw_msg);
                out.stock_locate  = swap16(msg->stock_locate);
                out.timestamp_ns  = decode_timestamp_48(msg->timestamp);
                out.order_id      = swap64(msg->order_ref_num);
                out.quantity      = swap32(msg->canceled_shares);
                out.price         = 0;
                out.is_buy        = false;
                return true;
            }
            case 'D': { // Order Delete
                const auto* msg = reinterpret_cast<const ItchOrderDeleteMsg*>(raw_msg);
                out.stock_locate  = swap16(msg->stock_locate);
                out.timestamp_ns  = decode_timestamp_48(msg->timestamp);
                out.order_id      = swap64(msg->order_ref_num);
                out.quantity      = 0;
                out.price         = 0;
                out.is_buy        = false;
                return true;
            }
            default:
                return false;
        }
    }
};

} // namespace epsilon::md
