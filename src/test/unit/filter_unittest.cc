#include <cstdint>
#include <cstring>

extern "C" {
#include "common/filter.h"
}

#include "gtest/gtest.h"

#define TEST_CUTOFF_HZ 110
#define TEST_LOOPTIME_US 1000

static filterApplyFnPtr selectedApplyFn(filterType_e filterType, float cutoffFrequency)
{
    filterApplyFnPtr applyFn = NULL;
    assignFilterApplyFn(filterType, cutoffFrequency, &applyFn);
    return applyFn;
}

TEST(FilterTest, AssignFilterApplyFnSelectsRequestedType)
{
    EXPECT_EQ((filterApplyFnPtr)pt1FilterApply, selectedApplyFn(FILTER_PT1, TEST_CUTOFF_HZ));
    EXPECT_EQ((filterApplyFnPtr)biquadFilterApply, selectedApplyFn(FILTER_BIQUAD, TEST_CUTOFF_HZ));
    EXPECT_EQ((filterApplyFnPtr)pt2FilterApply, selectedApplyFn(FILTER_PT2, TEST_CUTOFF_HZ));
    EXPECT_EQ((filterApplyFnPtr)pt3FilterApply, selectedApplyFn(FILTER_PT3, TEST_CUTOFF_HZ));
    EXPECT_EQ((filterApplyFnPtr)luluFilterApply, selectedApplyFn(FILTER_LULU, TEST_CUTOFF_HZ));
}

TEST(FilterTest, AssignFilterApplyFnWithZeroCutoffDisablesFilter)
{
    for (int type = FILTER_PT1; type <= FILTER_LULU; type++) {
        EXPECT_EQ((filterApplyFnPtr)nullFilterApply, selectedApplyFn(static_cast<filterType_e>(type), 0));
    }
}

TEST(FilterTest, InitFilterInitialisesRequestedType)
{
    const float dT = TEST_LOOPTIME_US * 1e-6f;

    for (int type = FILTER_PT1; type <= FILTER_LULU; type++) {
        filter_t expected;
        filter_t actual;
        memset(&expected, 0, sizeof(expected));
        memset(&actual, 0, sizeof(actual));

        switch (type) {
        case FILTER_PT1:
            pt1FilterInit(&expected.pt1, TEST_CUTOFF_HZ, dT);
            break;
        case FILTER_BIQUAD:
            biquadFilterInitLPF(&expected.biquad, TEST_CUTOFF_HZ, TEST_LOOPTIME_US);
            break;
        case FILTER_PT2:
            pt2FilterInit(&expected.pt2, pt2FilterGain(TEST_CUTOFF_HZ, dT));
            break;
        case FILTER_PT3:
            pt3FilterInit(&expected.pt3, pt3FilterGain(TEST_CUTOFF_HZ, dT));
            break;
        case FILTER_LULU:
            luluFilterInit(&expected.lulu, TEST_CUTOFF_HZ);
            break;
        }

        initFilter(static_cast<filterType_e>(type), &actual, TEST_CUTOFF_HZ, TEST_LOOPTIME_US);

        EXPECT_EQ(0, memcmp(&expected, &actual, sizeof(expected))) << "filter type " << type;
    }
}
