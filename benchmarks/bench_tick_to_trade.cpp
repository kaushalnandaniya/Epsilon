#include <iostream>
#include <vector>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include "market_data/zero_copy_parser.hpp"
#include "order_book/flat_order_book.hpp"
#include "execution/risk_engine.hpp"
#include "execution/ouch_order_builder.hpp"
#include "core/cpu_sympathy.hpp"

using namespace epsilon;

void create_synthetic_itch_add_order(
    uint8_t* RESTRICT buffer,
    uint16_t stockLocate,
    uint64_t timestampNs,
    uint64_t orderRefNum,
    char side,
    uint32_t shares,
    const char stock[8],
    uint32_t price
) {
    auto* msg = reinterpret_cast<md::ItchAddOrderMsg*>(buffer);
    msg->msg_type = 'A';
    msg->stock_locate = __builtin_bswap16(stockLocate);
    msg->tracking_number = 0;
    
    // 48-bit timestamp
    msg->timestamp[0] = static_cast<uint8_t>(timestampNs >> 40);
    msg->timestamp[1] = static_cast<uint8_t>(timestampNs >> 32);
    msg->timestamp[2] = static_cast<uint8_t>(timestampNs >> 24);
    msg->timestamp[3] = static_cast<uint8_t>(timestampNs >> 16);
    msg->timestamp[4] = static_cast<uint8_t>(timestampNs >> 8);
    msg->timestamp[5] = static_cast<uint8_t>(timestampNs);

    msg->order_ref_num = __builtin_bswap64(orderRefNum);
    msg->buy_sell_indicator = side;
    msg->shares = __builtin_bswap32(shares);
    std::memcpy(msg->stock, stock, 8);
    msg->price = __builtin_bswap32(price);
}

int main() {
    std::cout << "================================================================================\n";
    std::cout << "  EPSILON-NANOENGINE: End-to-End Tick-to-Trade Pipeline Benchmark\n";
    std::cout << "  Pipeline: NIC Packet Rx -> Zero-Copy ITCH -> L1 LOB -> Risk -> OUCH Order Tx\n";
    std::cout << "================================================================================\n\n";

    constexpr size_t NUM_TICKS = 2'000'000;
    constexpr size_t WARMUP    = 50'000;

    book::FlatOrderBook<1024, 4096> orderBook;
    orderBook.clear(10000); // $100.00 base

    risk::RiskEngine riskEngine;
    alignas(64) uint8_t rawPacketBuffer[sizeof(md::ItchAddOrderMsg)];
    alignas(64) uint8_t outboundTxBuffer[sizeof(execution::OuchEnterOrderMsg)];

    create_synthetic_itch_add_order(
        rawPacketBuffer,
        1,
        1234567890ULL,
        1001,
        'B',
        500,
        "AAPL    ",
        10050
    );

    // Warm-up cache and branch predictors
    for (size_t i = 0; i < WARMUP; ++i) {
        md::MarketDataUpdate update{};
        md::ZeroCopyItchParser::parse(rawPacketBuffer, update);
        orderBook.process_update(update);
        auto bbo = orderBook.get_bbo();
        uint32_t rejectReason = 0;
        if (riskEngine.validate_order(true, 10050, 100, bbo, rejectReason)) {
            execution::OuchOrderBuilder::build_enter_order(
                outboundTxBuffer,
                static_cast<uint32_t>(i),
                true,
                "AAPL",
                10050,
                100
            );
        }
    }
    orderBook.clear(10000);

    uint32_t orderTokenSeq = 1;
    size_t executedOrders = 0;

    // Measure overall batch throughput
    uint64_t tBatchStart = core::get_nanoseconds();

    for (size_t i = 0; i < NUM_TICKS; ++i) {
        const bool isBuy = (i % 2 == 0);
        const uint32_t tickPrice = 10000 + (static_cast<uint32_t>(i) % 200);
        reinterpret_cast<md::ItchAddOrderMsg*>(rawPacketBuffer)->price = __builtin_bswap32(tickPrice);
        reinterpret_cast<md::ItchAddOrderMsg*>(rawPacketBuffer)->buy_sell_indicator = isBuy ? 'B' : 'S';
        reinterpret_cast<md::ItchAddOrderMsg*>(rawPacketBuffer)->order_ref_num = __builtin_bswap64(i + 1);

        // 1. Zero-Copy Binary ITCH Parsing in Registers
        md::MarketDataUpdate update{};
        md::ZeroCopyItchParser::parse(rawPacketBuffer, update);

        // 2. L1-Resident Order Book Update
        orderBook.process_update(update);

        // 3. Instantaneous Top-Of-Book Snapshot
        const book::BBO bbo = orderBook.get_bbo();

        // 4. Alpha Trading Logic
        const bool signalTrigger = (bbo.spread() >= 2);
        const uint32_t targetPrice = isBuy ? (bbo.bid_price + 1) : (bbo.ask_price - 1);
        const uint32_t targetQty   = 100;

        // 5. Branchless Pre-Trade Risk Validation
        uint32_t rejectReason = 0;
        const bool approved = signalTrigger & riskEngine.validate_order(
            isBuy, targetPrice, targetQty, bbo, rejectReason
        );

        // 6. Direct Binary OUCH Order Serialization into NIC Outbound DMA Buffer
        if (approved) {
            execution::OuchOrderBuilder::build_enter_order(
                outboundTxBuffer,
                orderTokenSeq++,
                isBuy,
                "AAPL",
                targetPrice,
                targetQty
            );
            executedOrders++;
        }
    }

    uint64_t tBatchEnd = core::get_nanoseconds();
    double totalSeconds = static_cast<double>(tBatchEnd - tBatchStart) / 1e9;
    double avgLatencyNs = (static_cast<double>(tBatchEnd - tBatchStart) / NUM_TICKS);
    double mops = (NUM_TICKS / totalSeconds) / 1e6;

    std::cout << "Pipeline Performance Summary (" << NUM_TICKS << " market events processed):\n";
    std::cout << "  --------------------------------------------------\n";
    std::cout << "  Total Execution Time:    " << std::fixed << std::setprecision(3) << (totalSeconds * 1000.0) << " ms\n";
    std::cout << "  Full Pipeline Throughput:" << std::fixed << std::setprecision(2) << mops << " Million ticks/sec\n";
    std::cout << "  Average Tick-to-Trade:   " << std::fixed << std::setprecision(2) << avgLatencyNs << " nanoseconds / tick\n";
    std::cout << "  Total Orders Generated:  " << executedOrders << "\n";
    std::cout << "  --------------------------------------------------\n";

    std::cout << "\n================================================================================\n";
    return 0;
}
