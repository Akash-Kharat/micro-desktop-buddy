#include "micro_imu.h"
#include "micro_board.h"
#include "micro_i2c.h"
#include "esp_log.h"
#include <math.h>

static const char *TAG = "micro_imu";
static i2c_master_dev_handle_t s_imu_dev = NULL;

#define QMI8658_REG_WHO_AM_I    0x00
#define QMI8658_REG_CTRL1       0x02
#define QMI8658_REG_CTRL2       0x03
#define QMI8658_REG_CTRL3       0x04
#define QMI8658_REG_CTRL7       0x08
#define QMI8658_REG_AX_L        0x35

#define QMI8658_ACCEL_SCALE_4G  (1.0f / 8192.0f)
#define QMI8658_GYRO_SCALE_512  (1.0f / 64.0f)

esp_err_t micro_imu_init(void)
{
#if !MICRO_HAS_IMU
    (void)TAG;
    (void)s_imu_dev;
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (s_imu_dev != NULL) {
        return ESP_OK;
    }

    esp_err_t err = micro_i2c_add_device(MICRO_I2C_ADDR_IMU, MICRO_I2C_FREQ_HZ, &s_imu_dev);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t who_am_i = 0;
    err = micro_i2c_read_byte(s_imu_dev, QMI8658_REG_WHO_AM_I, &who_am_i);
    if (err != ESP_OK || who_am_i != 0x05) {
        ESP_LOGW(TAG, "QMI8658C probe mismatch (err=%s, who=0x%02X)", esp_err_to_name(err), who_am_i);
        return (err != ESP_OK) ? err : ESP_ERR_NOT_FOUND;
    }

    ESP_ERROR_CHECK(micro_i2c_write_byte(s_imu_dev, QMI8658_REG_CTRL1, 0x60));
    ESP_ERROR_CHECK(micro_i2c_write_byte(s_imu_dev, QMI8658_REG_CTRL2, 0x15));
    ESP_ERROR_CHECK(micro_i2c_write_byte(s_imu_dev, QMI8658_REG_CTRL3, 0x55));
    ESP_ERROR_CHECK(micro_i2c_write_byte(s_imu_dev, QMI8658_REG_CTRL7, 0x03));

    ESP_LOGI(TAG, "QMI8658C initialized (WHO_AM_I=0x%02X)", who_am_i);
    return ESP_OK;
#endif
}

esp_err_t micro_imu_read(micro_imu_data_t *out)
{
#if !MICRO_HAS_IMU
    (void)out;
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (out == NULL || s_imu_dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t raw[12] = {0};
    esp_err_t err = micro_i2c_read_reg(s_imu_dev, QMI8658_REG_AX_L, raw, sizeof(raw));
    if (err != ESP_OK) {
        return err;
    }

    int16_t ax = (int16_t)((raw[1] << 8) | raw[0]);
    int16_t ay = (int16_t)((raw[3] << 8) | raw[2]);
    int16_t az = (int16_t)((raw[5] << 8) | raw[4]);
    int16_t gx = (int16_t)((raw[7] << 8) | raw[6]);
    int16_t gy = (int16_t)((raw[9] << 8) | raw[8]);
    int16_t gz = (int16_t)((raw[11] << 8) | raw[10]);

    out->accel_x_g = ax * QMI8658_ACCEL_SCALE_4G;
    out->accel_y_g = ay * QMI8658_ACCEL_SCALE_4G;
    out->accel_z_g = az * QMI8658_ACCEL_SCALE_4G;
    out->gyro_x_dps = gx * QMI8658_GYRO_SCALE_512;
    out->gyro_y_dps = gy * QMI8658_GYRO_SCALE_512;
    out->gyro_z_dps = gz * QMI8658_GYRO_SCALE_512;
    return ESP_OK;
#endif
}

bool micro_imu_is_shaken(const micro_imu_data_t *data, float threshold_g)
{
    if (data == NULL) {
        return false;
    }
    float mag = sqrtf(data->accel_x_g * data->accel_x_g +
                      data->accel_y_g * data->accel_y_g +
                      data->accel_z_g * data->accel_z_g);
    return fabsf(mag - 1.0f) > threshold_g;
}

bool micro_imu_is_picked_up(const micro_imu_data_t *data)
{
    if (data == NULL) {
        return false;
    }
    float gyro_mag = fabsf(data->gyro_x_dps) + fabsf(data->gyro_y_dps) + fabsf(data->gyro_z_dps);
    return (gyro_mag > 140.0f) && !micro_imu_is_shaken(data, 0.85f);
}

micro_orientation_t micro_imu_get_orientation(const micro_imu_data_t *data)
{
    if (data == NULL) {
        return MICRO_ORIENT_UPRIGHT;
    }
    if (data->accel_z_g > 0.75f) {
        return MICRO_ORIENT_FACE_UP;
    }
    if (data->accel_z_g < -0.75f) {
        return MICRO_ORIENT_FACE_DOWN;
    }
    if (data->accel_x_g > 0.65f) {
        return MICRO_ORIENT_TILT_RIGHT;
    }
    if (data->accel_x_g < -0.65f) {
        return MICRO_ORIENT_TILT_LEFT;
    }
    return MICRO_ORIENT_UPRIGHT;
}
