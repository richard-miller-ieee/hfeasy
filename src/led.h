#ifndef _LED_H_
#define _LED_H_

#include <hsf.h>


#define LED_OFF              0
#define LED_ON               1
#define LED_TOGGLE           2


#define LED_SRC_HTTP         0
#define LED_SRC_SWITCH       3
#define LED_SRC_POWERON      6


void USER_FUNC led_init(void);
void USER_FUNC set_led_pin(uint8_t st);
void USER_FUNC led_set(uint8_t action, uint8_t source);

#endif
