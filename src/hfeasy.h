#ifndef _HFEASY_H_
#define _HFEASY_H_

#include <hsf.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

#include "gpio.h"
#include "httpd.h"
#include "config.h"
#include "led.h"
#include "network.h"
#include "uart.h"


#define HFEASY_VERSION_MAJOR	1
#define HFEASY_VERSION_MINOR	1


enum {
	HFTIMER_ID_RESERVED_0 = 0,
	HFTIMER_ID_RESERVED_1,
	HFTIMER_ID_RESERVED,
	HFTIMER_ID_RESET,
	HFTIMER_ID_RESERVED_4,
	HFTIMER_ID_RESERVED_5,
	HFTIMER_ID_RESERVED_2
};

#endif
