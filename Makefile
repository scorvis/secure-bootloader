CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
OBJDUMP = arm-none-eabi-objdump

CFLAGS  = -mcpu=cortex-m4 -mthumb -O2 -Wall -Wextra -ffreestanding -ffunction-sections -fdata-sections -nostdlib -g -Icommon -Ibootloader 
LDFLAGS_BL  = -T bootloader/bootloader.ld -nostdlib -Wl,--gc-sections
LDFLAGS_APP = -T app/app.ld -nostdlib -Wl,--gc-sections

.PHONY: all clean

all: bootloader.bin app.bin

bootloader.elf: bootloader/startup.s bootloader/main.c bootloader/uart.c bootloader/flash.c common/sha256.c common/monocypher-ed25519.c common/monocypher.c bootloader/bootloader.ld
	$(CC) $(CFLAGS) bootloader/startup.s bootloader/main.c bootloader/uart.c bootloader/flash.c common/sha256.c common/monocypher-ed25519.c common/monocypher.c $(LDFLAGS_BL) -o $@

bootloader.bin: bootloader.elf
	$(OBJCOPY) -O binary $< $@

app.elf: app/startup.s app/main.c app/uart.c app/app.ld
	$(CC) $(CFLAGS) app/startup.s app/main.c app/uart.c $(LDFLAGS_APP) -o $@

app.bin: app.elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -f *.elf *.bin