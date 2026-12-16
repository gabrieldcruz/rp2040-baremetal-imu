#include <stdint.h>
#include <stdbool.h>
#include "hardware/regs/addressmap.h"   /* must be first of the SDK regs */
#include "hardware/regs/uart.h"
#include "hardware/regs/io_bank0.h"
#include "hardware/regs/resets.h"
#include "hardware/regs/intctrl.h"      /* UART0_IRQ = 20 */
#include "hardware/regs/m0plus.h"       /* NVIC registers */
#include "reg.h"
#include "resets.h"
#include "ringbuf.h"
#include "uart.h"

/* Baud 115200 from clk_peri = 125 MHz (SDK default, verified in SDK source).
   BAUDDIV = 125e6 / (16 * 115200) = 67.8168 -> IBRD 67, FBRD round(0.8168*64) = 52.
   Actual ~115207 baud, error ~0.006%. */
#define UART_BAUD_IBRD 67u
#define UART_BAUD_FBRD 52u
#define UART_TIMEOUT_LOOPS 100000u

static ringbuf_t tx_buf;   /* bytes waiting to be sent: main puts, ISR gets */

/* ---------- private helpers (defined before use) ---------- */

/* Move bytes tx_buf -> TX FIFO while there's room. Caller must make sure
   the ISR can't run at the same time (only one consumer at a time). */
static void tx_fill_fifo(void)
{
    uint8_t c;
    while ( ((reg_read(UART0_BASE + UART_UARTFR_OFFSET) & UART_UARTFR_TXFF_BITS) == 0)
            && ringbuf_get(&tx_buf, &c) ) {
        reg_write(UART0_BASE + UART_UARTDR_OFFSET, c);
    }
}

/* Kick off sending. Briefly stops the UART interrupt so main can prime the
   FIFO as the only consumer (critical section), then lets the ISR take over. */
static void tx_start(void)
{
    /* Critical section begins: CPU stops listening to UART0 (IRQ 20). */
    reg_write(PPB_BASE + M0PLUS_NVIC_ICER_OFFSET, 1u << UART0_IRQ);

    tx_fill_fifo();   /* prime the FIFO */

    /* Bytes still waiting? Let the ISR send the rest as the FIFO drains. */
    if (!ringbuf_is_empty(&tx_buf)) {
        reg_set(UART0_BASE + UART_UARTIMSC_OFFSET, UART_UARTIMSC_TXIM_BITS);
    }

    /* Critical section ends: listen to IRQ 20 again. */
    reg_write(PPB_BASE + M0PLUS_NVIC_ISER_OFFSET, 1u << UART0_IRQ);
}

/* ---------- public API (declared in uart.h) ---------- */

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

    /* Start with an empty TX buffer. */
    ringbuf_init(&tx_buf);

    /* CPU side: listen to UART0's IRQ (20). TXIM stays off until there's data. */
    reg_write(PPB_BASE + M0PLUS_NVIC_ISER_OFFSET, 1u << UART0_IRQ);

    return true;
}

/* Queue a string for sending and return right away (interrupt-driven).
   Full-buffer policy: wait for the ISR to make room; give up after a timeout
   and drop the rest of the string (never hang forever). */
void uart0_write(const char *s)
{
    while (*s != '\0') {
        uint32_t i = 0;
        while (!ringbuf_put(&tx_buf, (uint8_t)*s)) {   /* buffer full */
            tx_start();                                /* make sure it's draining */
            if (++i >= UART_TIMEOUT_LOOPS) {
                return;                                /* timeout: drop the rest */
            }
        }
        s++;
    }
    tx_start();
}

/* Blocking send of one byte, straight to the FIFO (used by the loopback test).
   Don't mix with uart0_write while it's sending, or bytes can interleave. */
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

/* ---------- interrupt handler ---------- */

/* UART0 interrupt (IRQ 20): TX FIFO has room. Refill it; stop when empty. */
void isr_irq20(void)
{
    tx_fill_fifo();
    if (ringbuf_is_empty(&tx_buf)) {
        reg_clr(UART0_BASE + UART_UARTIMSC_OFFSET, UART_UARTIMSC_TXIM_BITS);  /* nothing left */
    }
}