#pragma once

#include <cstdint>
#include <string>

namespace cxarb::ui {

[[nodiscard]] std::string format_price_raw(std::int64_t price_raw);
[[nodiscard]] std::string trim_symbol(const char* symbol_field, std::size_t len = 8);

}  // namespace cxarb::ui
