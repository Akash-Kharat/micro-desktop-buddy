#include "unity.h"
#include "micro_personality.h"

TEST_CASE("personality initializes to IDLE with healthy stats", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    TEST_ASSERT_EQUAL(MICRO_MOOD_IDLE, state.mood);
    TEST_ASSERT_EQUAL_UINT8(85, state.energy);
    TEST_ASSERT_EQUAL_UINT8(75, state.happiness);
    TEST_ASSERT_EQUAL_UINT8(60, state.curiosity);
}

TEST_CASE("tap makes buddy HAPPY and boosts happiness", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    micro_event_t evt = { .type = MICRO_EVENT_TOUCH_TAP };
    micro_personality_handle_event(&state, &evt);

    TEST_ASSERT_EQUAL(MICRO_MOOD_HAPPY, state.mood);
    TEST_ASSERT_GREATER_THAN(75, state.happiness);
}

TEST_CASE("shake makes buddy DIZZY and reduces energy", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    micro_event_t evt = { .type = MICRO_EVENT_IMU_SHAKE };
    micro_personality_handle_event(&state, &evt);

    TEST_ASSERT_EQUAL(MICRO_MOOD_DIZZY, state.mood);
    TEST_ASSERT_LESS_THAN(85, state.energy);
}

TEST_CASE("long idle transitions buddy to SLEEPY", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    micro_event_t tick = { .type = MICRO_EVENT_TICK_1S };
    for (int i = 0; i < 45; i++) {
        micro_personality_handle_event(&state, &tick);
    }

    TEST_ASSERT_EQUAL(MICRO_MOOD_SLEEPY, state.mood);
}
