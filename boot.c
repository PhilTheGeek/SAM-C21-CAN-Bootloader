#include <xc.h>
#include <stdint.h>
#include <stdbool.h>
#include "can0.h"

#define APP 0x2000u
#define META (FLASH_SIZE - 256u)
#define MAGIC 0x314e4143u
#define N NVMCTRL_REGS
_Static_assert(FLASH_PAGE_SIZE == 64, "Unexpected flash page size");

void reset(void);
static void fault(void) { NVIC_SystemReset(); }
__attribute__((section(".vectors")))
const uintptr_t vectors[] = {0x20000000u + HSRAM_SIZE, (uintptr_t)reset,
                             (uintptr_t)fault, (uintptr_t)fault};

static uint32_t page[16];

static bool command(unsigned cmd, unsigned addr) {
    N->NVMCTRL_ADDR = addr / 2;
    N->NVMCTRL_CTRLA = 0xa500 | cmd;
    while (!(N->NVMCTRL_INTFLAG & NVMCTRL_INTFLAG_READY_Msk)) {}
    return !(N->NVMCTRL_STATUS & (NVMCTRL_STATUS_PROGE_Msk |
        NVMCTRL_STATUS_LOCKE_Msk | NVMCTRL_STATUS_NVME_Msk));
}

static bool write_page(unsigned addr) {
    if (addr < APP || addr > META || (addr & 63)) return false;
    // BEGIN already erased the metadata row.
    if (addr != META && !(addr & 255) && !command(NVMCTRL_CTRLA_CMD_ER, addr)) return false;
    if (!command(NVMCTRL_CTRLA_CMD_PBC, addr)) return false;
    volatile uint32_t *dest = (volatile uint32_t *)addr;
    for (unsigned i = 0; i < 16; ++i) dest[i] = page[i];
    if (!command(NVMCTRL_CTRLA_CMD_WP, addr)) return false;
    for (unsigned i = 0; i < 16; ++i) if (dest[i] != page[i]) return false;
    return true;
}

static bool valid(unsigned size, unsigned expected) {
    const uint32_t *v = (const uint32_t *)APP;
    if (size < 10 || size > META - APP || (v[0] & 7) ||
        v[0] <= 0x20000000 || v[0] > 0x20000000 + HSRAM_SIZE ||
        !(v[1] & 1) || v[1] < APP + 8 || v[1] >= APP + size) return false;
    unsigned crc = ~0u;
    const uint8_t *p = (const uint8_t *)APP;
    while (size--) {
        crc ^= *p++;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc == expected;
}

static void launch(unsigned ctrl) {
    SysTick->CTRL = 0;
    C->CAN_CCCR = INIT;
    while (!(C->CAN_CCCR & INIT)) {}
#ifdef TCAN1044_PA22
    // Return STB to its internal pull-up before handing over to the app.
    PORT_REGS->GROUP[0].PORT_DIRCLR = 1u << 22;
#endif
    PORT_REGS->GROUP[0].PORT_PINCFG[24] = 0;
    PORT_REGS->GROUP[0].PORT_PINCFG[25] = 0;
    GCLK_REGS->GCLK_PCHCTRL[CAN0_GCLK_ID] = 0;
    clock_div(12);
    N->NVMCTRL_CTRLB = ctrl;
    SCB->VTOR = APP;
    __DSB();
    __ISB();
    const uint32_t *v = (const uint32_t *)APP;
    __asm volatile("msr msp, %0\n bx %1" :: "r"(v[0]), "r"(v[1]) : "memory");
    __builtin_unreachable();
}

void reset(void) {
    unsigned ctrl = N->NVMCTRL_CTRLB;
    N->NVMCTRL_CTRLB = NVMCTRL_CTRLB_MANW_Msk | NVMCTRL_CTRLB_CACHEDIS_Msk |
                       NVMCTRL_CTRLB_RWS(1);
    clock_div(3);
    const uint32_t *m = (const uint32_t *)META;
    bool boot = m[0] == MAGIC && valid(m[1], m[2]);
    can_init();
    SysTick->LOAD = 15999999;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    unsigned size = 0, offset = 0;
    for (;;) {
        if (boot && (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk)) launch(ctrl);
        if (!(C->CAN_RXF0S & CAN_RXF0S_F0FL_Msk)) continue;
        unsigned dlc = (rx[1] >> 16) & 15, op = rx[2], data = rx[3];
        C->CAN_RXF0A = 0;
        if (dlc != 8) continue;
        unsigned status = 0;
        bool done = false;
        if (op == 0 && data == MAGIC) {
            status = META - APP;
        } else if (op == MAGIC && data >= 10 && data <= META - APP) {
            boot = false;
            offset = 0;
            size = data;
            if (!command(NVMCTRL_CTRLA_CMD_ER, META)) status = 2;
        } else if (size && offset < size && op == APP + offset) {
            page[(offset & 63) / 4] = data;
            offset += 4;
            if (!(offset & 63) || offset >= size) {
                for (unsigned i = offset; i & 63; i += 4) page[(i & 63) / 4] = ~0u;
                if (!write_page(op & ~63u)) status = 2;
            }
        } else if (size && offset && op == APP + offset - 4 &&
                   page[((offset - 4) & 63) / 4] == data) {
            // Acknowledge a repeated word after a lost reply.
        } else if (op == 2 && size && offset >= size) {
            if (!valid(size, data)) status = 3;
            else {
                page[0] = MAGIC;
                page[1] = size;
                page[2] = data;
                for (unsigned i = 3; i < 16; ++i) page[i] = ~0u;
                if (!write_page(META)) status = 2;
                else done = true;
            }
        } else continue;
        if (status && op) size = 0;
        tx[0] = 0x580u << 18;
        tx[1] = 8u << 16;
        tx[2] = op;
        tx[3] = status;
        __DMB();
        C->CAN_TXBAR = 1;
        while (C->CAN_TXBRP & 1) {}
        if (done) NVIC_SystemReset();
    }
}
