#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>

#include "cxarb/version.hpp"

#if defined(CXARB_HAS_LIBPCAP)

#include <atomic>
#include <thread>
#include <unistd.h>

#include "cxarb/app/pipeline_context.hpp"
#include "cxarb/arbitrage/detector.hpp"
#include "cxarb/replay/pcap_reader.hpp"
#include "cxarb/replay/replay_mode.hpp"
#include "cxarb/telemetry/metrics.hpp"

#if defined(CXARB_HAS_FTXUI)
#include "cxarb/ui/tui_dashboard.hpp"
#endif

namespace {

void print_usage(const char* prog) {
    std::cerr << "Usage: " << prog
              << " <pcap-file> [--mode unthrottled|realtime] [--port PORT] [--max N] [--tui]\n"
              << "  --port   Filter UDP by src/dst port (0 = all). IEX DEEP often 10378 or ITF 32001\n"
              << "  --max    Stop after N delivered UDP packets (0 = entire file)\n"
              << "  --min-edge RAW   Min arb edge in IEX price units (4 dp, default 0)\n"
              << "  --baseline-ask-offset RAW  Shift baseline ask at compare time (demo)\n"
              << "  --baseline-bid-offset RAW  Shift baseline bid at compare time (demo)\n"
#if defined(CXARB_HAS_FTXUI)
              << "  --tui    FTXUI dashboard (~60 fps, requires -DCXARB_BUILD_UI=ON)\n";
#else
              << "  --tui    (not built; reconfigure with -DCXARB_BUILD_UI=ON)\n";
#endif
}

cxarb::replay::ReplayMode parse_mode(std::string_view arg) {
    if (arg == "realtime" || arg == "1x") {
        return cxarb::replay::ReplayMode::Realtime;
    }
    return cxarb::replay::ReplayMode::Unthrottled;
}

void print_summary(const cxarb::app::PipelineContext& ctx, const cxarb::replay::ReplayStats& net) {
    const auto& qs = ctx.queue_stats;
    const auto& ps = ctx.parse_stats;
    const auto& bs = ctx.primary_book.stats();
    const auto telem = cxarb::telemetry::snapshot(ctx.telemetry);
    std::cout << "Replay complete (SPSC pipeline)\n"
              << "  frames_delivered: " << net.frames_delivered << '\n'
              << "  queue_pushed:     " << qs.pushed << '\n'
              << "  queue_popped:     " << qs.popped << '\n'
              << "  queue_full:       " << qs.push_failed << '\n'
              << "  queue_oversize:   " << qs.oversize_drops << '\n'
              << "  deep_datagrams:   " << ps.datagrams << '\n'
              << "  deep_messages:    " << ps.messages_total << '\n'
              << "  price_level_buy:  " << ps.price_level_buy << '\n'
              << "  price_level_sell: " << ps.price_level_sell << '\n'
              << "  trade_reports:    " << ps.trade_reports << '\n'
              << "  system_events:    " << ps.system_events << '\n'
              << "  unknown_msgs:     " << ps.messages_unknown << '\n'
              << "  parse_errors:     " << ps.parse_errors << '\n'
              << "  symbols_tracked:  " << ctx.primary_book.symbol_count() << '\n'
              << "  book_plu_updates: " << bs.price_level_updates << '\n'
              << "  book_nbbo_refresh:" << bs.nbbo_refreshes << '\n'
              << "  book_trades:      " << bs.trades << '\n'
              << "  arb_comparisons:  " << telem.comparisons << '\n'
              << "  arb_opportunities:" << telem.opportunities << '\n'
              << "  arb_best_edge:    " << telem.best_edge_raw << '\n';
}

int run_replay(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    const std::string_view first{argv[1]};
    if (first == "--help" || first == "-h") {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }

    const char* pcap_path = argv[1];
    auto mode = cxarb::replay::ReplayMode::Unthrottled;
    std::uint16_t port_filter = 0;
    std::uint64_t max_packets = 0;
    std::int64_t min_edge_raw = 0;
    std::int64_t baseline_ask_offset = 0;
    std::int64_t baseline_bid_offset = 0;
    bool use_tui = false;

    for (int i = 2; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--mode" && i + 1 < argc) {
            mode = parse_mode(argv[++i]);
        } else if (arg == "--port" && i + 1 < argc) {
            port_filter = static_cast<std::uint16_t>(std::strtoul(argv[++i], nullptr, 10));
        } else if (arg == "--max" && i + 1 < argc) {
            max_packets = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--min-edge" && i + 1 < argc) {
            min_edge_raw = std::strtoll(argv[++i], nullptr, 10);
        } else if (arg == "--baseline-ask-offset" && i + 1 < argc) {
            baseline_ask_offset = std::strtoll(argv[++i], nullptr, 10);
        } else if (arg == "--baseline-bid-offset" && i + 1 < argc) {
            baseline_bid_offset = std::strtoll(argv[++i], nullptr, 10);
        } else if (arg == "--tui") {
            use_tui = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return EXIT_SUCCESS;
        } else {
            std::cerr << "Unknown argument: " << arg << '\n';
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

#if !defined(CXARB_HAS_FTXUI)
    if (use_tui) {
        std::cerr << "TUI requested but binary was built without FTXUI. Reconfigure with -DCXARB_BUILD_UI=ON\n";
        return EXIT_FAILURE;
    }
#endif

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

    static cxarb::app::PipelineContext ctx;
    ctx.replay_done.store(false, std::memory_order_relaxed);
    ctx.queue_stats = {};
    ctx.parse_stats = {};
    ctx.primary_book.reset();
    ctx.baseline_book.reset();
    ctx.telemetry.reset();
    ctx.arb_detector = cxarb::arbitrage::ArbitrageDetector{
        cxarb::arbitrage::ArbitrageConfig{
            .min_edge_raw = min_edge_raw,
            .baseline_bid_offset_raw = baseline_bid_offset,
            .baseline_ask_offset_raw = baseline_ask_offset,
        },
    };
    ctx.arb_detector.set_telemetry(&ctx.telemetry);

    std::atomic<bool> ui_stop{false};
    cxarb::replay::PcapReaderError replay_err = cxarb::replay::PcapReaderError::Ok;

#if defined(CXARB_HAS_FTXUI)
    if (use_tui) {
        if (!isatty(STDOUT_FILENO)) {
            std::cerr << "Warning: not a terminal (TTY). The dashboard may not render in IDE "
                         "terminals — try macOS Terminal.app or iTerm.\n";
        }

        // FTXUI requires screen.Loop() on the main thread; replay runs in the background.
        std::thread pipeline_thread([&] {
            std::thread consumer(cxarb::app::consumer_thread_fn, &ctx);
            replay_err = reader.replay(&cxarb::app::on_packet_queued, &ctx);
            ctx.replay_done.store(true, std::memory_order_release);
            consumer.join();
        });

        cxarb::ui::run_tui_dashboard(&ctx, ui_stop);
        ui_stop.store(true, std::memory_order_release);
        pipeline_thread.join();
    } else
#endif
    {
        std::thread consumer(cxarb::app::consumer_thread_fn, &ctx);
        replay_err = reader.replay(&cxarb::app::on_packet_queued, &ctx);
        ctx.replay_done.store(true, std::memory_order_release);
        consumer.join();
    }

    if (replay_err != cxarb::replay::PcapReaderError::Ok) {
        std::cerr << "Replay error: " << cxarb::replay::to_string(replay_err) << " ("
                  << reader.last_error() << ")\n";
        return EXIT_FAILURE;
    }

    if (!use_tui) {
        print_summary(ctx, reader.stats());
    }

    return EXIT_SUCCESS;
}

}  // namespace

#endif  // CXARB_HAS_LIBPCAP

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
