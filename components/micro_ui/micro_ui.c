#include "micro_ui.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "micro_display.h"
#include <stdio.h>

static bool s_ui_ready = false;
static micro_screen_t s_cur_screen = MICRO_SCREEN_BUDDY;
static micro_mood_t s_last_mood = MICRO_MOOD_IDLE;
static uint8_t s_last_theme = 255;
static uint8_t s_last_style = 255;
static int8_t s_last_gaze_x = 0;

/* Screens */
static lv_obj_t *s_screens[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_time[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_mood[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_bat[MICRO_SCREEN_COUNT];

/* Buddy widgets */
static lv_obj_t *s_eye_l, *s_eye_r;
static lv_obj_t *s_pupil_l, *s_pupil_r;
static lv_obj_t *s_cheek_l, *s_cheek_r;
static lv_obj_t *s_mouth;
static lv_obj_t *s_zzz_lbl;
static lv_obj_t *s_tear;
static lv_obj_t *s_banner_lbl;
static lv_obj_t *s_bar_energy, *s_bar_happy;

/* Clock widgets */
static lv_obj_t *s_clk_greet, *s_clk_time, *s_clk_date, *s_clk_alarm;

/* Stats widgets */
static lv_obj_t *s_stat_bars[3];
static lv_obj_t *s_stat_counts;

/* Game widgets */
static lv_obj_t *s_game_card, *s_game_lbl, *s_game_best;

/* Net widgets */
static lv_obj_t *s_net_wifi, *s_net_ip, *s_net_ntp, *s_net_bt, *s_net_mac;

/* Settings widgets */
static lv_obj_t *s_set_rows[5];

static lv_color_t theme_color(uint8_t theme)
{
    switch (theme % 4) {
    case 1:  return lv_color_hex(0xFFBE46); /* Amber */
    case 2:  return lv_color_hex(0xFF7896); /* Coral */
    case 3:  return lv_color_hex(0x64EBA5); /* Mint */
    case 0:
    default: return lv_color_hex(0x5AE1FF); /* Cyan */
    }
}

static void anim_h_cb(void *var, int32_t v) { lv_obj_set_height((lv_obj_t *)var, v); }
static void anim_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }
static void anim_x_cb(void *var, int32_t v) { lv_obj_set_x((lv_obj_t *)var, v); }
static void anim_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, 0); }

static void start_anim(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t start, int32_t end,
                       uint32_t time_ms, uint32_t playback_ms, uint32_t repeat_cnt, lv_anim_path_cb_t path)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, start, end);
    lv_anim_set_duration(&a, time_ms);
    lv_anim_set_playback_duration(&a, playback_ms);
    lv_anim_set_repeat_count(&a, repeat_cnt);
    lv_anim_set_path_cb(&a, path ? path : lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

static void blink_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (s_cur_screen != MICRO_SCREEN_BUDDY) {
        return;
    }
    if (s_last_mood == MICRO_MOOD_SLEEPY || s_last_mood == MICRO_MOOD_DIZZY) {
        return;
    }
    int32_t cur_h = lv_obj_get_height(s_eye_l);
    if (cur_h > 16) {
        start_anim(s_eye_l, anim_h_cb, cur_h, 4, 90, 90, 0, lv_anim_path_ease_in_out);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 4, 90, 90, 0, lv_anim_path_ease_in_out);
    }
}

static lv_obj_t *create_base_screen(int idx)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0E121B), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, lv_pct(100), 32);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x181F2E), 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_hor(hdr, 10, 0);
    lv_obj_remove_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    s_hdr_time[idx] = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_time[idx], &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_hdr_time[idx], lv_color_hex(0xDCE6F5), 0);
    lv_obj_align(s_hdr_time[idx], LV_ALIGN_LEFT_MID, 0, 0);

    s_hdr_mood[idx] = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_mood[idx], &lv_font_montserrat_14, 0);
    lv_obj_align(s_hdr_mood[idx], LV_ALIGN_CENTER, 0, 0);

    s_hdr_bat[idx] = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_bat[idx], &lv_font_montserrat_14, 0);
    lv_obj_align(s_hdr_bat[idx], LV_ALIGN_RIGHT_MID, 0, 0);

    return scr;
}

