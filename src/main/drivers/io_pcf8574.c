/*
 * This file is part of INAV.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include <stdbool.h>
#include <stdint.h>
#include "drivers/bus.h"
#include "drivers/io_pcf8574.h"
#include "drivers/time.h"
#include "build/debug.h"

// The PCF8574 has no registers: a write sets the port. A register byte would
// land on the port as data, so every transfer is raw.
#define PCF8574_RAW_ACCESS 0xFF

static busDevice_t *busDev;

static bool deviceDetect(busDevice_t *busDev, uint8_t port)
{
    for (int retry = 0; retry < 5; retry++)
    {
        delay(150);

        bool ack = busWrite(busDev, PCF8574_RAW_ACCESS, port);
        if (ack)
        {
            return true;
        }
    };

    return false;
}

/*
 * Detects the expander by writing the initial port value to it (blocking).
 */
bool pcf8574Init(uint8_t port)
{
    busDev = busDeviceInit(BUSTYPE_I2C, DEVHW_PCF8574, 0, 0);
    if (busDev == NULL)
    {
        DEBUG_SET(DEBUG_PCF8574, 0, 1);
        return false;
    }

    if (!deviceDetect(busDev, port))
    {
        DEBUG_SET(DEBUG_PCF8574, 0, 2);
        busDeviceDeInit(busDev);
        busDev = NULL;
        return false;
    }

    return true;
}

/*
 * Starts a non-blocking write of the port. false = nothing was started (bus busy), try again later.
 */
bool pcf8574WriteStart(uint8_t data)
{
    return busWriteStart(busDev, PCF8574_RAW_ACCESS, data);
}

/*
 * true while the write is on the bus, otherwise error carries its outcome.
 */
bool pcf8574IsBusy(bool *error)
{
    return busIsBusy(busDev, error);
}
