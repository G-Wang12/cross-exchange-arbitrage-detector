#pragma once

#include <cstddef>
#include <cstdint>

namespace cxarb::replay {

/// Non-owning view into a captured UDP payload. Valid only until the next `PcapReader::replay` callback returns.
struct UdpPacketView {
    const std::uint8_t* payload{nullptr};
    std::size_t payload_len{0};
    std::uint16_t src_port{0};
    std::uint16_t dst_port{0};
    /// Capture timestamp in nanoseconds since Unix epoch.
    std::uint64_t capture_ns{0};
    std::size_t wire_len{0};
};

}  // namespace cxarb::replay