static lv_obj_t *make_eye(lv_obj_t *parent, int x_ofs, lv_obj_t **out_pupil)
{
    lv_obj_t *eye = lv_obj_create(parent);
    lv_obj_set_size(eye, 54, 58);
    lv_obj_align(eye, LV_ALIGN_CENTER, x_ofs, -16);
    lv_obj_set_style_border_width(eye, 0, 0);
    lv_obj_set_style_radius(eye, 18, 0);
    lv_obj_set_style_pad_all(eye, 0, 0);
    lv_obj_remove_flag(eye, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *pupil = lv_obj_create(eye);
    lv_obj_set_size(pupil, 20, 20);
    lv_obj_center(pupil);
    lv_obj_set_style_bg_color(pupil, lv_color_hex(0x121A28), 0);
    lv_obj_set_style_border_width(pupil, 0, 0);
    lv_obj_set_style_radius(pupil, LV_RADIUS_CIRCLE, 0);
    lv_obj_remove_flag(pupil, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *glint = lv_obj_create(pupil);
    lv_obj_set_size(glint, 7, 7);
    lv_obj_align(glint, LV_ALIGN_TOP_LEFT, 3, 3);
    lv_obj_set_style_bg_color(glint, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(glint, 0, 0);
    lv_obj_set_style_radius(glint, LV_RADIUS_CIRCLE, 0);

    *out_pupil = pupil;
    return eye;
}

static void build_buddy_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_BUDDY];

    s_banner_lbl = lv_label_create(scr);
    lv_obj_set_style_text_font(s_banner_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_banner_lbl, lv_color_hex(0xFFE68C), 0);
    lv_obj_align(s_banner_lbl, LV_ALIGN_TOP_MID, 0, 38);

    s_eye_l = make_eye(scr, -46, &s_pupil_l);
    s_eye_r = make_eye(scr, 46, &s_pupil_r);

    s_cheek_l = lv_obj_create(scr);
    lv_obj_set_size(s_cheek_l, 22, 10);
    lv_obj_align(s_cheek_l, LV_ALIGN_CENTER, -58, 22);
    lv_obj_set_style_bg_color(s_cheek_l, lv_color_hex(0xFF6E8C), 0);
    lv_obj_set_style_border_width(s_cheek_l, 0, 0);
    lv_obj_set_style_radius(s_cheek_l, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_opa(s_cheek_l, LV_OPA_0, 0);

    s_cheek_r = lv_obj_create(scr);
    lv_obj_set_size(s_cheek_r, 22, 10);
    lv_obj_align(s_cheek_r, LV_ALIGN_CENTER, 58, 22);
    lv_obj_set_style_bg_color(s_cheek_r, lv_color_hex(0xFF6E8C), 0);
    lv_obj_set_style_border_width(s_cheek_r, 0, 0);
    lv_obj_set_style_radius(s_cheek_r, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_opa(s_cheek_r, LV_OPA_0, 0);

    s_mouth = lv_obj_create(scr);
    lv_obj_set_size(s_mouth, 32, 8);
    lv_obj_align(s_mouth, LV_ALIGN_CENTER, 0, 42);
    lv_obj_set_style_border_width(s_mouth, 0, 0);
    lv_obj_set_style_radius(s_mouth, LV_RADIUS_CIRCLE, 0);

    s_zzz_lbl = lv_label_create(scr);
    lv_label_set_text(s_zzz_lbl, "Zzz");
    lv_obj_set_style_text_font(s_zzz_lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_zzz_lbl, lv_color_hex(0x7896D2), 0);
    lv_obj_align(s_zzz_lbl, LV_ALIGN_CENTER, 72, -52);
    lv_obj_add_flag(s_zzz_lbl, LV_OBJ_FLAG_HIDDEN);

    s_tear = lv_obj_create(scr);
    lv_obj_set_size(s_tear, 8, 12);
    lv_obj_align(s_tear, LV_ALIGN_CENTER, -56, 20);
    lv_obj_set_style_bg_color(s_tear, lv_color_hex(0x78C8FF), 0);
    lv_obj_set_style_border_width(s_tear, 0, 0);
    lv_obj_set_style_radius(s_tear, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_flag(s_tear, LV_OBJ_FLAG_HIDDEN);

    s_bar_energy = lv_bar_create(scr);
    lv_obj_set_size(s_bar_energy, lv_pct(80), 8);
    lv_obj_align(s_bar_energy, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_bar_set_range(s_bar_energy, 0, 100);
    lv_obj_set_style_bg_color(s_bar_energy, lv_color_hex(0x181F2E), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar_energy, lv_color_hex(0x50DC8C), LV_PART_INDICATOR);

    s_bar_happy = lv_bar_create(scr);
    lv_obj_set_size(s_bar_happy, lv_pct(80), 8);
    lv_obj_align(s_bar_happy, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_bar_set_range(s_bar_happy, 0, 100);
    lv_obj_set_style_bg_color(s_bar_happy, lv_color_hex(0x181F2E), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar_happy, lv_color_hex(0xFF96BE), LV_PART_INDICATOR);
}

static void build_clock_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_CLOCK];

    s_clk_greet = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_greet, &lv_font_montserrat_14, 0);
    lv_obj_align(s_clk_greet, LV_ALIGN_TOP_MID, 0, 46);

    s_clk_time = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_time, &lv_font_montserrat_40, 0);
    lv_obj_set_style_text_color(s_clk_time, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_clk_time, LV_ALIGN_CENTER, 0, -18);

    s_clk_date = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_date, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_clk_date, lv_color_hex(0xB8C7E0), 0);
    lv_obj_align(s_clk_date, LV_ALIGN_CENTER, 0, 26);

    s_clk_alarm = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_alarm, &lv_font_montserrat_14, 0);
    lv_obj_align(s_clk_alarm, LV_ALIGN_BOTTOM_MID, 0, -24);
}

