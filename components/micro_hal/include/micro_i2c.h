#pragma once

#include <stddef.h>
#include <stdint.h>
#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the shared I2C master bus using board pins.
 */
esp_err_t micro_i2c_init(void);

/**
 * @brief Register an I2C device on the shared bus.
 */
esp_err_t micro_i2c_add_device(uint8_t dev_addr, uint32_t scl_speed_hz, i2c_master_dev_handle_t *out_handle);

/**
 * @brief Probe whether a device ACKs on the shared I2C bus.
 */
esp_err_t micro_i2c_probe(uint8_t dev_addr);

/**
 * @brief Write bytes to a device register (thread-safe).
 */
esp_err_t micro_i2c_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, const uint8_t *data, size_t len);

/**
 * @brief Read bytes from a device register (thread-safe).
 */
esp_err_t micro_i2c_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *data, size_t len);

/**
 * @brief Write a single byte to a device register.
 */
esp_err_t micro_i2c_write_byte(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val);

/**
 * @brief Read a single byte from a device register.
 */
esp_err_t micro_i2c_read_byte(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *val);

#ifdef __cplusplus
}
#endif
