#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "micro_personality.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const micro_personality_state_t *personality;
    struct tm now;
    bool rtc_valid;
    uint8_t battery_percent;
    uint32_t frame_count;
    int8_t gaze_x; /* -1..1 */
    int8_t gaze_y; /* -1..1 */
} micro_ui_model_t;

/**
 * @brief Render one frame of the desktop buddy UI and flush to display.
 */
esp_err_t micro_ui_render(const micro_ui_model_t *model);

#ifdef __cplusplus
}
#endif