static void build_stats_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_STATS];
    static const char *names[] = {"ENERGY", "HAPPINESS", "CURIOSITY"};
    static const uint32_t cols[] = {0x50DC8C, 0xFF96BE, 0x5AE1FF};

    for (int i = 0; i < 3; i++) {
        lv_obj_t *lbl = lv_label_create(scr);
        lv_label_set_text(lbl, names[i]);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xB8C7E0), 0);
        lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 18, 42 + i * 36);

        s_stat_bars[i] = lv_bar_create(scr);
        lv_obj_set_size(s_stat_bars[i], lv_pct(84), 10);
        lv_obj_align(s_stat_bars[i], LV_ALIGN_TOP_MID, 0, 58 + i * 36);
        lv_bar_set_range(s_stat_bars[i], 0, 100);
        lv_obj_set_style_bg_color(s_stat_bars[i], lv_color_hex(0x181F2E), LV_PART_MAIN);
        lv_obj_set_style_bg_color(s_stat_bars[i], lv_color_hex(cols[i]), LV_PART_INDICATOR);
    }

    s_stat_counts = lv_label_create(scr);
    lv_obj_set_style_text_font(s_stat_counts, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_stat_counts, lv_color_hex(0xDCE6F5), 0);
    lv_obj_align(s_stat_counts, LV_ALIGN_BOTTOM_LEFT, 18, -16);
}

