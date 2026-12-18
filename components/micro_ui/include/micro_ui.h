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
    bool alarm_ringing;
    uint8_t play_mode;          /* 0=Duel, 1=Magic 8-Owl, 2=Focus */
    const char *oracle_answer;
    uint16_t focus_rem_sec;
    bool focus_running;
    bool tickle_anim;
    bool walk_anim;             /* one-shot: stroll left and right */
    /* Simon Says (play_mode == 3) */
    uint8_t simon_state;        /* 0=Idle/Over, 1=Watch, 2=Your Turn */
    uint8_t simon_level;
    uint8_t simon_lit_pad;      /* 0..3 active pad, 255=none */
    /* Lucky Owl High-Low (play_mode == 4) */
    uint8_t hl_cur_num;         /* 1..9 */
    uint8_t hl_streak;
    int8_t hl_last_result;      /* 0=ready, 1=correct, -1=wrong */
    /* 10s Tap Blitz (play_mode == 5) */
    uint8_t blitz_state;        /* 0=Idle, 1=Running, 2=Done */
    uint8_t blitz_rem_sec;
    uint16_t blitz_score;
    uint16_t blitz_best;
} micro_ui_model_t;

esp_err_t micro_ui_init(void);
esp_err_t micro_ui_render(const micro_ui_model_t *model);

#ifdef __cplusplus
}
#endif
