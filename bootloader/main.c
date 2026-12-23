#include "fw_header.h"
#include "sha256.h"
#include <stdint.h>
#include "pubkey.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include <stddef.h>
#include "flash.h"

/* Slot A: Sector 5 (0x08020000 - 0x0803FFFF, 128 KB) */
#define SLOT_A              0U
#define SLOT_A_SECTOR       5U
#define SLOT_A_HEADER_ADDR  0x08020000U

/* Slot B: Sector 6 (0x08040000 - 0x0805FFFF, 128 KB) */
#define SLOT_B              1U
#define SLOT_B_SECTOR       6U
#define SLOT_B_HEADER_ADDR  0x08040000U

#define SLOT_MAX_SIZE       (128U * 1024U - FW_HEADER_SIZE)
#define CHUNK_SIZE          256U

/* Metadata: Sector 4 (0x08010000 - 0x0801FFFF, 64 KB) */
#define META_SECTOR         4U
#define META_ADDR           0x08010000U
#define META_MAGIC          0x4D455441U /* "META" */

#define STATE_CONFIRMED     0U
#define STATE_PENDING       1U
#define MAX_BOOT_ATTEMPTS   3U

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

typedef struct {
    uint32_t magic;
    uint32_t min_version;
    uint32_t active_slot;
    uint32_t state;
    uint32_t boot_attempts;
} bl_meta_t;

void *memset(void *dst, int val, size_t len) {
    unsigned char *p = (unsigned char *)dst;
    while (len--) {
        *p++ = (unsigned char)val;
    }
    return dst;
}

static uint32_t slot_header_addr(uint32_t slot) {
    return (slot == SLOT_B) ? SLOT_B_HEADER_ADDR : SLOT_A_HEADER_ADDR;
}

static uint8_t slot_sector(uint32_t slot) {
    return (slot == SLOT_B) ? SLOT_B_SECTOR : SLOT_A_SECTOR;
}

static void meta_read(bl_meta_t *out) {
    const bl_meta_t *meta = (const bl_meta_t *)META_ADDR;
    if (meta->magic != META_MAGIC) {
        out->magic         = META_MAGIC;
        out->min_version   = 0U;
        out->active_slot   = SLOT_A;
        out->state         = STATE_CONFIRMED;
        out->boot_attempts = 0U;
        return;
    }
    *out = *meta;
}

static void meta_write(const bl_meta_t *in) {
    bl_meta_t m = *in;
    m.magic = META_MAGIC;

    flash_unlock();
    if (flash_erase_sector(META_SECTOR) == 0) {
        flash_write_buffer(META_ADDR, (const uint8_t *)&m, sizeof(m));
    }
    flash_lock();
}

static void uart_receive_update(bl_meta_t *meta) {
    uint8_t buf[CHUNK_SIZE];
    uint32_t total_size = 0U;

    /* Always write updates to the INACTIVE slot */
    uint32_t target_slot = (meta->active_slot == SLOT_A) ? SLOT_B : SLOT_A;
    uint32_t target_addr = slot_header_addr(target_slot);
    uint8_t  target_sec  = slot_sector(target_slot);

    uart_puts("[BL] Update mode! Target: ");
    uart_puts((target_slot == SLOT_B) ? "Slot B\r\n" : "Slot A\r\n");

    /* 1. Read 4-byte little-endian image size */
    for (int i = 0; i < 4; i++) {
        total_size |= ((uint32_t)uart_getc() << (i * 8));
    }

    if (total_size == 0U || total_size > (128U * 1024U)) {
        uart_putc('E');
        uart_puts("[BL] ERROR: Invalid image size!\r\n");
        return;
    }

    /* 2. Unlock and erase inactive slot */
    flash_unlock();
    if (flash_erase_sector(target_sec) != 0) {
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

        if (flash_write_buffer(target_addr + received, buf, chunk_len) != 0) {
            flash_lock();
            uart_putc('E');
            uart_puts("[BL] ERROR: Flash write failed!\r\n");
            return;
        }

        received += chunk_len;
        uart_putc('K'); /* ACK chunk written */
    }

    flash_lock();

    /* 4. Stage new slot as PENDING trial boot */
    meta->active_slot   = target_slot;
    meta->state         = STATE_PENDING;
    meta->boot_attempts = 0U;
    meta_write(meta);

    uart_puts("[BL] Update complete! Staged as PENDING.\r\n");
}

