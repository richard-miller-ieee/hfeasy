/* HFeasy

Copyright (c) 2021 Luis Alves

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

#include "hfeasy.h"
#include "modbus.h"

const hfat_cmd_t user_define_at_cmds_table[] = {
	{NULL,NULL,NULL,NULL}
};

void app_init(void)
{
	log_printf("HFeasy started...");
}

int USER_FUNC app_main(void)
{
	/* int i; */

	hfdbg_set_level(DEBUG_LEVEL_NON);
	
	config_init();
	network_init();
	hfeasy_gpio_init();
	relay_init();
	timer_init();
	httpd_init();
	mqttcli_init();
	uart_init();

	for (int i = 0; i < 20; i++) {
		set_relay_pin(RELAY_OFF);
		msleep(100);
		set_relay_pin(RELAY_ON);
		msleep(100);
	}
	relay_set(RELAY_ON, RELAY_SRC_POWERON);
	modbus_init();

	log_printf("sdk version(%s) build timestamp %s", hfsys_get_sdk_version(), BUILD_TIMESTAMP);

	return 1;
}
