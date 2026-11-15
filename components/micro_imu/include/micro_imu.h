#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float gyro_x_dps;
    float gyro_y_dps;
    float gyro_z_dps;
} micro_imu_data_t;

/**
 * @brief Initialize QMI8658C 6-axis IMU.
 */
esp_err_t micro_imu_init(void);

/**
 * @brief Read accelerometer (g) and gyroscope (deg/s) data.
 */
esp_err_t micro_imu_read(micro_imu_data_t *out);

/**
 * @brief Helper to check if acceleration magnitude indicates a shake.
 */
bool micro_imu_is_shaken(const micro_imu_data_t *data, float threshold_g);

#ifdef __cplusplus
}
#endif
