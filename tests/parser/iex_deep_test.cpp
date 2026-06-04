#include <array>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "cxarb/parser/iex_constants.hpp"
#include "cxarb/parser/iex_deep.hpp"
#include "cxarb/parser/iex_tp.hpp"

namespace cxarb::parser {
namespace {

void write_u16(std::uint8_t* p, std::uint16_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
}

void write_u32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
    p[2] = static_cast<std::uint8_t>(v >> 16);
    p[3] = static_cast<std::uint8_t>(v >> 24);
}

void write_u64(std::uint8_t* p, std::uint64_t v) noexcept {
    write_u32(p, static_cast<std::uint32_t>(v));
    write_u32(p + 4, static_cast<std::uint32_t>(v >> 32));
}

void write_i64(std::uint8_t* p, std::int64_t v) noexcept {
    write_u64(p, static_cast<std::uint64_t>(v));
}

std::vector<std::uint8_t> make_tp_header(std::uint16_t payload_length, std::uint16_t message_count) {
    std::vector<std::uint8_t> hdr(kIexTpHeaderSize, 0);
    hdr[0] = kIexTpVersion;
    write_u16(hdr.data() + 2, kIexProtocolDeep);
    write_u32(hdr.data() + 4, 1);
    write_u32(hdr.data() + 8, 1);
    write_u16(hdr.data() + 12, payload_length);
    write_u16(hdr.data() + 14, message_count);
    write_u64(hdr.data() + 16, 100);
    write_u64(hdr.data() + 24, 1'600'000'000'000'000'000ULL);
    return hdr;
}

// Spec example: Price Level Update buy, ZIEXT @ $99.05, 9700 shares.
std::array<std::uint8_t, 30> make_price_level_buy() {
    return {
        kDeepPriceLevelBuy, 0x01, 0xac, 0x63, 0xc0, 0x20, 0x96, 0x86, 0x6d, 0x14, 'Z', 'I', 'E',
        'X', 'T', ' ', ' ', ' ', 0xe4, 0x25, 0x00, 0x00, 0x24, 0x1d, 0x0f, 0x00, 0x00, 0x00,
        0x00, 0x00,
    };
}

// Spec example: Trade Report, 100 shares @ $99.05, trade id 429974.
std::array<std::uint8_t, 38> make_trade_report() {
    return {
        kDeepTradeReport, 0x00, 0xc3, 0xdf, 0xf7, 0x05, 0xa2, 0x86, 0x6d, 0x14, 'Z', 'I', 'E',
        'X', 'T', ' ', ' ', ' ', 0x64, 0x00, 0x00, 0x00, 0x24, 0x1d, 0x0f, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x96, 0x8f, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
}

struct CollectCtx {
    std::vector<std::uint8_t> types;
    std::vector<BookUpdateKind> kinds;
};

void collect_handler(void* user_data, const DeepMessageView& message, BookUpdateKind kind) noexcept {
    auto* ctx = static_cast<CollectCtx*>(user_data);
    ctx->types.push_back(message.message_type);
    ctx->kinds.push_back(kind);
}

TEST(IexTp, ParsesHeader) {
    auto hdr = make_tp_header(0, 0);
    IexTpHeaderView view{};
    ASSERT_EQ(parse_iex_tp_header(hdr.data(), hdr.size(), view), IexTpParseStatus::Ok);
    EXPECT_EQ(view.protocol_id, kIexProtocolDeep);
    EXPECT_EQ(view.payload_length, 0u);
    EXPECT_EQ(view.message_count, 0u);
}

TEST(IexDeep, DecodesPriceLevelUpdate) {
    const auto body = make_price_level_buy();
    DeepMessageView msg{};
    msg.message_type = body[0];
    msg.data = body.data();
    msg.length = body.size();

    PriceLevelUpdateView plu{};
    ASSERT_TRUE(decode_price_level_update(msg, plu));
    EXPECT_TRUE(plu.is_buy_side);
    EXPECT_EQ(plu.event_flags, 0x01);
    EXPECT_EQ(plu.size, 9700u);
    EXPECT_EQ(plu.price_raw, 990500);

    char sym[16]{};
    format_symbol(plu.symbol, sym, sizeof(sym));
    EXPECT_STREQ(sym, "ZIEXT");
}

TEST(IexDeep, DecodesTradeReport) {
    const auto body = make_trade_report();
    DeepMessageView msg{};
    msg.message_type = body[0];
    msg.data = body.data();
    msg.length = body.size();

    TradeReportView trade{};
    ASSERT_TRUE(decode_trade_report(msg, trade));
    EXPECT_EQ(trade.size, 100u);
    EXPECT_EQ(trade.price_raw, 990500);
    EXPECT_EQ(trade.trade_id, 429974);
}

TEST(IexDeep, ParsesDatagramWithTwoMessages) {
    const auto plu = make_price_level_buy();
    const auto trd = make_trade_report();

    std::vector<std::uint8_t> payload;
    {
        std::uint8_t len_prefix[2]{};
        write_u16(len_prefix, static_cast<std::uint16_t>(plu.size()));
        payload.insert(payload.end(), len_prefix, len_prefix + 2);
    }
    payload.insert(payload.end(), plu.begin(), plu.end());
    {
        std::uint8_t len_prefix[2]{};
        write_u16(len_prefix, static_cast<std::uint16_t>(trd.size()));
        payload.insert(payload.end(), len_prefix, len_prefix + 2);
    }
    payload.insert(payload.end(), trd.begin(), trd.end());

    auto datagram = make_tp_header(static_cast<std::uint16_t>(payload.size()), 2);
    datagram.insert(datagram.end(), payload.begin(), payload.end());

    CollectCtx ctx;
    DeepParseStats stats{};
    ASSERT_EQ(parse_deep_datagram(datagram.data(), datagram.size(), &collect_handler, &ctx, &stats),
              DeepParseStatus::Ok);
    ASSERT_EQ(ctx.types.size(), 2u);
    EXPECT_EQ(ctx.types[0], kDeepPriceLevelBuy);
    EXPECT_EQ(ctx.types[1], kDeepTradeReport);
    EXPECT_EQ(stats.price_level_buy, 1u);
    EXPECT_EQ(stats.trade_reports, 1u);
    EXPECT_EQ(stats.messages_total, 2u);
}

TEST(IexDeep, RejectsTruncatedDatagram) {
    const auto plu = make_price_level_buy();
    auto datagram = make_tp_header(static_cast<std::uint16_t>(2 + plu.size()), 1);
    write_u16(datagram.data() + kIexTpHeaderSize, static_cast<std::uint16_t>(plu.size()));
    datagram.insert(datagram.end(), plu.begin(), plu.begin() + 10);  // truncated body

    CollectCtx ctx;
    EXPECT_EQ(parse_deep_datagram(datagram.data(), datagram.size(), &collect_handler, &ctx, nullptr),
              DeepParseStatus::Truncated);
}

TEST(IexDeep, ClassifyMapsToBookSemantics) {
    EXPECT_EQ(classify_message(kDeepPriceLevelBuy), BookUpdateKind::LevelUpdateBuy);
    EXPECT_EQ(classify_message(kDeepPriceLevelSell), BookUpdateKind::LevelUpdateSell);
    EXPECT_EQ(classify_message(kDeepTradeReport), BookUpdateKind::Trade);
    EXPECT_EQ(classify_message(kDeepSystemEvent), BookUpdateKind::Unknown);
}

}  // namespace
}  // namespace cxarb::parser
