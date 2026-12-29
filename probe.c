// Bench application. Report the vector table installed by the loader.
#include "can_bus.h"

void reset(void);
static void fault(void) { for (;;) {} }
__attribute__((section(".vectors")))
const uintptr_t vectors[] = {0x20000000u + HSRAM_SIZE, (uintptr_t)reset,
                             (uintptr_t)fault, (uintptr_t)fault};

void reset(void) {
    NVMCTRL_REGS->NVMCTRL_CTRLB = NVMCTRL_CTRLB_RWS(1);
    clock_div(3);
    can_init();
    tx[0] = 0x581u << 18;
    tx[1] = 8u << 16;
    tx[2] = 0x544f4f42; // "BOOT"
    tx[3] = SCB->VTOR;
    __DMB();
    C->CAN_TXBAR = 1;
    while (1) __WFI();
}
