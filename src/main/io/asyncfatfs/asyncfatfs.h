/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "fat_standard.h"

typedef struct afatfsFile_t *afatfsFilePtr_t;

typedef enum {
    AFATFS_FILESYSTEM_STATE_UNKNOWN,
    AFATFS_FILESYSTEM_STATE_FATAL,
    AFATFS_FILESYSTEM_STATE_INITIALIZATION,
    AFATFS_FILESYSTEM_STATE_READY,
} afatfsFilesystemState_e;

typedef enum {
    AFATFS_OPERATION_IN_PROGRESS,
    AFATFS_OPERATION_SUCCESS,
    AFATFS_OPERATION_FAILURE,
} afatfsOperationStatus_e;

typedef enum {
    AFATFS_ERROR_NONE = 0,
    AFATFS_ERROR_GENERIC = 1,
    AFATFS_ERROR_BAD_MBR = 2,
    AFATFS_ERROR_BAD_FILESYSTEM_HEADER = 3
} afatfsError_e;

typedef struct afatfsDirEntryPointer_t {
    uint32_t sectorNumberPhysical;
    int16_t entryIndex;
} afatfsDirEntryPointer_t;

typedef afatfsDirEntryPointer_t afatfsFinder_t;

// In the order MSP_SDCARD_SUMMARY sends them
typedef struct afatfsSpace_t {
    uint32_t freeKB;        // the freefile, and the free clusters outside it
    uint32_t logTailsKB;    // the rest of the logs' last superclusters, taken without data
    uint32_t terrainKB;
    uint32_t lostKB;        // held by no file or directory, left by interrupted writes
} afatfsSpace_t;

typedef enum {
    AFATFS_SEEK_SET,
    AFATFS_SEEK_CUR,
    AFATFS_SEEK_END,
} afatfsSeek_e;

typedef void (*afatfsFileCallback_t)(afatfsFilePtr_t file);
typedef void (*afatfsCallback_t)(void);

bool afatfs_fopen(const char *filename, const char *mode, afatfsFileCallback_t complete);
/*
 * Mark the directory entry at `entryPos` deleted without touching its FAT chain. Use instead of
 * afatfs_funlink()/afatfs_ftruncate() for any file other than the most recently allocated one: those assume the
 * freed clusters are contiguous with the freefile.
 *
 * Returns AFATFS_OPERATION_IN_PROGRESS if the cache is busy; call again to retry.
 */
afatfsOperationStatus_e afatfs_deleteDirectoryEntryAt(afatfsDirEntryPointer_t *entryPos);
/*
 * Like afatfs_deleteDirectoryEntryAt(), but also clears the entry's first cluster and size so it no longer marks a
 * region boundary. For an entry that must not be picked again; its clusters are left unowned.
 *
 * Returns AFATFS_OPERATION_IN_PROGRESS if the cache is busy; call again to retry.
 */
afatfsOperationStatus_e afatfs_discardDirectoryEntryAt(afatfsDirEntryPointer_t *entryPos);
/*
 * True while any cache sector is dirty or a flush is in progress. Wait for this to go false before
 * afatfs_deleteDirectoryEntryAt() when reclaiming space, so the delete is flushed before the freefile relocation
 * (flushing is oldest-write-first); otherwise a power loss between the two writes would leave the freefile
 * overlapping a file that still looks live.
 */
bool afatfs_hasPendingWrites(void);
// First cluster of the freefile (the next cluster to be handed out)
uint32_t afatfs_freeFileFirstCluster(void);
/*
 * Size in bytes of one supercluster. A freefile smaller than this cannot be allocated from, so don't relocate it
 * to a smaller range.
 *
 * Not guarded by AFATFS_USE_FREEFILE, which is only defined inside asyncfatfs.c.
 */
uint32_t afatfs_freeFileSuperClusterSize(void);
// Size in bytes of one FAT cluster, to convert cluster-number differences to the byte sizes used by this API.
uint32_t afatfs_freeFileClusterSize(void);
/*
 * Move the freefile to a cluster range already known to be free (call afatfs_deleteDirectoryEntryAt() first and
 * wait for it to succeed). Clears afatfs_isFull() on success. `newSizeBytes` need not be a whole number of
 * superclusters; any remainder goes unused.
 *
 * Returns AFATFS_OPERATION_IN_PROGRESS if the cache is busy; call again to retry.
 */
afatfsOperationStatus_e afatfs_freeFileRelocate(uint32_t newFirstCluster, uint32_t newSizeBytes);
bool afatfs_ftruncate(afatfsFilePtr_t file, afatfsFileCallback_t callback);
bool afatfs_fclose(afatfsFilePtr_t file, afatfsCallback_t callback);
void afatfs_fcloseSync(afatfsFilePtr_t file);
bool afatfs_funlink(afatfsFilePtr_t file, afatfsCallback_t callback);

bool afatfs_feof(afatfsFilePtr_t file);
void afatfs_fputc(afatfsFilePtr_t file, uint8_t c);
uint32_t afatfs_fwrite(afatfsFilePtr_t file, const uint8_t *buffer, uint32_t len);
uint32_t afatfs_fwriteSync(afatfsFilePtr_t file, uint8_t *data, uint32_t length);
uint32_t afatfs_fread(afatfsFilePtr_t file, uint8_t *buffer, uint32_t len);
uint32_t afatfs_freadSync(afatfsFilePtr_t file, uint8_t *buffer, uint32_t length);
afatfsOperationStatus_e afatfs_fseek(afatfsFilePtr_t file, int32_t offset, afatfsSeek_e whence);
afatfsOperationStatus_e afatfs_fseekSync(afatfsFilePtr_t file, int32_t offset, afatfsSeek_e whence);
bool afatfs_ftell(afatfsFilePtr_t file, uint32_t *position);
uint32_t afatfs_fileSize(afatfsFilePtr_t file);

bool afatfs_mkdir(const char *filename, afatfsFileCallback_t complete);
bool afatfs_chdir(afatfsFilePtr_t dirHandle);

void afatfs_findFirst(afatfsFilePtr_t directory, afatfsFinder_t *finder);
afatfsOperationStatus_e afatfs_findNext(afatfsFilePtr_t directory, afatfsFinder_t *finder, fatDirectoryEntry_t **dirEntry);
void afatfs_findLast(afatfsFilePtr_t directory);

bool afatfs_flush(void);
void afatfs_init(void);
bool afatfs_destroy(bool dirty);
void afatfs_poll(void);

uint32_t afatfs_getFreeBufferSpace(void);
uint32_t afatfs_getContiguousFreeSpace(void);
void afatfs_countFreeSpace(bool run);
void afatfs_getSpace(afatfsSpace_t *space);
bool afatfs_isFull(void);

afatfsFilesystemState_e afatfs_getFilesystemState(void);
afatfsError_e afatfs_getLastError(void);

bool afatfs_isIdle(void);
bool afatfs_isCurrentDirRoot(void);