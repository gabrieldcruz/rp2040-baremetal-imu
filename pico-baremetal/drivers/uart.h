#ifndef UART_H
#define UART_H

#include <stdbool.h>

bool uart0_init(void);
bool uart0_loopback_test(void);
int uart0_getc(void);
void uart0_write(const char *s);
bool uart0_putc(char c);

#endif