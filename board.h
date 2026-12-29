#pragma once
#include <xc.h>

// Both transceiver controls on each TCAN334 board share a GPIO group.
#if defined(TCAN334_PA19_PA22)
#define LOW_MASK (PORT_PA19 | PORT_PA22)
#elif defined(TCAN334_PA22_PA23)
#define LOW_MASK (PORT_PA22 | PORT_PA23)
#elif defined(TCAN334_PA20_PA25)
#define LOW_MASK (PORT_PA20 | PORT_PA25)
#elif defined(TCAN334_PA12_PA28)
#define LOW_MASK (PORT_PA12 | PORT_PA28)
#elif defined(TCAN334_PB16_PB17)
#define LOW_GROUP 1
#define LOW_MASK (PORT_PB16 | PORT_PB17)
#elif defined(TCAN1044_PA22)
#define LOW_MASK PORT_PA22
#endif

#ifndef LOW_GROUP
#define LOW_GROUP 0
#endif

#ifdef TCAN334_PB16_PB17
#define C CAN1_REGS
#define CAN_AHB MCLK_AHBMASK_CAN1_Msk
#define CAN_CLOCK CAN1_GCLK_ID
#define TX_PIN PIN_PB14G_CAN1_TX
#define RX_PIN PIN_PB15G_CAN1_RX
#else
#define C CAN0_REGS
#define CAN_AHB MCLK_AHBMASK_CAN0_Msk
#define CAN_CLOCK CAN0_GCLK_ID
#ifdef TCAN334_PA20_PA25
#define TX_PIN PIN_PB22G_CAN0_TX
#define RX_PIN PIN_PB23G_CAN0_RX
#else
#define TX_PIN PIN_PA24G_CAN0_TX
#define RX_PIN PIN_PA25G_CAN0_RX
#endif
#endif

#define CAN_GROUP (TX_PIN / 32)
#define CAN_TX (TX_PIN % 32)
#define CAN_RX (RX_PIN % 32)
#define CAN_PORT PORT_REGS->GROUP[CAN_GROUP]
_Static_assert(TX_PIN % 2 == 0 && RX_PIN == TX_PIN + 1, "Expected paired CAN pins");
#ifdef LOW_MASK
_Static_assert(LOW_GROUP != CAN_GROUP ||
               !(LOW_MASK & ((1u << CAN_TX) | (1u << CAN_RX))), "CAN pin conflict");
#endif
