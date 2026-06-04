#pragma once

#include <cstddef>
#include <cstdint>

#include "cxarb/arbitrage/opportunity.hpp"
#include "cxarb/concurrency/cache_line.hpp"
#include "cxarb/orderbook/nbbo.hpp"
#include "cxarb/telemetry/atomic_metrics.hpp"

namespace cxarb::arbitrage {

struct ArbitrageConfig {
    /// Minimum edge in IEX price units (4 implied decimals, e.g. 100 = $0.01).
    std::int64_t min_edge_raw{0};
    std::uint32_t min_size{1};
    /// Synthetic baseline shift for demo/backtest (applied at compare time).
    std::int64_t baseline_bid_offset_raw{0};
    std::int64_t baseline_ask_offset_raw{0};
};

inline constexpr std::size_t kMaxRecentOpportunities = 32;

/// Compares primary vs baseline local NBBO per symbol. No heap on hot path.
class alignas(cxarb::concurrency::kCacheLineSize) ArbitrageDetector {
public:
    explicit ArbitrageDetector(ArbitrageConfig config = {}) noexcept;

    void reset() noexcept;

    /// Call after either book publishes a valid NBBO (e.g. IEX event_flags complete).
    void on_nbbo_pair(const char* symbol_field, const cxarb::orderbook::LocalNbbo& primary,
                      const cxarb::orderbook::LocalNbbo& baseline,
                      std::int64_t timestamp_ns) noexcept;

    void set_telemetry(cxarb::telemetry::AtomicMetrics* metrics) noexcept { telemetry_ = metrics; }

    [[nodiscard]] std::uint64_t opportunities_detected() const noexcept { return opportunities_detected_; }
    [[nodiscard]] std::size_t recent_count() const noexcept { return recent_count_; }
    [[nodiscard]] const ArbitrageOpportunity& recent(std::size_t index) const noexcept {
        return recent_[index % kMaxRecentOpportunities];
    }

private:
    void record_opportunity(const ArbitrageOpportunity& opp) noexcept;

    ArbitrageConfig config_{};
    cxarb::telemetry::AtomicMetrics* telemetry_{nullptr};
    ArbitrageOpportunity recent_[kMaxRecentOpportunities]{};
    std::size_t recent_head_{0};
    std::size_t recent_count_{0};
    std::uint64_t opportunities_detected_{0};
};

}  // namespace cxarb::arbitrage
