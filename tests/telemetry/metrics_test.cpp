#include <gtest/gtest.h>

#include "cxarb/telemetry/atomic_metrics.hpp"

namespace cxarb::telemetry {
namespace {

TEST(AtomicMetrics, SnapshotReadsPublishedCounters) {
    AtomicMetrics metrics{};
    metrics.comparisons.store(10, std::memory_order_relaxed);
    metrics.opportunities.store(2, std::memory_order_relaxed);
    metrics.best_edge_raw.store(500, std::memory_order_relaxed);
    metrics.version.store(7, std::memory_order_release);

    const auto snap = snapshot(metrics);
    EXPECT_EQ(snap.comparisons, 10u);
    EXPECT_EQ(snap.opportunities, 2u);
    EXPECT_EQ(snap.best_edge_raw, 500);
    EXPECT_EQ(snap.version, 7u);
}

}  // namespace
}  // namespace cxarb::telemetry
