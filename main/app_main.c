#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include "micro_audio.h"
#include "micro_board.h"
#include "micro_diagnostics.h"
#include "micro_display.h"
#include "micro_events.h"
#include "micro_gpio.h"
#include "micro_i2c.h"
#include "micro_imu.h"
#include "micro_net.h"
#include "micro_personality.h"
#include "micro_power.h"
#include "micro_rtc.h"
#include "micro_touch.h"
#include "micro_ui.h"

static const char *TAG = "app_main";

/* Taps closer together than this chain into a tickle (3+ taps). A double-tap waits this
 * long before feeding, in case it is the start of a tickle. */
#define TICKLE_WINDOW_MS 900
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
        *out_x = (MICRO_LCD_HEIGHT - 1) - raw_y;
        *out_y = raw_x;
        break;
    case 2: /* 180 deg */
        *out_x = (MICRO_LCD_WIDTH - 1) - raw_x;
        *out_y = (MICRO_LCD_HEIGHT - 1) - raw_y;
        break;
    case 3: /* 270 deg */
        *out_x = raw_y;
        *out_y = (MICRO_LCD_WIDTH - 1) - raw_x;
        break;
    case 0:
    default:
        *out_x = raw_x;
        *out_y = raw_y;
        break;
    }
}

static micro_touch_gesture_t map_touch_gesture(uint8_t rot, micro_touch_gesture_t g)
{
    switch (rot % 4) {
    case 1: /* 90 deg */
        switch (g) {
        case MICRO_GESTURE_SWIPE_LEFT:  return MICRO_GESTURE_SWIPE_DOWN;
        case MICRO_GESTURE_SWIPE_RIGHT: return MICRO_GESTURE_SWIPE_UP;
        case MICRO_GESTURE_SWIPE_UP:    return MICRO_GESTURE_SWIPE_LEFT;
        case MICRO_GESTURE_SWIPE_DOWN:  return MICRO_GESTURE_SWIPE_RIGHT;
        default: return g;
        }
    case 2: /* 180 deg */
        switch (g) {
        case MICRO_GESTURE_SWIPE_LEFT:  return MICRO_GESTURE_SWIPE_RIGHT;
        case MICRO_GESTURE_SWIPE_RIGHT: return MICRO_GESTURE_SWIPE_LEFT;
        case MICRO_GESTURE_SWIPE_UP:    return MICRO_GESTURE_SWIPE_DOWN;
        case MICRO_GESTURE_SWIPE_DOWN:  return MICRO_GESTURE_SWIPE_UP;
        default: return g;
        }
    case 3: /* 270 deg */
        switch (g) {
        case MICRO_GESTURE_SWIPE_LEFT:  return MICRO_GESTURE_SWIPE_UP;
        case MICRO_GESTURE_SWIPE_RIGHT: return MICRO_GESTURE_SWIPE_DOWN;
        case MICRO_GESTURE_SWIPE_UP:    return MICRO_GESTURE_SWIPE_RIGHT;
        case MICRO_GESTURE_SWIPE_DOWN:  return MICRO_GESTURE_SWIPE_LEFT;
        default: return g;
        }
    case 0:
    default:
        return g;
    }
}

