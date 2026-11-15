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

TEST_CASE("tap makes buddy HAPPY and increments memory taps", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    micro_event_t evt = { .type = MICRO_EVENT_TOUCH_TAP };
    micro_personality_handle_event(&state, &evt);

    TEST_ASSERT_EQUAL(MICRO_MOOD_HAPPY, state.mood);
    TEST_ASSERT_GREATER_THAN(75, state.happiness);
    TEST_ASSERT_EQUAL_UINT32(1, state.memory.total_taps);
}

TEST_CASE("pickup makes buddy SURPRISED", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);

    micro_event_t evt = { .type = MICRO_EVENT_IMU_PICKUP };
    micro_personality_handle_event(&state, &evt);

    TEST_ASSERT_EQUAL(MICRO_MOOD_SURPRISED, state.mood);
    TEST_ASSERT_EQUAL_UINT32(1, state.memory.total_pickups);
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

TEST_CASE("prolonged neglect lowers happiness and leads to SAD", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);
    state.happiness = 36;

    micro_event_t tick = { .type = MICRO_EVENT_TICK_1S };
    for (int i = 0; i < 65; i++) {
        micro_personality_handle_event(&state, &tick);
    }

    TEST_ASSERT_EQUAL(MICRO_MOOD_SAD, state.mood);
}

TEST_CASE("night routine transitions to SLEEPY faster on inactivity", "[personality]")
{
    micro_personality_state_t state;
    micro_personality_init(&state);
    micro_personality_set_hour(&state, 23);

    micro_event_t tick = { .type = MICRO_EVENT_TICK_1S };
    for (int i = 0; i < 20; i++) {
        micro_personality_handle_event(&state, &tick);
    }

    TEST_ASSERT_EQUAL(MICRO_MOOD_SLEEPY, state.mood);
}
