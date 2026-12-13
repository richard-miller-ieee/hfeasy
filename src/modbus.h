#ifndef _MODBUS_H_
#define _MODBUS_H_

#include <hsf.h>

#define MODBUS_TCP_PORT 502

enum modbus_listener_state {
	MODBUS_STARTING,
	MODBUS_LISTENING,
	MODBUS_FAILED
};

struct modbus_status {
	enum modbus_listener_state listener;
	int client_connected;
	int client_address_valid;
	uint32_t client_address;
	uint16_t client_port;
};

void USER_FUNC modbus_init(void);
int USER_FUNC modbus_get_status(struct modbus_status *status);

#endif
