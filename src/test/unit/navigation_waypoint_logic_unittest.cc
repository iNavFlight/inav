#include <gtest/gtest.h>

extern "C" {
#include "navigation/navigation_waypoint_logic.h"
}

TEST(NavigationWaypointLogicTest, DisabledAnticipationRejectsStalePlannerArrival)
{
    EXPECT_FALSE(navWaypointAllowsTurnAnticipation(-1));
    // Signed left turns must not be mistaken for the disabled sentinel.
    EXPECT_TRUE(navWaypointAllowsTurnAnticipation(-9000));
    EXPECT_TRUE(navWaypointAllowsTurnAnticipation(9000));
    EXPECT_TRUE(navWaypointAllowsTurnAnticipation(0));
}

TEST(NavigationWaypointLogicTest, JumpToNonAnticipatingWaypointCancelsFlyIntoAwayArc)
{
    // Independent of leg-bearing change: a jump farther down the same leg
    // must not pick up the second arc belonging to the previous waypoint.
    EXPECT_TRUE(navWaypointShouldCancelTurnAnticipation(true, true, -1));
    EXPECT_FALSE(navWaypointShouldCancelTurnAnticipation(true, true, -9000));
    EXPECT_FALSE(navWaypointShouldCancelTurnAnticipation(true, true, 9000));
}

TEST(NavigationWaypointLogicTest, FlyOverEntryAndCommittedFlyIntoArcArePreserved)
{
    EXPECT_FALSE(navWaypointShouldCancelTurnAnticipation(false, true, -1));
    // A normal FLY_INTO advances its waypoint at pickup and must finish the
    // committed main arc even when the next waypoint disables anticipation.
    EXPECT_FALSE(navWaypointShouldCancelTurnAnticipation(true, false, -1));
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
static bool uploadWaypoint(uint8_t number, bool isLast, uint8_t *missionIndex, uint8_t *lastWaypoint, uint8_t *approachIndex)
{
    return navMissionUploadApproachIndex(number, isLast, 120, 8, 17, missionIndex, lastWaypoint, approachIndex);
}

TEST(NavigationWaypointLogicTest, RepeatedUploadsKeepUsingTheFirstMissionApproach)
{
    uint8_t missionIndex = 0;
    uint8_t lastWaypoint = 0;

    for (int upload = 0; upload < 300; upload++) {
        for (uint8_t number = 1; number <= 3; number++) {
            uint8_t approachIndex = 0;
            EXPECT_TRUE(uploadWaypoint(number, number == 3, &missionIndex, &lastWaypoint, &approachIndex));
            EXPECT_EQ(8, approachIndex);
        }
    }
}

TEST(NavigationWaypointLogicTest, MultiMissionUploadUsesOneApproachPerMission)
{
    uint8_t missionIndex = 0;
    uint8_t lastWaypoint = 0;
    uint8_t number = 1;

    for (uint8_t mission = 0; mission < 9; mission++) {
        for (int i = 0; i < 2; i++) {
            uint8_t approachIndex = 0;
            EXPECT_TRUE(uploadWaypoint(number++, i == 1, &missionIndex, &lastWaypoint, &approachIndex));
            EXPECT_EQ(8 + mission, approachIndex);
        }
    }

    // A tenth mission has no record, however long it is
    for (int i = 0; i < 100; i++) {
        uint8_t approachIndex = 99;
        EXPECT_FALSE(uploadWaypoint(number++, true, &missionIndex, &lastWaypoint, &approachIndex));
        EXPECT_EQ(99, approachIndex);
    }
}

TEST(NavigationWaypointLogicTest, SpecialWaypointsHaveNoApproach)
{
    uint8_t missionIndex = 3;
    uint8_t lastWaypoint = 5;
    uint8_t approachIndex = 99;

    EXPECT_FALSE(uploadWaypoint(0, false, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_FALSE(uploadWaypoint(255, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(3, missionIndex);
    EXPECT_EQ(99, approachIndex);
}

TEST(NavigationWaypointLogicTest, WaypointSentAgainDoesNotCountTheMissionTwice)
{
    uint8_t missionIndex = 0;
    uint8_t lastWaypoint = 0;
    uint8_t approachIndex = 0;

    EXPECT_TRUE(uploadWaypoint(1, false, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_TRUE(uploadWaypoint(2, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(8, approachIndex);

    // The last waypoint again, with and without its flag: nothing more to clear
    approachIndex = 99;
    EXPECT_FALSE(uploadWaypoint(2, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_FALSE(uploadWaypoint(2, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_FALSE(uploadWaypoint(2, false, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(99, approachIndex);

    // The next mission of the same upload still gets the next record
    EXPECT_TRUE(uploadWaypoint(3, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(9, approachIndex);

    // A new upload, its only waypoint sent twice, stays on the first record
    EXPECT_TRUE(uploadWaypoint(1, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(8, approachIndex);
    EXPECT_TRUE(uploadWaypoint(1, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(8, approachIndex);
}

TEST(NavigationWaypointLogicTest, WaypointSentTooEarlyIsNotCounted)
{
    uint8_t missionIndex = 0;
    uint8_t lastWaypoint = 0;
    uint8_t approachIndex = 0;

    // Two missions of two waypoints. Waypoint 3 comes before 2: setWaypoint() refuses it, so it must not count
    EXPECT_TRUE(uploadWaypoint(1, false, &missionIndex, &lastWaypoint, &approachIndex));
    approachIndex = 99;
    EXPECT_FALSE(uploadWaypoint(3, false, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(99, approachIndex);

    // Sent again in order, every waypoint gets its own mission's record
    EXPECT_TRUE(uploadWaypoint(2, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(8, approachIndex);
    EXPECT_TRUE(uploadWaypoint(3, false, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(9, approachIndex);
    EXPECT_TRUE(uploadWaypoint(4, true, &missionIndex, &lastWaypoint, &approachIndex));
    EXPECT_EQ(9, approachIndex);
}
