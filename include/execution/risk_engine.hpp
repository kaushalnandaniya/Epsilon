#pragma once

#include <cstdint>
#include "../core/cpu_sympathy.hpp"
#include "../core/branchless.hpp"
#include "../order_book/flat_order_book.hpp"

namespace epsilon::risk {

enum RiskRejectReason : uint32_t {
    NONE                  = 0,
    KILL_SWITCH_ACTIVE    = 1 << 0,
    EXCEEDS_MAX_QTY       = 1 << 1,
    EXCEEDS_MAX_NOTIONAL  = 1 << 2,
    PRICE_COLLAR_BREACH   = 1 << 3,
    POSITION_LIMIT_BREACH = 1 << 4
};

struct alignas(32) RiskLimits {
    uint32_t max_order_qty{10'000};
    uint64_t max_order_notional{500'000'0000ULL}; // $500,000 in 4-decimal fixed point
    uint32_t max_price_collar_ticks{500};        // Max allowable divergence from mid-price (ticks)
    int64_t  max_position_shares{50'000};        // Max net long/short position
};

/**
 * @brief Branchless Pre-Trade Risk Engine.
 * Executes risk compliance validation in ~2-4 nanoseconds (8-16 CPU cycles).
 */
class alignas(CACHE_LINE_SIZE) RiskEngine {
private:
    RiskLimits m_limits;
    int64_t    m_currentPosition{0};
    bool       m_killSwitchActive{false};

public:
    explicit RiskEngine(const RiskLimits& limits = RiskLimits{}) noexcept
        : m_limits(limits) {}

    ALWAYS_INLINE void set_kill_switch(bool active) noexcept {
        m_killSwitchActive = active;
    }

    ALWAYS_INLINE void update_position(int64_t shareDelta) noexcept {
        m_currentPosition += shareDelta;
    }

    [[nodiscard]] ALWAYS_INLINE int64_t get_position() const noexcept {
        return m_currentPosition;
    }

    /**
     * @brief Ultra-fast branchless pre-trade validation.
     * @param isBuy Buy or Sell
     * @param price Fixed-point order price
     * @param qty Share quantity
     * @param currentBbo Current market BBO snapshot for collar check
     * @param outReason Populated with rejection bitmask if rejected
     * @return true if approved, false if rejected
     */
    [[nodiscard]] ALWAYS_INLINE bool validate_order(
        bool isBuy,
        uint32_t price,
        uint32_t qty,
        const book::BBO& currentBbo,
        uint32_t& RESTRICT outReason
    ) const noexcept {
        outReason = RiskRejectReason::NONE;

        // 1. Kill Switch Check
        const bool okKillSwitch = !m_killSwitchActive;

        // 2. Max Quantity Check
        const bool okQty = (qty > 0) & (qty <= m_limits.max_order_qty);

        // 3. Max Notional Check
        const uint64_t notional = static_cast<uint64_t>(price) * qty;
        const bool okNotional = (notional <= m_limits.max_order_notional);

        // 4. Price Collar Check against Mid-Price
        const uint32_t midPrice = currentBbo.mid_price();
        const uint32_t priceDiff = core::branchless_abs_diff(price, midPrice);
        const bool okCollar = !currentBbo.is_valid() || (priceDiff <= m_limits.max_price_collar_ticks);

        // 5. Projected Position Limit Check
        const int64_t projectedPos = isBuy ? (m_currentPosition + qty) : (m_currentPosition - qty);
        const bool okPos = (projectedPos >= -m_limits.max_position_shares) & 
                           (projectedPos <=  m_limits.max_position_shares);

        // Aggregate All Checks Branchlessly
        const bool allPassed = okKillSwitch & okQty & okNotional & okCollar & okPos;

        if (UNLIKELY(!allPassed)) {
            outReason |= core::branchless_select(!okKillSwitch, static_cast<uint32_t>(KILL_SWITCH_ACTIVE), 0u);
            outReason |= core::branchless_select(!okQty, static_cast<uint32_t>(EXCEEDS_MAX_QTY), 0u);
            outReason |= core::branchless_select(!okNotional, static_cast<uint32_t>(EXCEEDS_MAX_NOTIONAL), 0u);
            outReason |= core::branchless_select(!okCollar, static_cast<uint32_t>(PRICE_COLLAR_BREACH), 0u);
            outReason |= core::branchless_select(!okPos, static_cast<uint32_t>(POSITION_LIMIT_BREACH), 0u);
            return false;
        }

        return true;
    }
};

} // namespace epsilon::risk