static int validate_header(uint32_t hdr_addr, bl_meta_t *meta) {
    const fw_header_t *hdr = (const fw_header_t *)hdr_addr;
    uint32_t app_addr = hdr_addr + FW_HEADER_SIZE;

    if (hdr->magic != FW_HEADER_MAGIC) {
        uart_puts("[BL] ERROR: Invalid magic!\r\n");
        return 0;
    }

    if (hdr->image_size == 0U || hdr->image_size > SLOT_MAX_SIZE) {
        uart_puts("[BL] ERROR: Invalid image size!\r\n");
        return 0;
    }

    if (hdr->entry_addr != app_addr) {
        uart_puts("[BL] ERROR: Entry address mismatch!\r\n");
        return 0;
    }

    uint8_t calc_hash[32];
    const uint8_t *app_bytes = (const uint8_t *)app_addr;
    sha256_compute(app_bytes, hdr->image_size, calc_hash);

    for (uint32_t i = 0; i < 32U; ++i) {
        if (calc_hash[i] != hdr->sha256[i]) {
            uart_puts("[BL] ERROR: SHA-256 mismatch!\r\n");
            return 0;
        }
    }

    uart_puts("[BL] SHA-256 OK!\r\n");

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

    /* Anti-rollback check */
    if (hdr->version < meta->min_version) {
        uart_puts("[BL] ERROR: Rollback detected! Version too old.\r\n");
        return 0;
    }

    if (hdr->version > meta->min_version) {
        meta->min_version = hdr->version;
        meta_write(meta);
        uart_puts("[BL] Anti-rollback counter updated.\r\n");
    }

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

    bl_meta_t meta;
    meta_read(&meta);

    /* Wait briefly for host to send 'U' to enter UART update mode */
    uint8_t cmd = 0U;
    if (uart_getc_timeout(&cmd, 2000000UL) == 0 && cmd == 'U') {
        uart_receive_update(&meta);
    }

    /* Automatic rollback check if previous trial boot never confirmed */
    if (meta.state == STATE_PENDING) {
        if (meta.boot_attempts >= MAX_BOOT_ATTEMPTS) {
            uart_puts("[BL] WARNING: Max boot attempts reached! Rolling back...\r\n");
            meta.active_slot   = (meta.active_slot == SLOT_A) ? SLOT_B : SLOT_A;
            meta.state         = STATE_CONFIRMED;
            meta.boot_attempts = 0U;
            meta_write(&meta);
        } else {
            meta.boot_attempts++;
            meta_write(&meta);
            uart_puts("[BL] Trial boot (PENDING)...\r\n");
        }
    }

    uint32_t hdr_addr = slot_header_addr(meta.active_slot);
    if (!validate_header(hdr_addr, &meta)) {
        /* If PENDING slot failed validation, immediately fall back to previous slot */
        if (meta.state == STATE_PENDING) {
            uart_puts("[BL] Pending image invalid! Falling back...\r\n");
            meta.active_slot   = (meta.active_slot == SLOT_A) ? SLOT_B : SLOT_A;
            meta.state         = STATE_CONFIRMED;
            meta.boot_attempts = 0U;
            meta_write(&meta);

            hdr_addr = slot_header_addr(meta.active_slot);
            if (!validate_header(hdr_addr, &meta)) {
                while (1) {}
            }
        } else {
            while (1) {}
        }
    }

    uart_puts("[BL] Jumping to ");
    uart_puts((meta.active_slot == SLOT_B) ? "Slot B (0x08040080)...\r\n" : "Slot A (0x08020080)...\r\n");
    jump_to_app(hdr_addr + FW_HEADER_SIZE);

    while (1) {}
}