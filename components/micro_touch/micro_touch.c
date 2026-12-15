#include "micro_touch.h"
#include "micro_board.h"
#include "micro_gpio.h"
#include "micro_i2c.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdlib.h>

static const char *TAG = "micro_touch";
static i2c_master_dev_handle_t s_touch_dev = NULL;

#define CST816T_REG_GESTURE       0x01
#define CST816T_REG_CHIP_ID       0xA7
#define CST816T_REG_DIS_AUTOSLEEP 0xFE

#define FT_REG_TD_STATUS          0x02

static micro_touch_gesture_t detect_sw_gesture(bool pressed, uint16_t x, uint16_t y, micro_touch_gesture_t hw_hint)
{
    static bool s_was_pressed = false;
    static bool s_long_fired = false;
    static bool s_dbl_armed = false;
    static bool s_pending_click = false;
    static uint16_t s_start_x = 0, s_start_y = 0;
    static uint16_t s_last_x = 0, s_last_y = 0;
    static int64_t s_press_ms = 0;
    static int64_t s_click_ms = 0;

    int64_t now_ms = esp_timer_get_time() / 1000;
    micro_touch_gesture_t out_g = MICRO_GESTURE_NONE;

    if (pressed && !s_was_pressed) {
        s_start_x = x;
        s_start_y = y;
        s_last_x = x;
        s_last_y = y;
        s_press_ms = now_ms;
        s_long_fired = false;
        if (s_pending_click && (now_ms - s_click_ms <= 320)) {
            s_pending_click = false;
            s_dbl_armed = true;
        } else {
            s_dbl_armed = false;
        }
    } else if (pressed && s_was_pressed) {
        s_last_x = x;
        s_last_y = y;
        int32_t dx = (int32_t)s_last_x - (int32_t)s_start_x;
        int32_t dy = (int32_t)s_last_y - (int32_t)s_start_y;
        if (!s_long_fired && !s_dbl_armed && abs(dx) < 20 && abs(dy) < 20 && (now_ms - s_press_ms >= 650)) {
            s_long_fired = true;
            out_g = MICRO_GESTURE_LONG_PRESS;
        }
    } else if (!pressed && s_was_pressed) {
        if (!s_long_fired) {
            int32_t dx = (int32_t)s_last_x - (int32_t)s_start_x;
            int32_t dy = (int32_t)s_last_y - (int32_t)s_start_y;
            bool hw_swipe = (hw_hint == MICRO_GESTURE_SWIPE_UP ||
                             hw_hint == MICRO_GESTURE_SWIPE_DOWN ||
                             hw_hint == MICRO_GESTURE_SWIPE_LEFT ||
                             hw_hint == MICRO_GESTURE_SWIPE_RIGHT);
            if (abs(dx) >= 28 || abs(dy) >= 28) {
                s_pending_click = false;
                s_dbl_armed = false;
                if (abs(dx) >= abs(dy)) {
                    out_g = (dx > 0) ? MICRO_GESTURE_SWIPE_RIGHT : MICRO_GESTURE_SWIPE_LEFT;
                } else {
                    out_g = (dy > 0) ? MICRO_GESTURE_SWIPE_DOWN : MICRO_GESTURE_SWIPE_UP;
                }
            } else if (hw_swipe) {
                s_pending_click = false;
                s_dbl_armed = false;
                out_g = hw_hint;
            } else if (s_dbl_armed) {
                s_dbl_armed = false;
                out_g = MICRO_GESTURE_DOUBLE_CLICK;
            } else {
                s_pending_click = true;
                s_click_ms = now_ms;
            }
        }
    } else if (s_pending_click && (now_ms - s_click_ms > 320)) {
        s_pending_click = false;
        out_g = MICRO_GESTURE_SINGLE_CLICK;
    }

    s_was_pressed = pressed;
    return out_g;
}

