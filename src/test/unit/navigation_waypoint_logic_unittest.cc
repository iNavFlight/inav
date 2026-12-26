#include <gtest/gtest.h>

extern "C" {
#include "navigation/navigation_waypoint_logic.h"
}

TEST(NavigationWaypointLogicTest, ResolvesFirstAndLastWaypointInSingleMission)
{
    int16_t absoluteIndex = -1;

    EXPECT_TRUE(navMissionRelativeWaypointIndexToAbsolute(0, 0, 4, 60, &absoluteIndex));
    EXPECT_EQ(0, absoluteIndex);
    EXPECT_TRUE(navMissionRelativeWaypointIndexToAbsolute(3, 0, 4, 60, &absoluteIndex));
    EXPECT_EQ(3, absoluteIndex);
}

TEST(NavigationWaypointLogicTest, ResolvesRelativeIndexInsideSelectedMultiMission)
{
    int16_t absoluteIndex = -1;

    EXPECT_TRUE(navMissionRelativeWaypointIndexToAbsolute(0, 5, 4, 60, &absoluteIndex));
    EXPECT_EQ(5, absoluteIndex);
    EXPECT_TRUE(navMissionRelativeWaypointIndexToAbsolute(3, 5, 4, 60, &absoluteIndex));
    EXPECT_EQ(8, absoluteIndex);
}

TEST(NavigationWaypointLogicTest, RejectsIndexesOutsideSelectedMission)
{
    int16_t absoluteIndex = -1;

    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(-1, 5, 4, 60, &absoluteIndex));
    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(4, 5, 4, 60, &absoluteIndex));
    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(0, -1, 4, 60, &absoluteIndex));
    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(0, 5, 0, 60, &absoluteIndex));
    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(0, 58, 4, 60, &absoluteIndex));
    EXPECT_FALSE(navMissionRelativeWaypointIndexToAbsolute(0, 5, 4, 60, nullptr));
}

// 8 safehome records, then 9 mission records
static bool uploadWaypoint(uint8_t number, bool isLast, uint8_t *missionIndex, uint8_t *approachIndex)
{
    return navMissionUploadApproachIndex(number, isLast, 120, 8, 17, missionIndex, approachIndex);
}

TEST(NavigationWaypointLogicTest, RepeatedUploadsKeepUsingTheFirstMissionApproach)
{
    uint8_t missionIndex = 0;

    for (int upload = 0; upload < 300; upload++) {
        for (uint8_t number = 1; number <= 3; number++) {
            uint8_t approachIndex = 0;
            EXPECT_TRUE(uploadWaypoint(number, number == 3, &missionIndex, &approachIndex));
            EXPECT_EQ(8, approachIndex);
        }
    }
}

TEST(NavigationWaypointLogicTest, MultiMissionUploadUsesOneApproachPerMission)
{
    uint8_t missionIndex = 0;
    uint8_t number = 1;

    for (uint8_t mission = 0; mission < 9; mission++) {
        for (int i = 0; i < 2; i++) {
            uint8_t approachIndex = 0;
            EXPECT_TRUE(uploadWaypoint(number++, i == 1, &missionIndex, &approachIndex));
            EXPECT_EQ(8 + mission, approachIndex);
        }
    }

    // A tenth mission has no record, however long it is
    for (int i = 0; i < 100; i++) {
        uint8_t approachIndex = 99;
        EXPECT_FALSE(uploadWaypoint(number++, true, &missionIndex, &approachIndex));
        EXPECT_EQ(99, approachIndex);
    }
}

TEST(NavigationWaypointLogicTest, SpecialWaypointsHaveNoApproach)
{
    uint8_t missionIndex = 3;
    uint8_t approachIndex = 99;

    EXPECT_FALSE(uploadWaypoint(0, false, &missionIndex, &approachIndex));
    EXPECT_FALSE(uploadWaypoint(255, true, &missionIndex, &approachIndex));
    EXPECT_EQ(3, missionIndex);
    EXPECT_EQ(99, approachIndex);
}
