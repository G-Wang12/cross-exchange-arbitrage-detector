#include "cxarb/parser/iex_deep.hpp"

#include <cstring>

#include "cxarb/parser/iex_tp.hpp"

namespace cxarb::parser {

namespace {

std::uint16_t read_u16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int64_t read_i64(const std::uint8_t* p) noexcept {
    return static_cast<std::int64_t>(read_u32(p)) |
           (static_cast<std::int64_t>(read_u32(p + 4)) << 32);
}

void bump_stats(DeepParseStats* stats, std::uint8_t message_type) noexcept {
    if (stats == nullptr) {
        return;
    }
    switch (message_type) {
        case kDeepPriceLevelBuy:
            ++stats->price_level_buy;
            break;
        case kDeepPriceLevelSell:
            ++stats->price_level_sell;
            break;
        case kDeepTradeReport:
            ++stats->trade_reports;
            break;
        case kDeepSystemEvent:
            ++stats->system_events;
            break;
        default:
            ++stats->messages_unknown;
            break;
    }
}

}  // namespace

BookUpdateKind classify_message(const std::uint8_t message_type) noexcept {
    switch (message_type) {
        case kDeepPriceLevelBuy:
            return BookUpdateKind::LevelUpdateBuy;
        case kDeepPriceLevelSell:
            return BookUpdateKind::LevelUpdateSell;
        case kDeepTradeReport:
            return BookUpdateKind::Trade;
        default:
            return BookUpdateKind::Unknown;
    }
}

bool decode_price_level_update(const DeepMessageView& message, PriceLevelUpdateView& out) noexcept {
    out = {};
    if (message.data == nullptr || message.length < kDeepPriceLevelUpdateSize) {
        return false;
    }

    const std::uint8_t t = message.data[0];
    if (t != kDeepPriceLevelBuy && t != kDeepPriceLevelSell) {
        return false;
    }

    out.is_buy_side = (t == kDeepPriceLevelBuy);
    out.event_flags = message.data[1];
    out.timestamp_ns = read_i64(message.data + 2);
    out.symbol = reinterpret_cast<const char*>(message.data + 10);
    out.size = read_u32(message.data + 18);
    out.price_raw = read_i64(message.data + 22);
    return true;
}

bool decode_trade_report(const DeepMessageView& message, TradeReportView& out) noexcept {
    out = {};
    if (message.data == nullptr || message.length < kDeepTradeReportSize) {
        return false;
    }
    if (message.data[0] != kDeepTradeReport) {
        return false;
    }

    out.sale_condition_flags = message.data[1];
    out.timestamp_ns = read_i64(message.data + 2);
    out.symbol = reinterpret_cast<const char*>(message.data + 10);
    out.size = read_u32(message.data + 18);
    out.price_raw = read_i64(message.data + 22);
    out.trade_id = read_i64(message.data + 30);
    return true;
}

const char* format_symbol(const char* symbol_field, char* out, const std::size_t out_len) noexcept {
    if (symbol_field == nullptr || out == nullptr || out_len < 2) {
        return "";
    }

    std::size_t end = kDeepSymbolLen;
    while (end > 0 && symbol_field[end - 1] == ' ') {
        --end;
    }

    const std::size_t copy_len = (end < out_len - 1) ? end : (out_len - 1);
    if (copy_len > 0) {
        std::memcpy(out, symbol_field, copy_len);
    }
    out[copy_len] = '\0';
    return out;
}

DeepParseStatus parse_deep_datagram(const std::uint8_t* payload, const std::size_t payload_len,
                                    DeepMessageHandler handler, void* user_data,
                                    DeepParseStats* stats) noexcept {
    if (handler == nullptr) {
        return DeepParseStatus::Truncated;
    }

    if (stats != nullptr) {
        ++stats->datagrams;
    }

    IexTpHeaderView header{};
    const auto tp_status = parse_iex_tp_header(payload, payload_len, header);
    if (tp_status == IexTpParseStatus::Truncated) {
        if (stats != nullptr) {
            ++stats->parse_errors;
        }
        return DeepParseStatus::Truncated;
    }
    if (tp_status != IexTpParseStatus::Ok) {
        if (stats != nullptr) {
            ++stats->parse_errors;
        }
        return DeepParseStatus::InvalidTransport;
    }

    if (header.protocol_id != kIexProtocolDeep) {
        // Still attempt parse — captures may include mixed debugging traffic.
    }

    std::size_t region_len = 0;
    const std::uint8_t* region =
        iex_tp_message_region(header, payload, payload_len, region_len);
    if (region == nullptr) {
        if (stats != nullptr) {
            ++stats->parse_errors;
        }
        return DeepParseStatus::Truncated;
    }

    std::size_t offset = 0;
    std::uint16_t parsed_count = 0;

    while (offset + 2 <= region_len) {
        const std::uint16_t msg_len = read_u16(region + offset);
        if (msg_len == 0) {
            break;
        }

        const std::size_t total = 2u + static_cast<std::size_t>(msg_len);
        if (offset + total > region_len) {
            if (stats != nullptr) {
                ++stats->parse_errors;
            }
            return DeepParseStatus::Truncated;
        }

        const std::uint8_t* body = region + offset + 2;
        DeepMessageView view{};
        view.length = msg_len;
        view.data = body;
        view.message_type = body[0];

        const auto kind = classify_message(view.message_type);
        bump_stats(stats, view.message_type);
        if (stats != nullptr) {
            ++stats->messages_total;
        }

        handler(user_data, view, kind);

        offset += total;
        ++parsed_count;
    }

    (void)parsed_count;
    (void)header.message_count;

    return DeepParseStatus::Ok;
}

}  // namespace cxarb::parser