static void build_game_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_GAME];

    s_game_card = lv_obj_create(scr);
    lv_obj_set_size(s_game_card, lv_pct(84), 110);
    lv_obj_align(s_game_card, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_style_radius(s_game_card, 18, 0);
    lv_obj_set_style_border_width(s_game_card, 0, 0);
    lv_obj_remove_flag(s_game_card, LV_OBJ_FLAG_SCROLLABLE);

    s_game_lbl = lv_label_create(s_game_card);
    lv_obj_set_style_text_font(s_game_lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_game_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(s_game_lbl);

    s_game_best = lv_label_create(scr);
    lv_obj_set_style_text_font(s_game_best, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_game_best, lv_color_hex(0x50DC8C), 0);
    lv_obj_align(s_game_best, LV_ALIGN_BOTTOM_MID, 0, -20);
}

static void build_net_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_NET];
    lv_obj_t **ptrs[] = {&s_net_wifi, &s_net_ip, &s_net_ntp, &s_net_bt, &s_net_mac};
    for (int i = 0; i < 5; i++) {
        *ptrs[i] = lv_label_create(scr);
        lv_obj_set_style_text_font(*ptrs[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(*ptrs[i], lv_color_hex(0xDCE6F5), 0);
        lv_obj_align(*ptrs[i], LV_ALIGN_TOP_LEFT, 16, 46 + i * 32);
    }
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "TAP: SYNC / BT DISC  HOLD: AP");
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x8CA0C0), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -14);
}

static void build_settings_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_SETTINGS];
    for (int i = 0; i < 5; i++) {
        lv_obj_t *row = lv_obj_create(scr);
        lv_obj_set_size(row, lv_pct(88), 30);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 44 + i * 36);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x181F2E), 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        s_set_rows[i] = lv_label_create(row);
        lv_obj_set_style_text_font(s_set_rows[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_set_rows[i], lv_color_hex(0xDCE6F5), 0);
        lv_obj_align(s_set_rows[i], LV_ALIGN_LEFT_MID, 6, 0);
    }
}

esp_err_t micro_ui_init(void)
{
    if (s_ui_ready) {
        return ESP_OK;
    }
    if (!lvgl_port_lock(0)) {
        return ESP_ERR_TIMEOUT;
    }

    for (int i = 0; i < MICRO_SCREEN_COUNT; i++) {
        s_screens[i] = create_base_screen(i);
    }
    build_buddy_screen();
    build_clock_screen();
    build_stats_screen();
    build_game_screen();
    build_net_screen();
    build_settings_screen();

    lv_timer_create(blink_timer_cb, 3200, NULL);
    lv_screen_load(s_screens[MICRO_SCREEN_BUDDY]);
    s_cur_screen = MICRO_SCREEN_BUDDY;
    s_ui_ready = true;

    lvgl_port_unlock();
    return ESP_OK;
}

