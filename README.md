# STM32F446RE Secure Bootloader

A bare-metal, zero-HAL custom bootloader for the **STM32 NUCLEO-F446RE** (ARM Cortex-M4), written directly against hardware registers using reference manuals `RM0390`, `PM0214`, `UM1724`.

This secure bootloader covers the complete end-to-end boot and update lifecycle: Flash partitioning, linker scripts, register-level Flash/UART drivers, SHA-256 + Ed25519 verification, anti-rollback protection, Dual-Slot A/B staging with automatic rollback, and VTOR/MSP application handoff.

---

## Features

- **Bare-Metal Bootloader & Application Handoff:** Built directly against hardware registers with zero vendor HAL libraries. On reset, the bootloader validates the target image header, disables SysTick, relocates the vector table (`SCB->VTOR`), updates the Main Stack Pointer (`MSP`), and jumps cleanly to the application's reset handler.
- **Cryptographic Image Verification:** Before booting any application, the bootloader computes a **SHA-256** digest of the firmware payload to detect corruption or tampering, then verifies an **Ed25519 (RFC 8032)** digital signature against the embedded public key using Monocypher to ensure firmware authenticity.
- **Over-the-Wire UART Firmware Updates:** After the bootloader is flashed once, new signed images can be pushed over **USART2** using a custom Python host flasher (`tools/uart_flasher.py`). Firmware is transmitted in 256-byte chunks with per-chunk `K`-ACK handshaking, eliminating the need for an ST-LINK programmer during updates.
- **Monotonic Anti-Rollback Protection:** A dedicated Flash metadata sector (**Sector 4**) stores the highest verified firmware version (`min_version`). Even if an attack replays a legitimately signed older binary, the bootloader rejects it during header validation to prevent downgrade attacks.
- **Dual-Slot A/B Booting & Automatic Fallback:** Updates never overwrite the running application—instead, they are written to the *inactive* slot (ping-ponging between **Slot A** and **Slot B**). Newly flashed firmware boots in a `STATE_PENDING` trial state; if validation fails or the device resets 3 times (`boot_attempts >= 3`) without confirming health, the bootloader automatically falls back to the previous known-good slot.
---

## Hardware & Toolchain

- **MCU / Board:** STM32F446RET6 (512 KB Flash, 128 KB SRAM) on NUCLEO-F446RE
- **Compiler:** `arm-none-eabi-gcc`
- **Flashing / Debug:** STM32CubeProgrammer (`HWrst` + `Under Reset`), OpenOCD
- **Serial Monitor / OTA Port:** USART2 (`PA2`/`PA3` via ST-LINK VCP) at **115200 baud**
- **Host Environment:** Ubuntu on WSL2 (build/sign)

---

## Memory Map

| Region | Sector(s) | Start Address | Size | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| **Bootloader** | Sectors 0–3 | `0x08000000` | 64 KB | Custom bootloader firmware |
| **Metadata** | Sector 4 | `0x08010000` | 64 KB | `bl_meta_t` (`magic`, `min_version`, `active_slot`, `state`, `boot_attempts`) |
| **Slot A (Header)** | Sector 5 | `0x08020000` | 128 bytes | Packed `fw_header_t` metadata |
| **Slot A (App)** | Sector 5 | `0x08020080` | 128 KB − 128 B | Application binary (VTOR-aligned) |
| **Slot B (Header)** | Sector 6 | `0x08040000` | 128 bytes | Packed `fw_header_t` metadata |
| **Slot B (App)** | Sector 6 | `0x08040080` | 128 KB − 128 B | Inactive/staging application binary |
| **SRAM** | — | `0x20000000` | 128 KB | Shared RAM (`_estack = 0x20020000`) |

---

## Build & Run Procedure

### 1. Generate Ed25519 Keypair (One-Time)
```bash
python3 tools/keygen.py
```
- Saves private key to `keys/ed25519_private.pem` (**gitignored**).
- Exports raw 32-byte public key to `common/pubkey.h`.

### 2. Build Bootloader & Application
```bash
make clean && make
```
*(Optional sanity check to verify the bootloader fits inside its 64 KB Flash region: `arm-none-eabi-size bootloader.elf`)*

### 3. Sign the Application
```bash
python3 tools/sign_tool.py app.bin app_signed.bin 1
```


### 4. Flash (STM32CubeProgrammer — HWrst / Under Reset, Full Chip Erase OFF)
- `bootloader.bin` → `0x08000000`
- `app_signed.bin` → `0x08020000`

---

## UART Over-the-Wire Firmware Update

Once `bootloader.bin` is flashed to `0x08000000`, updates can be pushed directly over UART without ST-LINK or STM32CubeProgrammer.


### Flash a Signed Image over UART

1. Run the flasher:
   ```
   python tools/uart_flasher.py COM9 app_signed.bin
   ```
2. The bootloader enters update mode, erases the **inactive slot**, writes the image in 256-byte chunks with `K` ACK handshaking, stages it as `PENDING`, and verifies SHA-256, Ed25519, and anti-rollback before jumping.

---

## Security Tamper Tests

Generate both negative test images:
```bash
python3 tools/tamper_test.py app_signed.bin
```


| Image | Tampered Field | Expected Output |
| :--- | :--- | :--- |
| `app_bad_sha.bin` | 1 bit in app payload | `[BL] ERROR: SHA-256 mismatch!` |
| `app_bad_sig.bin` | 1 bit in Ed25519 signature | `[BL] SHA-256 OK!` → `[BL] ERROR: Invalid Ed25519 signature!` |

---

## Anti-Rollback & Dual-Slot Tests

### Anti-Rollback Test (Monotonic Counter)
1. Sign and flash **v2** over UART (`python3 tools/sign_tool.py app.bin app_v2.bin 2`). Confirm `[BL] Anti-rollback counter updated.` and normal boot.
2. Sign and flash **v1** over UART (`python3 tools/sign_tool.py app.bin app_v1.bin 1`).
3. **Expected Output:** SHA-256 and Ed25519 pass, then `[BL] ERROR: Rollback detected! Version too old.` and the bootloader refuses to jump (falling back to the previous valid slot if `PENDING`).

*(To reset `min_version` during development, erase Sector 4 (`0x08010000`) manually in STM32CubeProgrammer.)*

### Dual-Slot A/B & Automatic Fallback
- **Invalid/unverified `PENDING` image:** Immediately flips `active_slot` back to the previous slot, sets `STATE_CONFIRMED`, and boots the known-good image.
- **Unconfirmed trial boot:** Each reset while `state == STATE_PENDING` increments `boot_attempts`. On the 3rd reset (`boot_attempts >= 3`), the bootloader prints `[BL] WARNING: Max boot attempts reached! Rolling back...` and restores the previous slot automatically.