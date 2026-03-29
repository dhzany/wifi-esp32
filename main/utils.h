#ifndef __UTILS_H__
#define __UTILS_H__
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_event.h"

// Utility functions.
void delay_ms(uint32_t ms);
long get_usecs(void);
double secondsElapsed(long, long);
long random(long howbig);
long random(long howsmall, long howbig);

#endif
