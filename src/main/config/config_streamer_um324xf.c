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

#include <string.h>

#include "platform.h"

#include "common/utils.h"
#include "config/config_streamer.h"
#include "drivers/system.h"

#if defined(UM324xF) && !defined(CONFIG_IN_RAM) && !defined(CONFIG_IN_EXTERNAL_FLASH)

// Embedded Flash Controller (EFC) uses 8 KB pages
#define FLASH_PAGE_SIZE ((uint32_t)0x2000)

void config_streamer_impl_unlock(void)
{
    // LL_EFC_ErasePage() and LL_EFC_ProgramWord() unlock and re-lock the EFC internally
}

void config_streamer_impl_lock(void)
{
    // Flash caches do not snoop EFC program/erase cycles; restart both so
    // subsequent config reads do not hit stale cache lines
    LL_CACHE_Restart(ICACHE);
    LL_CACHE_Restart(DCACHE);
}

int config_streamer_impl_write_word(config_streamer_t *c, config_streamer_buffer_align_type_t *buffer)
{
    if (c->err != 0) {
        return c->err;
    }

    if (c->address % FLASH_PAGE_SIZE == 0) {
        if (LL_EFC_ErasePage(c->address) != SUCCESS) {
            return -1;
        }
    }

    STATIC_ASSERT(CONFIG_STREAMER_BUFFER_SIZE == sizeof(uint32_t), config_streamer_buffer_size_mismatch);
    if (LL_EFC_ProgramWord(c->address, *buffer) != SUCCESS) {
        return -2;
    }

    c->address += CONFIG_STREAMER_BUFFER_SIZE;
    return 0;
}

#endif
