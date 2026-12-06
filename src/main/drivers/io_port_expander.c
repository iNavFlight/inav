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
#include "platform.h"
#include "drivers/io_port_expander.h"
#include "drivers/io_pcf8574.h"

#ifdef USE_I2C_IO_EXPANDER

static ioPortExpanderState_t ioPortExpanderState;

void ioPortExpanderInit(void)
{
    // All ports OFF; the write is also the detection
    ioPortExpanderState.state = 0x00;
    ioPortExpanderState.active = pcf8574Init(ioPortExpanderState.state);
}

void ioPortExpanderSet(uint8_t pin, uint8_t value)
{
    if (pin > 7) {
        return;
    }

    const uint8_t newState = value ? (ioPortExpanderState.state | (1U << pin)) : (ioPortExpanderState.state & ~(1U << pin));

    // Write only when the port really changes, an active logic condition sets the same value on every pass
    if (newState != ioPortExpanderState.state) {
        ioPortExpanderState.state = newState;
        ioPortExpanderState.shouldSync = true;
    }
}

void ioPortExpanderSync(void)
{
    if (!ioPortExpanderState.active) {
        return;
    }

    if (ioPortExpanderState.writePending) {
        bool error;

        if (pcf8574IsBusy(&error)) {
            return;
        }

        ioPortExpanderState.writePending = false;

        if (error) {
            ioPortExpanderState.shouldSync = true;
        }
    }

    if (ioPortExpanderState.shouldSync) {
        const bool started = pcf8574WriteStart(ioPortExpanderState.state);

        // A refused start (bus busy) is retried on the next run
        if (started) {
            ioPortExpanderState.writePending = true;
            ioPortExpanderState.shouldSync = false;
        }
    }
}

#endif
