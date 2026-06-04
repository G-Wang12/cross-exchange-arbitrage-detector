#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "cxarb/concurrency/spsc_queue.hpp"
#include "cxarb/replay/udp_packet_view.hpp"

namespace cxarb::concurrency {

/// Maximum UDP payload copied across the SPSC boundary (setup-sized buffer per slot).
inline constexpr std::size_t kMaxDatagramPayload = 2048;

struct alignas(64) DatagramSlot {
    std::uint16_t payload_len{0};
    std::uint16_t src_port{0};
    std::uint16_t dst_port{0};
    std::uint64_t capture_ns{0};
    std::uint8_t payload[kMaxDatagramPayload]{};

    [[nodiscard]] bool assign_from(const cxarb::replay::UdpPacketView& packet) noexcept {
        if (packet.payload == nullptr || packet.payload_len > kMaxDatagramPayload) {
            return false;
        }
        payload_len = static_cast<std::uint16_t>(packet.payload_len);
        src_port = packet.src_port;
        dst_port = packet.dst_port;
        capture_ns = packet.capture_ns;
        if (payload_len > 0) {
            std::memcpy(payload, packet.payload, payload_len);
        }
        return true;
    }

    [[nodiscard]] cxarb::replay::UdpPacketView as_view() const noexcept {
        cxarb::replay::UdpPacketView view{};
        view.payload = payload;
        view.payload_len = payload_len;
        view.src_port = src_port;
        view.dst_port = dst_port;
        view.capture_ns = capture_ns;
        view.wire_len = payload_len;
        return view;
    }
};

inline constexpr std::size_t kDefaultDatagramQueueCapacity = 1024;

using DatagramQueue = SpscQueue<DatagramSlot, kDefaultDatagramQueueCapacity>;

/// Producer: copy pcap view into a slot and push (pcap buffer is not valid after callback returns).
[[nodiscard]] inline bool try_enqueue_datagram(DatagramQueue& queue,
                                    const cxarb::replay::UdpPacketView& packet,
                                    SpscQueueStats& stats) noexcept {
    DatagramSlot slot{};
    if (!slot.assign_from(packet)) {
        ++stats.oversize_drops;
        return false;
    }
    if (queue.try_push(std::move(slot))) {
        ++stats.pushed;
        return true;
    }
    ++stats.push_failed;
    return false;
}

}  // namespace cxarb::concurrency