esp_err_t micro_touch_init(void)
{
    if (s_touch_dev != NULL) {
        return ESP_OK;
    }

#if MICRO_PIN_TOUCH_RST >= 0
    ESP_ERROR_CHECK(micro_gpio_config_output(MICRO_PIN_TOUCH_RST, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    micro_gpio_set(MICRO_PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
#endif

#if MICRO_PIN_TOUCH_INT >= 0
    ESP_ERROR_CHECK(micro_gpio_config_input(MICRO_PIN_TOUCH_INT, true, false));
#endif

    esp_err_t err = micro_i2c_add_device(MICRO_I2C_ADDR_TOUCH, MICRO_I2C_FREQ_HZ, &s_touch_dev);
    if (err != ESP_OK) {
        return err;
    }

#if defined(MICRO_TOUCH_TYPE_CST816T)
    uint8_t chip_id = 0;
    err = micro_i2c_read_byte(s_touch_dev, CST816T_REG_CHIP_ID, &chip_id);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CST816T did not respond on init (%s) — may be sleeping until touch", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "CST816T initialized (chip_id=0x%02X)", chip_id);
    }
    (void)micro_i2c_write_byte(s_touch_dev, CST816T_REG_DIS_AUTOSLEEP, 0x01);
#elif defined(MICRO_TOUCH_TYPE_FT)
    ESP_LOGI(TAG, "FT3267/FT6336U touch initialized at 0x%02X", MICRO_I2C_ADDR_TOUCH);
#elif defined(MICRO_TOUCH_TYPE_CHSC6X)
    ESP_LOGI(TAG, "CHSC6X touch initialized at 0x%02X", MICRO_I2C_ADDR_TOUCH);
#endif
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

#if defined(MICRO_TOUCH_TYPE_CST816T)
    uint8_t buf[6] = {0};
    esp_err_t err = micro_i2c_read_reg(s_touch_dev, CST816T_REG_GESTURE, buf, sizeof(buf));
    if (err != ESP_OK) {
        out->gesture = detect_sw_gesture(false, 0, 0, MICRO_GESTURE_NONE);
        return err;
    }

    micro_touch_gesture_t hw_g = (micro_touch_gesture_t)buf[0];
    uint8_t points = buf[1] & 0x0F;
    out->pressed = (points > 0);
    out->x = (uint16_t)(((buf[2] & 0x0F) << 8) | buf[3]);
    out->y = (uint16_t)(((buf[4] & 0x0F) << 8) | buf[5]);
    out->gesture = detect_sw_gesture(out->pressed, out->x, out->y, hw_g);
#elif defined(MICRO_TOUCH_TYPE_FT)
    uint8_t buf[5] = {0};
    esp_err_t err = micro_i2c_read_reg(s_touch_dev, FT_REG_TD_STATUS, buf, sizeof(buf));
    if (err != ESP_OK) {
        out->gesture = detect_sw_gesture(false, 0, 0, MICRO_GESTURE_NONE);
        return err;
    }
    uint8_t points = buf[0] & 0x0F;
    if (points > 0 && points <= 2) {
        out->pressed = true;
        out->x = (uint16_t)(((buf[1] & 0x0F) << 8) | buf[2]);
        out->y = (uint16_t)(((buf[3] & 0x0F) << 8) | buf[4]);
    }
    out->gesture = detect_sw_gesture(out->pressed, out->x, out->y, MICRO_GESTURE_NONE);
#elif defined(MICRO_TOUCH_TYPE_CHSC6X)
#if MICRO_PIN_TOUCH_INT >= 0
    if (micro_gpio_get(MICRO_PIN_TOUCH_INT) == 0) {
        uint8_t buf[5] = {0};
        if (i2c_master_receive(s_touch_dev, buf, sizeof(buf), 50) == ESP_OK && buf[0] != 0) {
            out->pressed = true;
            out->x = buf[2];
            out->y = buf[4];
        }
    }
#else
    uint8_t buf[5] = {0};
    if (i2c_master_receive(s_touch_dev, buf, sizeof(buf), 50) == ESP_OK && buf[0] != 0) {
        out->pressed = true;
        out->x = buf[2];
        out->y = buf[4];
    }
#endif
    out->gesture = detect_sw_gesture(out->pressed, out->x, out->y, MICRO_GESTURE_NONE);
#endif
    return ESP_OK;
}
