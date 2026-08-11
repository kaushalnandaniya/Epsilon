#include <iostream>
#include <vector>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include "order_book/flat_order_book.hpp"
#include "core/cpu_sympathy.hpp"

using namespace epsilon;

int main() {
    std::cout << "================================================================================\n";
    std::cout << "  EPSILON-NANOENGINE: L1-Resident Limit Order Book Micro-Benchmark\n";
    std::cout << "  Cache Line Alignment: " << CACHE_LINE_SIZE << " bytes | Zero Heap Allocations\n";
    std::cout << "================================================================================\n\n";

    constexpr size_t BENCH_ITERS  = 1'000'000;
    constexpr size_t WARMUP_ITERS = 50'000;

    book::FlatOrderBook<1024, 4096> orderBook;
    orderBook.clear(10000); // Base price $100.00 (10000 ticks)

    // Warm-up cache hierarchy
    for (size_t i = 0; i < WARMUP_ITERS; ++i) {
        orderBook.add_order(i + 1, (i % 2 == 0), 10000 + (i % 500), 100);
        orderBook.reduce_order(i + 1, 100);
    }
    orderBook.clear(10000);

    // 1. Batch Benchmark: Add Order (L1 Cache Update)
    uint64_t tAddStart = core::get_nanoseconds();
    for (size_t i = 0; i < BENCH_ITERS; ++i) {
        const uint64_t orderId = i + 1;
        const bool isBuy = (i % 2 == 0);
        const uint32_t price = 10000 + (i % 400);
        const uint32_t qty = 100;
        orderBook.add_order(orderId, isBuy, price, qty);
    }
    uint64_t tAddEnd = core::get_nanoseconds();
    double addAvgNs = static_cast<double>(tAddEnd - tAddStart) / BENCH_ITERS;
    double addMops = (BENCH_ITERS / ((tAddEnd - tAddStart) / 1e9)) / 1e6;

    // 2. Batch Benchmark: BBO Snapshot Lookup
    volatile uint32_t dummy = 0;
    uint64_t tBboStart = core::get_nanoseconds();
    for (size_t i = 0; i < BENCH_ITERS; ++i) {
        auto bbo = orderBook.get_bbo();
        dummy += bbo.bid_price;
    }
    uint64_t tBboEnd = core::get_nanoseconds();
    double bboAvgNs = static_cast<double>(tBboEnd - tBboStart) / BENCH_ITERS;
    double bboMops = (BENCH_ITERS / ((tBboEnd - tBboStart) / 1e9)) / 1e6;

    // 3. Batch Benchmark: Reduce / Cancel Order
    uint64_t tRedStart = core::get_nanoseconds();
    for (size_t i = 0; i < BENCH_ITERS; ++i) {
        const uint64_t orderId = i + 1;
        orderBook.reduce_order(orderId, 100);
    }
    uint64_t tRedEnd = core::get_nanoseconds();
    double redAvgNs = static_cast<double>(tRedEnd - tRedStart) / BENCH_ITERS;
    double redMops = (BENCH_ITERS / ((tRedEnd - tRedStart) / 1e9)) / 1e6;

    std::cout << std::left << std::setw(28) << "Operation"
              << " | " << std::setw(16) << "Avg Latency (ns)"
              << " | " << std::setw(20) << "Throughput (MOps/s)" << "\n";
    std::cout << "-----------------------------+------------------+---------------------\n";
    std::cout << std::left << std::setw(28) << "Add Order (L1 LOB Insert)"
              << " | " << std::setw(13) << std::fixed << std::setprecision(2) << addAvgNs << " ns"
              << " | " << std::setw(15) << std::fixed << std::setprecision(2) << addMops << " M ops/s\n";
    std::cout << std::left << std::setw(28) << "BBO Top-Of-Book Lookup"
              << " | " << std::setw(13) << std::fixed << std::setprecision(2) << bboAvgNs << " ns"
              << " | " << std::setw(15) << std::fixed << std::setprecision(2) << bboMops << " M ops/s\n";
    std::cout << std::left << std::setw(28) << "Cancel / Reduce Order"
              << " | " << std::setw(13) << std::fixed << std::setprecision(2) << redAvgNs << " ns"
              << " | " << std::setw(15) << std::fixed << std::setprecision(2) << redMops << " M ops/s\n";

    std::cout << "\n================================================================================\n";
    return 0;
}
