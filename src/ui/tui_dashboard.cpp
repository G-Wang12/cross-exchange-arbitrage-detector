#include "cxarb/ui/tui_dashboard.hpp"

#include <chrono>
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_base.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <string>
#include <thread>

#include "cxarb/app/pipeline_context.hpp"
#include "cxarb/arbitrage/opportunity.hpp"
#include "cxarb/telemetry/metrics.hpp"
#include "cxarb/ui/format.hpp"
#include "cxarb/version.hpp"

namespace cxarb::ui {
namespace {

using namespace ftxui;

std::string format_u64(const std::uint64_t v) { return std::to_string(v); }

Element metric_row(const std::string& label, const std::string& value) {
    return hbox({text(label) | size(WIDTH, EQUAL, 28), text(value) | color(Color::CyanLight)});
}

Element build_dashboard(cxarb::app::PipelineContext* ctx) {
    const auto telem = cxarb::telemetry::snapshot(ctx->telemetry);
    const auto& qs = ctx->queue_stats;
    const auto& ps = ctx->parse_stats;
    const auto& bs = ctx->primary_book.stats();

    const std::size_t queue_depth = ctx->queue.size_approx();
    const std::size_t queue_cap = cxarb::concurrency::kDefaultDatagramQueueCapacity - 1;
    const float queue_fill =
        queue_cap > 0 ? static_cast<float>(queue_depth) / static_cast<float>(queue_cap) : 0.f;

    Elements recent_rows;
    const std::size_t recent_n = ctx->arb_detector.recent_count();
    const std::size_t show = std::min(recent_n, std::size_t{5});
    for (std::size_t i = 0; i < show; ++i) {
        const std::size_t idx = recent_n - 1 - i;
        const auto& opp = ctx->arb_detector.recent(idx);
        const char* dir = opp.direction == cxarb::arbitrage::ArbDirection::BuyBaselineSellPrimary
                              ? "B baseline / S primary"
                              : "B primary / S baseline";
        recent_rows.push_back(
            text(trim_symbol(opp.symbol) + "  " + dir + "  edge=" + format_price_raw(opp.edge_raw) +
                 "  sz=" + std::to_string(opp.size)));
    }
    if (recent_rows.empty()) {
        recent_rows.push_back(text("(none yet)"));
    }

    const bool done = ctx->replay_done.load(std::memory_order_acquire);

    return vbox({
        text("cxarb cross-exchange arbitrage detector") | bold | color(Color::Yellow),
        text(std::string("v") + cxarb::kVersion + (done ? "  [REPLAY DONE]" : "  [LIVE REPLAY]")) |
            dim,
        separator(),
        text("Queue / replay") | underlined,
        metric_row("Queue depth", format_u64(queue_depth) + " / " + format_u64(queue_cap)),
        hbox({text("Fill ") | dim, gauge(queue_fill) | flex}),
        metric_row("Pushed", format_u64(qs.pushed)),
        metric_row("Popped", format_u64(qs.popped)),
        metric_row("Full (drops)", format_u64(qs.push_failed)),
        separator(),
        text("Parser / books") | underlined,
        metric_row("DEEP datagrams", format_u64(ps.datagrams)),
        metric_row("DEEP messages", format_u64(ps.messages_total)),
        metric_row("Symbols", format_u64(ctx->primary_book.symbol_count())),
        metric_row("PLU updates", format_u64(bs.price_level_updates)),
        metric_row("NBBO refreshes", format_u64(bs.nbbo_refreshes)),
        separator(),
        text("Arbitrage") | underlined,
        metric_row("Comparisons", format_u64(telem.comparisons)),
        metric_row("Opportunities", format_u64(telem.opportunities)),
        metric_row("  buy baseline", format_u64(telem.opportunities_buy_baseline)),
        metric_row("  buy primary", format_u64(telem.opportunities_buy_primary)),
        metric_row("Best edge (raw)", format_u64(static_cast<std::uint64_t>(telem.best_edge_raw))),
        metric_row("Best edge ($)", format_price_raw(telem.best_edge_raw)),
        separator(),
        text("Recent signals (latest first)") | underlined,
        vbox(recent_rows),
        separator(),
        text("q = quit early") | dim | center,
    });
}

}  // namespace

void run_tui_dashboard(cxarb::app::PipelineContext* ctx, std::atomic<bool>& stop) noexcept {
    if (ctx == nullptr) {
        return;
    }

    auto screen = ScreenInteractive::Fullscreen();
    auto renderer = Renderer([&] { return build_dashboard(ctx); });

    std::thread refresher([&] {
        constexpr auto kFrame = std::chrono::milliseconds(16);
        while (!stop.load(std::memory_order_acquire)) {
            screen.Post(Event::Custom);
            std::this_thread::sleep_for(kFrame);
        }
        screen.ExitLoopClosure()();
    });

    auto component = CatchEvent(renderer, [&](const Event& event) {
        if (event == Event::Character('q') || event == Event::Escape) {
            stop.store(true, std::memory_order_release);
            screen.ExitLoopClosure()();
            return true;
        }
        return false;
    });

    screen.Loop(component);
    stop.store(true, std::memory_order_release);
    if (refresher.joinable()) {
        refresher.join();
    }
}

}  // namespace cxarb::ui
