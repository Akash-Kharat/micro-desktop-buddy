#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include "micro_audio.h"
#include "micro_board.h"
#include "micro_diagnostics.h"
#include "micro_display.h"
#include "micro_events.h"
#include "micro_i2c.h"
#include "micro_imu.h"
#include "micro_net.h"
#include "micro_personality.h"
#include "micro_power.h"
#include "micro_rtc.h"
#include "micro_touch.h"
#include "micro_ui.h"

static const char *TAG = "app_main";
static const char *NVS_NAMESPACE = "micro_mem";
static const char *NVS_KEY_MEMORY = "companion";

static void memory_load(micro_companion_memory_t *mem)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t sz = sizeof(*mem);
    if (nvs_get_blob(h, NVS_KEY_MEMORY, mem, &sz) == ESP_OK && sz == sizeof(*mem)) {
        ESP_LOGI(TAG, "Loaded companion memory (taps=%lu, theme=%u, style=%u)",
                 (unsigned long)mem->total_taps, mem->theme, mem->face_style);
    }
    nvs_close(h);
}

static void memory_save(const micro_companion_memory_t *mem)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (nvs_set_blob(h, NVS_KEY_MEMORY, mem, sizeof(*mem)) == ESP_OK) {
        (void)nvs_commit(h);
    }
    nvs_close(h);
}

static void play_mood_sfx(micro_mood_t mood)
{
    switch (mood) {
    case MICRO_MOOD_HAPPY:
    case MICRO_MOOD_AFFECTIONATE:
        micro_audio_play_sfx(MICRO_SFX_HAPPY);
        break;
    case MICRO_MOOD_SAD:
        micro_audio_play_sfx(MICRO_SFX_SAD);
        break;
    case MICRO_MOOD_CURIOUS:
        micro_audio_play_sfx(MICRO_SFX_CURIOUS);
        break;
    case MICRO_MOOD_SURPRISED:
        micro_audio_play_sfx(MICRO_SFX_SURPRISED);
        break;
    case MICRO_MOOD_SLEEPY:
        micro_audio_play_sfx(MICRO_SFX_SLEEPY);
        break;
    case MICRO_MOOD_DIZZY:
        micro_audio_play_sfx(MICRO_SFX_DIZZY);
        break;
    default:
        micro_audio_play_sfx(MICRO_SFX_BOOP);
        break;
    }
}

static void map_touch_coords(uint8_t rot, uint16_t raw_x, uint16_t raw_y, int32_t *out_x, int32_t *out_y)
{
    switch (rot % 4) {
    case 1: /* 90 deg */
        *out_x = raw_y;
        *out_y = (MICRO_LCD_WIDTH - 1) - raw_x;
        break;
    case 2: /* 180 deg */
        *out_x = (MICRO_LCD_WIDTH - 1) - raw_x;
        *out_y = (MICRO_LCD_HEIGHT - 1) - raw_y;
        break;
    case 3: /* 270 deg */
        *out_x = (MICRO_LCD_HEIGHT - 1) - raw_y;
        *out_y = raw_x;
        break;
    case 0:
    default:
        *out_x = raw_x;
        *out_y = raw_y;
        break;
    }
}

