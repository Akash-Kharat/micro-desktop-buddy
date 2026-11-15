#include "unity.h"
#include "micro_events.h"

TEST_CASE("events post and receive preserves payload", "[events]")
{
    TEST_ASSERT_EQUAL(ESP_OK, micro_events_init());
    TEST_ASSERT_EQUAL(ESP_OK, micro_events_post(MICRO_EVENT_TOUCH_TAP, 120, 140));

    micro_event_t out = {0};
    TEST_ASSERT_EQUAL(ESP_OK, micro_events_receive(&out, 50));
    TEST_ASSERT_EQUAL(MICRO_EVENT_TOUCH_TAP, out.type);
    TEST_ASSERT_EQUAL_INT32(120, out.param1);
    TEST_ASSERT_EQUAL_INT32(140, out.param2);
}
