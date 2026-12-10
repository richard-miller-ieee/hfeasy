#include "hfeasy.h"
#include "modbus.h"

#define MODBUS_TCP_PORT 502
#define MODBUS_TCP_MAX_ADU 260
#define MODBUS_RTU_MAX_ADU 255
#define MODBUS_TCP_FRAME_TIMEOUT_MS 2000
#define MODBUS_RTU_TIMEOUT_MS 1000
#define MODBUS_RTU_BYTE_TIMEOUT_MS 20
#define MODBUS_RTU_QUIET_MS 5
#define MODBUS_RTU_DRAIN_LIMIT_MS 100

static uint32_t rtu_recovery_start;
static int rtu_recovery_active;

static uint16_t modbus_crc(const uint8_t *data, int length)
{
	uint16_t crc = 0xffff;
	int i, bit;

	for (i = 0; i < length; i++) {
		crc ^= data[i];
		for (bit = 0; bit < 8; bit++)
			crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0xa001) : (uint16_t)(crc >> 1);
	}
	return crc;
}

static int tcp_read_remaining(int fd, uint8_t *buffer, int length, uint32_t start)
{
	struct timeval timeout;
	fd_set readfds;
	uint32_t elapsed, remaining;
	int ready, received, offset = 0;

	while (offset < length) {
		elapsed = hfsys_get_time() - start;
		if (elapsed >= MODBUS_TCP_FRAME_TIMEOUT_MS) {
			log_printf("modbus: incomplete TCP request");
			return -1;
		}
		remaining = MODBUS_TCP_FRAME_TIMEOUT_MS - elapsed;
		timeout.tv_sec = remaining / 1000;
		timeout.tv_usec = (remaining % 1000) * 1000;
		FD_ZERO(&readfds);
		FD_SET(fd, &readfds);
		ready = select(fd + 1, &readfds, NULL, NULL, &timeout);
		if (ready <= 0) {
			log_printf("modbus: TCP request timeout or select error (%d)", errno);
			return -1;
		}
		received = recv(fd, (char *)buffer + offset, length - offset, 0);
		if (received <= 0) {
			if (received < 0)
				log_printf("modbus: TCP receive failed (%d)", errno);
			return -1;
		}
		offset += received;
	}
	return 0;
}

static int tcp_read_request(int fd, uint8_t *request)
{
	uint32_t start;
	int received, length;

	received = recv(fd, (char *)request, 1, 0);
	if (received <= 0) {
		if (received < 0)
			log_printf("modbus: TCP receive failed (%d)", errno);
		return -1;
	}
	start = hfsys_get_time();
	if (tcp_read_remaining(fd, request + 1, 6, start) < 0)
		return -1;
	length = ((int)request[4] << 8) | request[5];
	if (request[2] != 0 || request[3] != 0 || length < 2 || length > 254) {
		log_printf("modbus: invalid TCP header");
		return -1;
	}
	if (tcp_read_remaining(fd, request + 7, length - 1, start) < 0)
		return -1;
	relay_set(RELAY_TOGGLE, RELAY_SRC_MODBUS);
	return length + 6;
}

static int tcp_send_all(int fd, const uint8_t *data, int length)
{
	int sent, offset = 0;

	while (offset < length) {
		sent = send(fd, (const char *)data + offset, length - offset, 0);
		if (sent <= 0) {
			log_printf("modbus: TCP send failed (%d, errno %d)", sent, errno);
			return -1;
		}
		offset += sent;
	}
	relay_set(RELAY_TOGGLE, RELAY_SRC_MODBUS);
	return 0;
}

static int rtu_drain(void)
{
	uint32_t start = hfsys_get_time();
	uint32_t elapsed;
	char byte;
	int received;

	while (rtu_recovery_active) {
		elapsed = hfsys_get_time() - rtu_recovery_start;
		if (elapsed >= MODBUS_RTU_TIMEOUT_MS) {
			rtu_recovery_active = 0;
			break;
		}
		received = uart0_recv(&byte, MODBUS_RTU_TIMEOUT_MS - elapsed);
		if (received < 0) {
			log_printf("modbus: UART recovery failed (%d)", received);
			return -1;
		}
	}
	start = hfsys_get_time();
	do {
		received = uart0_recv(&byte, MODBUS_RTU_QUIET_MS);
		if (received < 0) {
			log_printf("modbus: UART receive failed (%d)", received);
			return -1;
		}
		if (received == 0)
			return 0;
	} while (hfsys_get_time() - start < MODBUS_RTU_DRAIN_LIMIT_MS);
	log_printf("modbus: UART did not become idle");
	return -1;
}

static int rtu_failed(void)
{
	rtu_recovery_start = hfsys_get_time();
	rtu_recovery_active = 1;
	return -1;
}

