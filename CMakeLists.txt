cmake_minimum_required(VERSION 3.20)
project(EpsilonNanoEngine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# High-performance compiler optimization flags
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
    add_compile_options(
        -O3
        -march=native
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
        -fno-rtti
        -fno-exceptions
        -fno-omit-frame-pointer
    )
    # Enable Link-Time Optimization (LTO) in Release mode if supported
    include(CheckIPOSupported)
    check_ipo_supported(RESULT lto_supported OUTPUT error)
    if(lto_supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
endif()

include_directories(include)

# Main Executable
add_executable(epsilon_engine src/main.cpp)

# Benchmarks
add_executable(bench_orderbook benchmarks/bench_orderbook.cpp)
add_executable(bench_spsc_queue benchmarks/bench_spsc_queue.cpp)
add_executable(bench_tick_to_trade benchmarks/bench_tick_to_trade.cpp)
add_executable(bench_nse_tick_to_trade benchmarks/bench_nse_tick_to_trade.cpp)

# Multi-threading library for lock-free benchmarks
find_package(Threads REQUIRED)
target_link_libraries(bench_spsc_queue PRIVATE Threads::Threads)
target_link_libraries(bench_tick_to_trade PRIVATE Threads::Threads)
target_link_libraries(bench_nse_tick_to_trade PRIVATE Threads::Threads)
target_link_libraries(epsilon_engine PRIVATE Threads::Threads)
