# STM32F446RE Secure Bootloader

A bare-metal, zero-HAL custom bootloader for the **STM32 NUCLEO-F446RE** (ARM Cortex-M4), written directly against hardware registers using reference manuals (`RM0390`, `PM0214`, `UM1724`).

Built to understand every layer of MCU startup under the hood: Flash partitioning, linker scripts, vector table relocation, stack pointer handoff, firmware header validation, and secure boot.

---

## Hardware & Toolchain

* **MCU / Board:** STM32F446RET6 (512 KB Flash, 128 KB SRAM) on NUCLEO-F446RE
* **Compiler:** `arm-none-eabi-gcc`
* **Flashing / Debug:** STM32CubeProgrammer (`HWrst` + `Under Reset`), OpenOCD
* **Serial Monitor:** USART2 (`PA2`/`PA3` via ST-LINK VCP) at **115200 baud**
* **Host Environment:** Ubuntu on WSL2

---

## Memory Map

| Region | Start Address | Size | Purpose |
| :--- | :--- | :--- | :--- |
| **Bootloader** | `0x08000000` | 128 KB | Custom bootloader firmware |
| **Slot A (Header)** | `0x08020000` | 128 bytes | Packed `fw_header_t` metadata |
| **Slot A (App)** | `0x08020080` | 128 KB − 128 B | Application binary (VTOR-aligned) |
| **SRAM** | `0x20000000` | 128 KB | Shared RAM (`_estack = 0x20020000`) |

---

## Build & Run Procedure

### 1. Generate Ed25519 Keypair (One-Time)
```bash
python3 tools/keygen.py
```
- Saves private key to `keys/ed25519_private.pem` (**gitignored — never commit**).
- Exports raw 32-byte public key to `common/pubkey.h`.

### 2. Build Bootloader & Application
```bash
make clean && make
```
*(Optional sanity check to verify the bootloader fits inside its Flash region: `arm-none-eabi-size bootloader.elf`)*

### 3. Sign the Application
```bash
python3 tools/sign_tool.py app.bin app_signed.bin 1
```
*(Run this after every `make clean && make`, since `make clean` removes `*.bin`.)*

### 4. Flash (STM32CubeProgrammer — HWrst / Under Reset, Full Chip Erase OFF)
- `bootloader.bin` → `0x08000000`
- `app_signed.bin` → `0x08020000`

Press **B2 Reset** and open UART at **115200 baud**:
```text
[BL] Bootloader started!
[BL] SHA-256 OK!
[BL] Ed25519 signature OK!
[BL] Header valid! Jumping to Slot A (0x08020080)...
[APP] Hello from Slot A (0x08020000)!
```

## Security Tamper Tests
Generate both negative test images:
```bash
python3 tools/tamper_test.py app_signed.bin
```
Flash either file to `0x08020000` (leaving `bootloader.bin` untouched) and press **B2 Reset**:

| Image | Tampered Field | Expected Output |
| :--- | :--- | :--- |
| `app_bad_sha.bin` | 1 bit in app payload | SHA-256 mismatch error |
| `app_bad_sig.bin` | 1 bit in Ed25519 signature | `[BL] SHA-256 OK!` → `[BL] ERROR: Invalid Ed25519 signature!` |