static int rtu_exchange(const uint8_t *request, uint8_t *response, int quantity)
{
	uint8_t frame[8];
	uint16_t crc;
	uint32_t start, elapsed, wait;
	int sent, offset, received, expected = 0;
	char byte;

	if (rtu_drain() < 0)
		return rtu_failed();
	memcpy(frame, request + 6, 6);
	crc = modbus_crc(frame, 6);
	frame[6] = (uint8_t)crc;
	frame[7] = (uint8_t)(crc >> 8);
	offset = 0;
	while (offset < (int)sizeof(frame)) {
		sent = uart0_send((char *)frame + offset, sizeof(frame) - offset);
		if (sent <= 0) {
			log_printf("modbus: UART send failed (%d)", sent);
			return rtu_failed();
		}
		offset += sent;
	}

	start = hfsys_get_time();
	offset = 0;
	while (offset < MODBUS_RTU_MAX_ADU) {
		elapsed = hfsys_get_time() - start;
		if (elapsed >= MODBUS_RTU_TIMEOUT_MS)
			break;
		wait = MODBUS_RTU_TIMEOUT_MS - elapsed;
		if (offset > 0 && wait > MODBUS_RTU_BYTE_TIMEOUT_MS)
			wait = MODBUS_RTU_BYTE_TIMEOUT_MS;
		received = uart0_recv(&byte, wait);
		if (received < 0) {
			log_printf("modbus: UART receive failed (%d)", received);
			return rtu_failed();
		}
		if (received == 0)
			break;
		response[offset++] = (uint8_t)byte;
		if (offset == 2) {
			if (response[0] != frame[0] ||
			    (response[1] != 4 && response[1] != (4 | 0x80))) {
				log_printf("modbus: unexpected RTU response");
				return rtu_failed();
			}
			if (response[1] & 0x80)
				expected = 5;
		} else if (offset == 3 && response[1] == 4) {
			if (response[2] != quantity * 2) {
				log_printf("modbus: invalid RTU byte count");
				return rtu_failed();
			}
			expected = response[2] + 5;
		}
		if (expected && offset == expected) {
			crc = modbus_crc(response, offset - 2);
			if (response[offset - 2] != (uint8_t)crc ||
			    response[offset - 1] != (uint8_t)(crc >> 8)) {
				log_printf("modbus: invalid RTU CRC");
				return rtu_failed();
			}
			return offset;
		}
	}
	log_printf("modbus: RTU response timed out or incomplete");
	return rtu_failed();
}

static int modbus_process(int fd, uint8_t *request, int length)
{
	uint8_t response[MODBUS_RTU_MAX_ADU];
	int quantity, address, rtu_length;
	uint8_t exception = 0;

	if (request[7] != 4)
		exception = 1;
	else if (length != 12)
		exception = 3;
	else if (request[6] == 0 || request[6] > 247)
		exception = 0x0a;
	else {
		address = ((int)request[8] << 8) | request[9];
		quantity = ((int)request[10] << 8) | request[11];
		if (quantity < 1 || quantity > 125 || address + quantity > 65536)
			exception = 3;
		else {
			rtu_length = rtu_exchange(request, response, quantity);
			if (rtu_length < 0)
				exception = 0x0b;
			else {
				request[4] = 0;
				request[5] = (uint8_t)(rtu_length - 2);
				memcpy(request + 6, response, rtu_length - 2);
				return tcp_send_all(fd, request, rtu_length + 4);
			}
		}
	}
	request[4] = 0;
	request[5] = 3;
	request[7] |= 0x80;
	request[8] = exception;
	return tcp_send_all(fd, request, 9);
}

static void USER_FUNC modbus_thread(void *opaque)
{
	struct sockaddr_in local_addr;
	uint8_t request[MODBUS_TCP_MAX_ADU];
	int listenfd, clientfd, length;

	(void)opaque;
	listenfd = socket(AF_INET, SOCK_STREAM, 0);
	if (listenfd < 0) {
		log_printf("modbus: socket failed (%d)", errno);
		hfthread_destroy(NULL);
		return;
	}
	memset(&local_addr, 0, sizeof(local_addr));
	local_addr.sin_family = AF_INET;
	local_addr.sin_port = htons(MODBUS_TCP_PORT);
	local_addr.sin_len = sizeof(local_addr);
	local_addr.sin_addr.s_addr = INADDR_ANY;
	if (bind(listenfd, (struct sockaddr *)&local_addr, sizeof(local_addr)) < 0 ||
	    listen(listenfd, 1) < 0) {
		log_printf("modbus: bind or listen failed (%d)", errno);
		close(listenfd);
		hfthread_destroy(NULL);
		return;
	}
	log_printf("modbus: TCP listening on port %d", MODBUS_TCP_PORT);
	while (1) {
		clientfd = accept(listenfd, NULL, NULL);
		if (clientfd < 0) {
			log_printf("modbus: accept failed (%d)", errno);
			msleep(1000);
			continue;
		}
		log_printf("modbus: client connected");
		while ((length = tcp_read_request(clientfd, request)) > 0) {
			if (modbus_process(clientfd, request, length) < 0)
				break;
		}
		close(clientfd);
		log_printf("modbus: client disconnected");
	}
}

void USER_FUNC modbus_init(void)
{
	if (hfthread_create((PHFTHREAD_START_ROUTINE)modbus_thread,
	                    "modbus", 768, NULL, HFTHREAD_PRIORITIES_LOW,
	                    NULL, NULL) != HF_SUCCESS)
		log_printf("modbus: failed to create listener thread");
}
