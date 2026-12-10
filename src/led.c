#include "hfeasy.h"


void USER_FUNC set_led_pin(uint8_t st)
{
	struct hfeasy_state *state = config_get_state();

	if (state->cfg.gpio_config[CONFIG_GPIO_CONFIG] & GPIO_INV_LED)
		st ^= 1;

	if (st)
		hfgpio_fset_out_high(GPIO_LED);
	else
		hfgpio_fset_out_low(GPIO_LED);
}


void USER_FUNC led_set(uint8_t action, uint8_t source)
{
	struct hfeasy_state *state = config_get_state();

	if (!(state->func_state & FUNC_LED))
		return;

	switch(action) {
		default:
		case LED_OFF:
			/* off */
			state->led_state = 0;
			break;
		case LED_ON:
			/* on */
			state->led_state = 1;
			break;
		case LED_TOGGLE:
			/* toggle */
			state->led_state ^= 1;
			break;
	}

	state->led_modifier = source | ((action & 3) << 4);

	/* set gpio */
	if (state->led_state) {
		set_led_pin(1);
	} else {
		set_led_pin(0);
	}
}


void USER_FUNC led_init(void)
{
	struct hfeasy_state *state = config_get_state();

	if (*gpio_pin(GPIO_LED) == HFM_NOPIN)
		return;

	hfgpio_configure_fpin(GPIO_LED, HFM_IO_OUTPUT_0);
	state->func_state |= FUNC_LED;
	led_set(LED_OFF, LED_SRC_POWERON);
}
