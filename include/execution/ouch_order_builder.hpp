#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include "../core/cpu_sympathy.hpp"

namespace epsilon::execution {

#pragma pack(push, 1)

// NASDAQ OUCH 4.2 Enter Order Message ('O')
struct alignas(1) OuchEnterOrderMsg {
    char     msg_type{'O'};
    uint32_t order_token;        // Unique order token chosen by client
    char     buy_sell_indicator; // 'B' = Buy, 'S' = Sell
    uint32_t shares;             // Big-endian shares
    char     stock[8];           // Stock symbol right-padded with spaces
    uint32_t price;              // Big-endian price (4 decimals)
    uint32_t time_in_force{0};   // 0 = Immediate Or Cancel (IOC), 99998 = Day
    char     firm[4];            // Firm identifier
    char     display{'Y'};       // 'Y' = Displayed, 'N' = Non-displayed
    char     capacity{'P'};      // 'P' = Principal (Proprietary Trading)
    char     intermarket_sweep{'N'}; // 'N' = No, 'Y' = ISO
    uint32_t min_qty{0};         // Minimum acceptable quantity
    char     cross_type{'N'};    // 'N' = Continuous market
};

// NASDAQ OUCH Cancel Order Message ('X')
struct alignas(1) OuchCancelOrderMsg {
    char     msg_type{'X'};
    uint32_t order_token;
    uint32_t shares{0}; // 0 = Cancel all remaining
};

#pragma pack(pop)

class OuchOrderBuilder {
public:
    /**
     * @brief Serialize an Enter Order message directly into outbound packet buffer.
     * Operates in ~2-5 nanoseconds with single-cycle endian swaps.
     */
    ALWAYS_INLINE static size_t build_enter_order(
        uint8_t* RESTRICT dest_buffer,
        uint32_t orderToken,
        bool isBuy,
        std::string_view symbol,
        uint32_t price,
        uint32_t shares,
        const char firm[4] = "EPSL"
    ) noexcept {
        auto* msg = reinterpret_cast<OuchEnterOrderMsg*>(dest_buffer);
        msg->msg_type = 'O';
        msg->order_token = __builtin_bswap32(orderToken);
        msg->buy_sell_indicator = isBuy ? 'B' : 'S';
        msg->shares = __builtin_bswap32(shares);
        
        // Pad symbol with spaces
        std::memset(msg->stock, ' ', 8);
        const size_t symLen = (symbol.size() < 8) ? symbol.size() : 8;
        std::memcpy(msg->stock, symbol.data(), symLen);

        msg->price = __builtin_bswap32(price);
        msg->time_in_force = 0; // IOC for latency arbitrage
        std::memcpy(msg->firm, firm, 4);
        msg->display = 'Y';
        msg->capacity = 'P'; // Proprietary HFT
        msg->intermarket_sweep = 'N';
        msg->min_qty = 0;
        msg->cross_type = 'N';

        return sizeof(OuchEnterOrderMsg);
    }

    /**
     * @brief Serialize a Cancel Order message directly into outbound packet buffer.
     */
    ALWAYS_INLINE static size_t build_cancel_order(
        uint8_t* RESTRICT dest_buffer,
        uint32_t orderToken,
        uint32_t sharesToCancel = 0
    ) noexcept {
        auto* msg = reinterpret_cast<OuchCancelOrderMsg*>(dest_buffer);
        msg->msg_type = 'X';
        msg->order_token = __builtin_bswap32(orderToken);
        msg->shares = __builtin_bswap32(sharesToCancel);
        return sizeof(OuchCancelOrderMsg);
    }
};

} // namespace epsilon::execution
