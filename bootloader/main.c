#include <stdint.h>

#define APP_START_ADDR  0x08020000U

/* Core ARM Cortex-M4 System Control Block / SysTick registers */
#define SCB_VTOR        (*(volatile uint32_t *)0xE000ED08)
#define SYSTICK_CTRL    (*(volatile uint32_t *)0xE000E010)
#define SYSTICK_LOAD    (*(volatile uint32_t *)0xE000E014)
#define SYSTICK_VAL     (*(volatile uint32_t *)0xE000E018)

extern void uart_init(void);
extern void uart_puts(const char *s);

typedef void (*pFunction)(void);

static void jump_to_app(uint32_t app_addr) {
    /* 1. Read App's initial MSP and Reset_Handler from its vector table */
    uint32_t app_msp   = *(volatile uint32_t *)(app_addr);
    uint32_t app_reset = *(volatile uint32_t *)(app_addr + 4U);

    /* Valid SRAM stack pointer: 0x20000000 .. 0x20020000 (inclusive) */
    if (app_msp < 0x20000000U || app_msp > 0x20020000U) {
        uart_puts("[BL] ERROR: No valid app in Slot A!\r\n");
        while (1) {}
    }

    /* 2. Disable interrupts and stop SysTick so bootloader IRQs can't fire in the app */
    __asm volatile ("cpsid i" : : : "memory");
    SYSTICK_CTRL = 0;
    SYSTICK_LOAD = 0;
    SYSTICK_VAL  = 0;

    /* 3. Point hardware Vector Table Offset Register (VTOR) to Slot A */
    SCB_VTOR = app_addr;

    /* 4. Set Main Stack Pointer (MSP) to the App's stack top and ensure barriers */
    __asm volatile (
        "msr msp, %0 \n"
        "dsb         \n"
        "isb         \n"
        :
        : "r" (app_msp)
        : "memory"
    );

    /* 5. Re-enable interrupts and jump to App's Reset_Handler */
    __asm volatile ("cpsie i" : : : "memory");
    pFunction app_entry = (pFunction)app_reset;
    app_entry();
}

int main(void) {
    uart_init();
    uart_puts("\r\n[BL] Bootloader started!\r\n");
    uart_puts("[BL] Jumping to Slot A (0x08020000)...\r\n");
    jump_to_app(APP_START_ADDR);

    while (1) {}
}