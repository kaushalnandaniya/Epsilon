#include <iostream>
#include <thread>
#include <atomic>
#include <vector>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include "core/lockfree_spsc_queue.hpp"
#include "core/cpu_sympathy.hpp"

using namespace epsilon;

struct QueueMsg {
    uint64_t timestamp_ns;
    uint64_t seq_num;
    uint32_t payload;
};

int main() {
    std::cout << "================================================================================\n";
    std::cout << "  EPSILON-NANOENGINE: Lock-Free SPSC Ring Buffer Benchmark\n";
    std::cout << "  Thread-to-Thread Interconnect | Cache-Line Isolation: " << CACHE_LINE_SIZE << " bytes\n";
    std::cout << "================================================================================\n\n";

    constexpr size_t NUM_MESSAGES = 2'000'000;
    static core::SPSCQueue<QueueMsg, 65536> queue;

    std::vector<uint64_t> latencies;
    latencies.reserve(NUM_MESSAGES);

    std::atomic<bool> startFlag{false};
    std::atomic<bool> producerDone{false};

    // Consumer Thread
    std::thread consumer([&]() {
        while (!startFlag.load(std::memory_order_acquire)) {
            core::cpu_pause();
        }

        QueueMsg msg{};
        size_t received = 0;

        while (received < NUM_MESSAGES) {
            if (queue.try_pop(msg)) {
                uint64_t now = core::get_nanoseconds();
                if (now >= msg.timestamp_ns) {
                    latencies.push_back(now - msg.timestamp_ns);
                } else {
                    latencies.push_back(0);
                }
                received++;
            } else {
                core::cpu_pause();
            }
        }
    });

    // Producer Thread
    std::thread producer([&]() {
        while (!startFlag.load(std::memory_order_acquire)) {
            core::cpu_pause();
        }

        uint64_t tStart = core::get_nanoseconds();

        for (size_t i = 0; i < NUM_MESSAGES; ++i) {
            QueueMsg msg{
                .timestamp_ns = core::get_nanoseconds(),
                .seq_num = i,
                .payload = static_cast<uint32_t>(i * 3)
            };

            while (!queue.try_push(msg)) {
                core::cpu_pause();
            }
        }

        producerDone.store(true, std::memory_order_release);
        uint64_t tEnd = core::get_nanoseconds();
        double totalSeconds = (tEnd - tStart) / 1e9;
        double mps = (NUM_MESSAGES / totalSeconds) / 1e6;

        std::cout << "Producer Throughput: " << std::fixed << std::setprecision(2)
                  << mps << " Million msgs/sec ("
                  << (NUM_MESSAGES / totalSeconds) << " msgs/sec)\n";
    });

    // Launch both threads simultaneously
    startFlag.store(true, std::memory_order_release);

    producer.join();
    consumer.join();

    // Calculate latency distribution
    std::sort(latencies.begin(), latencies.end());
    double sum = std::accumulate(latencies.begin(), latencies.end(), 0.0);
    size_t n = latencies.size();

    std::cout << "\nCross-Core Queue Latency Distribution (" << n << " samples):\n";
    std::cout << "  Min:   " << latencies.front() << " ns\n";
    std::cout << "  Mean:  " << std::fixed << std::setprecision(2) << (sum / n) << " ns\n";
    std::cout << "  p50:   " << latencies[static_cast<size_t>(n * 0.50)] << " ns\n";
    std::cout << "  p90:   " << latencies[static_cast<size_t>(n * 0.90)] << " ns\n";
    std::cout << "  p99:   " << latencies[static_cast<size_t>(n * 0.99)] << " ns\n";
    std::cout << "  p99.9: " << latencies[static_cast<size_t>(n * 0.999)] << " ns\n";
    std::cout << "  Max:   " << latencies.back() << " ns\n";

    std::cout << "\n================================================================================\n";
    return 0;
}
