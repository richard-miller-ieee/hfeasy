/* Run with: gcc -std=c99 -Wall -Wextra -I src testing/modbus_proxy_test.c -o /tmp/modbus_proxy_test && /tmp/modbus_proxy_test */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

#define _HFEASY_H_
#define _MODBUS_H_
#define USER_FUNC
#define HF_SUCCESS 0
#define HFTHREAD_PRIORITIES_LOW 1
#define LED_OFF 0
#define LED_ON 1
#define sin_len sin_zero[0]
typedef void (*PHFTHREAD_START_ROUTINE)(void *);

static uint32_t now_ms;
static uint8_t uart_sent[8], uart_reply[255];
static int uart_sent_length, uart_reply_length, uart_reply_offset;
static int led_updates, led_pin = -1, sends_before_failure = -1;

static uint32_t hfsys_get_time(void) { return now_ms; }
static void log_printf(const char *format, ...) { (void)format; }
static void msleep(int ms) { now_ms += ms; }
static void hfthread_destroy(void *thread) { (void)thread; }
static void set_led_pin(uint8_t state)
{
	led_pin = state;
	led_updates++;
}
static int hfthread_create(PHFTHREAD_START_ROUTINE routine, const char *name,
                           int stack, void *arg, int priority, void *thread, void *buffer)
{
	(void)routine; (void)name; (void)stack; (void)arg;
	(void)priority; (void)thread; (void)buffer;
	return HF_SUCCESS;
}

static int uart0_send(char *data, uint32_t length)
{
	if (length > 3)
		length = 3;
	memcpy(uart_sent + uart_sent_length, data, length);
	uart_sent_length += length;
	return (int)length;
}

static int uart0_recv(char *byte, uint32_t timeout)
{
	if (uart_sent_length == 8 && uart_reply_offset < uart_reply_length) {
		*byte = (char)uart_reply[uart_reply_offset++];
		return 1;
	}
	now_ms += timeout;
	return 0;
}

static int short_recv(int fd, void *buffer, size_t length, int flags)
{
	return (int)recv(fd, buffer, length > 2 ? 2 : length, flags);
}

static int short_send(int fd, const void *buffer, size_t length, int flags)
{
	if (sends_before_failure == 0) {
		errno = EIO;
		return -1;
	}
	if (sends_before_failure > 0)
		sends_before_failure--;
	return (int)send(fd, buffer, length > 3 ? 3 : length, flags);
}

#define recv short_recv
#define send short_send
#include "modbus.c"
#undef recv
#undef send

static void reset_uart(void)
{
	uart_sent_length = 0;
	uart_reply_length = 0;
	uart_reply_offset = 0;
}

static void reply_with_crc(const uint8_t *data, int length)
{
	uint16_t crc = modbus_crc(data, length);
	memcpy(uart_reply, data, length);
	uart_reply[length] = (uint8_t)crc;
	uart_reply[length + 1] = (uint8_t)(crc >> 8);
	uart_reply_length = length + 2;
}

static void exchange(const uint8_t *input, int input_length,
                     const uint8_t *expected, int expected_length)
{
	uint8_t request[260], actual[260];
	int sockets[2], length, offset = 0, received, initial_updates = led_updates;

	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
	assert(send(sockets[0], input, input_length, 0) == input_length);
	length = tcp_read_request(sockets[1], request);
	assert(length == input_length);
	assert(led_updates == initial_updates + 1 && led_pin == LED_ON);
	assert(modbus_process(sockets[1], request, length) == 0);
	assert(led_updates == initial_updates + 2 && led_pin == LED_OFF);
	while (offset < expected_length) {
		received = (int)recv(sockets[0], actual + offset, expected_length - offset, 0);
		assert(received > 0);
		offset += received;
	}
	assert(memcmp(actual, expected, expected_length) == 0);
	close(sockets[0]);
	close(sockets[1]);
}

