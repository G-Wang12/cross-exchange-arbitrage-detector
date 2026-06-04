#include "cxarb/parser/iex_tp.hpp"

#include <cstring>

#include "cxarb/parser/iex_constants.hpp"

namespace cxarb::parser {

namespace {

std::uint16_t read_u16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* p) noexcept {
    return static_cast<std::uint64_t>(read_u32(p)) |
           (static_cast<std::uint64_t>(read_u32(p + 4)) << 32);
}

}  // namespace

IexTpParseStatus parse_iex_tp_header(const std::uint8_t* payload, std::size_t payload_len,
                                     IexTpHeaderView& out) noexcept {
    out = {};
    if (payload == nullptr || payload_len < kIexTpHeaderSize) {
        return IexTpParseStatus::Truncated;
    }

    out.raw = payload;
    out.version = payload[0];
    out.protocol_id = read_u16(payload + 2);
    out.channel_id = read_u32(payload + 4);
    out.session_id = read_u32(payload + 8);
    out.payload_length = read_u16(payload + 12);
    out.message_count = read_u16(payload + 14);
    out.sequence = read_u64(payload + 16);
    out.send_time_ns = read_u64(payload + 24);

    const std::size_t expected = kIexTpHeaderSize + static_cast<std::size_t>(out.payload_length);
    if (expected > payload_len) {
        return IexTpParseStatus::Truncated;
    }

    return IexTpParseStatus::Ok;
}

const std::uint8_t* iex_tp_message_region(const IexTpHeaderView& header, const std::uint8_t* payload,
                                          std::size_t payload_len, std::size_t& region_len) noexcept {
    region_len = 0;
    if (header.raw == nullptr || payload == nullptr || payload_len < kIexTpHeaderSize) {
        return nullptr;
    }

    region_len = static_cast<std::size_t>(header.payload_length);
    if (kIexTpHeaderSize + region_len > payload_len) {
        region_len = 0;
        return nullptr;
    }

    return payload + kIexTpHeaderSize;
}

}  // namespace cxarb::parser
