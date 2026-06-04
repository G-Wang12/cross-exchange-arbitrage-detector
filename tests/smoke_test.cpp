#include <gtest/gtest.h>

#include "cxarb/version.hpp"

TEST(CxarbSmoke, VersionIsSet) {
    EXPECT_STREQ(cxarb::kVersion, "0.1.0");
}

TEST(CxarbSmoke, LibraryLinks) {
    SUCCEED();
}