int main(void)
{
	const uint8_t request[] = {0x12, 0x34, 0, 0, 0, 6, 1, 4, 0, 0, 0, 2};
	const uint8_t rtu_request[] = {1, 4, 0, 0, 0, 2, 0x71, 0xcb};
	const uint8_t rtu_data[] = {1, 4, 4, 0, 111, 0, 222};
	const uint8_t expected[] = {0x12, 0x34, 0, 0, 0, 7, 1, 4, 4, 0, 111, 0, 222};
	const uint8_t exception_data[] = {1, 0x84, 2};
	const uint8_t exception_expected[] = {0x12, 0x34, 0, 0, 0, 3, 1, 0x84, 2};
	const uint8_t failed_expected[] = {0x12, 0x34, 0, 0, 0, 3, 1, 0x84, 0x0b};
	const uint8_t wrong_unit[] = {2, 4, 4, 0, 111, 0, 222};
	const uint8_t wrong_count[] = {1, 4, 2, 0, 111};
	uint8_t modified[12], exception[9], buffer[260], combined[24];
	uint8_t max_data[253], max_expected[259];
	int sockets[2], i;

	reset_uart();
	reply_with_crc(rtu_data, sizeof(rtu_data));
	exchange(request, sizeof(request), expected, sizeof(expected));
	assert(memcmp(uart_sent, rtu_request, sizeof(rtu_request)) == 0);

	reset_uart();
	reply_with_crc(exception_data, sizeof(exception_data));
	exchange(request, sizeof(request), exception_expected, sizeof(exception_expected));

	reset_uart();
	reply_with_crc(rtu_data, sizeof(rtu_data));
	uart_reply[uart_reply_length - 1] ^= 1;
	exchange(request, sizeof(request), failed_expected, sizeof(failed_expected));
	assert(rtu_recovery_active);

	reset_uart();
	reply_with_crc(wrong_unit, sizeof(wrong_unit));
	exchange(request, sizeof(request), failed_expected, sizeof(failed_expected));

	reset_uart();
	reply_with_crc(wrong_count, sizeof(wrong_count));
	exchange(request, sizeof(request), failed_expected, sizeof(failed_expected));

	reset_uart();
	exchange(request, sizeof(request), failed_expected, sizeof(failed_expected));
	assert(rtu_recovery_active);

	reset_uart();
	reply_with_crc(rtu_data, sizeof(rtu_data));
	exchange(request, sizeof(request), expected, sizeof(expected));
	assert(!rtu_recovery_active);

	reset_uart();
	memcpy(modified, request, sizeof(modified));
	modified[8] = 0xff; modified[9] = 0x83; modified[11] = 125;
	max_data[0] = 1; max_data[1] = 4; max_data[2] = 250;
	for (i = 3; i < (int)sizeof(max_data); i++)
		max_data[i] = (uint8_t)i;
	reply_with_crc(max_data, sizeof(max_data));
	memcpy(max_expected, request, 6);
	max_expected[5] = 253;
	memcpy(max_expected + 6, max_data, sizeof(max_data));
	exchange(modified, sizeof(modified), max_expected, sizeof(max_expected));

	memcpy(modified, request, sizeof(modified));
	memcpy(exception, failed_expected, sizeof(exception));
	modified[7] = 3;
	exception[7] = 0x83;
	exception[8] = 1;
	reset_uart();
	exchange(modified, sizeof(modified), exception, sizeof(exception));
	assert(uart_sent_length == 0);

	modified[7] = 4;
	modified[11] = 0;
	exception[7] = 0x84;
	exception[8] = 3;
	exchange(modified, sizeof(modified), exception, sizeof(exception));
	modified[11] = 126;
	exchange(modified, sizeof(modified), exception, sizeof(exception));
	memcpy(modified, request, sizeof(modified));
	modified[5] = 5;
	exchange(modified, sizeof(modified) - 1, exception, sizeof(exception));
	modified[8] = 0xff; modified[9] = 0xff; modified[11] = 2;
	modified[5] = 6;
	exchange(modified, sizeof(modified), exception, sizeof(exception));
	modified[6] = 0;
	exception[6] = 0; exception[8] = 0x0a;
	exchange(modified, sizeof(modified), exception, sizeof(exception));

	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
	memcpy(combined, request, sizeof(request));
	memcpy(combined + sizeof(request), request, sizeof(request));
	assert(send(sockets[0], combined, sizeof(combined), 0) == sizeof(combined));
	assert(tcp_read_request(sockets[1], buffer) == sizeof(request));
	assert(memcmp(buffer, request, sizeof(request)) == 0);
	assert(tcp_read_request(sockets[1], buffer) == sizeof(request));
	assert(memcmp(buffer, request, sizeof(request)) == 0);
	close(sockets[0]); close(sockets[1]);

	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
	memcpy(modified, request, sizeof(modified));
	modified[3] = 1;
	assert(send(sockets[0], modified, sizeof(modified), 0) == sizeof(modified));
	i = led_updates;
	assert(tcp_read_request(sockets[1], buffer) == -1);
	assert(led_updates == i);
	close(sockets[0]); close(sockets[1]);

	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
	sends_before_failure = 1;
	led_pin = LED_ON;
	i = led_updates;
	assert(tcp_send_all(sockets[1], request, sizeof(request)) == -1);
	assert(led_updates == i && led_pin == LED_ON);
	sends_before_failure = -1;
	close(sockets[0]); close(sockets[1]);

	puts("modbus proxy tests passed");
	return 0;
}
