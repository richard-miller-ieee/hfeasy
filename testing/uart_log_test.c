/* Run with: gcc -std=c99 -Wall -Wextra testing/uart_log_test.c -o /tmp/uart_log_test && /tmp/uart_log_test */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define _HFEASY_H_
#define USER_FUNC
#define HF_SUCCESS 0
#define COMPARITY_NONE 0
#define COMBITS_8 8
#define COMSTOPBITS_1 1
#define COMUARTNFC 0
#define hfthread_mutext_lock(mutex) hfthread_mutext_wait((mutex), 0xffffffff)

typedef void *hfuart_handle_t;
typedef void *hfthread_mutex_t;

static int configured_baud[2], fail_open, fail_config, fail_mutex, fail_send, fail_lock;
static int log_errors, unlocks, chunk_size = 3;
static char output[128];
static int output_len;

static void log_printf(const char *fmt, ...)
{
	(void)fmt;
	log_errors++;
}

static hfuart_handle_t hfuart_open(int id)
{
	if (fail_open == id + 1)
		return NULL;
	return (hfuart_handle_t)(uintptr_t)(id + 1);
}

static int hfuart_config(hfuart_handle_t uart, int baud, int parity, int bits, int stop, int flow)
{
	int id = (int)(uintptr_t)uart - 1;
	(void)parity; (void)bits; (void)stop; (void)flow;
	configured_baud[id] = baud;
	return fail_config == id + 1 ? -1 : HF_SUCCESS;
}

static int hfuart_send(hfuart_handle_t uart, char *data, uint32_t bytes, uint32_t timeout)
{
	int count = (int)bytes;
	(void)timeout;
	if (fail_send)
		return -1;
	if (uart == (hfuart_handle_t)(uintptr_t)2) {
		if (count > chunk_size)
			count = chunk_size;
		assert(output_len + count <= (int)sizeof(output));
		memcpy(output + output_len, data, count);
		output_len += count;
	}
	return count;
}

static int hfuart_recv(hfuart_handle_t uart, char *data, uint32_t bytes, uint32_t timeout)
{
	(void)uart; (void)data; (void)bytes; (void)timeout;
	return 0;
}

static int hfthread_mutext_new(hfthread_mutex_t *mutex)
{
	*mutex = (void *)(uintptr_t)1;
	return fail_mutex ? -1 : HF_SUCCESS;
}

static int hfthread_mutext_wait(hfthread_mutex_t mutex, uint32_t timeout)
{
	(void)mutex; (void)timeout;
	return fail_lock ? -1 : HF_SUCCESS;
}

static void hfthread_mutext_unlock(hfthread_mutex_t mutex)
{
	(void)mutex;
	unlocks++;
}

#include "../src/uart.c"

int main(void)
{
	char message[] = "1: test\r\n";

	uart_init();
	assert(configured_baud[0] == 9600 && configured_baud[1] == 921600);
	assert(uart1_write_log(message, strlen(message)) == 0);
	assert(output_len == (int)strlen(message) && memcmp(output, message, output_len) == 0);
	assert(unlocks == 1 && log_errors == 0);
	assert(uart0_send(message, 1) == 1);

	fail_send = 1;
	assert(uart1_write_log(message, strlen(message)) == -1);
	assert(unlocks == 2);
	fail_send = 0;
	fail_lock = 1;
	assert(uart1_write_log(message, strlen(message)) == -1);
	assert(unlocks == 2);
	fail_lock = 0;

	fail_config = 2;
	uart_init();
	assert(log_errors == 1);
	assert(uart1_write_log(message, strlen(message)) == 0);
	assert(unlocks == 2);
	fail_config = 0;
	fail_mutex = 1;
	uart_init();
	assert(log_errors == 2);
	assert(uart1_write_log(message, strlen(message)) == 0);
	assert(unlocks == 2);

	puts("UART logging tests passed");
	return 0;
}
