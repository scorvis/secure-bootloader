#include <stdint.h>

/* Base register addresses from RM0390 */
#define RCC_AHB1ENR   (*(volatile uint32_t *)0x40023830)
#define RCC_APB1ENR   (*(volatile uint32_t *)0x40023840)

#define GPIOA_MODER   (*(volatile uint32_t *)0x40020000)
#define GPIOA_AFRL    (*(volatile uint32_t *)0x40020020)

#define USART2_SR     (*(volatile uint32_t *)0x40004400)
#define USART2_DR     (*(volatile uint32_t *)0x40004404)
#define USART2_BRR    (*(volatile uint32_t *)0x40004408)
#define USART2_CR1    (*(volatile uint32_t *)0x4000440C)

void uart_init(void) {
    /* 1. Enable GPIOA (AHB1 bit 0) and USART2 (APB1 bit 17) clocks */
    RCC_AHB1ENR |= (1U << 0);
    RCC_APB1ENR |= (1U << 17);

    /* 2. Configure PA2 as Alternate Function (MODER[5:4] = 10), AF7 (USART2) */
    GPIOA_MODER &= ~(3U << 4);
    GPIOA_MODER |=  (2U << 4);
    GPIOA_AFRL  &= ~(0xFU << 8);
    GPIOA_AFRL  |=  (7U << 8);

    /* 3. Set 115200 baud @ 16 MHz HSI and enable UE (bit 13) + TE (bit 3) */
    USART2_BRR = 139U;
    USART2_CR1 = (1U << 13) | (1U << 3);
}

void uart_putc(char c) {
    while (!(USART2_SR & (1U << 7))) {} /* Wait for TXE (Transmit Data Register Empty) */
    USART2_DR = (uint8_t)c;
}

void uart_puts(const char *s) {
    while (*s) {
        uart_putc(*s++);
    }
    while (!(USART2_SR & (1U << 6))) {} /* Wait for TC (Transmission Complete) */
}