#include <gtest/gtest.h>

#include "cxarb/ui/format.hpp"

namespace cxarb::ui {
namespace {

TEST(UiFormat, FormatsIexPrice) {
    EXPECT_EQ(format_price_raw(990500), "99.0500");
    EXPECT_EQ(format_price_raw(10000), "1.0000");
}

TEST(UiFormat, TrimsSymbolSpaces) {
    constexpr char sym[] = {'Z', 'I', 'E', 'X', 'T', ' ', ' ', ' '};
    EXPECT_EQ(trim_symbol(sym), "ZIEXT");
}

}  // namespace
}  // namespace cxarb::ui
