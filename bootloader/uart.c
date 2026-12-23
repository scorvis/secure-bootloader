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

    /* 2. Configure PA2 (TX) and PA3 (RX) as Alternate Function (10), AF7 (USART2) */
    GPIOA_MODER &= ~((3U << 4) | (3U << 6));
    GPIOA_MODER |=  ((2U << 4) | (2U << 6));
    GPIOA_AFRL  &= ~((0xFU << 8) | (0xFU << 12));
    GPIOA_AFRL  |=  ((7U << 8) | (7U << 12));

    /* 3. Set 115200 baud @ 16 MHz HSI and enable UE (13) + TE (3) + RE (2) */
    USART2_BRR = 139U;
    USART2_CR1 = (1U << 13) | (1U << 3) | (1U << 2);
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

uint8_t uart_getc(void) {
    while (!(USART2_SR & (1U << 5))) {} /* Wait for RXNE (Read Data Register Not Empty) */
    return (uint8_t)(USART2_DR & 0xFFU);
}

int uart_getc_timeout(uint8_t *out, uint32_t loops) {
    while (loops--) {
        if (USART2_SR & (1U << 5)) {    /* RXNE set */
            *out = (uint8_t)(USART2_DR & 0xFFU);
            return 0;
        }
    }
    return -1;
}