static void apply_mood_animations(micro_mood_t mood, uint8_t style, lv_color_t accent)
{
    lv_anim_delete(s_eye_l, NULL);
    lv_anim_delete(s_eye_r, NULL);
    lv_anim_delete(s_zzz_lbl, NULL);
    lv_anim_delete(s_tear, NULL);

    lv_color_t eye_col = accent;
    if (mood == MICRO_MOOD_AFFECTIONATE) {
        eye_col = lv_color_hex(0xFF82AA);
    } else if (mood == MICRO_MOOD_DIZZY) {
        eye_col = lv_color_hex(0xFFD250);
    } else if (mood == MICRO_MOOD_SLEEPY || mood == MICRO_MOOD_SAD) {
        eye_col = lv_color_hex(0x7896D2);
    }

    lv_obj_set_style_bg_color(s_eye_l, eye_col, 0);
    lv_obj_set_style_bg_color(s_eye_r, eye_col, 0);
    lv_obj_set_style_bg_color(s_mouth, eye_col, 0);

    int32_t radius = (style % 3 == 2) ? 6 : ((style % 3 == 1) ? 27 : 18);
    lv_obj_set_style_radius(s_eye_l, radius, 0);
    lv_obj_set_style_radius(s_eye_r, radius, 0);

    lv_obj_add_flag(s_zzz_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_tear, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pupil_l, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pupil_r, LV_OBJ_FLAG_HIDDEN);

    bool show_cheek = (mood == MICRO_MOOD_HAPPY || mood == MICRO_MOOD_AFFECTIONATE || (style % 3 == 1));
    start_anim(s_cheek_l, anim_opa_cb, lv_obj_get_style_opa(s_cheek_l, 0), show_cheek ? LV_OPA_80 : LV_OPA_0, 220, 0, 0, NULL);
    start_anim(s_cheek_r, anim_opa_cb, lv_obj_get_style_opa(s_cheek_r, 0), show_cheek ? LV_OPA_80 : LV_OPA_0, 220, 0, 0, NULL);

    lv_obj_align(s_eye_l, LV_ALIGN_CENTER, -46, -16);
    lv_obj_align(s_eye_r, LV_ALIGN_CENTER, 46, -16);

    switch (mood) {
    case MICRO_MOOD_SLEEPY:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 10, 350, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 10, 350, 0, 0, NULL);
        lv_obj_add_flag(s_pupil_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_pupil_r, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_zzz_lbl, LV_OBJ_FLAG_HIDDEN);
        start_anim(s_zzz_lbl, anim_y_cb, -36, -68, 1200, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        lv_obj_set_size(s_mouth, 18, 6);
        break;
    case MICRO_MOOD_HAPPY:
    case MICRO_MOOD_AFFECTIONATE:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 28, 180, 0, 0, lv_anim_path_overshoot);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 28, 180, 0, 0, lv_anim_path_overshoot);
        start_anim(s_eye_l, anim_y_cb, -16, -24, 240, 240, 2, NULL);
        start_anim(s_eye_r, anim_y_cb, -16, -24, 240, 240, 2, NULL);
        lv_obj_set_size(s_mouth, 38, 14);
        break;
    case MICRO_MOOD_SURPRISED:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 68, 160, 0, 0, lv_anim_path_overshoot);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 68, 160, 0, 0, lv_anim_path_overshoot);
        lv_obj_set_size(s_mouth, 16, 16);
        break;
    case MICRO_MOOD_CURIOUS:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 48, 220, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 66, 220, 0, 0, lv_anim_path_overshoot);
        lv_obj_set_size(s_mouth, 22, 7);
        break;
    case MICRO_MOOD_DIZZY:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 44, 150, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 44, 150, 0, 0, NULL);
        start_anim(s_eye_l, anim_x_cb, -54, -38, 140, 140, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_eye_r, anim_x_cb, 38, 54, 140, 140, LV_ANIM_REPEAT_INFINITE, NULL);
        lv_obj_set_size(s_mouth, 18, 12);
        break;
    case MICRO_MOOD_SAD:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 32, 300, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 32, 300, 0, 0, NULL);
        lv_obj_remove_flag(s_tear, LV_OBJ_FLAG_HIDDEN);
        start_anim(s_tear, anim_y_cb, 12, 46, 900, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_in);
        lv_obj_set_size(s_mouth, 24, 6);
        break;
    case MICRO_MOOD_IDLE:
    default:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 58, 240, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 58, 240, 0, 0, NULL);
        lv_obj_set_size(s_mouth, 32, 8);
        break;
    }
}

