#include "hfeasy.h"

static hfuart_handle_t uart1;
static hfuart_handle_t uart0;
static int uart0_ready;
static int uart1_ready;
static hfthread_mutex_t uart1_log_mutex;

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

int USER_FUNC uart1_write_log(char *data, uint32_t bytes)
{
	uint32_t offset = 0;
	int sent, result = 0;

	if (!uart1_ready)
		return 0;
	if (hfthread_mutext_lock(uart1_log_mutex) != HF_SUCCESS)
		return -1;
	while (offset < bytes) {
		sent = hfuart_send(uart1, data + offset, bytes - offset, 1000);
		if (sent <= 0 || (uint32_t)sent > bytes - offset) {
			result = -1;
			break;
		}
		offset += (uint32_t)sent;
	}
	hfthread_mutext_unlock(uart1_log_mutex);
	return result;
}

void USER_FUNC uart_init(void)
{
	uart0_ready = 0;
	uart1_ready = 0;

	uart1 = hfuart_open(1);
	if (uart1 == NULL) {
		log_printf("uart: failed to open UART1");
	} else if (hfuart_config(uart1, 921600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART1");
	} else if (hfthread_mutext_new(&uart1_log_mutex) != HF_SUCCESS) {
		log_printf("uart: failed to create UART1 log mutex");
	} else {
		uart1_ready = 1;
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
