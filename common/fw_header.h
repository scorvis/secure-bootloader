#ifndef FW_HEADER_H
#define FW_HEADER_H

#include <stdint.h>

#define FW_HEADER_MAGIC   0x424F4F54U  /* "BOOT" in ASCII */
#define FW_HEADER_SIZE    128U

typedef struct __attribute__((packed)) {
    uint32_t magic;            /* 4 bytes:  Must be FW_HEADER_MAGIC */
    uint32_t version;          /* 4 bytes:  Monotonic firmware version */
    uint32_t image_size;       /* 4 bytes:  Size of raw app.bin in bytes */
    uint32_t entry_addr;       /* 4 bytes:  Expected app start (0x08020080) */
    uint8_t  sha256[32];       /* 32 bytes: SHA-256 hash of raw app.bin */
    uint8_t  signature[64];    /* 64 bytes: Ed25519 signature (placeholder) */
    uint8_t  reserved[16];     /* 16 bytes: Explicit padding -> 128 bytes total */
} fw_header_t;

#endif
