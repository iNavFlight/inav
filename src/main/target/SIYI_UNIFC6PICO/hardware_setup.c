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

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "drivers/time.h"
#include "drivers/io.h"
#include "drivers/io_impl.h"

static void setOutput(ioTag_t tag, bool high)
{
    IO_t io = IOGetByTag(tag);
    IOInit(io, OWNER_SYSTEM, RESOURCE_OUTPUT, 0);
    IOConfigGPIO(io, IOCFG_OUT_PP);
    if (high) {
        IOHi(io);
    } else {
        IOLo(io);
    }
}

void initialisePreBootHardware(void)
{
    // Sensor / peripheral power rails (all active high)
    setOutput(IO_TAG(PE10), true);  // VDD_3V3_SPI1_EN   - BMI088
    setOutput(IO_TAG(PG0),  true);  // VDD_3V3_SPI4_EN   - ICM-45686
    setOutput(IO_TAG(PI4),  true);  // VDD_3V3_ICP20100_1_EN
    setOutput(IO_TAG(PI11), true);  // VDD_3V3_ICP20100_2_EN
    setOutput(IO_TAG(PG8),  true);  // VDD_3V3_IST8310_EN
    setOutput(IO_TAG(PB1),  true);  // VDD_3V3_SD_CARD_EN

    // IMU heater off - INAV has no temperature control loop for it
    setOutput(IO_TAG(PG7),  false);

    // CAN2 transceiver silent (not supported). CAN1 (PG15) is handled by the DroneCAN driver.
    setOutput(IO_TAG(PA15), true);

    // Give the sensors time to power up before they are probed
    delay(50);
}
