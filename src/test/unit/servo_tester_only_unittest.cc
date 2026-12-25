/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <cstdint>
#include <cstring>

extern "C" {
    #include "platform.h"

    #include "common/crc.h"

    #include "config/config_eeprom.h"
    #include "config/parameter_group.h"

    #include "drivers/persistent.h"

    #include "fc/runtime_config.h"

    #include "flight/servo_tester.h"
    #include "flight/servos.h"

    uint32_t armingFlags;
    servoConfig_t servoConfig_System;

    static uint32_t resetReason;

    uint32_t persistentObjectRead(persistentObjectId_e) { return resetReason; }
    void persistentObjectWrite(persistentObjectId_e, uint32_t value) { resetReason = value; }
    bool sbusServoInitialize(void) { return false; }
    void sbusServoUpdate(uint8_t, uint16_t) {}
    void pwmWriteServoTesterPulse(uint8_t, uint16_t) {}

    // One parameter group and the flash it is stored in, where the linker script would put them
    uint8_t ram[4];
    uint8_t storage[64];
    extern const pgRegistry_t registry[1] = {{ 42, sizeof(ram), ram, nullptr, nullptr, { nullptr } }};

    __asm__(".globl __config_start, __config_end, __pg_registry_start, __pg_registry_end\n"
            ".set __config_start, storage\n"
            ".set __config_end, storage + 64\n"
            ".set __pg_registry_start, registry\n"
            ".set __pg_registry_end, registry + 40\n");
    static_assert(sizeof(registry) == 40, "adjust __pg_registry_end");

    void pgLoad(const pgRegistry_t *, int, const void *from, int size, int) { memcpy(ram, from, size); }
    void pgReset(const pgRegistry_t *, int) { memset(ram, 0, sizeof(ram)); }
}

#include "gtest/gtest.h"

// The streamer is not linked in: a build that could write would not get this far
class ServoTesterOnlyTest : public ::testing::Test {
protected:
    void SetUp() override {
        armingFlags = 0;
        resetReason = 0;
        memset(ram, 0xAA, sizeof(ram));
        memset(storage, 0xFF, sizeof(storage));
    }

    void storeValidSettings() {
        // Format, one system record (size, pgn, version, flags, content), terminator, checksum
        const uint8_t content[] = { EEPROM_CONF_VERSION, 10, 0, 42, 0, 0, 0, 1, 2, 3, 4, 0, 0 };
        memcpy(storage, content, sizeof(content));
        const uint16_t crc = crc16_ccitt_update(0, content, sizeof(content));
        memcpy(storage + sizeof(content), &crc, sizeof(crc));
    }
};

TEST_F(ServoTesterOnlyTest, RunsAfterEveryKindOfReset)
{
    for (uint32_t reason = 0; reason <= 7; reason++) {
        armingFlags = 0;
        resetReason = reason;
        servoTesterCheckBootRequest();

        EXPECT_TRUE(isServoTesterActive()) << reason;
        EXPECT_EQ(1u << 17, armingFlags) << reason;
        // The regular firmware flashed next must not find a request left behind
        EXPECT_EQ(reason == 7 ? 0 : reason, resetReason);
    }
}

TEST_F(ServoTesterOnlyTest, LoadsStoredSettings)
{
    storeValidSettings();
    ASSERT_TRUE(isEEPROMContentValid());

    EXPECT_TRUE(loadEEPROM());
    const uint8_t expected[] = { 1, 2, 3, 4 };
    EXPECT_EQ(0, memcmp(expected, ram, sizeof(expected)));
}

TEST_F(ServoTesterOnlyTest, InvalidSettingsLeaveTheDefaultsInRam)
{
    storeValidSettings();
    storage[8] ^= 1;    // record still well formed, checksum wrong
    ASSERT_FALSE(isEEPROMContentValid());

    EXPECT_TRUE(loadEEPROM());
    const uint8_t expected[] = { 0xAA, 0xAA, 0xAA, 0xAA };
    EXPECT_EQ(0, memcmp(expected, ram, sizeof(expected)));
}

TEST_F(ServoTesterOnlyTest, SavingLeavesTheStorageAlone)
{
    uint8_t before[sizeof(storage)];

    storeValidSettings();
    memcpy(before, storage, sizeof(storage));
    writeConfigToEEPROM();
    EXPECT_EQ(0, memcmp(before, storage, sizeof(storage)));

    memset(storage, 0x5A, sizeof(storage));
    memcpy(before, storage, sizeof(storage));
    writeConfigToEEPROM();
    EXPECT_EQ(0, memcmp(before, storage, sizeof(storage)));
}
