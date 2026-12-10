/* Run with: gcc -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter testing/gpio_recovery_test.c -o /tmp/gpio_recovery_test && /tmp/gpio_recovery_test */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define _HFEASY_H_
#define USER_FUNC
#define HF_SUCCESS 0
#define HFTHREAD_PRIORITIES_LOW 1
#define HFM_NOPIN -1
#define HFM_TYPE_LPB130 0
#define HFM_IO_TYPE_INPUT 1
#define HFPIO_PULLUP 0
#define HFM_MAX_FUNC_CODE 39
#define HFGPIO_F_USER_DEFINE 29
#define HFGPIO_F_USBDM 100
#define HFGPIO_F_USBDP 101
#define GPIO_SWITCH_PUSH (HFGPIO_F_USER_DEFINE + 3)
#define GPIO_RESERVED_4 (HFGPIO_F_USER_DEFINE + 4)
#define CONFIG_GPIO_MODULE 10
#define CONFIG_GPIO_CONFIG 11
#define CONFIG_GPIO_RESERVED_OUTPUT_END 1
#define CONFIG_GPIO_RESERVED_START 4
#define CONFIG_GPIO_RESERVED_END 9
#define FUNC_LED 2
#define LED_SRC_HTTP 0

enum {
	LPx30_GPIO0, LPx30_GPIO1, LPx30_GPIO2, LPx30_GPIO3,
	LPx30_GPIO4, LPx30_GPIO5, LPx30_GPIO7, LPx30_GPIO8,
	LPx30_GPIO9, LPx30_GPIO12, LPx30_GPIO13, LPx30_GPIO21,
	LPx30_GPIO22, LPx30_GPIO23, LPx30_GPIO24, LPx30_GPIO25,
	LPx30_GPIO26, LPx30_GPIO27, LPx30_GPADC0
};

typedef void (*PHFTHREAD_START_ROUTINE)(void *);
struct hfeasy_state {
	struct {
		uint8_t ver;
		int gpio_config[12];
		uint32_t recovery_time;
	} cfg;
	uint16_t func_state;
	uint8_t led_state;
};

static struct hfeasy_state state;
static int saves, reboots, ap_commands, threads, configured_pin;
static struct hfeasy_state *config_get_state(void) { return &state; }
static void config_save(void) { saves++; }
static void reboot(void) { reboots++; }
static void log_printf(const char *fmt, ...) { (void)fmt; }
static void led_set(int action, int source) { (void)action; (void)source; }
int hfgpio_fpin_is_high(int fid) { (void)fid; return 1; }
static int hfgpio_fmap_check(int type) { (void)type; return 0; }
static int hfgpio_configure_fpin(int fid, int flags) { configured_pin = fid; (void)flags; return 0; }
static uint32_t hfsys_get_time(void) { return 0; }
static void msleep(int ms) { (void)ms; }
static int hfthread_create(PHFTHREAD_START_ROUTINE fn, const char *name, int stack,
                           void *arg, int priority, void *thread, void *buffer)
{
	(void)fn; (void)name; (void)stack; (void)arg; (void)priority; (void)thread; (void)buffer;
	threads++;
	return HF_SUCCESS;
}
static int hfat_send_cmd(const char *cmd, int size, char *response, int length)
{
	(void)size; (void)response; (void)length;
	assert(strcmp(cmd, "AT+WMODE=AP\r\n") == 0);
	ap_commands++;
	return 0;
}
static int httpd_arg_find(char *url, char *arg, char *value)
{
	(void)url; (void)arg; (void)value;
	return 0;
}
static int httpd_add_page(const char *url, void (*callback)(char *, char *), char *type)
{
	(void)url; (void)callback; (void)type;
	return 0;
}

#include "../src/gpio.c"

int main(void)
{
	hfeasy_gpio_init();
	assert(threads == 0);
	state.cfg.gpio_config[CONFIG_GPIO_MODULE] = 1;
	hfeasy_gpio_init();
	assert(threads == 0);
	state.cfg.gpio_config[CONFIG_GPIO_MODULE] = 0;
	state.cfg.ver = 0xcd;
	state.cfg.recovery_time = 3000;
	state.cfg.gpio_config[2] = 4;
	state.cfg.gpio_config[3] = 5;
	state.cfg.gpio_config[4] = 6;
	hfeasy_gpio_init();
	assert(configured_pin == GPIO_SWITCH_PUSH && threads == 1);
	assert(hf_gpio_fid_to_pid_map_table[GPIO_RESERVED_4] == HFM_NOPIN);
	assert(state.cfg.gpio_config[4] == 6);

	recovery_poll(1, 100);
	recovery_poll(1, 3099);
	assert(reboots == 0);
	recovery_poll(0, 3099);
	recovery_poll(1, UINT32_MAX - 1000);
	recovery_poll(1, 1998);
	assert(reboots == 0);
	recovery_poll(1, 1999);
	assert(reboots == 1 && saves == 1 && ap_commands == 1 && state.cfg.ver == 0);
	recovery_poll(1, 5000);
	recovery_poll(0, 5001);
	recovery_poll(1, 9000);
	assert(reboots == 1);

	puts("GPIO long-press recovery tests passed");
	return 0;
}
