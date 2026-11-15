#include "micro_events.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static QueueHandle_t s_event_queue = NULL;

esp_err_t micro_events_init(void)
{
    if (s_event_queue != NULL) {
        return ESP_OK;
    }
    s_event_queue = xQueueCreate(32, sizeof(micro_event_t));
    return (s_event_queue != NULL) ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t micro_events_post(micro_event_type_t type, int32_t param1, int32_t param2)
{
    if (s_event_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    micro_event_t evt = {
        .type = type,
        .param1 = param1,
        .param2 = param2,
    };
    return (xQueueSend(s_event_queue, &evt, 0) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t micro_events_receive(micro_event_t *out, uint32_t timeout_ms)
{
    if (s_event_queue == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    TickType_t ticks = (timeout_ms == UINT32_MAX) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return (xQueueReceive(s_event_queue, out, ticks) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

const char *micro_event_type_name(micro_event_type_t type)
{
    switch (type) {
    case MICRO_EVENT_TOUCH_TAP:         return "TOUCH_TAP";
    case MICRO_EVENT_TOUCH_DOUBLE_TAP:  return "TOUCH_DOUBLE_TAP";
    case MICRO_EVENT_TOUCH_LONG_PRESS:  return "TOUCH_LONG_PRESS";
    case MICRO_EVENT_TOUCH_SWIPE_UP:    return "TOUCH_SWIPE_UP";
    case MICRO_EVENT_TOUCH_SWIPE_DOWN:  return "TOUCH_SWIPE_DOWN";
    case MICRO_EVENT_TOUCH_SWIPE_LEFT:  return "TOUCH_SWIPE_LEFT";
    case MICRO_EVENT_TOUCH_SWIPE_RIGHT: return "TOUCH_SWIPE_RIGHT";
    case MICRO_EVENT_IMU_SHAKE:         return "IMU_SHAKE";
    case MICRO_EVENT_IMU_PICKUP:        return "IMU_PICKUP";
    case MICRO_EVENT_IMU_ORIENTATION:   return "IMU_ORIENTATION";
    case MICRO_EVENT_PWR_SHORT_PRESS:   return "PWR_SHORT_PRESS";
    case MICRO_EVENT_PWR_LONG_PRESS:    return "PWR_LONG_PRESS";
    case MICRO_EVENT_BATTERY_LOW:       return "BATTERY_LOW";
    case MICRO_EVENT_ALARM_TRIGGER:     return "ALARM_TRIGGER";
    case MICRO_EVENT_TICK_1S:           return "TICK_1S";
    case MICRO_EVENT_NONE:
    default:                            return "NONE";
    }
}
