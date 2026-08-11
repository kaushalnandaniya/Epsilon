#pragma once

#include <cstdint>

namespace epsilon::nse {

#pragma pack(push, 2)

/**
 * @brief Common NSE TBT Multicast Packet Header.
 * NSE uses Little-Endian integers throughout (Native to x86_64 and ARM64).
 */
struct NseTbtHeader {
    int16_t  msg_length;      // Total message length in bytes
    int32_t  seq_number;      // Packet sequence number per multicast stream
    char     msg_type;        // 'N' = New Order, 'M' = Modify, 'X' = Cancel, 'T' = Trade
    int64_t  timestamp_ns;    // Nanoseconds timestamp from NSE Exchange Matching Engine
};

/**
 * @brief NSE Order Add / New Order Message ('N')
 */
struct NseOrderAddMsg {
    NseTbtHeader header;
    int32_t      token;          // NSE Security Token (e.g. 2885 for RELIANCE, NIFTY strikes)
    int64_t      order_id;       // Unique Exchange Order ID
    char         buy_sell;       // 'B' = Buy (1), 'S' = Sell (2)
    int32_t      price_paise;    // Price in Paise (e.g. 250050 = ₹2,500.50)
    int32_t      quantity;       // Number of shares / contracts
};

/**
 * @brief NSE Order Modify Message ('M')
 */
struct NseOrderModifyMsg {
    NseTbtHeader header;
    int32_t      token;
    int64_t      order_id;
    char         buy_sell;
    int32_t      new_price_paise;
    int32_t      new_quantity;
};

/**
 * @brief NSE Order Cancel Message ('X')
 */
struct NseOrderCancelMsg {
    NseTbtHeader header;
    int32_t      token;
    int64_t      order_id;
    char         buy_sell;
};

/**
 * @brief NSE Trade Confirmation Message ('T')
 */
struct NseTradeMsg {
    NseTbtHeader header;
    int32_t      token;
    int64_t      buy_order_id;
    int64_t      sell_order_id;
    int32_t      trade_price_paise;
    int32_t      trade_quantity;
};

#pragma pack(pop)

} // namespace epsilon::nse
