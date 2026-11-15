#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize battery ADC and power button monitoring.
 */
esp_err_t micro_power_init(void);

/**
 * @brief Read battery voltage in millivolts.
 */
esp_err_t micro_power_read_battery_mv(int *out_mv);

/**
 * @brief Estimate battery percentage (0..100%) from millivolts.
 */
uint8_t micro_power_mv_to_percent(int mv);

/**
 * @brief Return true if the PWR button (SYS_OUT) is currently pressed.
 */
bool micro_power_is_button_pressed(void);

/**
 * @brief Release SYS_EN to power down the board when running on battery.
 */
void micro_power_off(void);

#ifdef __cplusplus
}
#endif
