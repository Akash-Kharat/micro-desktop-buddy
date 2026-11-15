#pragma once

#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize PCF85063ATL real-time clock.
 */
esp_err_t micro_rtc_init(void);

/**
 * @brief Read current date/time from PCF85063ATL.
 */
esp_err_t micro_rtc_get_time(struct tm *out);

/**
 * @brief Set date/time on PCF85063ATL.
 */
esp_err_t micro_rtc_set_time(const struct tm *in);

#ifdef __cplusplus
}
#endif
