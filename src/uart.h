#ifndef _UART_H_
#define _UART_H_

#include <hsf.h>

void USER_FUNC uart_init(void);
int USER_FUNC uart0_send(char *data, uint32_t bytes);
int USER_FUNC uart0_recv(char *byte, uint32_t timeout_ms);
int USER_FUNC uart1_write_log(char *data, uint32_t bytes);

#endif
