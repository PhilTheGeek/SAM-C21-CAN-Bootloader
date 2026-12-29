#pragma once
#include <xc.h>
#include <stdint.h>

#define C CAN0_REGS
#define INIT CAN_CCCR_INIT_Msk

static volatile uint32_t filter, rx[4], tx[4];

static void clock_div(unsigned div) {
    OSCCTRL_REGS->OSCCTRL_OSC48MDIV = div - 1;
    while (OSCCTRL_REGS->OSCCTRL_OSC48MSYNCBUSY) {}
}

static void can_init(void) {
    MCLK_REGS->MCLK_AHBMASK |= MCLK_AHBMASK_CAN0_Msk;
    GCLK_REGS->GCLK_PCHCTRL[CAN0_GCLK_ID] = GCLK_PCHCTRL_CHEN_Msk;
    while (!(GCLK_REGS->GCLK_PCHCTRL[CAN0_GCLK_ID] & GCLK_PCHCTRL_CHEN_Msk)) {}
    PORT_REGS->GROUP[0].PORT_PMUX[12] = 0x66;
    PORT_REGS->GROUP[0].PORT_PINCFG[24] = PORT_PINCFG_PMUXEN_Msk;
    PORT_REGS->GROUP[0].PORT_PINCFG[25] = PORT_PINCFG_PMUXEN_Msk | PORT_PINCFG_INEN_Msk;
    C->CAN_CCCR = INIT;
    while (!(C->CAN_CCCR & INIT)) {}
    C->CAN_CCCR = INIT | CAN_CCCR_CCE_Msk;
    // 16 MHz / 2 / (1 + 12 + 3) = 500 kbit/s
    C->CAN_NBTP = CAN_NBTP_NBRP(1) | CAN_NBTP_NTSEG1(11) |
                  CAN_NBTP_NTSEG2(2) | CAN_NBTP_NSJW(2);
    filter = (2u << 30) | (1u << 27) | (0x600u << 16) | 0x7ff;
    C->CAN_GFC = 0x2b; // reject remote and nonmatching frames
    C->CAN_SIDFC = CAN_SIDFC_LSS(1) | ((uintptr_t)&filter & 0xfffc);
    C->CAN_RXF0C = CAN_RXF0C_F0S(1) | ((uintptr_t)rx & 0xfffc);
    C->CAN_TXBC = CAN_TXBC_NDTB(1) | ((uintptr_t)tx & 0xfffc);
#ifdef TCAN1044_PA22
    // CAN TX is recessive in INIT. Allow 20 us for STB to normal at 16 MHz.
    PORT_REGS->GROUP[0].PORT_OUTCLR = 1u << 22;
    PORT_REGS->GROUP[0].PORT_DIRSET = 1u << 22;
    for (unsigned i = 0; i < 400; ++i) __NOP();
#endif
    C->CAN_CCCR = 0;
    while (C->CAN_CCCR & INIT) {}
}
