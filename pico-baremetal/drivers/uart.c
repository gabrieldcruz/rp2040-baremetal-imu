#include <stdint.h>
#include <stdbool.h>
#include "hardware/regs/addressmap.h"   /* must be first */
#include "hardware/regs/uart.h"
#include "hardware/regs/io_bank0.h"
#include "hardware/regs/resets.h"
#include "reg.h"
#include "resets.h"
#include "uart.h"

/* Baud 115200 from clk_peri = 125 MHz (SDK default, verified in SDK source).
   BAUDDIV = 125e6 / (16 * 115200) = 67.8168 -> IBRD 67, FBRD round(0.8168*64) = 52.
   Actual ~115207 baud, error ~0.006%. */
#define UART_BAUD_IBRD 67u
#define UART_BAUD_FBRD 52u
#define UART_TIMEOUT_LOOPS 100000u

/* Set up UART0 on GP0 (TX) / GP1 (RX), 115200 8N1, FIFO on.
   Returns false if UART0 never came out of reset. */
bool uart0_init(void)
{
    /* Release UART0 from reset; stop if it times out. */
    if (!resets_release(RESETS_RESET_UART0_BITS)) {
        return false;
    }

    /* Give GP0 and GP1 to UART0 (FUNCSEL = 2 on both). */
    reg_write(IO_BANK0_BASE + IO_BANK0_GPIO0_CTRL_OFFSET,
              IO_BANK0_GPIO0_CTRL_FUNCSEL_VALUE_UART0_TX);
    reg_write(IO_BANK0_BASE + IO_BANK0_GPIO1_CTRL_OFFSET,
              IO_BANK0_GPIO1_CTRL_FUNCSEL_VALUE_UART0_RX);

    /* Baud rate 115200 (see math at top). */
    reg_write(UART0_BASE + UART_UARTIBRD_OFFSET, UART_BAUD_IBRD);
    reg_write(UART0_BASE + UART_UARTFBRD_OFFSET, UART_BAUD_FBRD);

    /* Frame format 8N1, FIFO on. Must come after the baud writes
       (writing LCR_H is what makes the new baud values take effect). */
    reg_write(UART0_BASE + UART_UARTLCR_H_OFFSET,
              UART_UARTLCR_H_WLEN_BITS | UART_UARTLCR_H_FEN_BITS);

    /* Enable UART, TX, RX: last, after all config. */
    reg_write(UART0_BASE + UART_UARTCR_OFFSET,
              UART_UARTCR_UARTEN_BITS | UART_UARTCR_TXE_BITS | UART_UARTCR_RXE_BITS);

    return true;
}

/* Send one byte. Waits (with a timeout) while the TX FIFO is full.
   Returns false if it never got room. */
bool uart0_putc(char c)
{
    for (uint32_t i = 0; i < UART_TIMEOUT_LOOPS; i++) {
        if ((reg_read(UART0_BASE + UART_UARTFR_OFFSET) & UART_UARTFR_TXFF_BITS) == 0) {
            reg_write(UART0_BASE + UART_UARTDR_OFFSET, (uint8_t)c);
            return true;
        }
    }
    return false;
}

/* Send a whole string, one byte at a time, until the '\0' end marker. */
void uart0_write(const char *s)
{
    while (*s != '\0') {
        uart0_putc(*s);
        s++;
    }
}

/* Receive one byte. Returns the byte (0-255), or -1 on timeout. */
int uart0_getc(void)
{
    for (uint32_t i = 0; i < UART_TIMEOUT_LOOPS; i++) {
        if ((reg_read(UART0_BASE + UART_UARTFR_OFFSET) & UART_UARTFR_RXFE_BITS) == 0) {
            return reg_read(UART0_BASE + UART_UARTDR_OFFSET) & 0xFF;
        }
    }
    return -1;
}

/* Loopback self-test (GP0 jumpered to GP1): send 'A', expect 'A' back. */
bool uart0_loopback_test(void)
{
    while (uart0_getc() != -1) {   /* drain old bytes */
    }
    uart0_putc('A');
    return uart0_getc() == 'A';
}