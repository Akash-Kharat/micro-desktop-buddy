#pragma once

#include <stdint.h>
#include "micro_events.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_MOOD_IDLE = 0,
    MICRO_MOOD_HAPPY,
    MICRO_MOOD_CURIOUS,
    MICRO_MOOD_SLEEPY,
    MICRO_MOOD_DIZZY,
    MICRO_MOOD_AFFECTIONATE,
} micro_mood_t;

typedef struct {
    micro_mood_t mood;
    uint8_t energy;      /* 0..100 */
    uint8_t happiness;   /* 0..100 */
    uint8_t curiosity;   /* 0..100 */
    uint32_t idle_sec;
    uint32_t mood_hold_sec;
} micro_personality_state_t;

/**
 * @brief Initialize personality state to default healthy values.
 */
void micro_personality_init(micro_personality_state_t *state);

/**
 * @brief Advance personality state machine by one event.
 */
void micro_personality_handle_event(micro_personality_state_t *state, const micro_event_t *event);

/**
 * @brief Return a short label for the current mood.
 */
const char *micro_mood_name(micro_mood_t mood);

#ifdef __cplusplus
}
#endif
