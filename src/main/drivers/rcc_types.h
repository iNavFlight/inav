#pragma once

#if defined(STM32H7) || defined(UM324xF)
typedef uint16_t rccPeriphTag_t;
#else
typedef uint8_t rccPeriphTag_t;
#endif
