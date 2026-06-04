#pragma once

#include <atomic>

#include "cxarb/arbitrage/detector.hpp"
#include "cxarb/concurrency/datagram_slot.hpp"
#include "cxarb/orderbook/l2_book.hpp"
#include "cxarb/parser/iex_deep.hpp"
#include "cxarb/replay/pcap_reader.hpp"
#include "cxarb/telemetry/atomic_metrics.hpp"

namespace cxarb::app {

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

void consumer_thread_fn(PipelineContext* ctx) noexcept;
void on_packet_queued(void* user_data, const cxarb::replay::UdpPacketView& packet) noexcept;
void on_deep_message(void* user_data, const cxarb::parser::DeepMessageView& message,
                     cxarb::parser::BookUpdateKind kind) noexcept;

}  // namespace cxarb::app
