#pragma once

#include <atomic>

namespace cxarb::app {
struct PipelineContext;
}

namespace cxarb::ui {

/// Runs FTXUI fullscreen loop (~60 Hz) until `stop` is set. Must run on the **main** thread.
void run_tui_dashboard(cxarb::app::PipelineContext* ctx, std::atomic<bool>& stop) noexcept;

}  // namespace cxarb::ui
