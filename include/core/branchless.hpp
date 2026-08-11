#pragma once

#include <cstdint>
#include <type_traits>
#include "cpu_sympathy.hpp"

namespace epsilon::core {

/**
 * @brief Branchless conditional select: returns (condition ? if_true : if_false)
 * Maps directly to conditional move instructions (`cmov` on x86, `csel` on ARM64).
 */
template <typename T>
ALWAYS_INLINE constexpr T branchless_select(bool condition, T if_true, T if_false) noexcept {
    return condition ? if_true : if_false;
}

/**
 * @brief Branchless minimum for integer types.
 */
template <typename T>
    requires std::is_integral_v<T>
ALWAYS_INLINE constexpr T branchless_min(T a, T b) noexcept {
    return (a < b) ? a : b;
}

/**
 * @brief Branchless maximum for integer types.
 */
template <typename T>
    requires std::is_integral_v<T>
ALWAYS_INLINE constexpr T branchless_max(T a, T b) noexcept {
    return (a > b) ? a : b;
}

/**
 * @brief Branchless clamp value within [low, high].
 */
template <typename T>
    requires std::is_integral_v<T>
ALWAYS_INLINE constexpr T branchless_clamp(T val, T low, T high) noexcept {
    return branchless_min(branchless_max(val, low), high);
}

/**
 * @brief Branchless absolute difference between two unsigned integers.
 */
template <typename T>
    requires std::is_unsigned_v<T>
ALWAYS_INLINE constexpr T branchless_abs_diff(T a, T b) noexcept {
    return (a > b) ? (a - b) : (b - a);
}

/**
 * @brief Branchless range check: (val >= low && val <= high)
 */
template <typename T>
    requires std::is_unsigned_v<T>
ALWAYS_INLINE constexpr bool branchless_in_range(T val, T low, T high) noexcept {
    return (val - low) <= (high - low);
}

} // namespace epsilon::core
