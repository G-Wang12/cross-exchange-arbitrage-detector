#pragma once

#include <cstddef>
#include <cstdint>

#include "cxarb/concurrency/cache_line.hpp"
#include "cxarb/orderbook/nbbo.hpp"
#include "cxarb/parser/iex_deep.hpp"

namespace cxarb::orderbook {

inline constexpr std::size_t kMaxLevelsPerSide = 64;
inline constexpr std::size_t kMaxSymbols = 128;
inline constexpr std::uint8_t kDeepEventComplete = 0x01;

struct alignas(cxarb::concurrency::kCacheLineSize) PriceLevel {
    std::int64_t price_raw{0};
    std::uint32_t size{0};
};

/// One side of the book — flat, pre-allocated level array (no heap).
struct alignas(cxarb::concurrency::kCacheLineSize) BookSide {
    PriceLevel levels[kMaxLevelsPerSide]{};
    std::uint16_t count{0};

    void upsert(std::int64_t price_raw, std::uint32_t size) noexcept;
    [[nodiscard]] bool best_bid(std::int64_t& price_raw, std::uint32_t& size) const noexcept;
    [[nodiscard]] bool best_ask(std::int64_t& price_raw, std::uint32_t& size) const noexcept;
};

struct alignas(cxarb::concurrency::kCacheLineSize) SymbolBook {
    char symbol[cxarb::parser::kDeepSymbolLen]{};
    bool active{false};
    BookSide bids;
    BookSide asks;
    LocalNbbo nbbo{};

    void apply_price_level(const cxarb::parser::PriceLevelUpdateView& update) noexcept;
    void apply_trade(const cxarb::parser::TradeReportView& trade) noexcept;

private:
    void refresh_nbbo(std::int64_t timestamp_ns) noexcept;
};

struct BookStats {
    std::uint64_t price_level_updates{0};
    std::uint64_t trades{0};
    std::uint64_t nbbo_refreshes{0};
    std::uint64_t level_overflow{0};
    std::uint64_t symbol_overflow{0};
};

/// Multi-symbol L2 engine — fixed symbol table, no heap on hot path.
class alignas(cxarb::concurrency::kCacheLineSize) L2BookEngine {
public:
    void reset() noexcept;

    void on_deep_message(const cxarb::parser::DeepMessageView& message,
                         cxarb::parser::BookUpdateKind kind) noexcept;

    [[nodiscard]] const BookStats& stats() const noexcept { return stats_; }
    [[nodiscard]] std::uint16_t symbol_count() const noexcept { return symbol_count_; }

    [[nodiscard]] const SymbolBook* find_symbol(const char* symbol_field) const noexcept;

private:
    [[nodiscard]] SymbolBook* find_or_create(const char* symbol_field) noexcept;

    SymbolBook books_[kMaxSymbols]{};
    std::uint16_t symbol_count_{0};
    BookStats stats_{};
    std::int64_t last_trade_id_{0};
};

}  // namespace cxarb::orderbook
