#pragma once

#include <atomic>
#include <cstdint>

#include "cxarb/concurrency/cache_line.hpp"

namespace cxarb::telemetry {

/// Hot-path counters (relaxed increments). UI thread reads via snapshot().
struct alignas(cxarb::concurrency::kCacheLineSize) AtomicMetrics {
    std::atomic<std::uint64_t> comparisons{0};
    std::atomic<std::uint64_t> opportunities{0};
    std::atomic<std::uint64_t> opportunities_buy_baseline{0};
    std::atomic<std::uint64_t> opportunities_buy_primary{0};
    std::atomic<std::int64_t> best_edge_raw{0};
    std::atomic<std::int64_t> last_opportunity_ns{0};
    std::atomic<std::uint64_t> version{0};

    void reset() noexcept;
};

struct MetricsSnapshot {
    std::uint64_t comparisons{0};
    std::uint64_t opportunities{0};
    std::uint64_t opportunities_buy_baseline{0};
    std::uint64_t opportunities_buy_primary{0};
    std::int64_t best_edge_raw{0};
    std::int64_t last_opportunity_ns{0};
    std::uint64_t version{0};
};

[[nodiscard]] MetricsSnapshot snapshot(const AtomicMetrics& metrics) noexcept;

}  // namespace cxarb::telemetry
