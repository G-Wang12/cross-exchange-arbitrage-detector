#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>

#include "cxarb/arbitrage/detector.hpp"
#include "cxarb/concurrency/datagram_slot.hpp"
#include "cxarb/orderbook/l2_book.hpp"
#include "cxarb/parser/iex_deep.hpp"
#include "cxarb/telemetry/metrics.hpp"
#include "cxarb/version.hpp"

#if defined(CXARB_HAS_LIBPCAP)
#include <atomic>
#include <thread>

#include "cxarb/replay/pcap_reader.hpp"
#include "cxarb/replay/replay_mode.hpp"
#endif

namespace {

void print_usage(const char* prog) {
    std::cerr << "Usage: " << prog
              << " <pcap-file> [--mode unthrottled|realtime] [--port PORT] [--max N]\n"
              << "  --port   Filter UDP by src/dst port (0 = all). IEX DEEP often 10378 or ITF 32001\n"
              << "  --max    Stop after N delivered UDP packets (0 = entire file)\n"
              << "  --min-edge RAW   Min arb edge in IEX price units (4 dp, default 0)\n"
              << "  --baseline-ask-offset RAW  Shift baseline ask at compare time (demo)\n"
              << "  --baseline-bid-offset RAW  Shift baseline bid at compare time (demo)\n";
}

#if defined(CXARB_HAS_LIBPCAP)

struct PipelineContext {
    cxarb::concurrency::DatagramQueue queue;
    std::atomic<bool> replay_done{false};
    cxarb::concurrency::SpscQueueStats queue_stats{};
    cxarb::parser::DeepParseStats parse_stats{};
    cxarb::orderbook::L2BookEngine primary_book;
    cxarb::orderbook::L2BookEngine baseline_book;
    cxarb::arbitrage::ArbitrageDetector arb_detector;
    cxarb::telemetry::AtomicMetrics telemetry;
};

void maybe_check_arbitrage(PipelineContext* ctx, const cxarb::parser::PriceLevelUpdateView& update) noexcept {
    if (update.event_flags != cxarb::orderbook::kDeepEventComplete) {
        return;
    }

    const auto* primary = ctx->primary_book.find_symbol(update.symbol);
    const auto* baseline = ctx->baseline_book.find_symbol(update.symbol);
    if (primary == nullptr || baseline == nullptr) {
        return;
    }
    if (!primary->nbbo.valid || !baseline->nbbo.valid) {
        return;
    }

    ctx->arb_detector.on_nbbo_pair(update.symbol, primary->nbbo, baseline->nbbo, update.timestamp_ns);
}

void on_deep_message(void* user_data, const cxarb::parser::DeepMessageView& message,
                     cxarb::parser::BookUpdateKind kind) noexcept {
    auto* ctx = static_cast<PipelineContext*>(user_data);
    ctx->primary_book.on_deep_message(message, kind);
    ctx->baseline_book.on_deep_message(message, kind);

    if (kind == cxarb::parser::BookUpdateKind::LevelUpdateBuy ||
        kind == cxarb::parser::BookUpdateKind::LevelUpdateSell) {
        cxarb::parser::PriceLevelUpdateView update{};
        if (cxarb::parser::decode_price_level_update(message, update)) {
            maybe_check_arbitrage(ctx, update);
        }
    }
}

void consumer_thread_fn(PipelineContext* ctx) {
    cxarb::concurrency::DatagramSlot slot{};
    while (true) {
        if (ctx->queue.try_pop(slot)) {
            ++ctx->queue_stats.popped;
            const auto view = slot.as_view();
            (void)cxarb::parser::parse_deep_datagram(view.payload, view.payload_len, &on_deep_message,
                                                     ctx, &ctx->parse_stats);
            continue;
        }

        if (ctx->replay_done.load(std::memory_order_acquire)) {
            while (ctx->queue.try_pop(slot)) {
                ++ctx->queue_stats.popped;
                const auto view = slot.as_view();
                (void)cxarb::parser::parse_deep_datagram(view.payload, view.payload_len, &on_deep_message,
                                                       ctx, &ctx->parse_stats);
            }
            break;
        }

        std::this_thread::yield();
    }
}

void on_packet_queued(void* user_data, const cxarb::replay::UdpPacketView& packet) noexcept {
    auto* ctx = static_cast<PipelineContext*>(user_data);
    (void)cxarb::concurrency::try_enqueue_datagram(ctx->queue, packet, ctx->queue_stats);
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
    std::uint16_t port_filter = 0;
    std::uint64_t max_packets = 0;
    std::int64_t min_edge_raw = 0;
    std::int64_t baseline_ask_offset = 0;
    std::int64_t baseline_bid_offset = 0;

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

    static PipelineContext ctx;
    ctx.replay_done.store(false, std::memory_order_relaxed);
    ctx.queue_stats = {};
    ctx.parse_stats = {};
    ctx.primary_book.reset();
    ctx.baseline_book.reset();
    ctx.telemetry.reset();
    ctx.arb_detector = cxarb::arbitrage::ArbitrageDetector{
        cxarb::arbitrage::ArbitrageConfig{
            .min_edge_raw = min_edge_raw,
            .baseline_ask_offset_raw = baseline_ask_offset,
            .baseline_bid_offset_raw = baseline_bid_offset,
        },
    };
    ctx.arb_detector.set_telemetry(&ctx.telemetry);

    std::thread consumer(consumer_thread_fn, &ctx);

    const auto replay_err = reader.replay(&on_packet_queued, &ctx);
    ctx.replay_done.store(true, std::memory_order_release);
    consumer.join();

    if (replay_err != cxarb::replay::PcapReaderError::Ok) {
        std::cerr << "Replay error: " << cxarb::replay::to_string(replay_err) << " ("
                  << reader.last_error() << ")\n";
        return EXIT_FAILURE;
    }

    const auto& net = reader.stats();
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
