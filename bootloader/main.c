#include "fw_header.h"
#include "sha256.h"
#include <stdint.h>

#define SLOT_A_HEADER_ADDR  0x08020000U
#define SLOT_A_APP_ADDR     (SLOT_A_HEADER_ADDR + FW_HEADER_SIZE)  /* 0x08020080 */
#define SLOT_A_MAX_SIZE     (128U * 1024U - FW_HEADER_SIZE)

#define SRAM_START          0x20000000U
#define SRAM_END            0x20020000U

#define SCB_VTOR            (*(volatile uint32_t *)0xE000ED08U)
#define SYSTICK_CTRL        (*(volatile uint32_t *)0xE000E010U)
#define SYSTICK_LOAD        (*(volatile uint32_t *)0xE000E014U)
#define SYSTICK_VAL         (*(volatile uint32_t *)0xE000E018U)

extern void uart_init(void);
extern void uart_puts(const char *s);

typedef void (*pFunction)(void);

static int validate_header(const fw_header_t *hdr) {
    if (hdr->magic != FW_HEADER_MAGIC) {
        uart_puts("[BL] ERROR: Invalid magic!\r\n");
        return 0;
    }

    if (hdr->image_size == 0U || hdr->image_size > SLOT_A_MAX_SIZE) {
        uart_puts("[BL] ERROR: Invalid image size!\r\n");
        return 0;
    }

    if (hdr->entry_addr != SLOT_A_APP_ADDR) {
        uart_puts("[BL] ERROR: Entry address mismatch!\r\n");
        return 0;
    }

    uint8_t calc_hash[32];
    const uint8_t *app_bytes = (const uint8_t *)SLOT_A_APP_ADDR;
    sha256_compute(app_bytes, hdr->image_size, calc_hash);

    for (uint32_t i = 0; i < 32U; ++i) {
        if (calc_hash[i] != hdr->sha256[i]) {
            uart_puts("[BL] ERROR: SHA-256 mismatch!\r\n");
            return 0;
        }
    }

    uart_puts("[BL] SHA-256 OK!\r\n");

    return 1;
}

static void jump_to_app(uint32_t app_addr) {
    uint32_t app_msp   = *(volatile uint32_t *)(app_addr);
    uint32_t app_reset = *(volatile uint32_t *)(app_addr + 4U);

    if (app_msp < SRAM_START || app_msp > SRAM_END) {
        uart_puts("[BL] ERROR: Invalid app MSP!\r\n");
        return;
    }

    __asm volatile ("cpsid i" ::: "memory");
    SYSTICK_CTRL = 0U;
    SYSTICK_LOAD = 0U;
    SYSTICK_VAL  = 0U;

    SCB_VTOR = app_addr;
    __asm volatile ("msr msp, %0" :: "r"(app_msp) : "memory");
    __asm volatile ("dsb" ::: "memory");
    __asm volatile ("isb" ::: "memory");
    __asm volatile ("cpsie i" ::: "memory");

    pFunction app_entry = (pFunction)app_reset;
    app_entry();
}

int main(void) {
    uart_init();
    uart_puts("[BL] Bootloader started!\r\n");

    const fw_header_t *hdr = (const fw_header_t *)SLOT_A_HEADER_ADDR;
    if (!validate_header(hdr)) {
        while (1) {}
    }

    uart_puts("[BL] Header valid! Jumping to Slot A (0x08020080)...\r\n");
    jump_to_app(SLOT_A_APP_ADDR);

    while (1) {}
}