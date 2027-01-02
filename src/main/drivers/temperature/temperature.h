#pragma once

#include "drivers/sensor.h"

typedef struct temperatureDev_s {
    busDevice_t *busDev;
    sensorTempReadStartFuncPtr readStart;   // starts a non-blocking read, false when the bus is busy
    sensorTempReadFuncPtr read;             // parses the result of a completed readStart(), no bus access
} temperatureDev_t;
