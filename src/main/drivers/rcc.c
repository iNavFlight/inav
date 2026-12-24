#include "build/debug.h"
#include "platform.h"
#include "rcc.h"

#define RCC_BIT_CMD(ptr, mask, state)       do { if (state != DISABLE) { ptr |= mask; } else { ptr &= ~mask; } } while(0)

#if defined(UM324xF)
// SystemInit() unlocks RCM_RCMPR and leaves it unlocked so LL_*_EnableClock/Reset writes take effect.
void RCC_ClockCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    const int tag = periphTag >> 5;
    const uint32_t mask = 1U << (periphTag & 0x1f);

#define UM324xF_RCC_CLK(bus)                    \
    if (NewState != DISABLE) {                  \
        LL_ ## bus ## _EnableClock(mask);       \
    } else {                                    \
        LL_ ## bus ## _DisableClock(mask);      \
    }

    switch (tag) {
    case RCC_AHB:
        UM324xF_RCC_CLK(AHB);
        break;
    case RCC_AHB0:
        UM324xF_RCC_CLK(AHB0);
        break;
    case RCC_AHB1:
        UM324xF_RCC_CLK(AHB1);
        break;
    case RCC_APB0:
        UM324xF_RCC_CLK(APB0);
        break;
    case RCC_APB1:
        UM324xF_RCC_CLK(APB1);
        break;
    case RCC_APB2:
        UM324xF_RCC_CLK(APB2);
        break;
    case RCC_APB3:
        UM324xF_RCC_CLK(APB3);
        break;
    default:
        break;
    }
#undef UM324xF_RCC_CLK
}

// Match STM32 RCC_ResetCmd semantics: ENABLE asserts reset, DISABLE releases reset.
void RCC_ResetCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    const int tag = periphTag >> 5;
    const uint32_t mask = 1U << (periphTag & 0x1f);

#define UM324xF_RCC_RESET(bus)                  \
    if (NewState != DISABLE) {                  \
        LL_ ## bus ## _ForceReset(mask);        \
    } else {                                    \
        LL_ ## bus ## _ReleaseReset(mask);      \
    }

    switch (tag) {
    case RCC_AHB:
        UM324xF_RCC_RESET(AHB);
        break;
    case RCC_AHB0:
        UM324xF_RCC_RESET(AHB0);
        break;
    case RCC_AHB1:
        UM324xF_RCC_RESET(AHB1);
        break;
    case RCC_APB0:
        UM324xF_RCC_RESET(APB0);
        break;
    case RCC_APB1:
        UM324xF_RCC_RESET(APB1);
        break;
    case RCC_APB2:
        UM324xF_RCC_RESET(APB2);
        break;
    case RCC_APB3:
        UM324xF_RCC_RESET(APB3);
        break;
    default:
        break;
    }
#undef UM324xF_RCC_RESET
}

#else

void RCC_ClockCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    int tag = periphTag >> 5;
    uint32_t mask = 1 << (periphTag & 0x1f);
    switch (tag) 
    {

        #if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)
            case RCC_AHB1:
                RCC_BIT_CMD(RCC->AHB1ENR, mask, NewState);
                break;

            case RCC_AHB2:
                RCC_BIT_CMD(RCC->AHB2ENR, mask, NewState);
                break;
        #endif

        #if defined(STM32H7)
            case RCC_AHB3:
                RCC_BIT_CMD(RCC->AHB3ENR, mask, NewState);
                break;

            case RCC_AHB4:
                RCC_BIT_CMD(RCC->AHB4ENR, mask, NewState);
                break;

            case RCC_APB1L:
                RCC_BIT_CMD(RCC->APB1LENR, mask, NewState);
                break;

            case RCC_APB1H:
                RCC_BIT_CMD(RCC->APB1HENR, mask, NewState);
                break;

            case RCC_APB3:
                RCC_BIT_CMD(RCC->APB3ENR, mask, NewState);
                break;

            case RCC_APB4:
                RCC_BIT_CMD(RCC->APB4ENR, mask, NewState);
                break;
        #endif

        #if defined(AT32F43x) 
            case RCC_AHB1:
                RCC_BIT_CMD(CRM->ahben1, mask, NewState);
                break;

            case RCC_AHB2:
                RCC_BIT_CMD(CRM->ahben2, mask, NewState);
                break;

            case RCC_APB1:
                RCC_BIT_CMD(CRM->apb1en, mask, NewState);
                break;

            case RCC_APB2:
                RCC_BIT_CMD(CRM->apb2en, mask, NewState);
                break;
        #else 
            #if !(defined(STM32H7) || defined(STM32G4))
            case RCC_APB1:
                RCC_BIT_CMD(RCC->APB1ENR, mask, NewState);
                break;
            #endif

            case RCC_APB2:
                RCC_BIT_CMD(RCC->APB2ENR, mask, NewState);
                break;
    
        #endif
    }
}

void RCC_ResetCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    int tag = periphTag >> 5;
    uint32_t mask = 1 << (periphTag & 0x1f);

    switch (tag) 
    {
       
        #if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)
            case RCC_AHB1:
                RCC_BIT_CMD(RCC->AHB1RSTR, mask, NewState);
                break;

            case RCC_AHB2:
                RCC_BIT_CMD(RCC->AHB2RSTR, mask, NewState);
                break;
        #endif

        #if defined(STM32H7)
            case RCC_AHB3:
                RCC_BIT_CMD(RCC->AHB3RSTR, mask, NewState);
                break;

            case RCC_AHB4:
                RCC_BIT_CMD(RCC->AHB4RSTR, mask, NewState);
                break;

            case RCC_APB1L:
                RCC_BIT_CMD(RCC->APB1LRSTR, mask, NewState);
                break;

            case RCC_APB1H:
                RCC_BIT_CMD(RCC->APB1HRSTR, mask, NewState);
                break;

            case RCC_APB3:
                RCC_BIT_CMD(RCC->APB3RSTR, mask, NewState);
                break;

            case RCC_APB4:
                RCC_BIT_CMD(RCC->APB4RSTR, mask, NewState);
                break;
        #endif
 
        #if defined(AT32F43x) 
            case RCC_AHB1:
                RCC_BIT_CMD(CRM->ahbrst1, mask, NewState);
                break; 
            case RCC_AHB2:
                RCC_BIT_CMD(CRM->ahbrst2, mask, NewState);
                break; 
            case RCC_APB1:
                RCC_BIT_CMD(CRM->apb1rst, mask, NewState);
                break;
            case RCC_APB2:
                RCC_BIT_CMD(CRM->apb2rst, mask, NewState);
                break;

        #else
             #if !(defined(STM32H7) || defined(STM32G4))
                case RCC_APB1:
                    RCC_BIT_CMD(RCC->APB1RSTR, mask, NewState);
                    break;
             #endif
            
        
             case RCC_APB2:
                RCC_BIT_CMD(RCC->APB2RSTR, mask, NewState);
                break;
        #endif 
    }
}
#endif // UM324xF
