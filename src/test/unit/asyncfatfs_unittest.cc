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

#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <vector>

extern "C" {
#include "platform.h"

#include "common/time.h"
#include "common/utils.h"
#include "drivers/sdcard/sdcard.h"
#include "io/asyncfatfs/asyncfatfs.h"
#include "io/asyncfatfs/fat_standard.h"
}

#include "gtest/gtest.h"

// A FAT16 card with one sector per cluster, so a FAT sector (and a supercluster) is 256 clusters
#define SECTOR_SIZE 512
#define ENTRIES_PER_FAT_SECTOR 256
#define CLUSTERS 6000
#define END_CLUSTER (CLUSTERS + FAT_SMALLEST_LEGAL_CLUSTER_NUMBER)
#define FAT_SECTORS ((END_CLUSTER + ENTRIES_PER_FAT_SECTOR - 1) / ENTRIES_PER_FAT_SECTOR)
#define PARTITION_START 1
#define FAT_START (PARTITION_START + 1)
#define ROOT_START (FAT_START + 2 * FAT_SECTORS)
#define ROOT_SECTORS 32
#define TOTAL_SECTORS (ROOT_START + ROOT_SECTORS + CLUSTERS)
#define END_OF_CHAIN 0xFFFF

static std::vector<uint8_t> card;

static struct {
    sdcard_operationCompleteCallback_c callback;
    sdcardBlockOperation_e operation;
    uint32_t block;
    uint8_t *buffer;
    uint32_t callbackData;
} pending;

// Blocks pre-erased by ACMD23 that the multiple-block write hasn't reached yet
static uint32_t multiWriteNext, multiWriteRemain;

static uint8_t *cardBlock(uint32_t block)
{
    return &card.at(block * SECTOR_SIZE);
}

// The SD specification leaves these blocks undefined; this card returns them erased
static void endMultiWrite(void)
{
    for (; multiWriteRemain; multiWriteRemain--) {
        memset(cardBlock(multiWriteNext++), 0, SECTOR_SIZE);
    }
}

extern "C" {

bool rtcGetDateTimeLocal(dateTime_t *) { return false; }
timeUs_t micros(void) { return 0; }

bool sdcard_poll(void)
{
    if (pending.callback) {
        const auto done = pending;
        pending.callback = NULL;
        done.callback(done.operation, done.block, done.buffer, done.callbackData);
    }
    return true;
}

bool sdcard_readBlock(uint32_t block, uint8_t *buffer, sdcard_operationCompleteCallback_c callback, uint32_t callbackData)
{
    if (pending.callback) {
        return false;
    }
    endMultiWrite();
    memcpy(buffer, cardBlock(block), SECTOR_SIZE);
    pending = { callback, SDCARD_BLOCK_OPERATION_READ, block, buffer, callbackData };
    return true;
}

sdcardOperationStatus_e sdcard_beginWriteBlocks(uint32_t block, uint32_t count)
{
    if (pending.callback) {
        return SDCARD_OPERATION_BUSY;
    }
    if (!multiWriteRemain || block != multiWriteNext) {
        endMultiWrite();
        multiWriteNext = block;
        multiWriteRemain = count;
    }
    return SDCARD_OPERATION_SUCCESS;
}

sdcardOperationStatus_e sdcard_writeBlock(uint32_t block, uint8_t *buffer, sdcard_operationCompleteCallback_c callback, uint32_t callbackData)
{
    if (pending.callback) {
        return SDCARD_OPERATION_BUSY;
    }
    if (multiWriteRemain && block == multiWriteNext) {
        multiWriteNext++;
        multiWriteRemain--;
    } else {
        endMultiWrite();
    }
    memcpy(cardBlock(block), buffer, SECTOR_SIZE);
    pending = { callback, SDCARD_BLOCK_OPERATION_WRITE, block, buffer, callbackData };
    return SDCARD_OPERATION_IN_PROGRESS;
}

} // extern "C"

static uint16_t *fatEntry(uint32_t cluster)
{
    return (uint16_t *)cardBlock(FAT_START) + cluster;
}

static void addFile(const char *name83, uint32_t first, uint32_t end)
{
    fatDirectoryEntry_t *entry = (fatDirectoryEntry_t *)cardBlock(ROOT_START);
    while (entry->filename[0]) {
        entry++;
    }
    memcpy(entry->filename, name83, FAT_FILENAME_LENGTH);
    entry->attrib = FAT_FILE_ATTRIBUTE_ARCHIVE;
    entry->firstClusterLow = first;
    entry->fileSize = (end - first) * SECTOR_SIZE;

    for (uint32_t cluster = first; cluster < end; cluster++) {
        *fatEntry(cluster) = cluster + 1 < end ? cluster + 1 : END_OF_CHAIN;
    }
}

