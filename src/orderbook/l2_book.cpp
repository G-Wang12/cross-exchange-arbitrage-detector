#include "cxarb/orderbook/l2_book.hpp"

#include <cstring>

namespace cxarb::orderbook {

namespace {

bool symbol_equals(const char* a, const char* b) noexcept {
    return std::memcmp(a, b, cxarb::parser::kDeepSymbolLen) == 0;
}

}  // namespace

void BookSide::upsert(const std::int64_t price_raw, const std::uint32_t size) noexcept {
    for (std::uint16_t i = 0; i < count; ++i) {
        if (levels[i].price_raw != price_raw) {
            continue;
        }
        if (size == 0) {
            levels[i] = levels[count - 1];
            --count;
        } else {
            levels[i].size = size;
        }
        return;
    }

    if (size == 0) {
        return;
    }

    if (count >= kMaxLevelsPerSide) {
        return;
    }

    levels[count].price_raw = price_raw;
    levels[count].size = size;
    ++count;
}

bool BookSide::best_bid(std::int64_t& price_raw, std::uint32_t& size) const noexcept {
    bool found = false;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (levels[i].size == 0) {
            continue;
        }
        if (!found || levels[i].price_raw > price_raw) {
            price_raw = levels[i].price_raw;
            size = levels[i].size;
            found = true;
        }
    }
    return found;
}

bool BookSide::best_ask(std::int64_t& price_raw, std::uint32_t& size) const noexcept {
    bool found = false;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (levels[i].size == 0) {
            continue;
        }
        if (!found || levels[i].price_raw < price_raw) {
            price_raw = levels[i].price_raw;
            size = levels[i].size;
            found = true;
        }
    }
    return found;
}

void SymbolBook::refresh_nbbo(const std::int64_t timestamp_ns) noexcept {
    std::int64_t bid_price = 0;
    std::uint32_t bid_size = 0;
    std::int64_t ask_price = 0;
    std::uint32_t ask_size = 0;

    const bool has_bid = bids.best_bid(bid_price, bid_size);
    const bool has_ask = asks.best_ask(ask_price, ask_size);

    nbbo.bid_price_raw = bid_price;
    nbbo.bid_size = bid_size;
    nbbo.ask_price_raw = ask_price;
    nbbo.ask_size = ask_size;
    nbbo.timestamp_ns = timestamp_ns;
    nbbo.valid = has_bid && has_ask;
}

void SymbolBook::apply_price_level(const cxarb::parser::PriceLevelUpdateView& update) noexcept {
    BookSide& side = update.is_buy_side ? bids : asks;
    side.upsert(update.price_raw, update.size);

    if (update.event_flags == kDeepEventComplete) {
        refresh_nbbo(update.timestamp_ns);
    }
}

void SymbolBook::apply_trade(const cxarb::parser::TradeReportView& trade) noexcept {
    (void)trade;
    // Trade reports do not mutate the DEEP price-level book; last trade tracked at engine level.
}

void L2BookEngine::reset() noexcept {
    for (auto& book : books_) {
        book = {};
    }
    symbol_count_ = 0;
    stats_ = {};
    last_trade_id_ = 0;
}

SymbolBook* L2BookEngine::find_or_create(const char* symbol_field) noexcept {
    if (symbol_field == nullptr) {
        return nullptr;
    }

    for (std::uint16_t i = 0; i < symbol_count_; ++i) {
        if (symbol_equals(books_[i].symbol, symbol_field)) {
            return &books_[i];
        }
    }

    if (symbol_count_ >= kMaxSymbols) {
        ++stats_.symbol_overflow;
        return nullptr;
    }

    auto& book = books_[symbol_count_++];
    std::memcpy(book.symbol, symbol_field, cxarb::parser::kDeepSymbolLen);
    book.active = true;
    return &book;
}

const SymbolBook* L2BookEngine::find_symbol(const char* symbol_field) const noexcept {
    if (symbol_field == nullptr) {
        return nullptr;
    }
    for (std::uint16_t i = 0; i < symbol_count_; ++i) {
        if (symbol_equals(books_[i].symbol, symbol_field)) {
            return &books_[i];
        }
    }
    return nullptr;
}

void L2BookEngine::on_deep_message(const cxarb::parser::DeepMessageView& message,
                                   const cxarb::parser::BookUpdateKind kind) noexcept {
    switch (kind) {
        case cxarb::parser::BookUpdateKind::LevelUpdateBuy:
        case cxarb::parser::BookUpdateKind::LevelUpdateSell: {
            cxarb::parser::PriceLevelUpdateView update{};
            if (!cxarb::parser::decode_price_level_update(message, update)) {
                return;
            }
            auto* book = find_or_create(update.symbol);
            if (book == nullptr) {
                return;
            }

            const std::uint16_t side_count =
                update.is_buy_side ? book->bids.count : book->asks.count;
            const bool side_was_full = side_count >= kMaxLevelsPerSide;
            book->apply_price_level(update);
            if (update.size != 0 && side_was_full) {
                const std::uint16_t new_count =
                    update.is_buy_side ? book->bids.count : book->asks.count;
                if (new_count == side_count) {
                    ++stats_.level_overflow;
                }
            }

            ++stats_.price_level_updates;
            if (update.event_flags == kDeepEventComplete && book->nbbo.valid) {
                ++stats_.nbbo_refreshes;
            }
            break;
        }
        case cxarb::parser::BookUpdateKind::Trade: {
            cxarb::parser::TradeReportView trade{};
            if (!cxarb::parser::decode_trade_report(message, trade)) {
                return;
            }
            (void)find_or_create(trade.symbol);
            last_trade_id_ = trade.trade_id;
            ++stats_.trades;
            break;
        }
        default:
            break;
    }
}

}  // namespace cxarb::orderbook
