#include "hfeasy.h"

static hfuart_handle_t uart1;
static hfuart_handle_t uart0;
static int uart0_ready;

int USER_FUNC uart0_send(char *data, uint32_t bytes)
{
	if (!uart0_ready)
		return -1;
	return hfuart_send(uart0, data, bytes, 1000);
}

int USER_FUNC uart0_recv(char *byte, uint32_t timeout_ms)
{
	if (!uart0_ready)
		return -1;
	return hfuart_recv(uart0, byte, 1, timeout_ms);
}

void USER_FUNC uart_init(void)
{
	uart0_ready = 0;

	uart1 = hfuart_open(1);
	if (uart1 == NULL) {
		log_printf("uart: failed to open UART1");
	} else if (hfuart_config(uart1, 9600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART1");
	}

	uart0 = hfuart_open(0);
	if (uart0 == NULL) {
		log_printf("uart: failed to open UART0");
	} else if (hfuart_config(uart0, 9600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART0");
	} else {
		uart0_ready = 1;
	}
}
