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

#pragma once

#include <stdbool.h>
#include <stdint.h>

void usbCdcAcmInit(uint8_t busid, uintptr_t regBase);
void usbCdcAcmWriteBuffer(const uint8_t *data, uint32_t count);
bool usbCdcAcmGetTxFlag(void);
bool usbCdcAcmIsConnected(void);
uint32_t usbCdcAcmGetBaudRate(void);
uint8_t usbCdcAcmGetStopBits(void);
uint8_t usbCdcAcmGetParity(void);
void usbVcpReceiveData(const uint8_t *data, uint32_t len);
