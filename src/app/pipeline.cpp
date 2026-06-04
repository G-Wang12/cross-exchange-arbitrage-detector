#include "cxarb/app/pipeline_context.hpp"

#include <thread>

namespace cxarb::app {

namespace {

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

}  // namespace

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

void consumer_thread_fn(PipelineContext* ctx) noexcept {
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

}  // namespace cxarb::app
