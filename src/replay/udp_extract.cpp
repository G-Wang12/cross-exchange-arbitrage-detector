#include "cxarb/replay/udp_extract.hpp"

#include <cstring>

namespace cxarb::replay {

namespace {

constexpr std::size_t kEthHeaderLen = 14;
constexpr std::size_t kVlanTagLen = 4;
constexpr std::uint16_t kEthertypeVlan = 0x8100;
constexpr std::uint16_t kEthertypeIpv4 = 0x0800;
constexpr std::uint8_t kIpProtoUdp = 17;
constexpr std::size_t kUdpHeaderLen = 8;
constexpr int kDltEn10mb = 1;

std::uint16_t read_be16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

bool extract_ipv4_udp(const std::uint8_t* frame, std::size_t frame_len, std::size_t l3_offset,
                      UdpExtractResult& out) noexcept {
    if (l3_offset + 20 > frame_len) {
        out.status = UdpExtractStatus::Truncated;
        return false;
    }

    const std::uint8_t version_ihl = frame[l3_offset];
    if ((version_ihl >> 4) != 4) {
        out.status = UdpExtractStatus::NotUdp;
        return false;
    }

    const std::size_t ihl = static_cast<std::size_t>(version_ihl & 0x0Fu) * 4u;
    if (ihl < 20 || l3_offset + ihl > frame_len) {
        out.status = UdpExtractStatus::Truncated;
        return false;
    }

    if (frame[l3_offset + 9] != kIpProtoUdp) {
        out.status = UdpExtractStatus::NotUdp;
        return false;
    }

    const std::size_t udp_offset = l3_offset + ihl;
    if (udp_offset + kUdpHeaderLen > frame_len) {
        out.status = UdpExtractStatus::Truncated;
        return false;
    }

    const std::uint16_t udp_len = read_be16(frame + udp_offset + 4);
    if (udp_len < kUdpHeaderLen) {
        out.status = UdpExtractStatus::Truncated;
        return false;
    }

    const std::size_t payload_len = static_cast<std::size_t>(udp_len) - kUdpHeaderLen;
    const std::size_t payload_offset = udp_offset + kUdpHeaderLen;
    if (payload_offset + payload_len > frame_len) {
        out.status = UdpExtractStatus::Truncated;
        return false;
    }

    out.status = UdpExtractStatus::Ok;
    out.src_port = read_be16(frame + udp_offset);
    out.dst_port = read_be16(frame + udp_offset + 2);
    out.payload = frame + payload_offset;
    out.payload_len = payload_len;
    return true;
}

}  // namespace

UdpExtractResult extract_udp_payload(const std::uint8_t* frame, std::size_t frame_len,
                                     int link_type) noexcept {
    UdpExtractResult out{};
    if (frame == nullptr || frame_len == 0) {
        out.status = UdpExtractStatus::Truncated;
        return out;
    }

    if (link_type != kDltEn10mb) {
        out.status = UdpExtractStatus::UnsupportedLink;
        return out;
    }

    if (frame_len < kEthHeaderLen) {
        out.status = UdpExtractStatus::Truncated;
        return out;
    }

    std::size_t l3_offset = kEthHeaderLen;
    std::uint16_t ethertype = read_be16(frame + 12);

    if (ethertype == kEthertypeVlan) {
        if (frame_len < kEthHeaderLen + kVlanTagLen) {
            out.status = UdpExtractStatus::Truncated;
            return out;
        }
        ethertype = read_be16(frame + 16);
        l3_offset = kEthHeaderLen + kVlanTagLen;
    }

    if (ethertype != kEthertypeIpv4) {
        out.status = UdpExtractStatus::NotUdp;
        return out;
    }

    if (!extract_ipv4_udp(frame, frame_len, l3_offset, out)) {
        return out;
    }

    return out;
}

}  // namespace cxarb::replay
