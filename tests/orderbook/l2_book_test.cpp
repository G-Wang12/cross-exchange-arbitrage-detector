#include <array>
#include <cstring>

#include <gtest/gtest.h>

#include "cxarb/orderbook/l2_book.hpp"
#include "cxarb/parser/iex_deep.hpp"

namespace cxarb::orderbook {
namespace {

constexpr char kZiext[] = {'Z', 'I', 'E', 'X', 'T', ' ', ' ', ' '};

cxarb::parser::PriceLevelUpdateView make_plu(bool buy, std::uint8_t event_flags, std::int64_t price,
                                             std::uint32_t size) {
    cxarb::parser::PriceLevelUpdateView update{};
    update.is_buy_side = buy;
    update.event_flags = event_flags;
    update.timestamp_ns = 100;
    update.symbol = kZiext;
    update.price_raw = price;
    update.size = size;
    return update;
}

cxarb::parser::DeepMessageView wrap_plu(const cxarb::parser::PriceLevelUpdateView& update) {
    static std::array<std::uint8_t, 30> buffer{};
    buffer[0] = update.is_buy_side ? cxarb::parser::kDeepPriceLevelBuy
                                   : cxarb::parser::kDeepPriceLevelSell;
    buffer[1] = update.event_flags;
    std::memcpy(buffer.data() + 2, &update.timestamp_ns, 8);
    std::memcpy(buffer.data() + 10, update.symbol, 8);
    std::memcpy(buffer.data() + 18, &update.size, 4);
    std::memcpy(buffer.data() + 22, &update.price_raw, 8);

    cxarb::parser::DeepMessageView msg{};
    msg.message_type = buffer[0];
    msg.data = buffer.data();
    msg.length = buffer.size();
    return msg;
}

TEST(L2Book, UpsertAndLocalNbbo) {
    L2BookEngine engine;
    engine.on_deep_message(wrap_plu(make_plu(true, kDeepEventComplete, 990500, 100)),
                          cxarb::parser::BookUpdateKind::LevelUpdateBuy);

    const auto* book = engine.find_symbol(kZiext);
    ASSERT_NE(book, nullptr);
    EXPECT_EQ(book->nbbo.bid_price_raw, 990500);
    EXPECT_EQ(book->nbbo.bid_size, 100u);
    EXPECT_FALSE(book->nbbo.valid);

    engine.on_deep_message(wrap_plu(make_plu(false, kDeepEventComplete, 990600, 200)),
                          cxarb::parser::BookUpdateKind::LevelUpdateSell);

    book = engine.find_symbol(kZiext);
    ASSERT_NE(book, nullptr);
    EXPECT_TRUE(book->nbbo.valid);
    EXPECT_EQ(book->nbbo.ask_price_raw, 990600);
    EXPECT_EQ(book->nbbo.ask_size, 200u);
    EXPECT_EQ(engine.stats().nbbo_refreshes, 1u);
}

TEST(L2Book, EventFlagDefersNbboRefresh) {
    L2BookEngine engine;
    engine.on_deep_message(wrap_plu(make_plu(true, 0, 100000, 50)),
                          cxarb::parser::BookUpdateKind::LevelUpdateBuy);

    const auto* book = engine.find_symbol(kZiext);
    ASSERT_NE(book, nullptr);
    EXPECT_EQ(book->bids.count, 1u);
    EXPECT_FALSE(book->nbbo.valid);
    EXPECT_EQ(engine.stats().nbbo_refreshes, 0u);
}

TEST(L2Book, RemoveLevelWithZeroSize) {
    L2BookEngine engine;
    engine.on_deep_message(wrap_plu(make_plu(true, kDeepEventComplete, 50000, 10)),
                          cxarb::parser::BookUpdateKind::LevelUpdateBuy);
    engine.on_deep_message(wrap_plu(make_plu(true, kDeepEventComplete, 50000, 0)),
                          cxarb::parser::BookUpdateKind::LevelUpdateBuy);

    const auto* book = engine.find_symbol(kZiext);
    ASSERT_NE(book, nullptr);
    EXPECT_EQ(book->bids.count, 0u);
    EXPECT_FALSE(book->nbbo.valid);
}

TEST(BookSide, BestBidAndAsk) {
    BookSide bids;
    bids.upsert(100, 10);
    bids.upsert(105, 5);
    bids.upsert(99, 1);

    std::int64_t price = 0;
    std::uint32_t size = 0;
    ASSERT_TRUE(bids.best_bid(price, size));
    EXPECT_EQ(price, 105);
    EXPECT_EQ(size, 5u);

    BookSide asks;
    asks.upsert(110, 1);
    asks.upsert(108, 2);
    ASSERT_TRUE(asks.best_ask(price, size));
    EXPECT_EQ(price, 108);
    EXPECT_EQ(size, 2u);
}

}  // namespace
}  // namespace cxarb::orderbook
