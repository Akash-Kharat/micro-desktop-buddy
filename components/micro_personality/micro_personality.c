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
    state->energy = 85;
    state->happiness = 75;
    state->curiosity = 60;
    state->idle_sec = 0;
    state->mood_hold_sec = 0;
}

void micro_personality_handle_event(micro_personality_state_t *state, const micro_event_t *event)
{
    if (state == NULL || event == NULL) {
        return;
    }

    switch (event->type) {
    case MICRO_EVENT_TOUCH_TAP:
        state->idle_sec = 0;
        state->happiness = clamp_u8((int)state->happiness + 8);
        state->energy = clamp_u8((int)state->energy + 2);
        state->mood = MICRO_MOOD_HAPPY;
        state->mood_hold_sec = 4;
        break;

    case MICRO_EVENT_TOUCH_DOUBLE_TAP:
        state->idle_sec = 0;
        state->curiosity = clamp_u8((int)state->curiosity + 12);
        state->mood = MICRO_MOOD_CURIOUS;
        state->mood_hold_sec = 5;
        break;

    case MICRO_EVENT_TOUCH_LONG_PRESS:
        state->idle_sec = 0;
        state->happiness = clamp_u8((int)state->happiness + 15);
        state->mood = MICRO_MOOD_AFFECTIONATE;
        state->mood_hold_sec = 6;
        break;

    case MICRO_EVENT_TOUCH_SWIPE_LEFT:
    case MICRO_EVENT_TOUCH_SWIPE_RIGHT:
    case MICRO_EVENT_TOUCH_SWIPE_UP:
    case MICRO_EVENT_TOUCH_SWIPE_DOWN:
        state->idle_sec = 0;
        state->curiosity = clamp_u8((int)state->curiosity + 6);
        state->mood = MICRO_MOOD_CURIOUS;
        state->mood_hold_sec = 3;
        break;

    case MICRO_EVENT_IMU_SHAKE:
        state->idle_sec = 0;
        state->energy = clamp_u8((int)state->energy - 5);
        state->mood = MICRO_MOOD_DIZZY;
        state->mood_hold_sec = 5;
        break;

    case MICRO_EVENT_IMU_TILT:
        state->idle_sec = 0;
        if (state->mood == MICRO_MOOD_SLEEPY || state->mood == MICRO_MOOD_IDLE) {
            state->mood = MICRO_MOOD_CURIOUS;
            state->mood_hold_sec = 3;
        }
        break;

    case MICRO_EVENT_BATTERY_LOW:
        state->energy = clamp_u8((int)state->energy - 10);
        state->mood = MICRO_MOOD_SLEEPY;
        state->mood_hold_sec = 10;
        break;

    case MICRO_EVENT_TICK_1S:
        state->idle_sec++;
        if (state->mood_hold_sec > 0) {
            state->mood_hold_sec--;
            if (state->mood_hold_sec == 0) {
                state->mood = (state->energy < 25 || state->idle_sec >= 45)
                                  ? MICRO_MOOD_SLEEPY
                                  : MICRO_MOOD_IDLE;
            }
        } else if (state->idle_sec >= 45) {
            state->mood = MICRO_MOOD_SLEEPY;
            if ((state->idle_sec % 10) == 0) {
                state->energy = clamp_u8((int)state->energy + 1);
            }
        }
        break;

    default:
        break;
    }
}

const char *micro_mood_name(micro_mood_t mood)
{
    switch (mood) {
    case MICRO_MOOD_HAPPY:        return "HAPPY";
    case MICRO_MOOD_CURIOUS:      return "CURIOUS";
    case MICRO_MOOD_SLEEPY:       return "SLEEPY";
    case MICRO_MOOD_DIZZY:        return "DIZZY";
    case MICRO_MOOD_AFFECTIONATE: return "LOVED";
    case MICRO_MOOD_IDLE:
    default:                      return "CHILL";
    }
}
