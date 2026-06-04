#include "cxarb/telemetry/atomic_metrics.hpp"

namespace cxarb::telemetry {

void AtomicMetrics::reset() noexcept {
    comparisons.store(0, std::memory_order_relaxed);
    opportunities.store(0, std::memory_order_relaxed);
    opportunities_buy_baseline.store(0, std::memory_order_relaxed);
    opportunities_buy_primary.store(0, std::memory_order_relaxed);
    best_edge_raw.store(0, std::memory_order_relaxed);
    last_opportunity_ns.store(0, std::memory_order_relaxed);
    version.store(0, std::memory_order_relaxed);
}

MetricsSnapshot snapshot(const AtomicMetrics& metrics) noexcept {
    MetricsSnapshot out{};
    out.comparisons = metrics.comparisons.load(std::memory_order_acquire);
    out.opportunities = metrics.opportunities.load(std::memory_order_acquire);
    out.opportunities_buy_baseline = metrics.opportunities_buy_baseline.load(std::memory_order_acquire);
    out.opportunities_buy_primary = metrics.opportunities_buy_primary.load(std::memory_order_acquire);
    out.best_edge_raw = metrics.best_edge_raw.load(std::memory_order_acquire);
    out.last_opportunity_ns = metrics.last_opportunity_ns.load(std::memory_order_acquire);
    out.version = metrics.version.load(std::memory_order_acquire);
    return out;
}

}  // namespace cxarb::telemetry
