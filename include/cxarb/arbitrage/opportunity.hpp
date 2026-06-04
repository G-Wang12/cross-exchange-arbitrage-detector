#pragma once

#include <cstdint>

#include "cxarb/parser/iex_constants.hpp"

namespace cxarb::arbitrage {

enum class ArbDirection : std::uint8_t {
    /// Buy on baseline (lower ask), sell on primary (higher bid).
    BuyBaselineSellPrimary,
    /// Buy on primary, sell on baseline.
    BuyPrimarySellBaseline,
};

struct alignas(64) ArbitrageOpportunity {
    char symbol[cxarb::parser::kDeepSymbolLen]{};
    ArbDirection direction{ArbDirection::BuyBaselineSellPrimary};
    std::int64_t edge_raw{0};
    std::int64_t primary_bid_raw{0};
    std::int64_t primary_ask_raw{0};
    std::int64_t baseline_bid_raw{0};
    std::int64_t baseline_ask_raw{0};
    std::uint32_t size{0};
    std::int64_t timestamp_ns{0};
};

}  // namespace cxarb::arbitrage