static afatfsFilePtr_t openedFile;

static void fileOpened(afatfsFilePtr_t file)
{
    openedFile = file;
}

static void pollFor(int polls)
{
    while (polls--) {
        afatfs_poll();
    }
}

class AsyncFatFSTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        card.assign(TOTAL_SECTORS * SECTOR_SIZE, 0);
        memset(&pending, 0, sizeof(pending));
        multiWriteRemain = 0;

        uint8_t *mbr = cardBlock(0);
        mbrPartitionEntry_t *partition = (mbrPartitionEntry_t *)(mbr + 446);
        partition->type = MBR_PARTITION_TYPE_FAT16_LBA;
        partition->lbaBegin = PARTITION_START;
        partition->numSectors = TOTAL_SECTORS - PARTITION_START;
        mbr[510] = 0x55;
        mbr[511] = 0xAA;

        uint8_t *boot = cardBlock(PARTITION_START);
        fatVolumeID_t *volume = (fatVolumeID_t *)boot;
        volume->bytesPerSector = SECTOR_SIZE;
        volume->sectorsPerCluster = 1;
        volume->reservedSectorCount = 1;
        volume->numFATs = 2;
        volume->rootEntryCount = ROOT_SECTORS * SECTOR_SIZE / FAT_DIRECTORY_ENTRY_SIZE;
        volume->FATSize16 = FAT_SECTORS;
        volume->totalSectors16 = TOTAL_SECTORS - PARTITION_START;
        boot[510] = FAT_VOLUME_ID_SIGNATURE_1;
        boot[511] = FAT_VOLUME_ID_SIGNATURE_2;

        *fatEntry(0) = 0xFFF8;
        *fatEntry(1) = END_OF_CHAIN;
    }

    void TearDown() override
    {
        afatfs_destroy(true);
    }

    void mount()
    {
        afatfs_init();
        pollFor(10000);
        ASSERT_EQ(AFATFS_FILESYSTEM_STATE_READY, afatfs_getFilesystemState());
    }

    void writeRegularFile(const char *name, uint32_t length)
    {
        openedFile = NULL;
        ASSERT_TRUE(afatfs_fopen(name, "a", fileOpened));
        pollFor(100);
        ASSERT_TRUE(openedFile != NULL);

        const uint8_t data[SECTOR_SIZE] = { 1 };
        for (int i = 0; length && i < 1000; i++) {
            length -= afatfs_fwrite(openedFile, data, std::min<uint32_t>(length, sizeof(data)));
            pollFor(1);
        }
        EXPECT_EQ(0U, length);
        afatfs_fclose(openedFile, NULL);
        pollFor(1000);
    }
};

#define HOLE_START 256

TEST_F(AsyncFatFSTest, NewFreefileLeavesTheNextFilesChainAlone)
{
    // More FAT sectors than the cache holds, so the card is writing them when the last one is read. The next file's
    // chain starts in that one.
    const uint32_t freefileEnd = HOLE_START + 12 * ENTRIES_PER_FAT_SECTOR + 1;
    const uint32_t nextFile = freefileEnd + 150;

    addFile("FIRST   BIN", FAT_SMALLEST_LEGAL_CLUSTER_NUMBER, HOLE_START);
    addFile("NEXT    BIN", nextFile, END_CLUSTER);

    mount();

    ASSERT_EQ((freefileEnd - HOLE_START) * SECTOR_SIZE, afatfs_getContiguousFreeSpace());
    for (uint32_t cluster = nextFile; cluster < END_CLUSTER - 1; cluster++) {
        ASSERT_EQ(cluster + 1, *fatEntry(cluster));
    }
}

TEST_F(AsyncFatFSTest, RegularFileNeverGetsAClusterInUse)
{
    // A used up freefile keeps one cluster; two more are free after it
    addFile("FIRST   BIN", FAT_SMALLEST_LEGAL_CLUSTER_NUMBER, HOLE_START - 2);
    addFile("OLD     BIN", HOLE_START - 2, HOLE_START);
    addFile("FREESPACE  ", HOLE_START, HOLE_START + 1);
    addFile("NEXT    BIN", HOLE_START + 3, END_CLUSTER);

    mount();
    writeRegularFile("a.bin", 1);
    openedFile = NULL;
    ASSERT_TRUE(afatfs_fopen("old.bin", "a", fileOpened));
    pollFor(100);
    ASSERT_TRUE(afatfs_funlink(openedFile, NULL));
    pollFor(1000);
    writeRegularFile("b.bin", 3 * SECTOR_SIZE);

    // The first link of NEXT.BIN
    EXPECT_EQ(HOLE_START + 4, *fatEntry(HOLE_START + 3));
}
