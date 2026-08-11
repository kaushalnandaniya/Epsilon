CXX := clang++
CXXFLAGS := -std=c++20 -O3 -march=native -flto -Wall -Wextra -Wpedantic -fno-rtti -fno-exceptions -fomit-frame-pointer -fstrict-aliasing -Iinclude
LDFLAGS := -flto -lpthread

BUILD_DIR := build
BINARIES := $(BUILD_DIR)/epsilon_engine \
            $(BUILD_DIR)/bench_orderbook \
            $(BUILD_DIR)/bench_spsc_queue \
            $(BUILD_DIR)/bench_tick_to_trade \
            $(BUILD_DIR)/bench_nse_tick_to_trade

.PHONY: all clean run bench bench-nse

all: $(BUILD_DIR) $(BINARIES)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/epsilon_engine: src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/bench_orderbook: benchmarks/bench_orderbook.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/bench_spsc_queue: benchmarks/bench_spsc_queue.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/bench_tick_to_trade: benchmarks/bench_tick_to_trade.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/bench_nse_tick_to_trade: benchmarks/bench_nse_tick_to_trade.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

run: all
	@./$(BUILD_DIR)/epsilon_engine

bench: all
	@echo "\n>>> RUNNING LIMIT ORDER BOOK BENCHMARK <<<"
	@./$(BUILD_DIR)/bench_orderbook
	@echo "\n>>> RUNNING SPSC QUEUE BENCHMARK <<<"
	@./$(BUILD_DIR)/bench_spsc_queue
	@echo "\n>>> RUNNING FULL NASDAQ TICK-TO-TRADE BENCHMARK <<<"
	@./$(BUILD_DIR)/bench_tick_to_trade
	@echo "\n>>> RUNNING FULL NSE (INDIAN MARKET) TICK-TO-TRADE BENCHMARK <<<"
	@./$(BUILD_DIR)/bench_nse_tick_to_trade

bench-nse: all
	@./$(BUILD_DIR)/bench_nse_tick_to_trade

clean:
	rm -rf $(BUILD_DIR)
