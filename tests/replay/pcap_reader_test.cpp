#include <gtest/gtest.h>

#if defined(CXARB_HAS_LIBPCAP)

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "cxarb/replay/pcap_reader.hpp"

namespace cxarb::replay {
namespace {

struct CountCtx {
    std::uint64_t packets{0};
    std::uint64_t bytes{0};
};

void count_handler(void* user_data, const UdpPacketView& packet) noexcept {
    auto* ctx = static_cast<CountCtx*>(user_data);
    ++ctx->packets;
    ctx->bytes += packet.payload_len;
}

bool write_minimal_pcap(const std::filesystem::path& path) {
    constexpr std::array<std::uint8_t, 46> frame = {
        0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x08, 0x00,
        0x45, 0x00, 0x00, 0x1c, 0x00, 0x01, 0x00, 0x00, 0x40, 0x11, 0x00, 0x00, 0x0a, 0x00,
        0x00, 0x01, 0x0a, 0x00, 0x00, 0x02, 0x9c, 0x40, 0x37, 0xe6, 0x00, 0x0c, 0x00, 0x00,
        0x44, 0x45, 0x45, 0x50,
    };

    constexpr std::array<std::uint8_t, 24> global_header = {
        0xd4, 0xc3, 0xb2, 0xa1, 0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    };
    constexpr std::array<std::uint8_t, 16> record_header = {
        0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x2e, 0x00, 0x00, 0x00, 0x2e, 0x00, 0x00, 0x00,
    };

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(global_header.data()),
              static_cast<std::streamsize>(global_header.size()));
    out.write(reinterpret_cast<const char*>(record_header.data()),
              static_cast<std::streamsize>(record_header.size()));
    out.write(reinterpret_cast<const char*>(frame.data()), static_cast<std::streamsize>(frame.size()));
    return out.good();
}

TEST(PcapReader, ReplaysWrittenPcap) {
    const auto path = std::filesystem::temp_directory_path() / "cxarb_test.pcap";
    ASSERT_TRUE(write_minimal_pcap(path));

    const std::string path_str = path.string();

    PcapReader reader;
    PcapReplayConfig config{};
    config.path = path_str.c_str();
    config.udp_port_filter = 14310;

    ASSERT_EQ(reader.open(config), PcapReaderError::Ok);

    CountCtx ctx;
    ASSERT_EQ(reader.replay(&count_handler, &ctx), PcapReaderError::Ok)
        << reader.last_error();
    EXPECT_EQ(ctx.packets, 1u);
    EXPECT_EQ(ctx.bytes, 4u);
    EXPECT_EQ(reader.stats().frames_delivered, 1u);

    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(PcapReader, OpenFailsOnMissingFile) {
    PcapReader reader;
    PcapReplayConfig config{};
    config.path = "/nonexistent/cxarb_missing.pcap";
    EXPECT_EQ(reader.open(config), PcapReaderError::OpenFailed);
}

}  // namespace
}  // namespace cxarb::replay

#endif  // CXARB_HAS_LIBPCAP
