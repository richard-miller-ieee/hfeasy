/* Run with: gcc -std=c99 -Wall -Wextra -Werror -I src testing/led_init_test.c -o /tmp/led_init_test && /tmp/led_init_test */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define _HFEASY_H_
#define USER_FUNC
#define GPIO_LED 2
#define GPIO_INV_LED 8
#define CONFIG_GPIO_CONFIG 1
#define FUNC_LED 2
#define HFM_NOPIN -1
#define HFM_IO_OUTPUT_0 0
#define LED_OFF 0
#define LED_ON 1
#define LED_TOGGLE 2
#define LED_SRC_POWERON 6

struct hfeasy_state {
	struct {
		int gpio_config[2];
		uint8_t reserved_legacy_state;
	} cfg;
	uint8_t led_state, led_modifier;
	uint16_t func_state;
};

static struct hfeasy_state state;
static int pin = GPIO_LED, output;

static struct hfeasy_state *config_get_state(void) { return &state; }
static int *gpio_pin(int id) { assert(id == GPIO_LED); return &pin; }
static void hfgpio_configure_fpin(int id, int mode) { assert(id == GPIO_LED); (void)mode; }
static void hfgpio_fset_out_high(int id) { assert(id == GPIO_LED); output = 1; }
static void hfgpio_fset_out_low(int id) { assert(id == GPIO_LED); output = 0; }

#include "led.c"

int main(void)
{
	const uint8_t saved_values[] = {0, 1, 255};
	int saved, inverted;

	for (saved = 0; saved < (int)sizeof(saved_values); saved++) {
		for (inverted = 0; inverted <= 1; inverted++) {
			memset(&state, 0, sizeof(state));
			state.cfg.reserved_legacy_state = saved_values[saved];
			state.cfg.gpio_config[CONFIG_GPIO_CONFIG] = inverted ? GPIO_INV_LED : 0;
			state.led_state = 1;
			output = -1;
			led_init();
			assert(state.func_state & FUNC_LED);
			assert(state.led_state == LED_OFF);
			assert(output == inverted);
		}
	}

	puts("LED initialization tests passed");
	return 0;
}
