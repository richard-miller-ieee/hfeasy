/* HFeasy

Copyright (c) 2019 Luis Alves

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#ifndef _CONFIG_H_
#define _CONFIG_H_

#include "hfeasy.h"

struct hfeasy_config {
	/* config version */
	uint8_t		ver;
	
	/* Reserved legacy MQTT settings preserve the flash configuration layout. */
	char      reserved_mqtt_server_hostname[50];
	uint16_t  reserved_mqtt_server_port;
	char      reserved_mqtt_server_user[30];
	char      reserved_mqtt_server_pass[30];
	char      reserved_mqtt_topic[30];
	char      reserved_mqtt_full_topic[50];
	uint8_t   reserved_mqtt_qos;
	char      reserved_mqtt_on_value[10];
	char      reserved_mqtt_off_value[10];
	
	/* module */
	char      friendly_name[50];
	char      httpd_settings;
	uint8_t   reserved_output_config[2];

	/* gpio */
	int       device;
	int       gpio_config[CONFIG_GPIO_CONFIG+1];
	
	uint32_t  recovery_time;
	uint32_t  debounce_time;
	uint8_t   recovery_count; 
	
	/* Reserved legacy time settings preserve the flash configuration layout. */
	int       reserved_ntp_tz;
	time_t    reserved_countdown[2];
	char      reserved_cron[100];
	
	uint8_t   reserved_legacy_state;
};

struct hfeasy_state {
	uint32_t reset_reason;
	
	uint8_t	led_state;
	uint8_t led_modifier;

	uint16_t func_state;
	
	struct hfeasy_config cfg;
	
	char module_name[30];

};

#define HTTPD_AUTH  0x01
#define HTTPD_CORS  0x02

#define FUNC_LED     0x0002
#define FUNC_BTN_PUSH  0x0004
#define FUNC_BTN_TOG   0x0008


enum {
	DEVICE_CUSTOM = 0,
#if defined(__LPXX00__)
	DEVICE_MODULE,
	DEVICE_PLUG,
	DEVICE_RESERVED,
	DEVICE_USWALLSW,
	DEVICE_GHOMA,
	DEVICE_WIWOS20,
	DEVICE_SWSA1,
#elif defined(__LPXX30__)
	DEVICE_PLUG,
#endif
	DEVICE_END
};

void USER_FUNC config_init(void);
void USER_FUNC config_save(void);
void USER_FUNC reboot(void);

extern const char BUILD_TIMESTAMP[];

int at_cmd(char *cmd, char **words, int nrwords, int maxlen);

struct hfeasy_state* USER_FUNC config_get_state(void);

void USER_FUNC log_printf(const char *fmt, ...);


#endif
