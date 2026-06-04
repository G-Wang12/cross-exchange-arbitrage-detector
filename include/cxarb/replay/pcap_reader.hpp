#pragma once

#include <cstddef>
#include <cstdint>

#include "cxarb/replay/replay_mode.hpp"
#include "cxarb/replay/udp_packet_view.hpp"

namespace cxarb::replay {

struct PcapReplayConfig {
    /// Path to a `.pcap` / `.pcapng` file (setup phase only).
    const char* path{nullptr};
    ReplayMode mode{ReplayMode::Unthrottled};
    /// When non-zero, deliver only UDP packets where src or dst port matches.
    std::uint16_t udp_port_filter{0};
    /// Stop after this many delivered UDP packets (0 = no limit).
    std::uint64_t max_packets{0};
};

struct ReplayStats {
    std::uint64_t frames_total{0};
    std::uint64_t frames_udp{0};
    std::uint64_t frames_delivered{0};
    std::uint64_t frames_filtered{0};
    std::uint64_t frames_parse_skip{0};
};

enum class PcapReaderError : std::uint8_t {
    Ok,
    NotConfigured,
    OpenFailed,
    ReplayFailed,
};

#if defined(CXARB_HAS_LIBPCAP)

/// Offline pcap replay. No heap allocations during `replay()` after a successful `open()`.
class PcapReader {
public:
    using PacketHandler = void (*)(void* user_data, const UdpPacketView& packet) noexcept;

    PcapReader() noexcept = default;
    PcapReader(const PcapReader&) = delete;
    PcapReader& operator=(const PcapReader&) = delete;
    ~PcapReader();

    [[nodiscard]] PcapReaderError open(const PcapReplayConfig& config) noexcept;
    void close() noexcept;

    [[nodiscard]] bool is_open() const noexcept { return handle_ != nullptr; }

    /// Iterates the capture, invoking `handler` for each matching UDP payload.
    [[nodiscard]] PcapReaderError replay(PacketHandler handler, void* user_data) noexcept;

    [[nodiscard]] const ReplayStats& stats() const noexcept { return stats_; }
    [[nodiscard]] int datalink() const noexcept { return datalink_; }

    /// Last libpcap error string (NUL-terminated, static storage from libpcap). Valid after failures.
    [[nodiscard]] const char* last_error() const noexcept { return last_error_; }

private:
    void* handle_{nullptr};  // pcap_t*, opaque to avoid including pcap.h in the header
    PcapReplayConfig config_{};
    ReplayStats stats_{};
    int datalink_{0};
    char last_error_[256]{};
};

const char* to_string(PcapReaderError error) noexcept;

#endif  // CXARB_HAS_LIBPCAP

}  // namespace cxarb::replay
