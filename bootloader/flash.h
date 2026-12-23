#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>

void flash_unlock(void);
void flash_lock(void);
int  flash_erase_sector(uint8_t sector);
int  flash_write_word(uint32_t addr, uint32_t data);
int  flash_write_buffer(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif