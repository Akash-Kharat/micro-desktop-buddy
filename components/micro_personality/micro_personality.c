#include "micro_personality.h"
#include <stddef.h>

static uint8_t clamp_u8(int val)
{
    if (val < 0) {
        return 0;
    }
    if (val > 100) {
        return 100;
    }
    return (uint8_t)val;
}

void micro_personality_init(micro_personality_state_t *state)
{
    if (state == NULL) {
        return;
    }
    state->mood = MICRO_MOOD_IDLE;
    state->day_period = MICRO_DAY_MORNING;
    state->energy = 85;
    state->happiness = 75;
    state->curiosity = 60;
    state->attention = 80;
    state->hunger = 80;
    state->cookies_eaten = 0;
    state->idle_sec = 0;
    state->mood_hold_sec = 0;

    state->memory.total_taps = 0;
    state->memory.total_shakes = 0;
    state->memory.total_pickups = 0;
    state->memory.total_swipes = 0;
    state->memory.games_played = 0;
    state->memory.games_won = 0;
    state->memory.best_reaction_ms = 0;
    state->memory.theme = 0;
    state->memory.face_style = 0;
    state->memory.rotation = 0;
    state->memory.brightness = 80;
    state->memory.sound_enabled = true;
    state->memory.alarm_enabled = false;
    state->memory.alarm_hour = 7;
    state->memory.alarm_min = 30;
    state->memory.xp = 0;
    state->memory.streak_days = 0;
    state->memory.last_checkin_yday = 0;
}

void micro_personality_set_hour(micro_personality_state_t *state, int hour)
{
    if (state == NULL) {
        return;
    }
    if (hour >= 6 && hour < 12) {
        state->day_period = MICRO_DAY_MORNING;
    } else if (hour >= 12 && hour < 18) {
        state->day_period = MICRO_DAY_AFTERNOON;
    } else if (hour >= 18 && hour < 22) {
        state->day_period = MICRO_DAY_EVENING;
    } else {
        state->day_period = MICRO_DAY_NIGHT;
    }
}

void micro_personality_handle_event(micro_personality_state_t *state, const micro_event_t *event)
{
    if (state == NULL || event == NULL) {
        return;
    }

    switch (event->type) {
    case MICRO_EVENT_TOUCH_TAP:
        state->idle_sec = 0;
        state->memory.total_taps++;
        micro_personality_add_xp(state, 2);
        state->attention = clamp_u8((int)state->attention + 12);
        if (state->mood == MICRO_MOOD_SLEEPY) {
            state->mood = MICRO_MOOD_SURPRISED;
            state->mood_hold_sec = 3;
        } else if (state->mood == MICRO_MOOD_SAD) {
            state->happiness = clamp_u8((int)state->happiness + 12);
            state->mood = MICRO_MOOD_CURIOUS;
            state->mood_hold_sec = 3;
        } else {
            state->happiness = clamp_u8((int)state->happiness + 8);
            state->energy = clamp_u8((int)state->energy + 2);
            state->mood = MICRO_MOOD_HAPPY;
            state->mood_hold_sec = 4;
        }
        break;

    case MICRO_EVENT_TOUCH_DOUBLE_TAP:
        state->idle_sec = 0;
        state->memory.total_taps += 2;
        micro_personality_add_xp(state, 3);
        state->curiosity = clamp_u8((int)state->curiosity + 12);
        state->attention = clamp_u8((int)state->attention + 10);
        state->mood = MICRO_MOOD_CURIOUS;
        state->mood_hold_sec = 5;
        break;

    case MICRO_EVENT_TOUCH_LONG_PRESS:
        state->idle_sec = 0;
        micro_personality_add_xp(state, 5);
        state->happiness = clamp_u8((int)state->happiness + 15);
        state->attention = clamp_u8((int)state->attention + 15);
        state->mood = MICRO_MOOD_AFFECTIONATE;
        state->mood_hold_sec = 6;
        break;

    case MICRO_EVENT_TOUCH_SWIPE_LEFT:
    case MICRO_EVENT_TOUCH_SWIPE_RIGHT:
    case MICRO_EVENT_TOUCH_SWIPE_UP:
    case MICRO_EVENT_TOUCH_SWIPE_DOWN:
        state->idle_sec = 0;
        state->memory.total_swipes++;
        state->curiosity = clamp_u8((int)state->curiosity + 5);
        break;

    case MICRO_EVENT_IMU_SHAKE:
        state->idle_sec = 0;
        state->memory.total_shakes++;
        state->energy = clamp_u8((int)state->energy - 6);
        state->happiness = clamp_u8((int)state->happiness - 4);
        state->mood = MICRO_MOOD_DIZZY;
        state->mood_hold_sec = 5;
        break;

    case MICRO_EVENT_IMU_PICKUP:
        state->idle_sec = 0;
        state->memory.total_pickups++;
        state->attention = clamp_u8((int)state->attention + 10);
        if (state->mood != MICRO_MOOD_DIZZY) {
            state->mood = MICRO_MOOD_SURPRISED;
            state->mood_hold_sec = 3;
        }
        break;

    case MICRO_EVENT_IMU_ORIENTATION:
        state->idle_sec = 0;
        state->curiosity = clamp_u8((int)state->curiosity + 4);
        if (state->mood == MICRO_MOOD_IDLE || state->mood == MICRO_MOOD_SLEEPY) {
            state->mood = MICRO_MOOD_CURIOUS;
            state->mood_hold_sec = 3;
        }
        break;

    case MICRO_EVENT_BATTERY_LOW:
        state->energy = clamp_u8((int)state->energy - 10);
        state->mood = (state->happiness < 40) ? MICRO_MOOD_SAD : MICRO_MOOD_SLEEPY;
        state->mood_hold_sec = 10;
        break;

    case MICRO_EVENT_ALARM_TRIGGER:
        state->idle_sec = 0;
        state->mood = MICRO_MOOD_SURPRISED;
        state->mood_hold_sec = 8;
        break;

    case MICRO_EVENT_TICK_1S: {
        state->idle_sec++;
        /* Owls are drowsiness-prone in the morning and livelier at night */
        uint32_t sleep_thresh = (state->day_period == MICRO_DAY_MORNING) ? 25U : 50U;

        /* Gradual attention, happiness & hunger decay when ignored */
        if ((state->idle_sec % 15U) == 0U) {
            state->attention = clamp_u8((int)state->attention - 2);
            if (state->idle_sec >= 60U) {
                state->happiness = clamp_u8((int)state->happiness - 2);
            }
        }
        if ((state->idle_sec % 30U) == 0U) {
            state->hunger = clamp_u8((int)state->hunger - 1);
        }

        if (state->mood_hold_sec > 0) {
            state->mood_hold_sec--;
            if (state->mood_hold_sec == 0) {
                if (state->happiness < 35 || state->hunger < 25) {
                    state->mood = MICRO_MOOD_SAD;
                } else if (state->energy < 25 || state->idle_sec >= sleep_thresh) {
                    state->mood = MICRO_MOOD_SLEEPY;
                } else {
                    state->mood = MICRO_MOOD_IDLE;
                }
            }
        } else {
            if (state->happiness < 35 || state->hunger < 25) {
                state->mood = MICRO_MOOD_SAD;
            } else if (state->idle_sec >= sleep_thresh || state->energy < 25) {
                state->mood = MICRO_MOOD_SLEEPY;
                if ((state->idle_sec % 10U) == 0U) {
                    state->energy = clamp_u8((int)state->energy + 1);
                }
            } else if (state->idle_sec > 10U && (state->idle_sec % 17U) == 0U) {
                /* Idle intelligence: occasional curious look-around */
                state->mood = MICRO_MOOD_CURIOUS;
                state->mood_hold_sec = 3;
            }
        }
        break;
    }

    default:
        break;
    }
}

void micro_personality_feed(micro_personality_state_t *state, uint8_t food_type)
{
    if (state == NULL) {
        return;
    }
    state->idle_sec = 0;
    if (food_type == 1U) {
        state->hunger = clamp_u8((int)state->hunger + 35);
        state->energy = clamp_u8((int)state->energy + 15);
        micro_personality_add_xp(state, 6);
        state->cookies_eaten = 0;
        state->mood = MICRO_MOOD_AFFECTIONATE;
        state->mood_hold_sec = 5;
    } else if (food_type == 2U) {
        state->hunger = clamp_u8((int)state->hunger + 10);
        state->happiness = clamp_u8((int)state->happiness + 18);
        micro_personality_add_xp(state, 4);
        state->cookies_eaten++;
        if (state->cookies_eaten >= 3U) {
            state->mood = MICRO_MOOD_DIZZY;
            state->mood_hold_sec = 6;
            state->cookies_eaten = 0;
        } else {
            state->mood = MICRO_MOOD_HAPPY;
            state->mood_hold_sec = 4;
        }
    } else {
        state->hunger = clamp_u8((int)state->hunger + 20);
        state->energy = clamp_u8((int)state->energy + 8);
        micro_personality_add_xp(state, 5);
        state->cookies_eaten = 0;
        state->mood = MICRO_MOOD_HAPPY;
        state->mood_hold_sec = 4;
    }
}

/* XP needed to reach a level grows with the level: L2 at 25, L5 at 250, L10 at 1125,
 * L20 at 4750, L30 at 10875 -- each level takes a little longer than the last. */
static uint32_t xp_for_level(uint32_t level)
{
    return 25U * level * (level - 1U) / 2U;
}

void micro_personality_add_xp(micro_personality_state_t *state, uint16_t amount)
{
    if (state == NULL) {
        return;
    }
    uint32_t xp = (uint32_t)state->memory.xp + amount;
    state->memory.xp = (uint16_t)(xp > 0xFFFFU ? 0xFFFFU : xp);   /* saturate, never wrap */
}

uint16_t micro_personality_get_level(const micro_personality_state_t *state)
{
    if (state == NULL) {
        return 1;
    }
    uint32_t level = 1;
    while (xp_for_level(level + 1U) <= state->memory.xp) {
        level++;
    }
    return (uint16_t)level;
}

uint8_t micro_personality_get_stage(const micro_personality_state_t *state)
{
    uint16_t level = micro_personality_get_level(state);
    if (level >= 30U) {
        return 3;
    }
    if (level >= 15U) {
        return 2;
    }
    if (level >= 5U) {
        return 1;
    }
    return 0;
}

const char *micro_personality_stage_name(uint8_t stage)
{
    switch (stage) {
    case 1:  return "NEKO";
    case 2:  return "SCHOLAR";
    case 3:  return "MASTER";
    case 0:
    default: return "KITTEN";
    }
}

const char *micro_mood_name(micro_mood_t mood)
{
    switch (mood) {
    case MICRO_MOOD_HAPPY:        return "HAPPY";
    case MICRO_MOOD_SAD:          return "SAD";
    case MICRO_MOOD_CURIOUS:      return "CURIOUS";
    case MICRO_MOOD_SLEEPY:       return "SLEEPY";
    case MICRO_MOOD_SURPRISED:    return "SURPRISED";
    case MICRO_MOOD_DIZZY:        return "DIZZY";
    case MICRO_MOOD_AFFECTIONATE: return "LOVED";
    case MICRO_MOOD_IDLE:
    default:                      return "CHILL";
    }
}

const char *micro_day_greeting(micro_day_period_t period)
{
    switch (period) {
    case MICRO_DAY_MORNING:   return "GOOD MORNING";
    case MICRO_DAY_AFTERNOON: return "GOOD AFTERNOON";
    case MICRO_DAY_EVENING:   return "GOOD EVENING";
    case MICRO_DAY_NIGHT:
    default:                  return "SLEEPY NIGHT";
    }
}