static void input_poll_task(void *arg)
{
    (void)arg;
    uint32_t tick_ms = 0;
    uint32_t sub_ms = 0;
    uint32_t touch_sub_ms = 0;
    uint32_t pwr_held_ms = 0;
    micro_touch_gesture_t last_gesture = MICRO_GESTURE_NONE;
    micro_orientation_t last_orient = MICRO_ORIENT_UPRIGHT;
    uint32_t motion_cooldown_ms = 0;

#if MICRO_HAS_ENCODER
    (void)micro_gpio_config_input(MICRO_PIN_ENC_A, true, false);
    (void)micro_gpio_config_input(MICRO_PIN_ENC_B, true, false);
    uint8_t enc_state = (uint8_t)((micro_gpio_get(MICRO_PIN_ENC_A) << 1) | micro_gpio_get(MICRO_PIN_ENC_B));
    int8_t enc_accum = 0;
    static const int8_t enc_lut[16] = {
        0, -1,  1,  0,
        1,  0,  0, -1,
       -1,  0,  0,  1,
        0,  1, -1,  0
    };
#endif

    while (1) {
#if MICRO_HAS_ENCODER
        uint8_t cur_enc = (uint8_t)((micro_gpio_get(MICRO_PIN_ENC_A) << 1) | micro_gpio_get(MICRO_PIN_ENC_B));
        if (cur_enc != enc_state) {
            enc_accum += enc_lut[(enc_state << 2) | cur_enc];
            enc_state = cur_enc;
            if (enc_accum >= 2) {
                enc_accum = 0;
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_RIGHT, 0, 0);
            } else if (enc_accum <= -2) {
                enc_accum = 0;
                micro_events_post(MICRO_EVENT_TOUCH_SWIPE_LEFT, 0, 0);
            }
        }
#endif

        sub_ms += 10;
        touch_sub_ms += 10;

        /* Touch is sampled every 20 ms so the driver's debounce stays quick. */
        micro_touch_point_t tp = {0};
        bool touch_sampled = false;
        if (touch_sub_ms >= 20) {
            touch_sub_ms = 0;
            touch_sampled = true;
        }
        if (touch_sampled && micro_touch_read(&tp) == ESP_OK && tp.gesture != MICRO_GESTURE_NONE && tp.gesture != last_gesture) {
            int32_t mx = 0;
            int32_t my = 0;
            uint8_t rot = micro_display_get_rotation();
            map_touch_coords(rot, tp.x, tp.y, &mx, &my);
            micro_touch_gesture_t mg = map_touch_gesture(rot, tp.gesture);
            switch (mg) {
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
        if (touch_sampled) {
            last_gesture = tp.gesture;
        }

        if (sub_ms < 50) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        sub_ms = 0;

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

        vTaskDelay(pdMS_TO_TICKS(10));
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
    /* Characters: 0 = Owl, 3 = Neko, 1 = Neko 3D (swipe up/down on the buddy screen to switch). */
    if (buddy.memory.face_style != 0 && buddy.memory.face_style != 3 && buddy.memory.face_style != 1) {
        buddy.memory.face_style = 0;
    }

    micro_audio_set_enabled(buddy.memory.sound_enabled);
    micro_display_set_rotation(buddy.memory.rotation);
    micro_display_set_backlight(buddy.memory.brightness);
    micro_audio_play_sfx(MICRO_SFX_STARTUP);

    xTaskCreatePinnedToCore(input_poll_task, "input_poll", 4096, NULL, 5, NULL, 0);

    micro_screen_t screen = MICRO_SCREEN_BUDDY;
    bool swipe_right = false;
    uint32_t frame = 0;
    uint32_t banner_sec = 4;
    const char *custom_banner = NULL;
    int last_alarm_min = -1;
    int snooze_target_min = -1;
    bool alarm_ringing = false;
    uint32_t alarm_ring_sec = 0;
    bool low_bat_warned = false;
    bool mem_dirty = false;
    uint32_t save_sec = 0;

    uint32_t screen_idle_sec = 0;
    bool screen_dimmed = false;
    bool screen_asleep = false;
    uint32_t hydration_sec = 0;

    int64_t last_tap_ms = 0;
    uint8_t rapid_taps = 0;
    int64_t feed_due_ms = 0;   /* 0 = no feeding pending */
    uint8_t next_food = 0;
    bool tickle_anim = false;
    bool walk_anim = false;

    uint8_t play_mode = 0; /* 0=Reaction Duel, 1=Magic 8-Owl, 2=Focus, 3=Simon, 4=HighLow, 5=Blitz */
    const char *oracle_answer = NULL;
    uint16_t focus_rem_sec = 25U * 60U;
    bool focus_running = false;

    uint8_t simon_seq[16] = {0};
    uint8_t simon_len = 0;
    uint8_t simon_show_idx = 0;
    uint8_t simon_user_idx = 0;
    uint8_t simon_state = 0; /* 0=Idle, 1=Showing, 2=Input */
    uint8_t simon_lit_pad = 255;
    int64_t simon_next_step_us = 0;
    static const uint32_t simon_freqs[4] = {440, 554, 659, 880};

    uint8_t hl_cur_num = 5;
    uint8_t hl_streak = 0;
    int8_t hl_last_result = 0;

    uint8_t blitz_state = 0; /* 0=Idle, 1=Running, 2=Done */
    uint8_t blitz_rem_sec = 10;
    uint8_t blitz_cooldown_sec = 0;
    uint16_t blitz_score = 0;
    uint16_t blitz_best = 0;

    micro_game_phase_t game_phase = MICRO_GAME_IDLE;
    int64_t game_wait_until_us = 0;
    int64_t game_go_us = 0;
    uint32_t last_reaction_ms = 0;

    static const char *const oracle_answers[8] = {
        "HOO-YES!", "DEFINITELY", "ASK AGAIN", "PROBABLE",
        "HOO-NO!", "DOUBTFUL", "NAP FIRST", "TRUST GUT"
    };

    while (1) {
        struct tm now = {0};
        bool rtc_ok = (micro_rtc_get_time(&now) == ESP_OK);
        if (rtc_ok) {
            micro_personality_set_hour(&buddy, now.tm_hour);
            if (now.tm_year >= (2024 - 1900)) {
                uint16_t yday = (uint16_t)(now.tm_yday + 1);
                if (buddy.memory.last_checkin_yday != yday) {
                    if (buddy.memory.last_checkin_yday > 0U &&
                        (uint16_t)(buddy.memory.last_checkin_yday + 1U) == yday) {
                        buddy.memory.streak_days++;
                    } else {
                        buddy.memory.streak_days = 1;
                    }
                    buddy.memory.last_checkin_yday = yday;
                    buddy.memory.xp += 10;
                    mem_dirty = true;
                }
            }
            int cur_mod = now.tm_hour * 60 + now.tm_min;
            bool match_sched = (buddy.memory.alarm_enabled &&
                                now.tm_hour == buddy.memory.alarm_hour &&
                                now.tm_min == buddy.memory.alarm_min &&
                                now.tm_min != last_alarm_min);
            bool match_snooze = (snooze_target_min >= 0 && cur_mod == snooze_target_min);
            if (match_sched || match_snooze) {
                last_alarm_min = now.tm_min;
                snooze_target_min = -1;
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

        if (play_mode == 0 && game_phase == MICRO_GAME_WAITING && esp_timer_get_time() >= game_wait_until_us) {
            game_phase = MICRO_GAME_GO;
            game_go_us = esp_timer_get_time();
            micro_audio_play_sfx(MICRO_SFX_SURPRISED);
        }

        if (screen == MICRO_SCREEN_GAME && play_mode == 3 && simon_state == 1 && esp_timer_get_time() >= simon_next_step_us) {
            if (simon_lit_pad != 255U) {
                simon_lit_pad = 255U;
                simon_next_step_us = esp_timer_get_time() + 180000;
                if (simon_show_idx >= simon_len) {
                    simon_state = 2;
                    simon_user_idx = 0;
                }
            } else if (simon_show_idx < simon_len) {
                simon_lit_pad = simon_seq[simon_show_idx];
                micro_audio_play_tone(simon_freqs[simon_lit_pad], 110);
                simon_show_idx++;
                simon_next_step_us = esp_timer_get_time() + 340000;
            }
        }

        micro_event_t evt;
        if (micro_events_receive(&evt, 80) == ESP_OK) {
            bool is_wake_evt = (evt.type == MICRO_EVENT_TOUCH_TAP ||
                                evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP ||
                                evt.type == MICRO_EVENT_TOUCH_LONG_PRESS ||
                                evt.type == MICRO_EVENT_TOUCH_SWIPE_LEFT ||
                                evt.type == MICRO_EVENT_TOUCH_SWIPE_RIGHT ||
                                evt.type == MICRO_EVENT_TOUCH_SWIPE_UP ||
                                evt.type == MICRO_EVENT_TOUCH_SWIPE_DOWN ||
                                evt.type == MICRO_EVENT_IMU_SHAKE ||
                                evt.type == MICRO_EVENT_IMU_PICKUP ||
                                evt.type == MICRO_EVENT_PWR_SHORT_PRESS ||
                                evt.type == MICRO_EVENT_ALARM_TRIGGER);
            bool consume_wake_tap = false;
            if (is_wake_evt) {
                screen_idle_sec = 0;
                if (screen_asleep || screen_dimmed) {
                    micro_display_set_backlight(buddy.memory.brightness);
                    if (screen_asleep && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        consume_wake_tap = true;
                    }
                    screen_asleep = false;
                    screen_dimmed = false;
                }
            }

            bool is_char_input = (evt.type == MICRO_EVENT_TOUCH_TAP ||
                                  evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP ||
                                  evt.type == MICRO_EVENT_TOUCH_LONG_PRESS ||
                                  evt.type == MICRO_EVENT_IMU_SHAKE ||
                                  evt.type == MICRO_EVENT_IMU_PICKUP);

            if (!consume_wake_tap) {
                if (!is_char_input || screen == MICRO_SCREEN_BUDDY) {
                    micro_personality_handle_event(&buddy, &evt);
                    if (is_char_input) {
                        mem_dirty = true;
                    }
                }

                if (evt.type == MICRO_EVENT_TOUCH_SWIPE_LEFT) {
                    screen = (micro_screen_t)((screen + 1) % MICRO_SCREEN_COUNT);
                    swipe_right = false;
                    micro_audio_play_sfx(MICRO_SFX_BOOP);
                } else if (evt.type == MICRO_EVENT_TOUCH_SWIPE_RIGHT) {
                    screen = (micro_screen_t)((screen + MICRO_SCREEN_COUNT - 1) % MICRO_SCREEN_COUNT);
                    swipe_right = true;
                    micro_audio_play_sfx(MICRO_SFX_BOOP);
                } else if (screen == MICRO_SCREEN_BUDDY &&
                           (evt.type == MICRO_EVENT_TOUCH_SWIPE_UP || evt.type == MICRO_EVENT_TOUCH_SWIPE_DOWN)) {
                    /* Cycle Owl -> Neko -> Neko 3D (up) or the reverse (down). */
                    static const uint8_t order[3] = {0, 3, 1};
                    static const char *const hello[3] = {"HOO! OWL IS BACK!", "NYA~ NEKO IS HERE!", "WHOA! NEKO 3D!"};
                    int cur = 0;
                    for (int k = 0; k < 3; k++) {
                        if (order[k] == buddy.memory.face_style) {
                            cur = k;
                        }
                    }
                    cur = (evt.type == MICRO_EVENT_TOUCH_SWIPE_UP) ? (cur + 1) % 3 : (cur + 2) % 3;
                    buddy.memory.face_style = order[cur];
                    custom_banner = hello[cur];
                    banner_sec = 3;
                    mem_dirty = false;
                    memory_save(&buddy.memory);
                    micro_audio_play_sfx(MICRO_SFX_CHIRP);
                } else if (evt.type == MICRO_EVENT_PWR_SHORT_PRESS) {
                    uint8_t next_b = (buddy.memory.brightness >= 100) ? 20 : (uint8_t)(buddy.memory.brightness + 30);
                    if (next_b > 100) {
                        next_b = 100;
                    }
                    buddy.memory.brightness = next_b;
                    micro_display_set_backlight(buddy.memory.brightness);
                    mem_dirty = false;
                    memory_save(&buddy.memory);
                } else if (evt.type == MICRO_EVENT_PWR_LONG_PRESS) {
                    memory_save(&buddy.memory);
                    micro_audio_play_sfx(MICRO_SFX_SLEEPY);
                    micro_power_off();
                } else if (evt.type == MICRO_EVENT_ALARM_TRIGGER) {
                    alarm_ringing = true;
                    alarm_ring_sec = 0;
                    screen = MICRO_SCREEN_CLOCK;
                    custom_banner = "ALARM! TAP=SNOOZE HOLD=STOP";
                    banner_sec = 30;
                    micro_audio_play_sfx(MICRO_SFX_ALARM);
                } else if (evt.type == MICRO_EVENT_TICK_1S) {
                    if (banner_sec > 0) {
                        banner_sec--;
                        if (banner_sec == 0) {
                            custom_banner = NULL;
                        }
                    }
                    if (alarm_ringing) {
                        alarm_ring_sec++;
                        if (alarm_ring_sec >= 60U) {
                            alarm_ringing = false;
                        } else if ((alarm_ring_sec % 2U) == 0U) {
                            micro_audio_play_sfx(MICRO_SFX_ALARM);
                        }
                    }
                    if (!focus_running && !alarm_ringing) {
                        screen_idle_sec++;
                        /* Left alone but awake: the pet takes a little stroll every 15 s. */
                        if (screen == MICRO_SCREEN_BUDDY && buddy.mood == MICRO_MOOD_IDLE &&
                            !screen_dimmed && !screen_asleep && (screen_idle_sec % 15U) == 8U) {
                            ESP_LOGI(TAG, "WALK");
                            walk_anim = true;
                        }
                        if (screen_idle_sec == 45U && !screen_dimmed && !screen_asleep) {
                            micro_display_set_backlight(15);
                            screen_dimmed = true;
                        } else if (screen_idle_sec == 90U && !screen_asleep) {
                            micro_display_set_backlight(0);
                            screen_asleep = true;
                        }
                    } else {
                        screen_idle_sec = 0;
                    }
                    if (focus_running && focus_rem_sec > 0U) {
                        focus_rem_sec--;
                        if (focus_rem_sec == 0U) {
                            focus_running = false;
                            focus_rem_sec = 25U * 60U;
                            buddy.memory.xp += 25;
                            mem_dirty = true;
                            screen = MICRO_SCREEN_BUDDY;
                            custom_banner = "FOCUS COMPLETE! +25 XP";
                            banner_sec = 6;
                            micro_audio_play_sfx(MICRO_SFX_HAPPY);
                        }
                    }
                    if (simon_state == 2) {
                        simon_lit_pad = 255U;
                    }
                    if (blitz_state == 1) {
                        if (blitz_rem_sec > 0U) {
                            blitz_rem_sec--;
                        }
                        if (blitz_rem_sec == 0U) {
                            blitz_state = 2;
                            blitz_cooldown_sec = 2;
                            if (blitz_score > blitz_best) {
                                blitz_best = blitz_score;
                            }
                            buddy.memory.xp += 10;
                            buddy.memory.games_played++;
                            buddy.memory.games_won++;
                            mem_dirty = true;
                            micro_audio_play_sfx(MICRO_SFX_HAPPY);
                        }
                    } else if (blitz_state == 2) {
                        if (blitz_cooldown_sec > 0U) {
                            blitz_cooldown_sec--;
                        } else {
                            blitz_state = 0;
                        }
                    }
                    hydration_sec++;
                    if (hydration_sec >= 2700U) {
                        hydration_sec = 0;
                        custom_banner = "HYDRATION TIME! DRINK WATER";
                        banner_sec = 8;
                        micro_audio_play_sfx(MICRO_SFX_CHIRP);
                    }
                    save_sec++;
                    if (save_sec >= 30U) {
                        save_sec = 0;
                        if (mem_dirty) {
                            mem_dirty = false;
                            memory_save(&buddy.memory);
                        }
                    }
                } else if (screen == MICRO_SCREEN_CLOCK) {
                    if (alarm_ringing && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        int w = micro_display_get_width();
                        int h = micro_display_get_height();
                        alarm_ringing = false;
                        custom_banner = NULL;
                        banner_sec = 0;
                        if (evt.param2 >= h - 98 && evt.param1 >= (2 * w) / 3) {
                            snooze_target_min = -1;
                            micro_audio_play_sfx(MICRO_SFX_CHIRP);
                        } else {
                            int base_mod = rtc_ok ? (now.tm_hour * 60 + now.tm_min) : (buddy.memory.alarm_hour * 60 + buddy.memory.alarm_min);
                            snooze_target_min = (base_mod + 5) % 1440;
                            micro_audio_play_sfx(MICRO_SFX_BOOP);
                        }
                    } else if (alarm_ringing && evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        alarm_ringing = false;
                        snooze_target_min = -1;
                        custom_banner = NULL;
                        banner_sec = 0;
                        micro_audio_play_sfx(MICRO_SFX_CHIRP);
                    } else if (evt.type == MICRO_EVENT_TOUCH_TAP) {
                        int32_t x = evt.param1;
                        int32_t y = evt.param2;
                        int w = micro_display_get_width();
                        int h = micro_display_get_height();
                        if (y >= h - 98) {
                            if (x < w / 3) {
                                buddy.memory.alarm_hour = (uint8_t)((buddy.memory.alarm_hour + 1) % 24);
                            } else if (x < (2 * w) / 3) {
                                buddy.memory.alarm_min = (uint8_t)((buddy.memory.alarm_min + 1) % 60);
                            } else {
                                buddy.memory.alarm_enabled = !buddy.memory.alarm_enabled;
                            }
                        } else {
                            buddy.memory.alarm_enabled = !buddy.memory.alarm_enabled;
                        }
                        last_alarm_min = -1;
                        snooze_target_min = -1;
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                        mem_dirty = false;
                        memory_save(&buddy.memory);
                    } else if (evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP) {
                        buddy.memory.alarm_min = (uint8_t)((buddy.memory.alarm_min + 10) % 60);
                        last_alarm_min = -1;
                        snooze_target_min = -1;
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                        mem_dirty = false;
                        memory_save(&buddy.memory);
                    } else if (evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        if (rtc_ok) {
                            int nm = (now.tm_hour * 60 + now.tm_min + 1) % 1440;
                            buddy.memory.alarm_hour = (uint8_t)(nm / 60);
                            buddy.memory.alarm_min = (uint8_t)(nm % 60);
                        }
                        buddy.memory.alarm_enabled = true;
                        last_alarm_min = -1;
                        snooze_target_min = -1;
                        micro_audio_play_sfx(MICRO_SFX_HAPPY);
                        mem_dirty = false;
                        memory_save(&buddy.memory);
                    }
                } else if (screen == MICRO_SCREEN_GAME) {
                    if (evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP ||
                        (evt.type == MICRO_EVENT_TOUCH_TAP && evt.param2 < 56)) {
                        play_mode = (uint8_t)((play_mode + 1U) % 6U);
                        game_phase = MICRO_GAME_IDLE;
                        simon_state = 0;
                        simon_lit_pad = 255U;
                        blitz_state = 0;
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                    } else if (play_mode == 1 && (evt.type == MICRO_EVENT_TOUCH_TAP || evt.type == MICRO_EVENT_IMU_SHAKE)) {
                        oracle_answer = oracle_answers[esp_random() % 8U];
                        buddy.memory.xp += 4;
                        mem_dirty = true;
                        micro_audio_play_sfx(MICRO_SFX_CURIOUS);
                    } else if (play_mode == 2 && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        focus_running = !focus_running;
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                    } else if (play_mode == 2 && evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        focus_running = false;
                        focus_rem_sec = 25U * 60U;
                        micro_audio_play_sfx(MICRO_SFX_CHIRP);
                    } else if (play_mode == 3 && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        if (simon_state == 0) {
                            simon_len = 1;
                            simon_seq[0] = (uint8_t)(esp_random() % 4U);
                            simon_show_idx = 0;
                            simon_state = 1;
                            simon_lit_pad = 255U;
                            simon_next_step_us = esp_timer_get_time() + 300000;
                            micro_audio_play_sfx(MICRO_SFX_BOOP);
                        } else if (simon_state == 2) {
                            uint8_t pad = (uint8_t)(((evt.param2 >= (micro_display_get_height() / 2)) ? 2 : 0) +
                                                    ((evt.param1 >= (micro_display_get_width() / 2)) ? 1 : 0));
                            simon_lit_pad = pad;
                            micro_audio_play_tone(simon_freqs[pad], 90);
                            if (pad == simon_seq[simon_user_idx]) {
                                simon_user_idx++;
                                if (simon_user_idx >= simon_len) {
                                    buddy.memory.xp += 6;
                                    buddy.memory.games_won++;
                                    mem_dirty = true;
                                    if (simon_len < 16U) {
                                        simon_seq[simon_len] = (uint8_t)(esp_random() % 4U);
                                        simon_len++;
                                    }
                                    simon_show_idx = 0;
                                    simon_state = 1;
                                    simon_next_step_us = esp_timer_get_time() + 450000;
                                }
                            } else {
                                simon_state = 0;
                                simon_lit_pad = 255U;
                                buddy.memory.games_played++;
                                mem_dirty = true;
                                micro_audio_play_sfx(MICRO_SFX_SAD);
                            }
                        }
                    } else if (play_mode == 4 && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        bool guess_high = (evt.param1 >= (micro_display_get_width() / 2));
                        uint8_t next_n = (uint8_t)(1U + (esp_random() % 9U));
                        if (next_n == hl_cur_num) {
                            next_n = (uint8_t)((next_n % 9U) + 1U);
                        }
                        bool win = (guess_high && next_n > hl_cur_num) || (!guess_high && next_n < hl_cur_num);
                        hl_cur_num = next_n;
                        if (win) {
                            hl_streak++;
                            hl_last_result = 1;
                            buddy.memory.xp += 4;
                            buddy.memory.games_won++;
                            mem_dirty = true;
                            micro_audio_play_sfx(MICRO_SFX_CHIRP);
                        } else {
                            hl_streak = 0;
                            hl_last_result = -1;
                            buddy.memory.games_played++;
                            mem_dirty = true;
                            micro_audio_play_sfx(MICRO_SFX_SAD);
                        }
                    } else if (play_mode == 5 && (evt.type == MICRO_EVENT_TOUCH_TAP || evt.type == MICRO_EVENT_IMU_SHAKE)) {
                        if (blitz_state == 0) {
                            blitz_state = 1;
                            blitz_rem_sec = 10;
                            blitz_score = 1;
                            micro_audio_play_sfx(MICRO_SFX_BOOP);
                        } else if (blitz_state == 1) {
                            blitz_score += (evt.type == MICRO_EVENT_IMU_SHAKE) ? 3U : 1U;
                            micro_audio_play_tone(500U + (blitz_score % 15U) * 35U, 25);
                        }
                    } else if (play_mode == 0 && evt.type == MICRO_EVENT_TOUCH_TAP) {
                        if (game_phase == MICRO_GAME_IDLE || game_phase == MICRO_GAME_RESULT) {
                            game_phase = MICRO_GAME_WAITING;
                            int64_t delay_ms = 1200 + (int64_t)(esp_random() % 2200U);
                            game_wait_until_us = esp_timer_get_time() + delay_ms * 1000;
                        } else if (game_phase == MICRO_GAME_WAITING) {
                            game_phase = MICRO_GAME_RESULT;
                            last_reaction_ms = 9999U;
                            micro_audio_play_sfx(MICRO_SFX_SAD);
                        } else if (game_phase == MICRO_GAME_GO) {
                            last_reaction_ms = (uint32_t)((esp_timer_get_time() - game_go_us) / 1000);
                            game_phase = MICRO_GAME_RESULT;
                            buddy.memory.games_played++;
                            buddy.memory.games_won++;
                            buddy.memory.xp += 8;
                            if (buddy.memory.best_reaction_ms == 0 || last_reaction_ms < buddy.memory.best_reaction_ms) {
                                buddy.memory.best_reaction_ms = (uint16_t)last_reaction_ms;
                            }
                            micro_audio_play_sfx(MICRO_SFX_HAPPY);
                            mem_dirty = false;
                            memory_save(&buddy.memory);
                        }
                    }
                } else if (screen == MICRO_SCREEN_NET) {
                    micro_net_info_t ni;
                    micro_net_get_info(&ni);
                    if (evt.type == MICRO_EVENT_TOUCH_TAP) {
                        if (evt.param1 < (micro_display_get_width() / 2)) {
                            if (ni.ble_connected) {
                                (void)micro_net_ble_send_media_key(0x01); /* Play/Pause */
                                micro_audio_play_sfx(MICRO_SFX_BOOP);
                            } else {
                                (void)micro_net_sync_time();
                                micro_audio_play_sfx(MICRO_SFX_CHIRP);
                            }
                        } else if (ni.ble_connected) {
                            (void)micro_net_ble_disconnect();
                            micro_audio_play_sfx(MICRO_SFX_BOOP);
                        } else {
                            (void)micro_net_set_ap_enabled(!ni.ap_active);
                            micro_audio_play_sfx(MICRO_SFX_BOOP);
                        }
                    } else if (evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        (void)micro_net_set_ap_enabled(!ni.ap_active);
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                    }
                } else if (screen == MICRO_SCREEN_SETTINGS) {
                    if (evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        micro_personality_init(&buddy);
                        buddy.memory.face_style = 0;
                        micro_audio_set_enabled(buddy.memory.sound_enabled);
                        micro_display_set_rotation(buddy.memory.rotation);
                        micro_display_set_backlight(buddy.memory.brightness);
                        mem_dirty = false;
                        memory_save(&buddy.memory);
                        screen = MICRO_SCREEN_BUDDY;
                        custom_banner = "FACTORY RESET COMPLETE";
                        banner_sec = 4;
                        micro_audio_play_sfx(MICRO_SFX_STARTUP);
                    } else if (evt.type == MICRO_EVENT_TOUCH_TAP) {
                        int32_t y = evt.param2;
                        int step_y = (micro_display_get_height() < 260) ? 45 : 56;
                        if (y < (36 + step_y)) {
                            buddy.memory.theme = (uint8_t)((buddy.memory.theme + 1) % 4);
                        } else if (y < (36 + 2 * step_y)) {
                            buddy.memory.sound_enabled = !buddy.memory.sound_enabled;
                            micro_audio_set_enabled(buddy.memory.sound_enabled);
                        } else if (y < (36 + 3 * step_y)) {
                            uint8_t next_b = (buddy.memory.brightness >= 100) ? 20 : (uint8_t)(buddy.memory.brightness + 30);
                            buddy.memory.brightness = (next_b > 100) ? 100 : next_b;
                            micro_display_set_backlight(buddy.memory.brightness);
                        } else {
                            buddy.memory.rotation = (uint8_t)((buddy.memory.rotation + 1) % 4);
                            micro_display_set_rotation(buddy.memory.rotation);
                        }
                        micro_audio_play_sfx(MICRO_SFX_BOOP);
                        mem_dirty = false;
                        memory_save(&buddy.memory);
                    }
                } else if (screen == MICRO_SCREEN_BUDDY && is_char_input) {
                    if (evt.type == MICRO_EVENT_TOUCH_TAP || evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP) {
                        /* Fast taps tickle. A double-tap counts as 2 taps, and only feeds
                         * once no more taps follow (see feed_due_ms below). */
                        int64_t now_ms = esp_timer_get_time() / 1000;
                        uint8_t n = (evt.type == MICRO_EVENT_TOUCH_DOUBLE_TAP) ? 2U : 1U;
                        if ((now_ms - last_tap_ms) <= TICKLE_WINDOW_MS) {
                            rapid_taps = (uint8_t)(rapid_taps + n);
                        } else {
                            rapid_taps = n;
                        }
                        last_tap_ms = now_ms;
                        if (rapid_taps >= 3) {
                            rapid_taps = 0;
                            feed_due_ms = 0;   /* it was a tickle, not a feeding */
                            ESP_LOGI(TAG, "TICKLE");
                            tickle_anim = true;
                            custom_banner = "HEHE! TICKLISH! (+3 XP)";
                            banner_sec = 3;
                            buddy.memory.xp += 3;
                            mem_dirty = true;
                            micro_audio_play_sfx(MICRO_SFX_HAPPY);
                        } else if (n == 2U) {
                            feed_due_ms = now_ms + TICKLE_WINDOW_MS;
                        } else {
                            play_mood_sfx(buddy.mood);
                        }
                    } else if (evt.type == MICRO_EVENT_TOUCH_LONG_PRESS) {
                        custom_banner = "COZY HUG <3 (+5 XP)";
                        banner_sec = 3;
                        mem_dirty = true;
                        micro_audio_play_sfx(MICRO_SFX_HAPPY);
                    } else {
                        play_mood_sfx(buddy.mood);
                    }
                }
            }
        }

        /* A double-tap feeds only after the tickle window passes with no more taps. */
        if (feed_due_ms != 0 && (esp_timer_get_time() / 1000) >= feed_due_ms) {
            feed_due_ms = 0;
            rapid_taps = 0;
            ESP_LOGI(TAG, "FEED (food %u)", (unsigned)next_food);
            micro_personality_feed(&buddy, next_food);
            if (buddy.mood == MICRO_MOOD_DIZZY) {
                custom_banner = "SUGAR RUSH! DIZZY!";
            } else if (next_food == 1U) {
                custom_banner = "DELICIOUS FISH (+6 XP)";
            } else if (next_food == 2U) {
                custom_banner = "CRUNCH! COOKIE (+4 XP)";
            } else {
                custom_banner = "YUM! BERRY (+5 XP)";
            }
            next_food = (uint8_t)((next_food + 1U) % 3U);
            banner_sec = 3;
            mem_dirty = true;
            micro_audio_play_sfx(MICRO_SFX_CHIRP);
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
            .banner_text = (banner_sec > 0) ? (custom_banner ? custom_banner : micro_day_greeting(buddy.day_period)) : NULL,
            .game_phase = game_phase,
            .last_reaction_ms = last_reaction_ms,
            .alarm_ringing = alarm_ringing,
            .play_mode = play_mode,
            .oracle_answer = oracle_answer,
            .focus_rem_sec = focus_rem_sec,
            .focus_running = focus_running,
            .tickle_anim = tickle_anim,
            .walk_anim = walk_anim,
            .simon_state = simon_state,
            .simon_level = simon_len,
            .simon_lit_pad = simon_lit_pad,
            .hl_cur_num = hl_cur_num,
            .hl_streak = hl_streak,
            .hl_last_result = hl_last_result,
            .blitz_state = blitz_state,
            .blitz_rem_sec = blitz_rem_sec,
            .blitz_score = blitz_score,
            .blitz_best = blitz_best,
        };
        micro_ui_render(&ui_model);
        tickle_anim = false;
        walk_anim = false;
    }
}
