#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "micro_audio.h"
#include "micro_board.h"
#include "micro_diagnostics.h"
#include "micro_display.h"
#include "micro_events.h"
#include "micro_i2c.h"
#include "micro_imu.h"
#include "micro_personality.h"
#include "micro_power.h"
#include "micro_rtc.h"
#include "micro_touch.h"
#include "micro_ui.h"

static const char *TAG = "app_main";

static void input_poll_task(void *arg)
{
    (void)arg;
    uint32_t tick_ms = 0;
    uint32_t pwr_held_ms = 0;
    micro_touch_gesture_t last_gesture = MICRO_GESTURE_NONE;

    while (1) {
        /* Poll Touch */
        micro_touch_point_t tp = {0};
        if (micro_touch_read(&tp) == ESP_OK && tp.gesture != MICRO_GESTURE_NONE && tp.gesture != last_gesture) {
            switch (tp.gesture) {
            case MICRO_GESTURE_SINGLE_CLICK:
                micro_events_post(MICRO_EVENT_TOUCH_TAP, tp.x, tp.y);
                break;
            case MICRO_GESTURE_DOUBLE_CLICK:
                micro_events_post(MICRO_EVENT_TOUCH_DOUBLE_TAP, tp.x, tp.y);
                break;
            case MICRO_GESTURE_LONG_PRESS:
                micro_events_post(MICRO_EVENT_TOUCH_LONG_PRESS, tp.x, tp.y);
                break;
            case MICRO_GESTURE_SWIPE_UP:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_UP, tp.x, tp.y);
                break;
            case MICRO_GESTURE_SWIPE_DOWN:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_DOWN, tp.x, tp.y);
                break;
            case MICRO_GESTURE_SWIPE_LEFT:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_LEFT, tp.x, tp.y);
                break;
            case MICRO_GESTURE_SWIPE_RIGHT:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_RIGHT, tp.x, tp.y);
                break;
            default:
                break;
            }
        }
        last_gesture = tp.gesture;

        /* Poll IMU for shake */
        micro_imu_data_t imu = {0};
        if (micro_imu_read(&imu) == ESP_OK) {
            if (micro_imu_is_shaken(&imu, 0.85f)) {
                micro_events_post(MICRO_EVENT_IMU_SHAKE, 0, 0);
            }
        }

        /* Poll Power Button */
        if (micro_power_is_button_pressed()) {
            pwr_held_ms += 50;
            if (pwr_held_ms == 1500) {
                micro_events_post(MICRO_EVENT_PWR_LONG_PRESS, 0, 0);
            }
        } else {
            if (pwr_held_ms >= 50 && pwr_held_ms < 1500) {
                micro_events_post(MICRO_EVENT_PWR_SHORT_PRESS, 0, 0);
            }
            pwr_held_ms = 0;
        }

        /* 1-second heartbeat */
        tick_ms += 50;
        if (tick_ms >= 1000) {
            tick_ms = 0;
            micro_events_post(MICRO_EVENT_TICK_1S, 0, 0);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting micro desktop buddy...");

    ESP_ERROR_CHECK(micro_board_init());
    ESP_ERROR_CHECK(micro_i2c_init());
    ESP_ERROR_CHECK(micro_display_init());
    ESP_ERROR_CHECK(micro_audio_init());
    ESP_ERROR_CHECK(micro_power_init());

    /* Non-fatal if any I2C peripheral is absent/sleeping */
    (void)micro_touch_init();
    (void)micro_imu_init();
    (void)micro_rtc_init();

    micro_diag_report_t diag = {0};
    (void)micro_diagnostics_run(&diag);

    ESP_ERROR_CHECK(micro_events_init());

    micro_personality_state_t buddy;
    micro_personality_init(&buddy);

    micro_audio_play_sfx(MICRO_SFX_CHIRP);

    xTaskCreatePinnedToCore(input_poll_task, "input_poll", 4096, NULL, 5, NULL, 0);

    uint32_t frame = 0;
    bool backlight_dimmed = false;

    while (1) {
        micro_event_t evt;
        if (micro_events_receive(&evt, 100) == ESP_OK) {
            micro_personality_handle_event(&buddy, &evt);

            switch (evt.type) {
            case MICRO_EVENT_TOUCH_TAP:
                micro_audio_play_sfx(MICRO_SFX_HAPPY);
                break;
            case MICRO_EVENT_TOUCH_LONG_PRESS:
                micro_audio_play_sfx(MICRO_SFX_CHIRP);
                break;
            case MICRO_EVENT_IMU_SHAKE:
                micro_audio_play_sfx(MICRO_SFX_DIZZY);
                break;
            case MICRO_EVENT_PWR_SHORT_PRESS:
                backlight_dimmed = !backlight_dimmed;
                micro_display_set_backlight(backlight_dimmed ? 20 : 80);
                break;
            case MICRO_EVENT_PWR_LONG_PRESS:
                micro_audio_play_sfx(MICRO_SFX_SLEEPY);
                micro_power_off();
                break;
            default:
                break;
            }
        }

        struct tm now = {0};
        bool rtc_ok = (micro_rtc_get_time(&now) == ESP_OK);

        int bat_mv = 4000;
        (void)micro_power_read_battery_mv(&bat_mv);

        int8_t gaze_x = 0;
        if ((frame % 60) < 15) {
            gaze_x = -1;
        } else if ((frame % 60) >= 30 && (frame % 60) < 45) {
            gaze_x = 1;
        }

        micro_ui_model_t ui_model = {
            .personality = &buddy,
            .now = now,
            .rtc_valid = rtc_ok,
            .battery_percent = micro_power_mv_to_percent(bat_mv),
            .frame_count = frame++,
            .gaze_x = gaze_x,
            .gaze_y = 0,
        };
        micro_ui_render(&ui_model);
    }
}
