#ifndef __DHT11_H__
#define __DHT11_H__
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

// 定义DHT11的引脚
#define DHT11_PIN GPIO_NUM_1
//DHT11 functions.
void DHT11(uint8_t *Temp, uint8_t *Temp_decimal, uint8_t *Humi, uint8_t *Humi_decimal);

#endif
