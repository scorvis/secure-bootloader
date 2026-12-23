#include "fw_header.h"
#include "sha256.h"
#include <stdint.h>
#include "pubkey.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include <stddef.h>
#include "flash.h"

#define SLOT_A_HEADER_ADDR  0x08020000U
#define SLOT_A_APP_ADDR     (SLOT_A_HEADER_ADDR + FW_HEADER_SIZE)  /* 0x08020080 */
#define SLOT_A_MAX_SIZE     (128U * 1024U - FW_HEADER_SIZE)
#define SLOT_A_SECTOR       5U          /* Sector 5: 0x08020000 - 0x0803FFFF (128 KB) */
#define CHUNK_SIZE          256U

#define SRAM_START          0x20000000U
#define SRAM_END            0x20020000U

#define SCB_VTOR            (*(volatile uint32_t *)0xE000ED08U)
#define SYSTICK_CTRL        (*(volatile uint32_t *)0xE000E010U)
#define SYSTICK_LOAD        (*(volatile uint32_t *)0xE000E014U)
#define SYSTICK_VAL         (*(volatile uint32_t *)0xE000E018U)

extern void uart_init(void);
extern void uart_putc(char c);
extern void uart_puts(const char *s);
extern uint8_t uart_getc(void);
extern int uart_getc_timeout(uint8_t *out, uint32_t loops);

typedef void (*pFunction)(void);

void *memset(void *dst, int val, size_t len) {
    unsigned char *p = (unsigned char *)dst;
    while (len--) {
        *p++ = (unsigned char)val;
    }
    return dst;
}

static void uart_receive_update(void) {
    uint8_t buf[CHUNK_SIZE];
    uint32_t total_size = 0U;

    uart_puts("[BL] Update mode! Waiting for size...\r\n");

    /* 1. Read 4-byte little-endian image size */
    for (int i = 0; i < 4; i++) {
        total_size |= ((uint32_t)uart_getc() << (i * 8));
    }

    if (total_size == 0U || total_size > (128U * 1024U)) {
        uart_putc('E');
        uart_puts("[BL] ERROR: Invalid image size!\r\n");
        return;
    }

    /* 2. Unlock and erase Slot A (Sector 5) */
    flash_unlock();
    if (flash_erase_sector(SLOT_A_SECTOR) != 0) {
        flash_lock();
        uart_putc('E');
        uart_puts("[BL] ERROR: Flash erase failed!\r\n");
        return;
    }
    uart_putc('K'); /* ACK erase complete */

    /* 3. Receive and program 256-byte chunks */
    uint32_t received = 0U;
    while (received < total_size) {
        uint32_t chunk_len = total_size - received;
        if (chunk_len > CHUNK_SIZE) {
            chunk_len = CHUNK_SIZE;
        }

        for (uint32_t i = 0; i < chunk_len; i++) {
            buf[i] = uart_getc();
        }

        if (flash_write_buffer(SLOT_A_HEADER_ADDR + received, buf, chunk_len) != 0) {
            flash_lock();
            uart_putc('E');
            uart_puts("[BL] ERROR: Flash write failed!\r\n");
            return;
        }

        received += chunk_len;
        uart_putc('K'); /* ACK chunk written */
    }

    flash_lock();
    uart_puts("[BL] Update complete! Verifying...\r\n");
}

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

    /* Verify Ed25519 signature over the 32-byte SHA-256 digest */
    int sig_ok = crypto_ed25519_check(
        hdr->signature,
        BL_ED25519_PUBKEY,
        calc_hash,
        32U
    );

    if (sig_ok != 0) {
        uart_puts("[BL] ERROR: Invalid Ed25519 signature!\r\n");
        return 0;
    }

    uart_puts("[BL] Ed25519 signature OK!\r\n");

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

    /* Wait briefly for host to send 'U' to enter UART update mode */
    uint8_t cmd = 0U;
    if (uart_getc_timeout(&cmd, 2000000UL) == 0 && cmd == 'U') {
        uart_receive_update();
    }

    const fw_header_t *hdr = (const fw_header_t *)SLOT_A_HEADER_ADDR;
    if (!validate_header(hdr)) {
        while (1) {}
    }

    uart_puts("[BL] Header valid! Jumping to Slot A (0x08020080)...\r\n");
    jump_to_app(SLOT_A_APP_ADDR);

    while (1) {}
}