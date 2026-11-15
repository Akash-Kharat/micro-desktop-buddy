#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool i2c_touch_ok;
    bool i2c_imu_ok;
    bool i2c_rtc_ok;
    int battery_mv;
} micro_diag_report_t;

/**
 * @brief Probe onboard peripherals and log a startup diagnostics summary.
 */
esp_err_t micro_diagnostics_run(micro_diag_report_t *out_report);

#ifdef __cplusplus
}
#endif
