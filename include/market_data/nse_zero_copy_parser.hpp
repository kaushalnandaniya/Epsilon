#pragma once

#include <cstdint>
#include "nse_tbt_protocol.hpp"
#include "../core/cpu_sympathy.hpp"

namespace epsilon::nse {

// Normalized internal event for Indian stock market feeds
struct alignas(32) NseMarketUpdate {
    int64_t timestamp_ns;
    int64_t order_id;
    int32_t token;          // NSE Security Token ID
    int32_t price_paise;    // Price in Paise (₹1.00 = 100 paise)
    int32_t quantity;
    char    msg_type;       // 'N' = New, 'M' = Modify, 'X' = Cancel, 'T' = Trade
    bool    is_buy;
};

class NseZeroCopyParser {
public:
    /**
     * @brief Parse raw UDP multicast payload from NSE TBT stream.
     * Because NSE packets are natively Little-Endian, this operation is a pure
     * direct memory load without any byte-swap (bswap) overhead on x86 or Apple Silicon.
     */
    ALWAYS_INLINE static bool parse(const uint8_t* RESTRICT raw_buffer, NseMarketUpdate& RESTRICT out) noexcept {
        const auto* header = reinterpret_cast<const NseTbtHeader*>(raw_buffer);
        out.msg_type = header->msg_type;
        out.timestamp_ns = header->timestamp_ns;

        switch (header->msg_type) {
            case 'N': { // New Order
                const auto* msg = reinterpret_cast<const NseOrderAddMsg*>(raw_buffer);
                out.token       = msg->token;
                out.order_id    = msg->order_id;
                out.is_buy      = (msg->buy_sell == 'B');
                out.price_paise = msg->price_paise;
                out.quantity    = msg->quantity;
                return true;
            }
            case 'M': { // Modify Order
                const auto* msg = reinterpret_cast<const NseOrderModifyMsg*>(raw_buffer);
                out.token       = msg->token;
                out.order_id    = msg->order_id;
                out.is_buy      = (msg->buy_sell == 'B');
                out.price_paise = msg->new_price_paise;
                out.quantity    = msg->new_quantity;
                return true;
            }
            case 'X': { // Cancel Order
                const auto* msg = reinterpret_cast<const NseOrderCancelMsg*>(raw_buffer);
                out.token       = msg->token;
                out.order_id    = msg->order_id;
                out.is_buy      = (msg->buy_sell == 'B');
                out.price_paise = 0;
                out.quantity    = 0;
                return true;
            }
            case 'T': { // Trade Execution
                const auto* msg = reinterpret_cast<const NseTradeMsg*>(raw_buffer);
                out.token       = msg->token;
                out.order_id    = msg->buy_order_id;
                out.is_buy      = true;
                out.price_paise = msg->trade_price_paise;
                out.quantity    = msg->trade_quantity;
                return true;
            }
            default:
                return false;
        }
    }
};

} // namespace epsilon::nse
