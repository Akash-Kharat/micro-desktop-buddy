#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_ORIENT_UPRIGHT = 0,
    MICRO_ORIENT_TILT_LEFT,
    MICRO_ORIENT_TILT_RIGHT,
    MICRO_ORIENT_FACE_UP,
    MICRO_ORIENT_FACE_DOWN,
} micro_orientation_t;

typedef struct {
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float gyro_x_dps;
    float gyro_y_dps;
    float gyro_z_dps;
} micro_imu_data_t;

esp_err_t micro_imu_init(void);
esp_err_t micro_imu_read(micro_imu_data_t *out);
bool micro_imu_is_shaken(const micro_imu_data_t *data, float threshold_g);
bool micro_imu_is_picked_up(const micro_imu_data_t *data);
micro_orientation_t micro_imu_get_orientation(const micro_imu_data_t *data);

#ifdef __cplusplus
}
#endif
