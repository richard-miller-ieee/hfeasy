#include "hfeasy.h"

#define UART_HTTP_MAX_BYTES 90

static hfuart_handle_t uart1;
static hfuart_handle_t uart0;

static int uart_hex_value(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int uart_decode_request(char *url, char *data, uint32_t *bytes)
{
	size_t pos = 0, start, hex_length, i;
	int high, low;

	while (pos < 200 && url[pos] != '\0' && url[pos] != '?')
		pos++;
	if (pos >= 200 || url[pos] != '?')
		return 0;

	pos++;
	if (pos + 4 > 200 || url[pos] != 'h' || url[pos + 1] != 'e' ||
	    url[pos + 2] != 'x' || url[pos + 3] != '=')
		return 0;
	pos += 4;
	start = pos;

	while (pos < 200 && url[pos] != '\0' && url[pos] != '&') {
		if (pos - start >= UART_HTTP_MAX_BYTES * 2)
			return 0;
		pos++;
	}
	if (pos >= 200 || url[pos] != '\0')
		return 0;

	hex_length = pos - start;
	if (hex_length == 0 || (hex_length & 1) != 0)
		return 0;

	for (i = 0; i < hex_length; i += 2) {
		high = uart_hex_value(url[start + i]);
		low = uart_hex_value(url[start + i + 1]);
		if (high < 0 || low < 0)
			return 0;
		data[i / 2] = (char)((high << 4) | low);
	}

	*bytes = (uint32_t)(hex_length / 2);
	return 1;
}

static void USER_FUNC httpd_page_uart_send(char *url, char *rsp)
{
	char data[UART_HTTP_MAX_BYTES];
	uint32_t bytes;
	int sent;

	if (!uart_decode_request(url, data, &bytes)) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Invalid UART1 payload.");
		return;
	}

	sent = uart_send_data(data, bytes);
	if (sent != (int)bytes) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "UART1 send failed (%d of %u bytes).",
		         sent, (unsigned int)bytes);
		return;
	}

	snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Sent %u bytes to UART1.",
	         (unsigned int)bytes);
}

void USER_FUNC uart_init(void)
{
	uart1 = hfuart_open(1);
	if (uart1 == NULL) {
		log_printf("uart: failed to open UART1");
	} else if (hfuart_config(uart1, 921600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART1");
	}

	uart0 = hfuart_open(0);
	if (uart0 == NULL) {
		log_printf("uart: failed to open UART0");
	} else if (hfuart_config(uart0, 9600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART0");
	}

	if (httpd_add_page("/uart_send", httpd_page_uart_send, "plain") != 0)
		log_printf("uart: failed to register UART1 send callback");
}

int USER_FUNC uart_send_data(char *data, uint32_t bytes)
{
	if (uart1 == NULL)
		return -1;

	return hfuart_send(uart1, data, bytes, 1000);
}

void USER_FUNC uart_send_boot_message(void)
{
	char uart1_message[64];
	char uart0_message[96];

	snprintf(uart1_message, sizeof(uart1_message), "\r\nBuild: %s\r\n", BUILD_TIMESTAMP);
	hfuart_send(uart1, uart1_message, strlen(uart1_message), 1000);

	snprintf(uart0_message, sizeof(uart0_message),
	         "\r\nUART0 CN1 test - build %s\r\n", BUILD_TIMESTAMP);
	hfuart_send(uart0, uart0_message, strlen(uart0_message), 1000);
}
