#pragma once

#include <cstddef>
#include <cstdint>

namespace cxarb::parser {

// IEX Transport Protocol (IEX-TP)
inline constexpr std::size_t kIexTpHeaderSize = 40;
inline constexpr std::uint16_t kIexProtocolDeep = 0x8004;
inline constexpr std::uint8_t kIexTpVersion = 1;

// IEX DEEP v1.x — message type bytes (message data, offset 0)
inline constexpr std::uint8_t kDeepSystemEvent = 0x53;           // 'S'
inline constexpr std::uint8_t kDeepSecurityDirectory = 0x44;     // 'D'
inline constexpr std::uint8_t kDeepSecurityEvent = 0x45;         // 'E'
inline constexpr std::uint8_t kDeepPriceLevelSell = 0x35;        // '5'
inline constexpr std::uint8_t kDeepPriceLevelBuy = 0x38;          // '8'
inline constexpr std::uint8_t kDeepTradeReport = 0x54;           // 'T'
inline constexpr std::uint8_t kDeepOfficialPrice = 0x58;         // 'X'
inline constexpr std::uint8_t kDeepTradeBreak = 0x42;            // 'B'

inline constexpr std::size_t kDeepSymbolLen = 8;
inline constexpr std::size_t kDeepPriceLevelUpdateSize = 30;
inline constexpr std::size_t kDeepTradeReportSize = 38;
inline constexpr std::size_t kDeepSystemEventSize = 10;

}  // namespace cxarb::parser
