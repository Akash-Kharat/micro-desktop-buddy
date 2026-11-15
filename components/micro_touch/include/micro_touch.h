#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_GESTURE_NONE = 0x00,
    MICRO_GESTURE_SWIPE_UP = 0x01,
    MICRO_GESTURE_SWIPE_DOWN = 0x02,
    MICRO_GESTURE_SWIPE_LEFT = 0x03,
    MICRO_GESTURE_SWIPE_RIGHT = 0x04,
    MICRO_GESTURE_SINGLE_CLICK = 0x05,
    MICRO_GESTURE_DOUBLE_CLICK = 0x0B,
    MICRO_GESTURE_LONG_PRESS = 0x0C,
} micro_touch_gesture_t;

typedef struct {
    bool pressed;
    uint16_t x;
    uint16_t y;
    micro_touch_gesture_t gesture;
} micro_touch_point_t;

/**
 * @brief Reset and initialize the CST816T touch controller.
 */
esp_err_t micro_touch_init(void);

/**
 * @brief Read current touch state and gesture from CST816T.
 */
esp_err_t micro_touch_read(micro_touch_point_t *out);

#ifdef __cplusplus
}
#endif
