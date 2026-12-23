extern void uart_init(void);
extern void uart_puts(const char *s);

int main(void) {
    /* Re-initializing UART here is fine for this quick test */
    uart_init();
    uart_puts("[APP] Hello from Slot A (0x08020000)!\r\n");

    while (1) {
        /* App stays alive here */
    }
}