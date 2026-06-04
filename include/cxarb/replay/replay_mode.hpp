#pragma once

#include <cstdint>

namespace cxarb::replay {

enum class ReplayMode : std::uint8_t {
    /// Process packets as fast as possible (backtest).
    Unthrottled,
    /// Pace replay to wall-clock using capture timestamps (1x demo).
    Realtime,
};

}  // namespace cxarb::replay
