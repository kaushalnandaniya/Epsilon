#pragma once

#include <cstdint>
#include "../core/cpu_sympathy.hpp"
#include "../core/branchless.hpp"
#include "../order_book/nse_token_order_book.hpp"

namespace epsilon::nse {

enum SebiRejectReason : uint32_t {
    SEBI_REJECT_NONE             = 0,
    SEBI_KILL_SWITCH_ACTIVE      = 1 << 0,
    SEBI_EXCEEDS_FREEZE_QTY      = 1 << 1,
    SEBI_EXCEEDS_MAX_ORDER_VALUE = 1 << 2,
    SEBI_CIRCUIT_LIMIT_BREACH    = 1 << 3,
    SEBI_OTR_RATIO_EXCEEDED      = 1 << 4,
    SEBI_POSITION_LIMIT_BREACH   = 1 << 5
};

struct alignas(32) SebiRiskLimits {
    int32_t  max_order_qty{1800};                  // Max single order freeze limit (e.g. 1800 for NIFTY)
    int64_t  max_order_value_paise{10'000'000'00ULL}; // Max ₹1 Crore per single order in paise
    uint32_t max_otr_ratio{100};                   // SEBI Order-to-Trade Ratio penalty ceiling (e.g. 100:1)
    int64_t  max_net_position_qty{25'000};         // Max open contracts
};

/**
 * @brief Branchless SEBI & Exchange Pre-Trade Risk Engine for Indian Markets.
 * Enforces SEBI Order-to-Trade Ratio (OTR), circuit limits, freeze quantities, and notional ceilings.
 */
class alignas(CACHE_LINE_SIZE) SebiRiskEngine {
private:
    SebiRiskLimits m_limits;
    int64_t        m_totalOrdersPlaced{0};
    int64_t        m_totalTradesExecuted{0};
    int64_t        m_currentPositionQty{0};
    bool           m_killSwitchActive{false};

public:
    explicit SebiRiskEngine(const SebiRiskLimits& limits = SebiRiskLimits{}) noexcept
        : m_limits(limits) {}

    ALWAYS_INLINE void set_kill_switch(bool active) noexcept {
        m_killSwitchActive = active;
    }

    ALWAYS_INLINE void record_trade_fill(int32_t fillQty) noexcept {
        m_totalTradesExecuted++;
        m_currentPositionQty += fillQty;
    }

    [[nodiscard]] ALWAYS_INLINE int64_t get_orders_placed() const noexcept { return m_totalOrdersPlaced; }
    [[nodiscard]] ALWAYS_INLINE int64_t get_trades_executed() const noexcept { return m_totalTradesExecuted; }
    [[nodiscard]] ALWAYS_INLINE int64_t get_current_position() const noexcept { return m_currentPositionQty; }

    /**
     * @brief Real-time SEBI Order-to-Trade Ratio (OTR) calculation.
     */
    [[nodiscard]] ALWAYS_INLINE double get_current_otr() const noexcept {
        if (m_totalTradesExecuted == 0) return static_cast<double>(m_totalOrdersPlaced);
        return static_cast<double>(m_totalOrdersPlaced) / static_cast<double>(m_totalTradesExecuted);
    }

    /**
     * @brief Validate outbound order against SEBI & NSE pre-trade compliance in ~2-4 nanoseconds.
     */
    [[nodiscard]] ALWAYS_INLINE bool validate_order(
        [[maybe_unused]] int32_t token,
        bool isBuy,
        int32_t pricePaise,
        int32_t qty,
        int32_t lowerCircuitPaise,
        int32_t upperCircuitPaise,
        uint32_t& RESTRICT outReason
    ) noexcept {
        outReason = SebiRejectReason::SEBI_REJECT_NONE;

        // 1. Kill Switch
        const bool okKillSwitch = !m_killSwitchActive;

        // 2. Quantity Freeze Limit Check
        const bool okQty = (qty > 0) & (qty <= m_limits.max_order_qty);

        // 3. Maximum Order Value Check (₹1 Crore ceiling)
        const int64_t orderValuePaise = static_cast<int64_t>(pricePaise) * qty;
        const bool okValue = (orderValuePaise <= m_limits.max_order_value_paise);

        // 4. Operating Range / Circuit Band Check (DPR)
        const bool okCircuit = (pricePaise >= lowerCircuitPaise) & (pricePaise <= upperCircuitPaise);

        // 5. SEBI Order-to-Trade Ratio (OTR) Governor
        const int64_t currentOtr = (m_totalTradesExecuted > 0) 
            ? (m_totalOrdersPlaced / m_totalTradesExecuted) 
            : m_totalOrdersPlaced;
        const bool okOtr = (currentOtr <= m_limits.max_otr_ratio);

        // 6. Net Position Limit Check
        const int64_t projectedPos = isBuy ? (m_currentPositionQty + qty) : (m_currentPositionQty - qty);
        const bool okPos = (projectedPos >= -m_limits.max_net_position_qty) & 
                           (projectedPos <=  m_limits.max_net_position_qty);

        // Aggregate All Checks Branchlessly
        const bool allPassed = okKillSwitch & okQty & okValue & okCircuit & okOtr & okPos;

        if (LIKELY(allPassed)) {
            m_totalOrdersPlaced++;
            return true;
        }

        // Branchless Rejection Reason Encoding
        outReason |= core::branchless_select(!okKillSwitch, static_cast<uint32_t>(SEBI_KILL_SWITCH_ACTIVE), 0u);
        outReason |= core::branchless_select(!okQty, static_cast<uint32_t>(SEBI_EXCEEDS_FREEZE_QTY), 0u);
        outReason |= core::branchless_select(!okValue, static_cast<uint32_t>(SEBI_EXCEEDS_MAX_ORDER_VALUE), 0u);
        outReason |= core::branchless_select(!okCircuit, static_cast<uint32_t>(SEBI_CIRCUIT_LIMIT_BREACH), 0u);
        outReason |= core::branchless_select(!okOtr, static_cast<uint32_t>(SEBI_OTR_RATIO_EXCEEDED), 0u);
        outReason |= core::branchless_select(!okPos, static_cast<uint32_t>(SEBI_POSITION_LIMIT_BREACH), 0u);

        return false;
    }
};

} // namespace epsilon::nse
