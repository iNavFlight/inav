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
    ioPortExpanderState.outState = ioPortExpanderState.state;
    ioPortExpanderState.active = pcf8574Init(ioPortExpanderState.state);
}

void ioPortExpanderSet(uint8_t pin, uint8_t value)
{
    if (pin > 7) {
        return;
    }

    // Only the wanted value is kept here, ioPortExpanderSync() decides about the write
    if (value) {
        ioPortExpanderState.state |= (1U << pin);
    } else {
        ioPortExpanderState.state &= ~(1U << pin);
    }
}

void ioPortExpanderSync(void)
{
    if (!ioPortExpanderState.active) {
        return;
    }

    // Passes since outState was taken, counted while it is on the bus or waiting. Saturates: past the limit the current
    // state is taken on every pass anyway
    if ((ioPortExpanderState.writePending || ioPortExpanderState.shouldRetry)
            && ioPortExpanderState.outAge < IO_PORT_EXPANDER_RETRY_MAX_AGE) {
        ioPortExpanderState.outAge++;
    }

    if (ioPortExpanderState.writePending) {
        bool error;

        if (pcf8574IsBusy(&error)) {
            return;
        }

        ioPortExpanderState.writePending = false;

        if (error) {
            ioPortExpanderState.shouldRetry = true;
        }
    }

    if (ioPortExpanderState.shouldRetry) {
        // A value that did not get out goes first and the current state follows on the next pass. Sending the current
        // state instead would lose a state that lasts one pass only: by the retry the port is back at the value the
        // chip still has and the pulse never shows on the pin.
        // Only while the value is fresh though: after a bus that stayed blocked for long the conditions have moved
        // on, and a pulse showing up that late does more harm than a lost one. The current state goes out then, even
        // if it equals the old value - what the chip has after a failed write is not known
        if (ioPortExpanderState.outAge >= IO_PORT_EXPANDER_RETRY_MAX_AGE) {
            ioPortExpanderState.outState = ioPortExpanderState.state;
        }
    } else {
        // Write only when the port differs from what the chip has at the end of the pass: active logic conditions set
        // their value on every pass and two of them may flip a pin there and back
        if (ioPortExpanderState.state == ioPortExpanderState.outState) {
            return;
        }

        ioPortExpanderState.outState = ioPortExpanderState.state;
        ioPortExpanderState.outAge = 0;
    }

    // A refused start (bus busy) is retried on the next pass
    if (pcf8574WriteStart(ioPortExpanderState.outState)) {
        ioPortExpanderState.writePending = true;
        ioPortExpanderState.shouldRetry = false;
    } else {
        ioPortExpanderState.shouldRetry = true;
    }
}

#endif
