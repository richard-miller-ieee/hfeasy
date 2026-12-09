#include "hfeasy.h"

#define UART_HTTP_MAX_BYTES 90
#define UART_HEARTBEAT_PERIOD_MS 5000

static hfuart_handle_t uart1;
static hfuart_handle_t uart0;
static int uart1_ready;
static int uart0_ready;
static int uart_heartbeat_enabled = 0;
static int uart_heartbeat_ready;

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

static void USER_FUNC httpd_page_uart_send_to(int uart_id, char *url, char *rsp)
{
	char data[UART_HTTP_MAX_BYTES];
	const char *uart_name = uart_id == 0 ? "UART0" : "UART1";
	hfuart_handle_t uart;
	uint32_t bytes;
	int sent;

	if (uart_id != 0 && uart_id != 1) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Invalid UART.");
		return;
	}

	if (!uart_decode_request(url, data, &bytes)) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Invalid %s payload.", uart_name);
		return;
	}

	uart = uart_id == 0 ? uart0 : uart1;
	if (uart == NULL) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "%s send failed.", uart_name);
		return;
	}

	sent = hfuart_send(uart, data, bytes, 1000);
	if (sent != (int)bytes) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "%s send failed (%d of %u bytes).",
		         uart_name, sent, (unsigned int)bytes);
		return;
	}

	snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Sent %u bytes to %s.",
	         (unsigned int)bytes, uart_name);
}

static void USER_FUNC httpd_page_uart1_send(char *url, char *rsp)
{
	httpd_page_uart_send_to(1, url, rsp);
}

static void USER_FUNC httpd_page_uart0_send(char *url, char *rsp)
{
	httpd_page_uart_send_to(0, url, rsp);
}

static void USER_FUNC httpd_page_uart_heartbeat(char *url, char *rsp)
{
	int enabled;

	if (strcmp(url, "/uart_heartbeat?enabled=1") == 0)
		enabled = 1;
	else if (strcmp(url, "/uart_heartbeat?enabled=0") == 0)
		enabled = 0;
	else {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "Invalid UART heartbeat request.");
		return;
	}

	if (!uart_heartbeat_ready) {
		snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "UART heartbeat unavailable.");
		return;
	}

	__atomic_store_n(&uart_heartbeat_enabled, enabled, __ATOMIC_RELAXED);
	rsp[0] = '\0';
}

static void USER_FUNC uart_heartbeat_thread(void *opaque)
{
	static char uart1_heartbeat[] = "UART1 heartbeat\r\n";
	static char uart0_heartbeat[] = "UART0 heartbeat\r\n";
	int sent;

	(void)opaque;
	while (1) {
		if (uart1_ready && __atomic_load_n(&uart_heartbeat_enabled, __ATOMIC_RELAXED)) {
			sent = hfuart_send(uart1, uart1_heartbeat,
			                   sizeof(uart1_heartbeat) - 1, 1000);
			if (sent != (int)(sizeof(uart1_heartbeat) - 1))
				log_printf("uart: UART1 heartbeat send failed (%d bytes)", sent);
		}
		if (uart0_ready && __atomic_load_n(&uart_heartbeat_enabled, __ATOMIC_RELAXED)) {
			sent = hfuart_send(uart0, uart0_heartbeat,
			                   sizeof(uart0_heartbeat) - 1, 1000);
			if (sent != (int)(sizeof(uart0_heartbeat) - 1))
				log_printf("uart: UART0 heartbeat send failed (%d bytes)", sent);
		}
		msleep(UART_HEARTBEAT_PERIOD_MS);
	}
}

static void USER_FUNC uart_forward_to_uart1_thread(void *opaque)
{
	char byte;
	int received;
	int sent;

	(void)opaque;
	if (!uart1_ready || !uart0_ready) {
		log_printf("uart: UART0 to UART1 forwarding unavailable");
		hfthread_destroy(NULL);
		return;
	}

	log_printf("uart: UART0 to UART1 forwarding started");
	while (1) {
		received = hfuart_recv(uart0, &byte, 1, 100);
		if (received == 1) {
			sent = hfuart_send(uart1, &byte, 1, 1000);
			if (sent != 1)
				log_printf("uart: UART1 forwarding send failed (%d bytes)", sent);
		} else if (received != 0) {
			log_printf("uart: UART0 forwarding receive failed (%d)", received);
			msleep(1000);
		}
	}
}

static void USER_FUNC uart_forward_to_uart0_thread(void *opaque)
{
	char byte;
	int received;
	int sent;

	(void)opaque;
	if (!uart1_ready || !uart0_ready) {
		log_printf("uart: UART1 to UART0 forwarding unavailable");
		hfthread_destroy(NULL);
		return;
	}

	log_printf("uart: UART1 to UART0 forwarding started");
	while (1) {
		received = hfuart_recv(uart1, &byte, 1, 100);
		if (received == 1) {
			sent = hfuart_send(uart0, &byte, 1, 1000);
			if (sent != 1)
				log_printf("uart: UART0 forwarding send failed (%d bytes)", sent);
		} else if (received != 0) {
			log_printf("uart: UART1 forwarding receive failed (%d)", received);
			msleep(1000);
		}
	}
}

void USER_FUNC uart_init(void)
{
	uart1_ready = 0;
	uart0_ready = 0;

	uart1 = hfuart_open(1);
	if (uart1 == NULL) {
		log_printf("uart: failed to open UART1");
	} else if (hfuart_config(uart1, 9600, COMPARITY_NONE, COMBITS_8,
	                         COMSTOPBITS_1, COMUARTNFC) != HF_SUCCESS) {
		log_printf("uart: failed to configure UART1");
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

	if (httpd_add_page("/uart1_send", httpd_page_uart1_send, "plain") != 0)
		log_printf("uart: failed to register UART1 send callback");
	if (httpd_add_page("/uart0_send", httpd_page_uart0_send, "plain") != 0)
		log_printf("uart: failed to register UART0 send callback");
	if (uart1_ready || uart0_ready) {
		if (hfthread_create((PHFTHREAD_START_ROUTINE)uart_heartbeat_thread,
		                    "uart_heartbeat", 256, NULL, HFTHREAD_PRIORITIES_LOW,
		                    NULL, NULL) != HF_SUCCESS)
			log_printf("uart: failed to create heartbeat thread");
		else
			uart_heartbeat_ready = 1;
	}
	if (httpd_add_page("/uart_heartbeat", httpd_page_uart_heartbeat, "plain") != 0)
		log_printf("uart: failed to register heartbeat callback");
	if (hfthread_create((PHFTHREAD_START_ROUTINE)uart_forward_to_uart1_thread,
	                    "uart_to_uart1", 256, NULL, HFTHREAD_PRIORITIES_LOW,
	                    NULL, NULL) != HF_SUCCESS)
		log_printf("uart: failed to create UART0 to UART1 thread");
	else
		log_printf("uart: UART0 to UART1 thread created");
	if (hfthread_create((PHFTHREAD_START_ROUTINE)uart_forward_to_uart0_thread,
	                    "uart_to_uart0", 256, NULL, HFTHREAD_PRIORITIES_LOW,
	                    NULL, NULL) != HF_SUCCESS)
		log_printf("uart: failed to create UART1 to UART0 thread");
}
