#include "micro_i2c.h"
#include "micro_board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "micro_i2c";
static i2c_master_bus_handle_t s_bus_handle = NULL;
static SemaphoreHandle_t s_i2c_mutex = NULL;

esp_err_t micro_i2c_init(void)
{
    if (s_bus_handle != NULL) {
        return ESP_OK;
    }

    s_i2c_mutex = xSemaphoreCreateMutex();
    if (s_i2c_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = MICRO_I2C_PORT,
        .sda_io_num = MICRO_PIN_I2C_SDA,
        .scl_io_num = MICRO_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2C master bus: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "I2C master bus initialized (SDA=%d, SCL=%d)", MICRO_PIN_I2C_SDA, MICRO_PIN_I2C_SCL);
    return ESP_OK;
}

esp_err_t micro_i2c_add_device(uint8_t dev_addr, uint32_t scl_speed_hz, i2c_master_dev_handle_t *out_handle)
{
    if (s_bus_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = dev_addr,
        .scl_speed_hz = scl_speed_hz > 0 ? scl_speed_hz : MICRO_I2C_FREQ_HZ,
    };
    return i2c_master_bus_add_device(s_bus_handle, &dev_cfg, out_handle);
}

esp_err_t micro_i2c_probe(uint8_t dev_addr)
{
    if (s_bus_handle == NULL || s_i2c_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_probe(s_bus_handle, dev_addr, 50);
    xSemaphoreGive(s_i2c_mutex);
    return err;
}

esp_err_t micro_i2c_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, const uint8_t *data, size_t len)
{
    if (dev == NULL || s_i2c_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t stack_buf[32];
    uint8_t *buf = stack_buf;
    if (len + 1 > sizeof(stack_buf)) {
        buf = malloc(len + 1);
        if (buf == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    buf[0] = reg;
    if (len > 0 && data != NULL) {
        memcpy(buf + 1, data, len);
    }

    xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_transmit(dev, buf, len + 1, 100);
    xSemaphoreGive(s_i2c_mutex);

    if (buf != stack_buf) {
        free(buf);
    }
    return err;
}

esp_err_t micro_i2c_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *data, size_t len)
{
    if (dev == NULL || s_i2c_mutex == NULL || data == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_transmit_receive(dev, &reg, 1, data, len, 100);
    xSemaphoreGive(s_i2c_mutex);
    return err;
}

esp_err_t micro_i2c_write_byte(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val)
{
    return micro_i2c_write_reg(dev, reg, &val, 1);
}

esp_err_t micro_i2c_read_byte(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *val)
{
    return micro_i2c_read_reg(dev, reg, val, 1);
}
