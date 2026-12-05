#ifndef _UART_H_
#define _UART_H_

#include <hsf.h>

void USER_FUNC uart_init(void);
void USER_FUNC uart_send_boot_message(void);
int USER_FUNC uart_send_data(int uart_id, char *data, uint32_t bytes);

#endif
