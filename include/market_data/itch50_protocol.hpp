#pragma once

#include <cstdint>
#include <string_view>

namespace epsilon::md {

#pragma pack(push, 1)

// Common ITCH 5.0 Message Header
struct ItchHeader {
    uint16_t length;        // Big-endian length of the packet payload
    char     msg_type;      // Message Type character (e.g. 'A', 'E', 'X', 'D', 'U')
};

// System Event Message ('S')
struct ItchSystemEventMsg {
    char     msg_type;           // 'S'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];       // 48-bit nanoseconds since midnight
    char     event_code;         // 'O' = Start of Messages, 'S' = Start of System Hours, 'Q' = Start of Market Hours
};

// Add Order Message ('A') - Most frequent hot-path message in US Equities
struct ItchAddOrderMsg {
    char     msg_type;           // 'A'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];       // 48-bit nanoseconds since midnight
    uint64_t order_ref_num;      // Unique order identifier (big-endian)
    char     buy_sell_indicator; // 'B' = Buy, 'S' = Sell
    uint32_t shares;             // Number of shares (big-endian)
    char     stock[8];           // Stock symbol (right-padded with spaces)
    uint32_t price;              // Fixed-point price (4 decimal places, big-endian)
};

// Order Executed Message ('E')
struct ItchOrderExecutedMsg {
    char     msg_type;           // 'E'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];
    uint64_t order_ref_num;
    uint32_t executed_shares;
    uint64_t match_number;
};

// Order Cancel Message ('X')
struct ItchOrderCancelMsg {
    char     msg_type;           // 'X'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];
    uint64_t order_ref_num;
    uint32_t canceled_shares;
};

// Order Delete Message ('D')
struct ItchOrderDeleteMsg {
    char     msg_type;           // 'D'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];
    uint64_t order_ref_num;
};

// Order Replace Message ('U')
struct ItchOrderReplaceMsg {
    char     msg_type;           // 'U'
    uint16_t stock_locate;
    uint16_t tracking_number;
    uint8_t  timestamp[6];
    uint64_t original_order_ref_num;
    uint64_t new_order_ref_num;
    uint32_t shares;
    uint32_t price;
};

#pragma pack(pop)

} // namespace epsilon::md
