#include <gtest/gtest.h>

extern "C" {
#include "platform.h"
#include "drivers/bus_i2c.h"
}

TEST(I2cAddressResults, CompletionOnAnotherSensorCannotClearAnError)
{
    i2cAddrResults_t results = {};
    for (unsigned failedAddress = 0; failedAddress < 128; failedAddress++) {
        i2cAddrResultSet(&results, failedAddress, true);
        for (unsigned other = 0; other < 128; other++) {
            if (other != failedAddress) {
                i2cAddrResultSet(&results, other, false);
                EXPECT_FALSE(i2cAddrResultFailed(&results, other));
            }
            EXPECT_TRUE(i2cAddrResultFailed(&results, failedAddress));
        }
        i2cAddrResultSet(&results, failedAddress, false);
        EXPECT_FALSE(i2cAddrResultFailed(&results, failedAddress));
    }
}

TEST(I2cAddressResults, SameAddressOnSeparateBusesHasIndependentStatus)
{
    i2cAddrResults_t first = {};
    i2cAddrResults_t second = {};
    i2cAddrResultSet(&first, 0x76, true);
    i2cAddrResultSet(&second, 0x76, false);
    EXPECT_TRUE(i2cAddrResultFailed(&first, 0x76));
    EXPECT_FALSE(i2cAddrResultFailed(&second, 0x76));
}
