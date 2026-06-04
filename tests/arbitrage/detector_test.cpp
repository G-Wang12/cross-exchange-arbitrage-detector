#include <cstring>

#include <gtest/gtest.h>

#include "cxarb/arbitrage/detector.hpp"
#include "cxarb/telemetry/atomic_metrics.hpp"

namespace cxarb::arbitrage {
namespace {

constexpr char kSym[] = {'A', 'A', 'P', 'L', ' ', ' ', ' ', ' '};

cxarb::orderbook::LocalNbbo make_nbbo(std::int64_t bid, std::uint32_t bid_sz, std::int64_t ask,
                                      std::uint32_t ask_sz) {
    cxarb::orderbook::LocalNbbo nbbo{};
    nbbo.bid_price_raw = bid;
    nbbo.bid_size = bid_sz;
    nbbo.ask_price_raw = ask;
    nbbo.ask_size = ask_sz;
    nbbo.timestamp_ns = 42;
    nbbo.valid = true;
    return nbbo;
}

TEST(ArbitrageDetector, DetectsBuyBaselineSellPrimary) {
    ArbitrageConfig config{};
    config.min_edge_raw = 9;
    ArbitrageDetector detector(config);
    cxarb::telemetry::AtomicMetrics metrics{};
    detector.set_telemetry(&metrics);

    const auto primary = make_nbbo(100500, 100, 100600, 100);
    const auto baseline = make_nbbo(100400, 100, 100490, 100);

    detector.on_nbbo_pair(kSym, primary, baseline, 99);

    EXPECT_EQ(detector.opportunities_detected(), 1u);
    EXPECT_EQ(metrics.opportunities.load(), 1u);
    EXPECT_EQ(metrics.opportunities_buy_baseline.load(), 1u);
    EXPECT_EQ(detector.recent(0).edge_raw, 100500 - 100490);
}

TEST(ArbitrageDetector, BaselineOffsetEnablesSyntheticArb) {
    ArbitrageConfig config{};
    config.min_edge_raw = 1;
    config.baseline_ask_offset_raw = -200;
    ArbitrageDetector detector(config);

    const auto primary = make_nbbo(100000, 10, 100100, 10);
    const auto baseline = make_nbbo(99900, 10, 100100, 10);

    detector.on_nbbo_pair(kSym, primary, baseline, 1);
    EXPECT_EQ(detector.opportunities_detected(), 1u);
}

TEST(ArbitrageDetector, IgnoresInvalidNbbo) {
    ArbitrageDetector detector;
    cxarb::orderbook::LocalNbbo invalid{};
    const auto valid = make_nbbo(1, 1, 2, 1);
    detector.on_nbbo_pair(kSym, invalid, valid, 0);
    detector.on_nbbo_pair(kSym, valid, invalid, 0);
    EXPECT_EQ(detector.opportunities_detected(), 0u);
}

}  // namespace
}  // namespace cxarb::arbitrage
