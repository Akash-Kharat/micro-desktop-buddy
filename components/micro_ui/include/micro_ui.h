#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "micro_net.h"
#include "micro_personality.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_SCREEN_BUDDY = 0,
    MICRO_SCREEN_CLOCK,
    MICRO_SCREEN_STATS,
    MICRO_SCREEN_GAME,
    MICRO_SCREEN_NET,
    MICRO_SCREEN_SETTINGS,
    MICRO_SCREEN_COUNT
} micro_screen_t;

typedef enum {
    MICRO_GAME_IDLE = 0,
    MICRO_GAME_WAITING,
    MICRO_GAME_GO,
    MICRO_GAME_RESULT,
} micro_game_phase_t;

typedef struct {
    const micro_personality_state_t *personality;
    const micro_net_info_t *net_info;
    micro_screen_t screen;
    bool swipe_right;
    struct tm now;
    bool rtc_valid;
    uint8_t battery_percent;
    bool low_battery;
    uint32_t frame_count;
    int8_t gaze_x;
    int8_t gaze_y;
    const char *banner_text;
    micro_game_phase_t game_phase;
    uint32_t last_reaction_ms;
} micro_ui_model_t;

esp_err_t micro_ui_init(void);
esp_err_t micro_ui_render(const micro_ui_model_t *model);

#ifdef __cplusplus
}
#endif
