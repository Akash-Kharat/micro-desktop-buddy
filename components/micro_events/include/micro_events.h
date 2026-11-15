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
    MICRO_EVENT_IMU_PICKUP,
    MICRO_EVENT_IMU_ORIENTATION,
    MICRO_EVENT_PWR_SHORT_PRESS,
    MICRO_EVENT_PWR_LONG_PRESS,
    MICRO_EVENT_BATTERY_LOW,
    MICRO_EVENT_ALARM_TRIGGER,
    MICRO_EVENT_TICK_1S,
} micro_event_type_t;

typedef struct {
    micro_event_type_t type;
    int32_t param1;
    int32_t param2;
} micro_event_t;

esp_err_t micro_events_init(void);
esp_err_t micro_events_post(micro_event_type_t type, int32_t param1, int32_t param2);
esp_err_t micro_events_receive(micro_event_t *out, uint32_t timeout_ms);
const char *micro_event_type_name(micro_event_type_t type);

#ifdef __cplusplus
}
#endif
