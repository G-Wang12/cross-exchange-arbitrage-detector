#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>

#include "cxarb/version.hpp"

#if defined(CXARB_HAS_LIBPCAP)
#include "cxarb/replay/pcap_reader.hpp"
#include "cxarb/replay/replay_mode.hpp"
#endif

namespace {

void print_usage(const char* prog) {
    std::cerr << "Usage: " << prog
              << " <pcap-file> [--mode unthrottled|realtime] [--port PORT] [--max N]\n"
              << "  --port   Filter UDP by src/dst port (0 = all). IEX DEEP default: 14310\n"
              << "  --max    Stop after N delivered UDP packets (0 = entire file)\n";
}

#if defined(CXARB_HAS_LIBPCAP)

struct ReplayContext {
    std::uint64_t bytes{0};
};

void on_packet(void* user_data, const cxarb::replay::UdpPacketView& packet) noexcept {
    auto* ctx = static_cast<ReplayContext*>(user_data);
    ctx->bytes += packet.payload_len;
}

cxarb::replay::ReplayMode parse_mode(std::string_view arg) {
    if (arg == "realtime" || arg == "1x") {
        return cxarb::replay::ReplayMode::Realtime;
    }
    return cxarb::replay::ReplayMode::Unthrottled;
}

int run_replay(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    const char* pcap_path = argv[1];
    auto mode = cxarb::replay::ReplayMode::Unthrottled;
    std::uint16_t port_filter = 14310;
    std::uint64_t max_packets = 0;

    for (int i = 2; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--mode" && i + 1 < argc) {
            mode = parse_mode(argv[++i]);
        } else if (arg == "--port" && i + 1 < argc) {
            port_filter = static_cast<std::uint16_t>(std::strtoul(argv[++i], nullptr, 10));
        } else if (arg == "--max" && i + 1 < argc) {
            max_packets = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return EXIT_SUCCESS;
        } else {
            std::cerr << "Unknown argument: " << arg << '\n';
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    cxarb::replay::PcapReader reader;
    cxarb::replay::PcapReplayConfig config{};
    config.path = pcap_path;
    config.mode = mode;
    config.udp_port_filter = port_filter;
    config.max_packets = max_packets;

    const auto open_err = reader.open(config);
    if (open_err != cxarb::replay::PcapReaderError::Ok) {
        std::cerr << "Failed to open pcap: " << cxarb::replay::to_string(open_err) << " ("
                  << reader.last_error() << ")\n";
        return EXIT_FAILURE;
    }

    ReplayContext ctx;
    const auto replay_err = reader.replay(&on_packet, &ctx);
    if (replay_err != cxarb::replay::PcapReaderError::Ok) {
        std::cerr << "Replay error: " << cxarb::replay::to_string(replay_err) << " ("
                  << reader.last_error() << ")\n";
        return EXIT_FAILURE;
    }

    const auto& stats = reader.stats();
    std::cout << "Replay complete\n"
              << "  frames_total:     " << stats.frames_total << '\n'
              << "  frames_udp:       " << stats.frames_udp << '\n'
              << "  frames_delivered: " << stats.frames_delivered << '\n'
              << "  frames_filtered:  " << stats.frames_filtered << '\n'
              << "  frames_skipped:   " << stats.frames_parse_skip << '\n'
              << "  payload_bytes:    " << ctx.bytes << '\n';

    return EXIT_SUCCESS;
}

#endif  // CXARB_HAS_LIBPCAP

}  // namespace

int main(int argc, char* argv[]) {
#if defined(CXARB_HAS_LIBPCAP)
    if (argc >= 2) {
        return run_replay(argc, argv);
    }
    std::cout << "cxarb simulator v" << cxarb::kVersion << " (libpcap enabled)\n";
    print_usage(argv[0]);
    return EXIT_FAILURE;
#else
    (void)argc;
    (void)argv;
    std::cout << "cxarb simulator v" << cxarb::kVersion << '\n';
    std::cerr << "Built without libpcap. Install libpcap and reconfigure.\n";
    return EXIT_FAILURE;
#endif
}
