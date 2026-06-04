#pragma once

#include <cstdint>

namespace cxarb::orderbook {

/// Local NBBO snapshot (IEX DEEP price-level book).
struct alignas(64) LocalNbbo {
    std::int64_t bid_price_raw{0};
    std::uint32_t bid_size{0};
    std::int64_t ask_price_raw{0};
    std::uint32_t ask_size{0};
    std::int64_t timestamp_ns{0};
    bool valid{false};
};

}  // namespace cxarb::orderbook
