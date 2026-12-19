#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "micro_events.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_MOOD_IDLE = 0,
    MICRO_MOOD_HAPPY,
    MICRO_MOOD_SAD,
    MICRO_MOOD_CURIOUS,
    MICRO_MOOD_SLEEPY,
    MICRO_MOOD_SURPRISED,
    MICRO_MOOD_DIZZY,
    MICRO_MOOD_AFFECTIONATE,
} micro_mood_t;

typedef enum {
    MICRO_DAY_MORNING = 0,   /* 06:00 - 11:59 */
    MICRO_DAY_AFTERNOON,     /* 12:00 - 17:59 */
    MICRO_DAY_EVENING,       /* 18:00 - 21:59 */
    MICRO_DAY_NIGHT,         /* 22:00 - 05:59 */
} micro_day_period_t;

typedef struct {
    uint32_t total_taps;
    uint32_t total_shakes;
    uint32_t total_pickups;
    uint32_t total_swipes;
    uint32_t games_played;
    uint32_t games_won;
    uint16_t best_reaction_ms;
    uint8_t theme;          /* 0=Cyan, 1=Amber, 2=Coral, 3=Mint */
    uint8_t face_style;     /* 0=Classic, 1=Kawaii, 2=Cyber */
    uint8_t rotation;       /* 0=0, 1=90, 2=180, 3=270 */
    uint8_t brightness;     /* 20..100 */
    bool sound_enabled;
    bool alarm_enabled;
    uint8_t alarm_hour;
    uint8_t alarm_min;
    uint16_t xp;
    uint16_t streak_days;
    uint16_t last_checkin_yday;
} micro_companion_memory_t;

typedef struct {
    micro_mood_t mood;
    micro_day_period_t day_period;
    uint8_t energy;         /* 0..100 */
    uint8_t happiness;      /* 0..100 */
    uint8_t curiosity;      /* 0..100 */
    uint8_t attention;      /* 0..100 */
    uint8_t hunger;         /* 0..100 */
    uint8_t cookies_eaten;  /* 0..10 */
    uint32_t idle_sec;
    uint32_t mood_hold_sec;
    micro_companion_memory_t memory;
} micro_personality_state_t;

void micro_personality_init(micro_personality_state_t *state);
void micro_personality_set_hour(micro_personality_state_t *state, int hour);
void micro_personality_handle_event(micro_personality_state_t *state, const micro_event_t *event);
void micro_personality_feed(micro_personality_state_t *state, uint8_t food_type);
void micro_personality_add_xp(micro_personality_state_t *state, uint16_t amount);
uint16_t micro_personality_get_level(const micro_personality_state_t *state);
uint8_t micro_personality_get_stage(const micro_personality_state_t *state);
const char *micro_personality_stage_name(uint8_t stage);
const char *micro_mood_name(micro_mood_t mood);
const char *micro_day_greeting(micro_day_period_t period);

#ifdef __cplusplus
}
#endif
