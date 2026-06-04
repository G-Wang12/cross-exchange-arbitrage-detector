#include "cxarb/ui/format.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace cxarb::ui {

std::string format_price_raw(const std::int64_t price_raw) {
    const double dollars = static_cast<double>(price_raw) / 10000.0;
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%.4f", dollars);
    return buf;
}

std::string trim_symbol(const char* symbol_field, const std::size_t len) {
    if (symbol_field == nullptr || len == 0) {
        return "";
    }
    std::size_t end = len;
    while (end > 0 && symbol_field[end - 1] == ' ') {
        --end;
    }
    return std::string(symbol_field, end);
}

}  // namespace cxarb::ui
