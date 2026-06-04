#include <array>
#include <cstdint>

#include <gtest/gtest.h>

#include "cxarb/replay/udp_extract.hpp"

namespace cxarb::replay {
namespace {

// Minimal Ethernet / IPv4 / UDP frame: UDP payload "DEEP" (0x44 0x45 0x45 0x50).
constexpr std::array<std::uint8_t, 46> kSampleFrame = {
    // Ethernet
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x08, 0x00,
    // IPv4 (20 bytes, UDP protocol)
    0x45, 0x00, 0x00, 0x1c, 0x00, 0x01, 0x00, 0x00, 0x40, 0x11, 0x00, 0x00, 0x0a, 0x00,
    0x00, 0x01, 0x0a, 0x00, 0x00, 0x02,
    // UDP (src 40000, dst 14310, len 12 = 8 hdr + 4 payload)
    0x9c, 0x40, 0x37, 0xe6, 0x00, 0x0c, 0x00, 0x00,
    // Payload
    0x44, 0x45, 0x45, 0x50,
};

TEST(UdpExtract, ParsesIpv4UdpPayload) {
    const auto result = extract_udp_payload(kSampleFrame.data(), kSampleFrame.size(), 1);
    ASSERT_EQ(result.status, UdpExtractStatus::Ok);
    EXPECT_EQ(result.src_port, 40000);
    EXPECT_EQ(result.dst_port, 14310);
    ASSERT_EQ(result.payload_len, 4u);
    EXPECT_EQ(result.payload[0], 0x44);
    EXPECT_EQ(result.payload[1], 0x45);
    EXPECT_EQ(result.payload[2], 0x45);
    EXPECT_EQ(result.payload[3], 0x50);
}

TEST(UdpExtract, RejectsNonIpv4Ethertype) {
    auto frame = kSampleFrame;
    frame[12] = 0x86;
    frame[13] = 0xDD;  // IPv6
    const auto result = extract_udp_payload(frame.data(), frame.size(), 1);
    EXPECT_EQ(result.status, UdpExtractStatus::NotUdp);
}

TEST(UdpExtract, RejectsTruncatedFrame) {
    const auto result = extract_udp_payload(kSampleFrame.data(), 10, 1);
    EXPECT_EQ(result.status, UdpExtractStatus::Truncated);
}

TEST(UdpExtract, RejectsUnsupportedDatalink) {
    const auto result = extract_udp_payload(kSampleFrame.data(), kSampleFrame.size(), 101);
    EXPECT_EQ(result.status, UdpExtractStatus::UnsupportedLink);
}

}  // namespace
}  // namespace cxarb::replay