static void input_poll_task(void *arg)
{
    (void)arg;
    uint32_t tick_ms = 0;
    uint32_t pwr_held_ms = 0;
    micro_touch_gesture_t last_gesture = MICRO_GESTURE_NONE;
    micro_orientation_t last_orient = MICRO_ORIENT_UPRIGHT;
    uint32_t motion_cooldown_ms = 0;

    while (1) {
        micro_touch_point_t tp = {0};
        if (micro_touch_read(&tp) == ESP_OK && tp.gesture != MICRO_GESTURE_NONE && tp.gesture != last_gesture) {
            int32_t mx = 0;
            int32_t my = 0;
            map_touch_coords(micro_display_get_rotation(), tp.x, tp.y, &mx, &my);
            switch (tp.gesture) {
            case MICRO_GESTURE_SINGLE_CLICK:
                micro_events_post(MICRO_EVENT_TOUCH_TAP, mx, my);
                break;
            case MICRO_GESTURE_DOUBLE_CLICK:
                micro_events_post(MICRO_EVENT_TOUCH_DOUBLE_TAP, mx, my);
                break;
            case MICRO_GESTURE_LONG_PRESS:
                micro_events_post(MICRO_EVENT_TOUCH_LONG_PRESS, mx, my);
                break;
            case MICRO_GESTURE_SWIPE_UP:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_UP, mx, my);
                break;
            case MICRO_GESTURE_SWIPE_DOWN:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_DOWN, mx, my);
                break;
            case MICRO_GESTURE_SWIPE_LEFT:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_LEFT, mx, my);
                break;
            case MICRO_GESTURE_SWIPE_RIGHT:
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_RIGHT, mx, my);
                break;
            default:
                break;
            }
        }
        last_gesture = tp.gesture;

        if (motion_cooldown_ms > 0) {
            motion_cooldown_ms -= 50;
        } else {
            micro_imu_data_t imu = {0};
            if (micro_imu_read(&imu) == ESP_OK) {
                micro_orientation_t orient = micro_imu_get_orientation(&imu);
                if (micro_imu_is_shaken(&imu, 0.85f)) {
                    micro_events_post(MICRO_EVENT_IMU_SHAKE, 0, 0);
                    motion_cooldown_ms = 800;
                } else if (micro_imu_is_picked_up(&imu)) {
                    micro_events_post(MICRO_EVENT_IMU_PICKUP, 0, 0);
                    motion_cooldown_ms = 1200;
                } else if (orient != last_orient) {
                    last_orient = orient;
                    micro_events_post(MICRO_EVENT_IMU_ORIENTATION, (int32_t)orient, 0);
                    motion_cooldown_ms = 800;
                }
            }
        }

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
    ESP_ERROR_CHECK(micro_ui_init());
    ESP_ERROR_CHECK(micro_audio_init());
    ESP_ERROR_CHECK(micro_power_init());

    (void)micro_touch_init();
    (void)micro_imu_init();
    (void)micro_rtc_init();
    (void)micro_net_init();

    micro_diag_report_t diag = {0};
    (void)micro_diagnostics_run(&diag);
    ESP_ERROR_CHECK(micro_events_init());

    micro_personality_state_t buddy;
    micro_personality_init(&buddy);
    memory_load(&buddy.memory);

    micro_audio_set_enabled(buddy.memory.sound_enabled);
    micro_display_set_rotation(buddy.memory.rotation);
    micro_display_set_backlight(buddy.memory.brightness);
    micro_audio_play_sfx(MICRO_SFX_STARTUP);

    xTaskCreatePinnedToCore(input_poll_task, "input_poll", 4096, NULL, 5, NULL, 0);

    micro_screen_t screen = MICRO_SCREEN_BUDDY;
    bool swipe_right = false;
    uint32_t frame = 0;
    uint32_t banner_sec = 4;
    int last_alarm_min = -1;
    bool low_bat_warned = false;
    uint32_t save_sec = 0;

    micro_game_phase_t game_phase = MICRO_GAME_IDLE;
    int64_t game_wait_until_us = 0;
    int64_t game_go_us = 0;
    uint32_t last_reaction_ms = 0;

    while (1) {
        struct tm now = {0};
        bool rtc_ok = (micro_rtc_get_time(&now) == ESP_OK);
        if (rtc_ok) {
            micro_personality_set_hour(&buddy, now.tm_hour);
            if (buddy.memory.alarm_enabled &&
                now.tm_hour == buddy.memory.alarm_hour &&
                now.tm_min == buddy.memory.alarm_min &&
                now.tm_min != last_alarm_min) {
                last_alarm_min = now.tm_min;
                micro_events_post(MICRO_EVENT_ALARM_TRIGGER, 0, 0);
            }
        }

        int bat_mv = 4000;
        (void)micro_power_read_battery_mv(&bat_mv);
        uint8_t bat_pct = micro_power_mv_to_percent(bat_mv);
        bool low_bat = (bat_pct <= 20);
        if (low_bat && !low_bat_warned) {
            low_bat_warned = true;
            micro_display_set_backlight(25);
            micro_events_post(MICRO_EVENT_BATTERY_LOW, bat_pct, 0);
        } else if (!low_bat) {
            low_bat_warned = false;
        }

        if (game_phase == MICRO_GAME_WAITING && esp_timer_get_time() >= game_wait_until_us) {
            game_phase = MICRO_GAME_GO;
            game_go_us = esp_timer_get_time();
            micro_audio_play_sfx(MICRO_SFX_SURPRISED);
        }

        micro_event_t evt;
        if (micro_events_receive(&evt, 80) == ESP_OK) {
            micro_personality_handle_event(&buddy, &evt);

            if (evt.type == MICRO_EVENT_TOUCH_SWIPE_LEFT) {
                screen = (micro_screen_t)((screen + 1) % MICRO_SCREEN_COUNT);
                swipe_right = false;
                micro_audio_play_sfx(MICRO_SFX_BOOP);
            } else if (evt.type == MICRO_EVENT_TOUCH_SWIPE_RIGHT) {
                screen = (micro_screen_t)((screen + MICRO_SCREEN_COUNT - 1) % MICRO_SCREEN_COUNT);
                swipe_right = true;
                micro_audio_play_sfx(MICRO_SFX_BOOP);
            } else if (evt.type == MICRO_EVENT_PWR_SHORT_PRESS) {
                uint8_t next_b = (buddy.memory.brightness >= 100) ? 20 : (uint8_t)(buddy.memory.brightness + 30);
                if (next_b > 100) {
                    next_b = 100;
                }
                buddy.memory.brightness = next_b;
                micro_display_set_backlight(buddy.memory.brightness);
                memory_save(&buddy.memory);
            } else if (evt.type == MICRO_EVENT_PWR_LONG_PRESS) {
                memory_save(&buddy.memory);
                micro_audio_play_sfx(MICRO_SFX_SLEEPY);
                micro_power_off();
            } else if (evt.type == MICRO_EVENT_ALARM_TRIGGER) {
                screen = MICRO_SCREEN_BUDDY;
                banner_sec = 6;
                micro_audio_play_sfx(MICRO_SFX_ALARM);
            } else if (evt.type == MICRO_EVENT_TICK_1S) {
                if (banner_sec > 0) {
                    banner_sec--;
                }
                save_sec++;
                if (save_sec >= 30) {
                    save_sec = 0;
                    memory_save(&buddy.memory);
                }
            } else if (screen == MICRO_SCREEN_CLOCK && evt.type == MICRO_EVENT_TOUCH_TAP) {
                buddy.memory.alarm_enabled = !buddy.memory.alarm_enabled;
                micro_audio_play_sfx(MICRO_SFX_BOOP);
                memory_save(&buddy.memory);
            } else if (screen == MICRO_SCREEN_GAME && evt.type == MICRO_EVENT_TOUCH_TAP) {
                if (game_phase == MICRO_GAME_IDLE || game_phase == MICRO_GAME_RESULT) {
                    game_phase = MICRO_GAME_WAITING;
                    int64_t delay_ms = 1200 + ((esp_timer_get_time() / 1000) % 2000);
                    game_wait_until_us = esp_timer_get_time() + delay_ms * 1000;
                } else if (game_phase == MICRO_GAME_GO) {
                    last_reaction_ms = (uint32_t)((esp_timer_get_time() - game_go_us) / 1000);
                    game_phase = MICRO_GAME_RESULT;
                    buddy.memory.games_played++;
                    buddy.memory.games_won++;
                    if (buddy.memory.best_reaction_ms == 0 || last_reaction_ms < buddy.memory.best_reaction_ms) {
                        buddy.memory.best_reaction_ms = (uint16_t)last_reaction_ms;
                    }
                    micro_audio_play_sfx(MICRO_SFX_HAPPY);
                    memory_save(&buddy.memory);
                }
            } else if (screen == MICRO_SCREEN_NET) {
                if (evt.type == MICRO_EVENT_TOUCH_TAP) {
                    micro_net_info_t ni;
                    micro_net_get_info(&ni);
                    if (ni.ble_connected) {
                        (void)micro_net_ble_disconnect();
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                    } else {
                        (void)micro_net_sync_time();
                        micro_audio_play_sfx(MICRO_SFX_CHIRP);
                    }
                } else if (evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                    micro_net_info_t ni;
                    micro_net_get_info(&ni);
                    (void)micro_net_set_ap_enabled(!ni.ap_active);
                    micro_audio_play_sfx(MICRO_SFX_BOOP);
                }
            } else if (screen == MICRO_SCREEN_SETTINGS && evt.type == MICRO_EVENT_TOUCH_TAP) {
                int32_t y = evt.param2;
                if (y < 76) {
                    buddy.memory.theme = (uint8_t)((buddy.memory.theme + 1) % 4);
                } else if (y < 112) {
                    buddy.memory.face_style = (uint8_t)((buddy.memory.face_style + 1) % 3);
                } else if (y < 148) {
                    buddy.memory.sound_enabled = !buddy.memory.sound_enabled;
                    micro_audio_set_enabled(buddy.memory.sound_enabled);
                } else if (y < 184) {
                    uint8_t next_b = (buddy.memory.brightness >= 100) ? 20 : (uint8_t)(buddy.memory.brightness + 30);
                    buddy.memory.brightness = (next_b > 100) ? 100 : next_b;
                    micro_display_set_backlight(buddy.memory.brightness);
                } else {
                    buddy.memory.rotation = (uint8_t)((buddy.memory.rotation + 1) % 4);
                    micro_display_set_rotation(buddy.memory.rotation);
                }
                micro_audio_play_sfx(MICRO_SFX_BOOP);
                memory_save(&buddy.memory);
            } else if (evt.type == MICRO_EVENT_TOUCH_TAP ||
                       evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP ||
                       evt.type == MICRO_EVENT_TOUCH_LONG_PRESS ||
                       evt.type == MICRO_EVENT_IMU_SHAKE ||
                       evt.type == MICRO_EVENT_IMU_PICKUP) {
                play_mood_sfx(buddy.mood);
            }
        }

        int8_t gaze_x = 0;
        if ((frame % 60) < 15) {
            gaze_x = -1;
        } else if ((frame % 60) >= 30 && (frame % 60) < 45) {
            gaze_x = 1;
        }

        micro_net_info_t net_info = {0};
        micro_net_get_info(&net_info);

        micro_ui_model_t ui_model = {
            .personality = &buddy,
            .net_info = &net_info,
            .screen = screen,
            .swipe_right = swipe_right,
            .now = now,
            .rtc_valid = rtc_ok,
            .battery_percent = bat_pct,
            .low_battery = low_bat,
            .frame_count = frame++,
            .gaze_x = gaze_x,
            .gaze_y = 0,
            .banner_text = (banner_sec > 0) ? micro_day_greeting(buddy.day_period) : NULL,
            .game_phase = game_phase,
            .last_reaction_ms = last_reaction_ms,
        };
        micro_ui_render(&ui_model);
    }
}
