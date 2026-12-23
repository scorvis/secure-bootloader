#include "flash.h"

#define FLASH_BASE      0x40023C00UL
#define FLASH_KEYR      (*(volatile uint32_t *)(FLASH_BASE + 0x04UL))
#define FLASH_SR        (*(volatile uint32_t *)(FLASH_BASE + 0x0CUL))
#define FLASH_CR        (*(volatile uint32_t *)(FLASH_BASE + 0x10UL))

#define FLASH_KEY1      0x45670123UL
#define FLASH_KEY2      0xCDEF89ABUL

/* FLASH_SR bits */
#define FLASH_SR_BSY    (1UL << 16)
#define FLASH_SR_ERRS   (0x000000F2UL) /* PGSERR | PGPERR | PGAERR | WRPERR | OPERR */

/* FLASH_CR bits */
#define FLASH_CR_PG     (1UL << 0)
#define FLASH_CR_SER    (1UL << 1)
#define FLASH_CR_SNB_Pos 3U
#define FLASH_CR_SNB_Msk (0xFUL << FLASH_CR_SNB_Pos)
#define FLASH_CR_PSIZE_Pos 8U
#define FLASH_CR_PSIZE_32  (2UL << FLASH_CR_PSIZE_Pos) /* 2.7V - 3.6V */
#define FLASH_CR_STRT   (1UL << 16)
#define FLASH_CR_LOCK   (1UL << 31)

static void flash_wait_busy(void) {
    while (FLASH_SR & FLASH_SR_BSY) {
    }
}

static void flash_clear_errors(void) {
    FLASH_SR = FLASH_SR_ERRS; /* rc_w1: write 1 to clear */
}

void flash_unlock(void) {
    if (FLASH_CR & FLASH_CR_LOCK) {
        FLASH_KEYR = FLASH_KEY1;
        FLASH_KEYR = FLASH_KEY2;
    }
}

void flash_lock(void) {
    FLASH_CR |= FLASH_CR_LOCK;
}

int flash_erase_sector(uint8_t sector) {
    if (sector > 7U) {
        return -1; /* STM32F446RE has 8 sectors: 0..7 (512 KB total) */
    }

    flash_wait_busy();
    flash_clear_errors();

    FLASH_CR &= ~(FLASH_CR_SNB_Msk | FLASH_CR_PG | FLASH_CR_SER);
    FLASH_CR |= FLASH_CR_SER | ((uint32_t)sector << FLASH_CR_SNB_Pos);
    FLASH_CR |= FLASH_CR_STRT;

    flash_wait_busy();
    FLASH_CR &= ~FLASH_CR_SER;

    return (FLASH_SR & FLASH_SR_ERRS) ? -1 : 0;
}

int flash_write_word(uint32_t addr, uint32_t data) {
    if (addr & 0x3UL) {
        return -1; /* Must be 4-byte aligned */
    }

    flash_wait_busy();
    flash_clear_errors();

    FLASH_CR &= ~(FLASH_CR_SNB_Msk | FLASH_CR_SER | (3UL << FLASH_CR_PSIZE_Pos));
    FLASH_CR |= FLASH_CR_PSIZE_32 | FLASH_CR_PG;

    *(volatile uint32_t *)addr = data;

    flash_wait_busy();
    FLASH_CR &= ~FLASH_CR_PG;

    return (FLASH_SR & FLASH_SR_ERRS) ? -1 : 0;
}

int flash_write_buffer(uint32_t addr, const uint8_t *buf, uint32_t len) {
    for (uint32_t i = 0; i < len; i += 4U) {
        uint32_t word = 0xFFFFFFFFUL;
        for (uint32_t b = 0; b < 4U && (i + b) < len; b++) {
            word &= ~(0xFFUL << (b * 8U));
            word |= ((uint32_t)buf[i + b] << (b * 8U));
        }
        if (flash_write_word(addr + i, word) != 0) {
            return -1;
        }
    }
    return 0;
}