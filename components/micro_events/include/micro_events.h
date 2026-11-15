#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_EVENT_NONE = 0,
    MICRO_EVENT_TOUCH_TAP,
    MICRO_EVENT_TOUCH_DOUBLE_TAP,
    MICRO_EVENT_TOUCH_LONG_PRESS,
    MICRO_EVENT_TOUCH_SWIPE_UP,
    MICRO_EVENT_TOUCH_SWIPE_DOWN,
    MICRO_EVENT_TOUCH_SWIPE_LEFT,
    MICRO_EVENT_TOUCH_SWIPE_RIGHT,
    MICRO_EVENT_IMU_SHAKE,
    MICRO_EVENT_IMU_TILT,
    MICRO_EVENT_PWR_SHORT_PRESS,
    MICRO_EVENT_PWR_LONG_PRESS,
    MICRO_EVENT_BATTERY_LOW,
    MICRO_EVENT_TICK_1S,
} micro_event_type_t;

typedef struct {
    micro_event_type_t type;
    int32_t param1;
    int32_t param2;
} micro_event_t;

/**
 * @brief Initialize the global event bus.
 */
esp_err_t micro_events_init(void);

/**
 * @brief Post an event to the event queue.
 */
esp_err_t micro_events_post(micro_event_type_t type, int32_t param1, int32_t param2);

/**
 * @brief Receive the next event (blocks up to timeout_ms).
 */
esp_err_t micro_events_receive(micro_event_t *out, uint32_t timeout_ms);

/**
 * @brief Return a human-readable name for an event type.
 */
const char *micro_event_type_name(micro_event_type_t type);

#ifdef __cplusplus
}
#endif