esp_err_t micro_ui_render(const micro_ui_model_t *m)
{
    if (!s_ui_ready || m == NULL || m->personality == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(20)) {
        return ESP_ERR_TIMEOUT;
    }

    lv_color_t accent = theme_color(m->personality->memory.theme);

    if (m->screen != s_cur_screen) {
        s_cur_screen = m->screen;
        lv_scr_load_anim_t dir = m->swipe_right ? LV_SCR_LOAD_ANIM_MOVE_RIGHT : LV_SCR_LOAD_ANIM_MOVE_LEFT;
        lv_screen_load_anim(s_screens[s_cur_screen], dir, 240, 0, false);
    }

    /* Update header on active screen */
    char buf[64];
    if (m->rtc_valid) {
        snprintf(buf, sizeof(buf), "%02d:%02d", m->now.tm_hour, m->now.tm_min);
    } else {
        snprintf(buf, sizeof(buf), "--:--");
    }
    lv_label_set_text(s_hdr_time[s_cur_screen], buf);
    lv_label_set_text(s_hdr_mood[s_cur_screen], micro_mood_name(m->personality->mood));
    lv_obj_set_style_text_color(s_hdr_mood[s_cur_screen], accent, 0);

    snprintf(buf, sizeof(buf), "%u%%", m->battery_percent);
    lv_label_set_text(s_hdr_bat[s_cur_screen], buf);
    lv_obj_set_style_text_color(s_hdr_bat[s_cur_screen],
                                m->low_battery ? lv_color_hex(0xFF5A5A) : lv_color_hex(0xDCE6F5), 0);

    if (s_cur_screen == MICRO_SCREEN_BUDDY) {
        if (m->personality->mood != s_last_mood ||
            m->personality->memory.theme != s_last_theme ||
            m->personality->memory.face_style != s_last_style) {
            s_last_mood = m->personality->mood;
            s_last_theme = m->personality->memory.theme;
            s_last_style = m->personality->memory.face_style;
            apply_mood_animations(s_last_mood, s_last_style, accent);
        }
        if (m->gaze_x != s_last_gaze_x) {
            s_last_gaze_x = m->gaze_x;
            start_anim(s_pupil_l, anim_x_cb, lv_obj_get_x(s_pupil_l), m->gaze_x * 8, 220, 0, 0, lv_anim_path_ease_out);
            start_anim(s_pupil_r, anim_x_cb, lv_obj_get_x(s_pupil_r), m->gaze_x * 8, 220, 0, 0, lv_anim_path_ease_out);
        }
        lv_label_set_text(s_banner_lbl, m->banner_text ? m->banner_text : "");
        lv_bar_set_value(s_bar_energy, m->personality->energy, LV_ANIM_ON);
        lv_bar_set_value(s_bar_happy, m->personality->happiness, LV_ANIM_ON);
    } else if (s_cur_screen == MICRO_SCREEN_CLOCK) {
        static const char *wdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        lv_label_set_text(s_clk_greet, micro_day_greeting(m->personality->day_period));
        lv_obj_set_style_text_color(s_clk_greet, accent, 0);
        if (m->rtc_valid) {
            snprintf(buf, sizeof(buf), "%02d:%02d:%02d", m->now.tm_hour, m->now.tm_min, m->now.tm_sec);
            lv_label_set_text(s_clk_time, buf);
            int wd = (m->now.tm_wday >= 0 && m->now.tm_wday < 7) ? m->now.tm_wday : 0;
            snprintf(buf, sizeof(buf), "%s %02d/%02d/%04d", wdays[wd], m->now.tm_mday, m->now.tm_mon + 1, m->now.tm_year + 1900);
            lv_label_set_text(s_clk_date, buf);
        } else {
            lv_label_set_text(s_clk_time, "--:--:--");
            lv_label_set_text(s_clk_date, "RTC NOT SET");
        }
        snprintf(buf, sizeof(buf), "ALARM %02u:%02u %s (TAP)",
                 m->personality->memory.alarm_hour, m->personality->memory.alarm_min,
                 m->personality->memory.alarm_enabled ? "ON" : "OFF");
        lv_label_set_text(s_clk_alarm, buf);
        lv_obj_set_style_text_color(s_clk_alarm,
                                    m->personality->memory.alarm_enabled ? lv_color_hex(0x50DC8C) : lv_color_hex(0x8CA0C0), 0);
    } else if (s_cur_screen == MICRO_SCREEN_STATS) {
        lv_bar_set_value(s_stat_bars[0], m->personality->energy, LV_ANIM_ON);
        lv_bar_set_value(s_stat_bars[1], m->personality->happiness, LV_ANIM_ON);
        lv_bar_set_value(s_stat_bars[2], m->personality->curiosity, LV_ANIM_ON);
        snprintf(buf, sizeof(buf), "TAPS: %lu   SHAKES: %lu\nPICKUPS: %lu   WINS: %lu",
                 (unsigned long)m->personality->memory.total_taps,
                 (unsigned long)m->personality->memory.total_shakes,
                 (unsigned long)m->personality->memory.total_pickups,
                 (unsigned long)m->personality->memory.games_won);
        lv_label_set_text(s_stat_counts, buf);
    } else if (s_cur_screen == MICRO_SCREEN_GAME) {
        if (m->game_phase == MICRO_GAME_IDLE) {
            lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0x181F2E), 0);
            lv_label_set_text(s_game_lbl, "TAP TO START");
        } else if (m->game_phase == MICRO_GAME_WAITING) {
            lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0xB43C46), 0);
            lv_label_set_text(s_game_lbl, "WAIT...");
        } else if (m->game_phase == MICRO_GAME_GO) {
            lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0x32C86E), 0);
            lv_label_set_text(s_game_lbl, "TAP NOW!");
        } else {
            lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0x181F2E), 0);
            snprintf(buf, sizeof(buf), "%lu MS", (unsigned long)m->last_reaction_ms);
            lv_label_set_text(s_game_lbl, buf);
        }
        if (m->personality->memory.best_reaction_ms > 0) {
            snprintf(buf, sizeof(buf), "BEST: %u MS", m->personality->memory.best_reaction_ms);
            lv_label_set_text(s_game_best, buf);
        } else {
            lv_label_set_text(s_game_best, "REACTION CHALLENGE");
        }
    } else if (s_cur_screen == MICRO_SCREEN_NET && m->net_info != NULL) {
        const micro_net_info_t *n = m->net_info;
        if (n->wifi_connected) {
            snprintf(buf, sizeof(buf), "WIFI: %s (%d dBm)", n->ssid[0] ? n->ssid : "OK", n->rssi);
            lv_label_set_text(s_net_wifi, buf);
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0x50DC8C), 0);
            snprintf(buf, sizeof(buf), "WEB: http://%s", n->ip_str);
            lv_label_set_text(s_net_ip, buf);
        } else if (n->ap_active) {
            lv_label_set_text(s_net_wifi, "AP: MICRO-Buddy");
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0xFFBE46), 0);
            lv_label_set_text(s_net_ip, "SETUP: 192.168.4.1");
        } else {
            lv_label_set_text(s_net_wifi, "WIFI: OFFLINE");
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0xFF6E6E), 0);
            lv_label_set_text(s_net_ip, "HOLD TO START AP");
        }
        snprintf(buf, sizeof(buf), "NTP CLOCK: %s", n->sntp_synced ? "SYNCED" : "WAITING");
        lv_label_set_text(s_net_ntp, buf);
        if (n->ble_connected) {
            snprintf(buf, sizeof(buf), "BT: %s", n->ble_peer_str);
            lv_label_set_text(s_net_bt, buf);
            lv_obj_set_style_text_color(s_net_bt, lv_color_hex(0x50DC8C), 0);
        } else {
            lv_label_set_text(s_net_bt, "BT: READY (MICRO-Buddy)");
            lv_obj_set_style_text_color(s_net_bt, accent, 0);
        }
        snprintf(buf, sizeof(buf), "MAC: %s", n->mac_str);
        lv_label_set_text(s_net_mac, buf);
    } else if (s_cur_screen == MICRO_SCREEN_SETTINGS) {
        static const char *themes[] = {"CYAN", "AMBER", "CORAL", "MINT"};
        static const char *styles[] = {"CLASSIC", "KAWAII", "CYBER"};
        static const char *rots[] = {"0 DEG", "90 DEG", "180 DEG", "270 DEG"};
        snprintf(buf, sizeof(buf), "THEME:   %s", themes[m->personality->memory.theme % 4]);
        lv_label_set_text(s_set_rows[0], buf);
        snprintf(buf, sizeof(buf), "STYLE:   %s", styles[m->personality->memory.face_style % 3]);
        lv_label_set_text(s_set_rows[1], buf);
        snprintf(buf, sizeof(buf), "SOUND:   %s", m->personality->memory.sound_enabled ? "ON" : "OFF");
        lv_label_set_text(s_set_rows[2], buf);
        snprintf(buf, sizeof(buf), "BRIGHT:  %u%%", m->personality->memory.brightness);
        lv_label_set_text(s_set_rows[3], buf);
        snprintf(buf, sizeof(buf), "ROTATE:  %s", rots[m->personality->memory.rotation % 4]);
        lv_label_set_text(s_set_rows[4], buf);
    }

    lvgl_port_unlock();
    return ESP_OK;
}
