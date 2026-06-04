#include "cxarb/arbitrage/detector.hpp"

#include <algorithm>
#include <cstring>

namespace cxarb::arbitrage {

ArbitrageDetector::ArbitrageDetector(const ArbitrageConfig config) noexcept : config_(config) {}

void ArbitrageDetector::reset() noexcept {
    recent_head_ = 0;
    recent_count_ = 0;
    opportunities_detected_ = 0;
}

void ArbitrageDetector::record_opportunity(const ArbitrageOpportunity& opp) noexcept {
    recent_[recent_head_] = opp;
    recent_head_ = (recent_head_ + 1) % kMaxRecentOpportunities;
    if (recent_count_ < kMaxRecentOpportunities) {
        ++recent_count_;
    }
    ++opportunities_detected_;

    if (telemetry_ == nullptr) {
        return;
    }

    telemetry_->opportunities.fetch_add(1, std::memory_order_relaxed);
    if (opp.direction == ArbDirection::BuyBaselineSellPrimary) {
        telemetry_->opportunities_buy_baseline.fetch_add(1, std::memory_order_relaxed);
    } else {
        telemetry_->opportunities_buy_primary.fetch_add(1, std::memory_order_relaxed);
    }

    const std::int64_t prev_best = telemetry_->best_edge_raw.load(std::memory_order_relaxed);
    if (opp.edge_raw > prev_best) {
        telemetry_->best_edge_raw.store(opp.edge_raw, std::memory_order_relaxed);
    }
    telemetry_->last_opportunity_ns.store(opp.timestamp_ns, std::memory_order_relaxed);
    telemetry_->version.fetch_add(1, std::memory_order_release);
}

void ArbitrageDetector::on_nbbo_pair(const char* symbol_field,
                                     const cxarb::orderbook::LocalNbbo& primary,
                                     const cxarb::orderbook::LocalNbbo& baseline,
                                     const std::int64_t timestamp_ns) noexcept {
    if (symbol_field == nullptr || !primary.valid || !baseline.valid) {
        return;
    }

    if (telemetry_ != nullptr) {
        telemetry_->comparisons.fetch_add(1, std::memory_order_relaxed);
    }

    const std::int64_t baseline_bid =
        baseline.bid_price_raw + config_.baseline_bid_offset_raw;
    const std::int64_t baseline_ask =
        baseline.ask_price_raw + config_.baseline_ask_offset_raw;

    // Buy baseline / sell primary: primary bid crosses above baseline ask.
    if (primary.bid_price_raw > baseline_ask + config_.min_edge_raw) {
        if (std::min(primary.bid_size, baseline.ask_size) >= config_.min_size) {
            ArbitrageOpportunity opp{};
            std::memcpy(opp.symbol, symbol_field, cxarb::parser::kDeepSymbolLen);
            opp.direction = ArbDirection::BuyBaselineSellPrimary;
            opp.edge_raw = primary.bid_price_raw - baseline_ask;
            opp.primary_bid_raw = primary.bid_price_raw;
            opp.primary_ask_raw = primary.ask_price_raw;
            opp.baseline_bid_raw = baseline_bid;
            opp.baseline_ask_raw = baseline_ask;
            opp.size = std::min(primary.bid_size, baseline.ask_size);
            opp.timestamp_ns = timestamp_ns;
            record_opportunity(opp);
        }
    }

    // Buy primary / sell baseline: baseline bid crosses above primary ask.
    if (baseline_bid > primary.ask_price_raw + config_.min_edge_raw) {
        if (std::min(baseline.bid_size, primary.ask_size) >= config_.min_size) {
            ArbitrageOpportunity opp{};
            std::memcpy(opp.symbol, symbol_field, cxarb::parser::kDeepSymbolLen);
            opp.direction = ArbDirection::BuyPrimarySellBaseline;
            opp.edge_raw = baseline_bid - primary.ask_price_raw;
            opp.primary_bid_raw = primary.bid_price_raw;
            opp.primary_ask_raw = primary.ask_price_raw;
            opp.baseline_bid_raw = baseline_bid;
            opp.baseline_ask_raw = baseline_ask;
            opp.size = std::min(baseline.bid_size, primary.ask_size);
            opp.timestamp_ns = timestamp_ns;
            record_opportunity(opp);
        }
    }
}

}  // namespace cxarb::arbitrage
