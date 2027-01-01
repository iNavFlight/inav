#include <cstdint>

extern "C" {
#include "common/typeconversion.h"
}

#include "gtest/gtest.h"

TEST(TypeConversionTest, ParseHex)
{
    uint32_t value = 0;

    EXPECT_TRUE(parseHex("77", &value));
    EXPECT_EQ(value, 0x77u);
    EXPECT_TRUE(parseHex("aBcD", &value));
    EXPECT_EQ(value, 0xABCDu);
    EXPECT_TRUE(parseHex("FFFFFFFF", &value));
    EXPECT_EQ(value, 0xFFFFFFFFu);
}

TEST(TypeConversionTest, ParseHexRejectsInvalidInput)
{
    uint32_t value = 42;

    EXPECT_FALSE(parseHex("", &value));
    EXPECT_FALSE(parseHex("7G", &value));
    EXPECT_FALSE(parseHex("0x77", &value));
    EXPECT_FALSE(parseHex("-1", &value));
    EXPECT_FALSE(parseHex("100000000", &value));
    EXPECT_EQ(value, 42u);
}
