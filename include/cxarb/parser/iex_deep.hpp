#pragma once

#include <cstddef>
#include <cstdint>

#include "cxarb/parser/iex_constants.hpp"

namespace cxarb::parser {

enum class DeepParseStatus : std::uint8_t {
    Ok,
    Truncated,
    InvalidTransport,
};

/// Semantic mapping for the L2 book layer (Step 4).
/// IEX DEEP is price-level aggregated; there are no per-order Add/Modify/Execute messages.
enum class BookUpdateKind : std::uint8_t {
    Unknown,
    /// Price level update — buy side ('8'). Size 0 removes the level.
    LevelUpdateBuy,
    /// Price level update — sell side ('5').
    LevelUpdateSell,
    /// Trade report ('T') — execution / fill.
    Trade,
};

/// Non-owning DEEP message body: `data` starts at message type byte; `length` is IEX-TP message length field value.
struct DeepMessageView {
    std::uint8_t message_type{0};
    const std::uint8_t* data{nullptr};
    std::size_t length{0};
};

struct DeepParseStats {
    std::uint64_t datagrams{0};
    std::uint64_t messages_total{0};
    std::uint64_t messages_unknown{0};
    std::uint64_t price_level_buy{0};
    std::uint64_t price_level_sell{0};
    std::uint64_t trade_reports{0};
    std::uint64_t system_events{0};
    std::uint64_t parse_errors{0};
};

struct PriceLevelUpdateView {
    std::uint8_t event_flags{0};
    std::int64_t timestamp_ns{0};
    const char* symbol{nullptr};  // 8 bytes, space-padded (not NUL-terminated)
    std::uint32_t size{0};
    std::int64_t price_raw{0};  // 4 implied decimal places
    bool is_buy_side{false};
};

struct TradeReportView {
    std::uint8_t sale_condition_flags{0};
    std::int64_t timestamp_ns{0};
    const char* symbol{nullptr};
    std::uint32_t size{0};
    std::int64_t price_raw{0};
    std::int64_t trade_id{0};
};

using DeepMessageHandler = void (*)(void* user_data, const DeepMessageView& message,
                                    BookUpdateKind kind) noexcept;

/// Zero-copy walk of one UDP payload: IEX-TP header + length-prefixed DEEP messages.
[[nodiscard]] DeepParseStatus parse_deep_datagram(const std::uint8_t* payload, std::size_t payload_len,
                                                  DeepMessageHandler handler, void* user_data,
                                                  DeepParseStats* stats) noexcept;

[[nodiscard]] bool decode_price_level_update(const DeepMessageView& message,
                                             PriceLevelUpdateView& out) noexcept;

[[nodiscard]] bool decode_trade_report(const DeepMessageView& message, TradeReportView& out) noexcept;

[[nodiscard]] BookUpdateKind classify_message(std::uint8_t message_type) noexcept;

/// Trim trailing spaces from fixed 8-byte symbol (stack buffer `out` must hold >= 9 bytes).
[[nodiscard]] const char* format_symbol(const char* symbol_field, char* out, std::size_t out_len) noexcept;

}  // namespace cxarb::parser
