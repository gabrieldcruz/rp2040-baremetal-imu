#ifndef UART_H
#define UART_H

#include <stdbool.h>

bool uart_init(void);
bool uart_loopback_test(void);
int uart_getc(void);
void uart_write(const char *s);
bool uart_putc(char c);

#endif