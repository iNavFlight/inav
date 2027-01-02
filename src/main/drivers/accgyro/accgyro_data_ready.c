/*
 * This file is part of INAV.
 *
 * INAV is free software. You can redistribute this software
 * and/or modify this software under the terms of the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * INAV is distributed in the hope that they will be
 * useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <platform.h>

#include "drivers/bus_spi.h"

#if defined(USE_SPI_DATA_READY)

#include "build/atomic.h"
#include "build/debug.h"

#include "common/maths.h"
#include "common/utils.h"

#include "drivers/accgyro/accgyro.h"
#include "drivers/accgyro/accgyro_data_ready.h"
#include "drivers/bus.h"
#include "drivers/exti.h"
#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/time.h"

// The IMU's data-ready interrupt starts an SPI read the CPU does not wait on, and its end queues
// the sample for the gyro task. A gyro nobody reads fills its queue, and its interrupt goes off

// Without a sample for this long the registers are read as they would be without data-ready
#define GYRO_DATA_READY_TIMEOUT_US  2000

struct gyroDataReady_s {
    extiCallbackRec_t exti;             // first: the EXTI callback is handed a pointer to it
    gyroDev_t *gyro;                    // NULL: free
    const gyroDataReadyDriver_t *driver;
    bool withAccAndTemp;
    volatile bool paused;               // the queue filled up and the interrupt is off
    volatile int16_t acc[XYZ_AXIS_COUNT];
    volatile int16_t temp;
    volatile timeUs_t lastSampleUs;
    timeUs_t resumedUs;                 // when a read after a pause turned the interrupt back on
#ifdef USE_GYRO_FIFO
    uint8_t fifoSamples;                // samples per interrupt through the IMU's FIFO, 0 for register reads
    uint8_t fifoPackets;                // packets each read brings: one more than that where it fits, unless exact
    uint8_t fifoPacketLen;
    volatile bool fifoFlush;            // the FIFO fell behind or out of step: empty it from the task
    uint8_t fifoFruitlessReads;         // reads in a row that found packets counted but no sample
    uint8_t fifoFaults;                 // flushes for a fault since fifoFaultsSinceUs
    timeUs_t fifoFaultsSinceUs;
    bool fifoGaveUp;                    // read from the registers for the rest of the session
    uint16_t fifoFlushes;               // for the GYRO_FIFO debug mode
    uint16_t fifoDropped;
#endif
};

#ifdef USE_GYRO_FIFO
// Reads in a row with packets counted but none held: out of step. One alone is normal (a packet
// counted just before it can be read); a read that found the queue full doesn't count
#define GYRO_DATA_READY_FIFO_FRUITLESS 4

// Further behind than this many reads' worth, the FIFO is emptied rather than caught up
#define GYRO_DATA_READY_FIFO_BEHIND 2

// This many fault flushes within the window is a fault the FIFO won't get over: the registers are read from then on
#define GYRO_DATA_READY_FIFO_MAX_FAULTS 3
#define GYRO_DATA_READY_FIFO_FAULT_WINDOW_US 1000000

#ifdef USE_GYRO_FIFO_EXACT_READS
#define GYRO_FIFO_EXACT_READS(fifo) ((fifo)->exactReads)
#else
#define GYRO_FIFO_EXACT_READS(fifo) false
#endif
#endif

// The primary gyro and the secondary
static gyroDataReady_t gyroDataReady[2];

// NULL unless the last read brought the accelerometer and is recent, so values never freeze
static const gyroDataReady_t *gyroDataReadyRecent(const busDevice_t *dev)
{
    for (unsigned i = 0; i < ARRAYLEN(gyroDataReady); i++) {
        const gyroDataReady_t *d = &gyroDataReady[i];
        if (d->gyro && d->gyro->busDev == dev) {
            if (!d->withAccAndTemp || cmpTimeUs(micros(), d->lastSampleUs) > GYRO_DATA_READY_TIMEOUT_US) {
                return NULL;
            }
            return d;
        }
    }
    return NULL;
}

bool gyroDataReadyAcc(const busDevice_t *dev, int16_t *acc)
{
    const gyroDataReady_t *d = gyroDataReadyRecent(dev);
    if (!d) {
        return false;
    }
    ATOMIC_BLOCK(NVIC_PRIO_GYRO_DATA_READY) {
        acc[X] = d->acc[X];
        acc[Y] = d->acc[Y];
        acc[Z] = d->acc[Z];
    }
    return true;
}

bool gyroDataReadyTemperature(const busDevice_t *dev, int16_t *temp)
{
    const gyroDataReady_t *d = gyroDataReadyRecent(dev);
    if (!d || !d->driver->hasTemp) {
        return false;
    }
    *temp = d->temp;
    return true;
}

// In the interrupt that ended the read, with the bytes that followed the address
static void gyroDataReadySample(void *arg, const uint8_t *data)
{
    gyroDataReady_t *d = arg;
    int16_t gyro[XYZ_AXIS_COUNT];
    int16_t acc[XYZ_AXIS_COUNT];
    int16_t temp = 0;

    d->driver->parse(data, d->withAccAndTemp, gyro, acc, &temp);
    if (d->withAccAndTemp) {
        d->acc[X] = acc[X];
        d->acc[Y] = acc[Y];
        d->acc[Z] = acc[Z];
        d->temp = temp;
    }

    if (!gyroSampleQueuePush(d->gyro, gyro[X], gyro[Y], gyro[Z])) {
        // No sample taken for as long as the queue lasts
        EXTIEnable(d->gyro->busDev->irqPin, false);
        d->paused = true;
    }
    d->lastSampleUs = microsISR();
}

#ifdef USE_GYRO_FIFO
// The count, then fifoPackets packets, oldest first. Every packet read has left the FIFO, even
// one that came after the count, so all are decoded up to the first empty one
static void gyroDataReadyFifoSamples(void *arg, const uint8_t *data)
{
    gyroDataReady_t *d = arg;
    const gyroDataReadyFifo_t *fifo = d->driver->fifo;
    const uint16_t count = fifo->count(data, d->fifoPacketLen);
    const uint8_t *packet = &data[fifo->countLen];
    int16_t gyro[XYZ_AXIS_COUNT];
    int16_t acc[XYZ_AXIS_COUNT];
    int16_t temp = 0;

    if (GYRO_FIFO_EXACT_READS(fifo)) {
        // CS is high by now: an edge latched during the read may have counted packets it took, and the next packet raises it again
        EXTIClearPending(d->gyro->busDev->irqPin);
    }

    bool readAgain = false;
    if (count > GYRO_DATA_READY_FIFO_BEHIND * d->fifoSamples) {
        d->fifoFlush = true;
    } else if (fifo->levelInterrupt && count + 1 >= d->fifoSamples + d->fifoPackets) {
        // One more sample during this read and the threshold stays met
        readAgain = true;
    }

    unsigned pushed = 0;
    for (unsigned i = 0; i < d->fifoPackets; i++, packet += d->fifoPacketLen) {
        const gyroFifoPacket_e what = fifo->parse(packet, d->withAccAndTemp, gyro, acc, &temp);
        if (what == GYRO_FIFO_PACKET_EMPTY) {
            break;
        }
        if (what == GYRO_FIFO_PACKET_UNEXPECTED) {
            d->fifoFlush = true;
            break;
        }
        if (what == GYRO_FIFO_PACKET_INVALID) {
            continue;
        }
        if (d->withAccAndTemp) {
            d->acc[X] = acc[X];
            d->acc[Y] = acc[Y];
            d->acc[Z] = acc[Z];
            d->temp = temp;
        }
        if (!gyroSampleQueuePush(d->gyro, gyro[X], gyro[Y], gyro[Z])) {
            EXTIEnable(d->gyro->busDev->irqPin, false);
            d->paused = true;
            break;
        }
        pushed++;
    }

    if (pushed) {
        d->fifoFruitlessReads = 0;
        d->lastSampleUs = microsISR();
    } else if (count && !d->paused && ++d->fifoFruitlessReads >= GYRO_DATA_READY_FIFO_FRUITLESS) {
        // Until the flush, and whenever no sample comes for a while, the task reads the registers
        d->fifoFlush = true;
        d->fifoFruitlessReads = 0;
    }
    // Only while the pin is still high: that read starts with the threshold met, so only its last frame can be empty
    if (readAgain && !d->paused && !d->fifoFlush && !d->fifoGaveUp && IORead(d->gyro->busDev->irqPin)) {
        spiDataReadyRequest(d->gyro->busDev, true);
    }
    if (d == &gyroDataReady[0]) {
        DEBUG_SET(DEBUG_GYRO_FIFO, 2, pushed);
    }
}

static void gyroDataReadyFifoFault(gyroDataReady_t *d)
{
    const timeUs_t now = micros();
    if (cmpTimeUs(now, d->fifoFaultsSinceUs) > GYRO_DATA_READY_FIFO_FAULT_WINDOW_US) {
        d->fifoFaultsSinceUs = now;
        d->fifoFaults = 0;
    }
    if (++d->fifoFaults >= GYRO_DATA_READY_FIFO_MAX_FAULTS) {
        ATOMIC_BLOCK(NVIC_PRIO_GYRO_DATA_READY) {
            EXTIEnable(d->gyro->busDev->irqPin, false);
            d->fifoGaveUp = true;
        }
    }
}
#endif

static void gyroDataReadyExti(extiCallbackRec_t *cb)
{
    gyroDataReady_t *d = (gyroDataReady_t *)cb;
#ifdef USE_GYRO_FIFO_EXACT_READS
    // Started later, an exact read could find fewer packets than it takes; such an IMU signals again at its next packet
    spiDataReadyRequest(d->gyro->busDev, !(d->fifoSamples && d->driver->fifo->exactReads));
#else
    spiDataReadyRequest(d->gyro->busDev, true);
#endif
}

// The gyro's readFn: hands out the queued samples one per call
static bool gyroDataReadyRead(gyroDev_t *gyro)
{
    gyroDataReady_t *d = gyro->dataReadyState;

#ifdef USE_GYRO_FIFO
    if (d->fifoGaveUp) {
        // A read started as it gave up may have queued a sample, which would keep gyroUpdate reading
        gyro->sampleQueueTail = gyro->sampleQueueHead;
        return d->driver->registerRead(gyro);
    }

    if (d->fifoSamples && (d->paused || d->fifoFlush)) {
        // A fault, not the restart after a pause
        const bool fault = d->fifoFlush;
        // No read starts between the flush and the clear; the one in flight can only re-raise what the flush empties
        const SPIDevice bus = gyro->busDev->busdev.spi.spiBus;
        spiBusAcquire(bus);
        // What the FIFO holds is old, or out of step with the reads, and so is what came from it
        d->driver->fifo->flush(gyro);
        d->fifoFlush = false;
        ATOMIC_BLOCK(NVIC_PRIO_GYRO_DATA_READY) {
            d->fifoDropped += (gyro->sampleQueueHead + GYRO_SAMPLE_QUEUE_LENGTH - gyro->sampleQueueTail) % GYRO_SAMPLE_QUEUE_LENGTH;
            gyro->sampleQueueTail = gyro->sampleQueueHead;
            if (d->paused) {
                d->paused = false;
                EXTIEnable(gyro->busDev->irqPin, true);
            }
        }
        spiBusRelease(bus);
        d->resumedUs = micros();
        d->fifoFlushes++;
        if (fault) {
            gyroDataReadyFifoFault(d);
        }
        if (d == &gyroDataReady[0]) {
            DEBUG_SET(DEBUG_GYRO_FIFO, 0, d->fifoFlushes);
            DEBUG_SET(DEBUG_GYRO_FIFO, 1, d->fifoDropped);
            DEBUG_SET(DEBUG_GYRO_FIFO, 3, d->fifoGaveUp);
        }
        // No register read: a sample taken during the flush would come again from the FIFO
        return false;
    }
#endif

    if (d->paused) {
        // After a pause the queue is old: turn the interrupt back on and read the registers
        ATOMIC_BLOCK(NVIC_PRIO_GYRO_DATA_READY) {
            gyro->sampleQueueTail = gyro->sampleQueueHead;
            d->paused = false;
            EXTIEnable(gyro->busDev->irqPin, true);
        }
        d->resumedUs = micros();
        return d->driver->registerRead(gyro);
    }

    if (gyroSampleQueuePop(gyro)) {
        return true;
    }

    // Nothing queued: if samples stopped coming, read the registers so a lost interrupt line cannot
    // freeze the gyro (after a pause, counting from the restart)
    const timeUs_t now = micros();
    if (cmpTimeUs(now, d->lastSampleUs) > GYRO_DATA_READY_TIMEOUT_US && cmpTimeUs(now, d->resumedUs) > GYRO_DATA_READY_TIMEOUT_US) {
#ifdef USE_GYRO_FIFO
        // No new edge may come: a level interrupt stays high, and exact reads rely on the IMU repeating an edge they dropped
        if (d->fifoSamples && (d->driver->fifo->levelInterrupt || GYRO_FIFO_EXACT_READS(d->driver->fifo))) {
            d->fifoFlush = true;
        }
#endif
        return d->driver->registerRead(gyro);
    }
    return false;
}

// No reads during a flash write: with a DMA read in flight and the USB port closing, an H7 has
// stopped entirely
void gyroDataReadySuspend(void)
{
    for (unsigned i = 0; i < ARRAYLEN(gyroDataReady); i++) {
        gyroDataReady_t *d = &gyroDataReady[i];
        if (!d->gyro) {
            continue;
        }
        ATOMIC_BLOCK(NVIC_PRIO_GYRO_DATA_READY) {
            EXTIEnable(d->gyro->busDev->irqPin, false);
            d->paused = true;
        }
        const SPIDevice bus = d->gyro->busDev->busdev.spi.spiBus;
        spiBusAcquire(bus);
        spiDataReadyCancelPending(bus);
        spiBusRelease(bus);
    }
}

bool gyroDataReadyWanted(const gyroDev_t *gyro)
{
    const gyroDataReadyDriver_t *driver = gyro->dataReadyDriver;
    const busDevice_t *dev = gyro->busDev;
    return driver && dev && dev->irqPin && gyro->readOnDataReady != GYRO_DEV_DATA_READY_OFF &&
        (gyro->readOnDataReady != GYRO_DEV_DATA_READY_WHERE_TESTED || driver->tested);
}

void gyroDataReadyStart(gyroDev_t *gyro)
{
    const gyroDataReadyDriver_t *driver = gyro->dataReadyDriver;
    busDevice_t *dev = gyro->busDev;
    if (!gyroDataReadyWanted(gyro)) {
        return;
    }
    // A pin already owned stays with its owner; a wrong but free pin only means polling as before
    if (IOGetOwner(dev->irqPin) != OWNER_FREE) {
        return;
    }

    gyroDataReady_t *d = NULL;
    for (unsigned i = 0; i < ARRAYLEN(gyroDataReady) && !d; i++) {
        if (!gyroDataReady[i].gyro) {
            d = &gyroDataReady[i];
        }
    }
    if (!d) {
        return;
    }

    d->driver = driver;
    d->lastSampleUs = micros();

    bool viaFifo = false;
#ifdef USE_GYRO_FIFO
    const gyroDataReadyFifo_t *fifo = driver->fifo;
    d->fifoSamples = 0;
    // Exact reads of one sample stay one behind once an edge is dropped: such an IMU takes 2 or more
    if (fifo && gyro->dataReadyFifoSamples > GYRO_FIFO_EXACT_READS(fifo)) {
        d->withAccAndTemp = gyro->readOnDataReadyWithAcc && fifo->packetLen;
        d->fifoPacketLen = d->withAccAndTemp ? fifo->packetLen : fifo->gyroOnlyPacketLen;
        // One packet more than the threshold where it fits and the IMU allows it, or a read behind by one stays behind
        for (d->fifoPackets = gyro->dataReadyFifoSamples + !GYRO_FIFO_EXACT_READS(fifo); d->fifoPacketLen && d->fifoPackets >= gyro->dataReadyFifoSamples; d->fifoPackets--) {
            if (spiDataReadyInit(dev, fifo->countReg, fifo->countLen + d->fifoPackets * d->fifoPacketLen, gyroDataReadyFifoSamples, d)) {
                d->fifoSamples = gyro->dataReadyFifoSamples;
                fifo->start(gyro, d->withAccAndTemp, d->fifoSamples);
                viaFifo = true;
                break;
            }
        }
    }
#endif

    if (!viaFifo) {
        d->withAccAndTemp = gyro->readOnDataReadyWithAcc && driver->withAccAndTemp.len;
        if (!d->withAccAndTemp || !spiDataReadyInit(dev, driver->withAccAndTemp.reg, driver->withAccAndTemp.len, gyroDataReadySample, d)) {
            // Read alone, the gyro would freeze such a driver's accelerometer: the first gyro stays polled
            if (gyro->readOnDataReadyWithAcc && driver->accFromGyroRead) {
                return;
            }
            d->withAccAndTemp = false;
            if (!driver->gyroOnly.len || !spiDataReadyInit(dev, driver->gyroOnly.reg, driver->gyroOnly.len, gyroDataReadySample, d)) {
                return;
            }
        }
    }
    d->gyro = gyro;

    IOInit(dev->irqPin, OWNER_MPU, RESOURCE_EXTI, RESOURCE_INDEX(gyro->imuSensorToUse));
    EXTIHandlerInit(&d->exti, gyroDataReadyExti);
#if defined(STM32F7) || defined(STM32H7)
    EXTIConfig(dev->irqPin, &d->exti, NVIC_PRIO_GYRO_DATA_READY, IOCFG_IN_FLOATING);   // always on the rising edge
#else
    EXTIConfig(dev->irqPin, &d->exti, NVIC_PRIO_GYRO_DATA_READY, EXTI_Trigger_Rising);
#endif
    EXTIEnable(dev->irqPin, true);

    gyro->dataReadyState = d;
    gyro->readFn = gyroDataReadyRead;
}
#endif
