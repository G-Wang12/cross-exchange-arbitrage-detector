#pragma once

#include <cstddef>
#include <cstdint>

namespace cxarb::parser {

enum class IexTpParseStatus : std::uint8_t {
    Ok,
    Truncated,
    InvalidPayload,
};

/// Parsed IEX-TP header (40 bytes, little-endian). Points into caller buffer.
struct IexTpHeaderView {
    const std::uint8_t* raw{nullptr};
    std::uint8_t version{0};
    std::uint16_t protocol_id{0};
    std::uint32_t channel_id{0};
    std::uint32_t session_id{0};
    std::uint16_t payload_length{0};
    std::uint16_t message_count{0};
    std::uint64_t sequence{0};
    std::uint64_t send_time_ns{0};
};

[[nodiscard]] IexTpParseStatus parse_iex_tp_header(const std::uint8_t* payload, std::size_t payload_len,
                                                 IexTpHeaderView& out) noexcept;

/// First byte of the DEEP message body (after the 2-byte length prefix).
[[nodiscard]] const std::uint8_t* iex_tp_message_region(const IexTpHeaderView& header,
                                                        const std::uint8_t* payload,
                                                        std::size_t payload_len,
                                                        std::size_t& region_len) noexcept;

}  // namespace cxarb::parser
