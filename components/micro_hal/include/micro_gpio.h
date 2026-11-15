#pragma once

#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t micro_gpio_config_output(gpio_num_t pin, int initial_level);
esp_err_t micro_gpio_config_input(gpio_num_t pin, bool pull_up, bool pull_down);
esp_err_t micro_gpio_set(gpio_num_t pin, int level);
int micro_gpio_get(gpio_num_t pin);

#ifdef __cplusplus
}
#endif
