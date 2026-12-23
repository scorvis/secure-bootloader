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
