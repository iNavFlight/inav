#include <gtest/gtest.h>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

extern "C" {
#include "build/debug.h"
}

static std::string readSource(const std::string &path)
{
    const std::string testPath = __FILE__;
    const auto rootEnd = testPath.rfind("src/test/unit/");
    if (rootEnd == std::string::npos) {
        ADD_FAILURE() << "Cannot locate source root from " << testPath;
        return {};
    }
    std::ifstream input(testPath.substr(0, rootEnd) + path);
    if (!input) {
        ADD_FAILURE() << "Cannot read " << path;
        return {};
    }
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static std::vector<std::string> quotedNames(const std::string &text)
{
    const std::regex quoted("\"([A-Z0-9_]+)\"");
    std::vector<std::string> names;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), quoted); it != std::sregex_iterator(); ++it) {
        names.push_back((*it)[1]);
    }
    return names;
}

TEST(DebugModeRegistry, CliAndSettingsMatchEnumSlotsAfterMerge)
{
    const auto cli = readSource("src/main/fc/cli.c");
    const auto settings = readSource("src/main/fc/settings.yaml");
    std::smatch cliArray;
    std::smatch settingsArray;
    ASSERT_TRUE(std::regex_search(cli, cliArray,
        std::regex("debugModeNames\\[DEBUG_COUNT\\]\\s*=\\s*\\{([^}]*)\\}")));
    ASSERT_TRUE(std::regex_search(settings, settingsArray,
        std::regex("name: debug_modes\\s+values:\\s*\\[([^\\]]*)\\]")));
    const auto cliNames = quotedNames(cliArray[1]);
    const auto settingsNames = quotedNames(settingsArray[1]);
    ASSERT_EQ(static_cast<size_t>(DEBUG_COUNT), cliNames.size());
    EXPECT_EQ(cliNames, settingsNames);
    EXPECT_EQ("VTOL_TRANSITION", cliNames[DEBUG_VTOL_TRANSITION]);
    EXPECT_EQ("VTOL_MC_PROTECT", cliNames[DEBUG_VTOL_MC_PROTECT]);
    EXPECT_EQ("I2C", cliNames[DEBUG_I2C]);
    EXPECT_EQ("VTOL_WEATHERVANE", cliNames[DEBUG_VTOL_WEATHERVANE]);
    EXPECT_EQ("MARKER_GUIDANCE", cliNames[DEBUG_MARKER_GUIDANCE]);
    EXPECT_EQ(DEBUG_MAG + 1, DEBUG_I2C);
    EXPECT_EQ(DEBUG_I2C + 1, DEBUG_VTOL_WEATHERVANE);
    EXPECT_EQ(DEBUG_VTOL_WEATHERVANE + 1, DEBUG_MARKER_GUIDANCE);
}
