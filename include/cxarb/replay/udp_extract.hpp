#pragma once

#include <cstddef>
#include <cstdint>

namespace cxarb::replay {

enum class UdpExtractStatus : std::uint8_t {
    Ok,
    Truncated,
    NotUdp,
    UnsupportedLink,
};

struct UdpExtractResult {
    UdpExtractStatus status{UdpExtractStatus::Truncated};
    const std::uint8_t* payload{nullptr};
    std::size_t payload_len{0};
    std::uint16_t src_port{0};
    std::uint16_t dst_port{0};
};

/// Zero-copy parse of Ethernet (DLT_EN10MB) → IPv4 → UDP payload.
/// `link_type` is the pcap datalink (e.g. `DLT_EN10MB` == 1).
[[nodiscard]] UdpExtractResult extract_udp_payload(const std::uint8_t* frame,
                                                   std::size_t frame_len,
                                                   int link_type) noexcept;

}  // namespace cxarb::replay
