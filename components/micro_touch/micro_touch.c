#include "micro_touch.h"
#include "micro_board.h"
#include "micro_gpio.h"
#include "micro_i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "micro_touch";
static i2c_master_dev_handle_t s_touch_dev = NULL;

#define CST816T_REG_GESTURE     0x01
#define CST816T_REG_CHIP_ID     0xA7
#define CST816T_REG_DIS_AUTOSLEEP 0xFE

esp_err_t micro_touch_init(void)
{
    if (s_touch_dev != NULL) {
        return ESP_OK;
    }

    ESP_ERROR_CHECK(micro_gpio_config_output(MICRO_PIN_TOUCH_RST, 0));
    ESP_ERROR_CHECK(micro_gpio_config_input(MICRO_PIN_TOUCH_INT, true, false));

    vTaskDelay(pdMS_TO_TICKS(10));
    micro_gpio_set(MICRO_PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    esp_err_t err = micro_i2c_add_device(MICRO_I2C_ADDR_TOUCH, MICRO_I2C_FREQ_HZ, &s_touch_dev);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t chip_id = 0;
    err = micro_i2c_read_byte(s_touch_dev, CST816T_REG_CHIP_ID, &chip_id);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CST816T did not respond on init (%s) — may be sleeping until touch", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "CST816T initialized (chip_id=0x%02X)", chip_id);
    }

    /* Disable auto-sleep if awake so polling remains responsive */
    (void)micro_i2c_write_byte(s_touch_dev, CST816T_REG_DIS_AUTOSLEEP, 0x01);
    return ESP_OK;
}

esp_err_t micro_touch_read(micro_touch_point_t *out)
{
    if (out == NULL || s_touch_dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->pressed = false;
    out->x = 0;
    out->y = 0;
    out->gesture = MICRO_GESTURE_NONE;

    uint8_t buf[6] = {0};
    esp_err_t err = micro_i2c_read_reg(s_touch_dev, CST816T_REG_GESTURE, buf, sizeof(buf));
    if (err != ESP_OK) {
        return err;
    }

    out->gesture = (micro_touch_gesture_t)buf[0];
    uint8_t points = buf[1] & 0x0F;
    out->pressed = (points > 0);
    out->x = (uint16_t)(((buf[2] & 0x0F) << 8) | buf[3]);
    out->y = (uint16_t)(((buf[4] & 0x0F) << 8) | buf[5]);
    return ESP_OK;
}
