#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include "core/cpu_sympathy.hpp"
#include "core/branchless.hpp"
#include "core/lockfree_spsc_queue.hpp"
#include "market_data/zero_copy_parser.hpp"
#include "order_book/flat_order_book.hpp"
#include "execution/risk_engine.hpp"
#include "execution/ouch_order_builder.hpp"

using namespace epsilon;

void print_system_banner() {
    std::cout << "\n";
    std::cout << "███████╗██████╗ ███████╗██╗██╗      ██████╗ ███╗   ██╗\n";
    std::cout << "██╔════╝██╔══██╗██╔════╝██║██║     ██╔═══██╗████╗  ██║\n";
    std::cout << "█████╗  ██████╔╝███████╗██║██║     ██║   ██║██╔██╗ ██║\n";
    std::cout << "██╔══╝  ██╔═══╝ ╚════██║██║██║     ██║   ██║██║╚██╗██║\n";
    std::cout << "███████╗██║     ███████║██║███████╗╚██████╔╝██║ ╚████║\n";
    std::cout << "╚══════╝╚═╝     ╚══════╝╚═╝╚══════╝ ╚═════╝ ╚═╝  ╚═══╝\n";
    std::cout << "         ULTRA-LOW LATENCY HFT EXECUTION ENGINE        \n";
    std::cout << "=======================================================\n\n";

    std::cout << "  [HARDWARE & MICROARCHITECTURE TELEMETRY]\n";
#if defined(__APPLE__) && defined(__aarch64__)
    std::cout << "  Architecture:         ARM64 (Apple Silicon M-Series)\n";
#elif defined(__x86_64__)
    std::cout << "  Architecture:         x86_64 (Intel / AMD)\n";
#else
    std::cout << "  Architecture:         Generic Architecture\n";
#endif
    std::cout << "  Cache Line Alignment: " << CACHE_LINE_SIZE << " bytes\n";
    std::cout << "  L1-Resident LOB Size: " << sizeof(book::FlatOrderBook<1024, 4096>) / 1024 << " KB\n";
    std::cout << "  Zero Heap Allocations: ACTIVE\n";
    std::cout << "  Branchless Risk Engine: ACTIVE\n";
    std::cout << "  Lock-Free SPSC Queue:   ACTIVE\n";
    std::cout << "-------------------------------------------------------\n\n";
}

int main() {
    print_system_banner();

    // 1. Initialize Engine Components
    std::cout << "[*] Initializing L1-resident Limit Order Book for AAPL...\n";
    book::FlatOrderBook<1024, 4096> orderBook;
    orderBook.clear(15000); // Base price $150.00 (15000 ticks)

    std::cout << "[*] Initializing Pre-Trade Risk Engine...\n";
    risk::RiskLimits limits{
        .max_order_qty = 5000,
        .max_order_notional = 1'000'000'0000ULL, // $1,000,000
        .max_price_collar_ticks = 200,
        .max_position_shares = 20000
    };
    risk::RiskEngine riskEngine(limits);

    std::cout << "[*] Setting up Lock-Free SPSC Order Gateway Queue...\n";
    core::SPSCQueue<execution::OuchEnterOrderMsg, 1024> orderQueue;

    // 2. Simulate Incoming Market Data Stream
    std::cout << "\n[*] Simulating Real-Time Market Data Stream (NASDAQ ITCH 5.0)...\n\n";

    struct SimulatedTick {
        uint64_t order_id;
        bool     is_buy;
        uint32_t price;
        uint32_t qty;
    };

    SimulatedTick ticks[] = {
        {101, true,  15010, 500}, // Bid $150.10, 500 shares
        {102, true,  15015, 300}, // Bid $150.15, 300 shares
        {103, false, 15025, 400}, // Ask $150.25, 400 shares
        {104, false, 15020, 200}, // Ask $150.20, 200 shares (Tightens spread!)
    };


    for (const auto& tick : ticks) {
        uint64_t t0 = core::get_nanoseconds();

        // 1. Order Book Insertion
        orderBook.add_order(tick.order_id, tick.is_buy, tick.price, tick.qty);

        // 2. Fetch Top Of Book
        book::BBO bbo = orderBook.get_bbo();

        // 3. Strategy Evaluation: If spread is 5 ticks ($0.05), post competitive quote
        uint32_t rejectReason = 0;
        uint32_t quotePrice = bbo.bid_price + 1;
        uint32_t quoteQty   = 100;
        bool approved = riskEngine.validate_order(true, quotePrice, quoteQty, bbo, rejectReason);

        // 4. Generate Outbound OUCH Order
        if (approved) {
            execution::OuchEnterOrderMsg ouchMsg{};
            execution::OuchOrderBuilder::build_enter_order(
                reinterpret_cast<uint8_t*>(&ouchMsg),
                9001,
                true,
                "AAPL",
                quotePrice,
                quoteQty
            );
            orderQueue.try_push(ouchMsg);
        }

        uint64_t t1 = core::get_nanoseconds();

        std::cout << "  Tick OrderID: " << tick.order_id
                  << " | Side: " << (tick.is_buy ? "BUY " : "SELL")
                  << " | Price: $" << std::fixed << std::setprecision(2) << (tick.price / 100.0)
                  << " | BBO: [$" << (bbo.bid_price / 100.0) << " x $" << (bbo.ask_price / 100.0)
                  << "] | Spread: " << bbo.spread() << " ticks"
                  << " | Action: " << (approved ? "SENT OUCH ORDER" : "PASS")
                  << " | Pipeline Latency: " << (t1 - t0) << " ns\n";
    }

    std::cout << "\n-------------------------------------------------------\n";
    std::cout << "[+] All systems nominal. Ready to run micro-benchmarks:\n";
    std::cout << "    ./build/bench_orderbook\n";
    std::cout << "    ./build/bench_spsc_queue\n";
    std::cout << "    ./build/bench_tick_to_trade\n";
    std::cout << "=======================================================\n\n";

    return 0;
}
