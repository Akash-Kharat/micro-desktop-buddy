#include "micro_ui.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "micro_display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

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

/* Buddy widgets (Minimalist styles) */
static lv_obj_t *s_eye_l, *s_eye_r;
static lv_obj_t *s_pupil_l, *s_pupil_r;
static lv_obj_t *s_cheek_l, *s_cheek_r;
static lv_obj_t *s_mouth;
static lv_obj_t *s_zzz_lbl;
static lv_obj_t *s_tear;
static lv_obj_t *s_banner_pill, *s_banner_lbl;
static lv_obj_t *s_buddy_glow;
static lv_obj_t *s_buddy_lvl_chip, *s_buddy_lvl_lbl;
static lv_obj_t *s_buddy_need_chip, *s_buddy_need_lbl;
static uint8_t s_last_stage = 255;

/* Duolingo-style Animated Owl Rig */
static lv_obj_t *s_owl_root;
static lv_obj_t *s_owl_rig; /* Bouncing/breathing group */
static lv_obj_t *s_owl_shadow;
static lv_obj_t *s_owl_hat;
static lv_obj_t *s_owl_wing_l, *s_owl_wing_r;
static lv_obj_t *s_owl_foot_l, *s_owl_foot_r;
static lv_obj_t *s_owl_body;
static lv_obj_t *s_owl_sclera_l, *s_owl_sclera_r;
static lv_obj_t *s_owl_pupil_l, *s_owl_pupil_r;
static lv_obj_t *s_owl_lid_l, *s_owl_lid_r;
static lv_obj_t *s_owl_beak;
static lv_obj_t *s_owl_cheek_l, *s_owl_cheek_r;
static lv_obj_t *s_owl_tear;
static lv_obj_t *s_owl_fx_lbl;

/* Neko: chibi anime cat rig (face_style 3) */
#define MICRO_STYLE_NEKO 3
#define MICRO_STYLE_NEKO3D 1   /* pre-rendered 3D Neko (tools/render3d) */

/* ---- Neko 3D: pre-rendered expression loops (tools/render3d) ---- */
#include "neko3d_frames.h"
extern const lv_image_dsc_t *const neko3d_frames[NEKO3D_FRAMES];
static lv_obj_t *s_n3d_root;      /* moves (walk / tickle / hop) */
static lv_obj_t *s_n3d_img;
static lv_obj_t *s_n3d_fx_lbl;
static lv_timer_t *s_n3d_timer;
static uint8_t s_n3d_start, s_n3d_count, s_n3d_pos;   /* mood loop: a run of frames */
static const uint8_t *s_n3d_ovl;  /* one-shot overlay (blink / glance) or NULL */
static uint8_t s_n3d_ovl_len, s_n3d_ovl_pos;
static uint8_t s_n3d_blink_in = 2; /* idle loops until the next blink */
static lv_obj_t *s_neko_root;
static lv_obj_t *s_neko_rig;     /* Bouncing/breathing group */
#define NEKO_TAIL_SEGS 7
static lv_obj_t *s_neko_tail_seg[NEKO_TAIL_SEGS];   /* round segments, base -> tip */
static lv_obj_t *s_neko_ear_l, *s_neko_ear_r;
static lv_obj_t *s_neko_iris_l, *s_neko_iris_r;
static lv_obj_t *s_neko_lid_l, *s_neko_lid_r;
static lv_obj_t *s_neko_happy_l, *s_neko_happy_r;  /* "^ ^" closed happy eyes */
static lv_obj_t *s_neko_mouth_l, *s_neko_mouth_r;  /* ":3" mouth halves */
static lv_obj_t *s_neko_mouth_o;
static lv_obj_t *s_neko_cheek_l, *s_neko_cheek_r;
static lv_obj_t *s_neko_tear;
static lv_obj_t *s_neko_bell;    /* Evolution collar bell */
static lv_obj_t *s_neko_fx_lbl;
static lv_obj_t *s_neko_paw_l, *s_neko_paw_r;

#define NEKO_FUR      0xFFE6C7
#define NEKO_STRIPE   0xF2A35E
#define NEKO_EAR_IN   0xFF9DB4
#define NEKO_LINE     0x5A3A2E
#define NEKO_IRIS_TOP 0x2A1B4D
#define NEKO_IRIS_BOT 0x8A5CD6
#define NEKO_EAR_Y    4

/* Clock widgets */
static lv_obj_t *s_clk_greet, *s_clk_time, *s_clk_date, *s_clk_alarm;
static lv_obj_t *s_clk_btn_tog, *s_clk_btn_tog_lbl;

/* Game / Play Hub widgets */
static lv_obj_t *s_game_mode_lbl, *s_game_card, *s_game_icon, *s_game_lbl, *s_game_best;
static lv_obj_t *s_simon_grid;
static lv_obj_t *s_simon_pads[4];
static micro_game_phase_t s_last_game_phase = (micro_game_phase_t)255;
static uint8_t s_last_play_mode = 255;

/* Net widgets */
static lv_obj_t *s_net_wifi_card, *s_net_bt_card;
static lv_obj_t *s_net_wifi, *s_net_ip, *s_net_ntp, *s_net_bt, *s_net_mac;
static lv_obj_t *s_net_btn_l, *s_net_btn_l_lbl, *s_net_btn_r, *s_net_btn_r_lbl;

/* Settings widgets (4 icon-based animated cards) */
static lv_obj_t *s_set_cards[4];
static lv_obj_t *s_set_icon_bg[4];
static lv_obj_t *s_set_icons[4];
static lv_obj_t *s_set_val_bg[4];
static lv_obj_t *s_set_vals[4];
static lv_obj_t *s_set_bright_bar;
static uint8_t s_last_set[4] = {255, 255, 255, 255};

#define M3_SURFACE_BG   lv_color_hex(0x10131A)
#define M3_SURFACE_CARD lv_color_hex(0x1A1E28)
#define M3_SURFACE_HIGH lv_color_hex(0x242A38)
#define M3_OUTLINE      lv_color_hex(0x2E3546)
#define M3_ON_SURFACE   lv_color_hex(0xE8EAED)
#define M3_ON_SUB       lv_color_hex(0x9AA0A6)

static lv_color_t theme_color(uint8_t theme)
{
    switch (theme % 4) {
    case 1:  return lv_color_hex(0xFDD663); /* Google Amber */
    case 2:  return lv_color_hex(0xF28B82); /* Google Coral */
    case 3:  return lv_color_hex(0x81C995); /* Google Mint */
    case 0:
    default: return lv_color_hex(0x8AB4F8); /* Google Blue */
    }
}

static lv_color_t tonal_bg(lv_color_t accent)
{
    return lv_color_mix(accent, M3_SURFACE_CARD, 48);
}

static void anim_h_cb(void *var, int32_t v) { lv_obj_set_height((lv_obj_t *)var, v); }
static void anim_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }
static void anim_x_cb(void *var, int32_t v) { lv_obj_set_x((lv_obj_t *)var, v); }
static void anim_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, 0); }

/* ---- Neko tail: a chain of overlapping circles that wags with a travelling wave ---- */

typedef enum { TAIL_UP = 0, TAIL_DOWN } tail_pose_t;

/* Segment centres in rig coordinates (rig is 180x152; the body spans x 49..131, y 98..144). */
static const int16_t s_tail_path[2][NEKO_TAIL_SEGS][2] = {
    /* UP: out from the hip, curling up behind the body */
    {{124, 127}, {133, 124}, {141, 119}, {147, 112}, {151, 104}, {152, 95}, {150, 87}},
    /* DOWN: resting low along the ground */
    {{124, 131}, {133, 134}, {142, 136}, {151, 137}, {160, 137}, {168, 135}, {175, 132}},
};
static const uint8_t s_tail_diam[NEKO_TAIL_SEGS] = {15, 14, 14, 13, 13, 12, 12};

static tail_pose_t s_tail_pose = TAIL_UP;
static int32_t s_tail_amp = 0;      /* wag amplitude at the tip, px */
static int32_t s_tail_puff = 0;     /* extra diameter when startled */

static void neko_tail_place(int32_t phase_deg)
{
    for (int i = 0; i < NEKO_TAIL_SEGS; i++) {
        /* The base stays put; the wave grows toward the tip and lags behind the base. */
        int32_t amp = s_tail_amp * i / (NEKO_TAIL_SEGS - 1);
        int16_t ang = (int16_t)((phase_deg - i * 28 + 720) % 360);
        int32_t dx = (amp * lv_trigo_sin(ang)) >> LV_TRIGO_SHIFT;
        int32_t dy = ((amp / 3) * lv_trigo_cos(ang)) >> LV_TRIGO_SHIFT;
        int32_t d = s_tail_diam[i] + s_tail_puff;
        lv_obj_set_size(s_neko_tail_seg[i], d, d);
        lv_obj_set_pos(s_neko_tail_seg[i], s_tail_path[s_tail_pose][i][0] - d / 2 + dx,
                       s_tail_path[s_tail_pose][i][1] - d / 2 + dy);
    }
}

static void anim_tail_cb(void *var, int32_t v)
{
    (void)var;
    neko_tail_place(v);
}

/* period_ms = 0 holds the tail still in its pose. */
static void neko_tail_set(tail_pose_t pose, int32_t amp, uint32_t period_ms, int32_t puff)
{
    lv_anim_delete(s_neko_tail_seg[0], anim_tail_cb);
    s_tail_pose = pose;
    s_tail_amp = amp;
    s_tail_puff = puff;
    neko_tail_place(0);
    if (period_ms == 0 || amp == 0) {
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_neko_tail_seg[0]);
    lv_anim_set_exec_cb(&a, anim_tail_cb);
    lv_anim_set_values(&a, 0, 359);
    lv_anim_set_duration(&a, period_ms);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);
}

static void start_anim(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t start, int32_t end,
                       uint32_t time_ms, uint32_t playback_ms, uint32_t repeat_cnt, lv_anim_path_cb_t path);

/* ---- Walk action (shared by Owl and Neko) ---- */
#define WALK_PX        34     /* how far the pet strolls to each side */
#define WALK_MS        4800   /* one stroll: left, back, right, back */
#define STEP_MS        170    /* one foot lift (up or down) */

/* x follows a sine wave: centre -> left -> centre -> right -> centre */
static void anim_walk_x_cb(void *var, int32_t deg)
{
    int32_t s = lv_trigo_sin((int16_t)deg);
    lv_obj_set_x((lv_obj_t *)var, -(WALK_PX * s) >> LV_TRIGO_SHIFT);
}

static void start_walk(lv_obj_t *root, lv_obj_t *foot_l, lv_obj_t *foot_r, int32_t foot_y)
{
    if (foot_l == NULL || foot_r == NULL) {
        /* Sprite pets have no separate feet: just stroll. */
        if (lv_anim_get(root, anim_walk_x_cb) == NULL) {
            lv_anim_t w;
            lv_anim_init(&w);
            lv_anim_set_var(&w, root);
            lv_anim_set_exec_cb(&w, anim_walk_x_cb);
            lv_anim_set_values(&w, 0, 360);
            lv_anim_set_duration(&w, WALK_MS);
            lv_anim_set_path_cb(&w, lv_anim_path_linear);
            lv_anim_start(&w);
        }
        return;
    }
    if (lv_anim_get(root, anim_walk_x_cb) != NULL) {
        return;   /* already walking */
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, root);
    lv_anim_set_exec_cb(&a, anim_walk_x_cb);
    lv_anim_set_values(&a, 0, 360);
    lv_anim_set_duration(&a, WALK_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);

    /* Alternate feet: each lifts 4 px, the right one half a step behind. */
    uint32_t steps = WALK_MS / (2 * STEP_MS);
    start_anim(foot_l, anim_y_cb, foot_y, foot_y - 4, STEP_MS, STEP_MS, steps, lv_anim_path_ease_in_out);
    lv_anim_t b;
    lv_anim_init(&b);
    lv_anim_set_var(&b, foot_r);
    lv_anim_set_exec_cb(&b, anim_y_cb);
    lv_anim_set_values(&b, foot_y, foot_y - 4);
    lv_anim_set_duration(&b, STEP_MS);
    lv_anim_set_playback_duration(&b, STEP_MS);
    lv_anim_set_repeat_count(&b, steps);
    lv_anim_set_delay(&b, STEP_MS);
    lv_anim_set_path_cb(&b, lv_anim_path_ease_in_out);
    lv_anim_start(&b);
}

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

static void set_lbl(lv_obj_t *lbl, const char *txt)
{
    if (lbl && txt && strcmp(lv_label_get_text(lbl), txt) != 0) {
        lv_label_set_text(lbl, txt);
    }
}

/* One-shot overlays, played from the idle pose and then back to the mood loop. */
static const uint8_t s_n3d_glance[] = {
    NEKO3D_IDLE_START, NEKO3D_GLANCE_START + 1, NEKO3D_GLANCE_START, NEKO3D_GLANCE_START, NEKO3D_GLANCE_START,
    NEKO3D_GLANCE_START + 1, NEKO3D_IDLE_START, NEKO3D_GLANCE_START + 2, NEKO3D_GLANCE_START + 3,
    NEKO3D_GLANCE_START + 3, NEKO3D_GLANCE_START + 3, NEKO3D_GLANCE_START + 2, NEKO3D_IDLE_START};
static const uint8_t s_n3d_blink[] = {NEKO3D_BLINK_START, NEKO3D_BLINK_START + 1, NEKO3D_BLINK_START,
                                      NEKO3D_IDLE_START};

static void n3d_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (s_n3d_img == NULL || s_n3d_count == 0 || lv_obj_is_hidden(s_n3d_root) || s_cur_screen != MICRO_SCREEN_BUDDY) {
        return;
    }
    uint8_t f;
    if (s_n3d_ovl != NULL) {
        f = s_n3d_ovl[s_n3d_ovl_pos++];
        if (s_n3d_ovl_pos >= s_n3d_ovl_len) {
            s_n3d_ovl = NULL;
            s_n3d_pos = 0;
        }
    } else {
        s_n3d_pos = (uint8_t)((s_n3d_pos + 1) % s_n3d_count);
        f = (uint8_t)(s_n3d_start + s_n3d_pos);
        /* Idle: blink now and then, like a real cat. */
        if (s_n3d_start == NEKO3D_IDLE_START && s_n3d_pos == 0 && --s_n3d_blink_in == 0) {
            s_n3d_blink_in = (uint8_t)(2 + (lv_rand(0, 2)));
            s_n3d_ovl = s_n3d_blink;
            s_n3d_ovl_len = sizeof(s_n3d_blink);
            s_n3d_ovl_pos = 0;
        }
    }
    lv_image_set_src(s_n3d_img, neko3d_frames[f]);
}

/* Loop frames start..start+count-1, one every frame_ms. The cat never spins: only face and pose change. */
static void n3d_play(uint8_t start, uint8_t count, uint32_t frame_ms)
{
    s_n3d_start = start;
    s_n3d_count = count;
    s_n3d_pos = 0;
    s_n3d_ovl = NULL;
    s_n3d_blink_in = 2;
    lv_timer_set_period(s_n3d_timer, frame_ms);
    lv_image_set_src(s_n3d_img, neko3d_frames[start]);
}

/* Idle action: glance left and right, then back to the current loop. */
static void n3d_look_around(void)
{
    if (s_n3d_count != 0 && s_n3d_ovl == NULL && s_n3d_start == NEKO3D_IDLE_START) {
        s_n3d_ovl = s_n3d_glance;
        s_n3d_ovl_len = sizeof(s_n3d_glance);
        s_n3d_ovl_pos = 0;
    }
}

static void build_neko3d(lv_obj_t *scr)
{
    s_n3d_root = lv_obj_create(scr);
    lv_obj_set_size(s_n3d_root, 240, 246);   /* full screen below the status chips */
    lv_obj_set_style_bg_opa(s_n3d_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_n3d_root, 0, 0);
    lv_obj_set_style_pad_all(s_n3d_root, 0, 0);
    lv_obj_set_scrollable(s_n3d_root, false);

    s_n3d_img = lv_image_create(s_n3d_root);
    lv_image_set_src(s_n3d_img, neko3d_frames[NEKO3D_IDLE_START]);
    lv_obj_align(s_n3d_img, LV_ALIGN_BOTTOM_MID, 0, -4);

    s_n3d_fx_lbl = lv_label_create(s_n3d_root);
    lv_obj_set_style_text_font(s_n3d_fx_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(s_n3d_fx_lbl, LV_ALIGN_TOP_RIGHT, -12, 6);
    lv_obj_set_hidden(s_n3d_fx_lbl, true);

    s_n3d_timer = lv_timer_create(n3d_timer_cb, 80, NULL);
    lv_obj_set_hidden(s_n3d_root, true);
}

static void apply_neko3d_mood(micro_mood_t mood)
{
    lv_anim_delete(s_n3d_img, NULL);
    lv_anim_delete(s_n3d_fx_lbl, NULL);
    lv_obj_align(s_n3d_img, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_hidden(s_n3d_fx_lbl, true);

    const char *fx = NULL;
    uint32_t fx_col = 0;
    switch (mood) {
    case MICRO_MOOD_HAPPY:
        n3d_play(NEKO3D_HAPPY_START, NEKO3D_HAPPY_COUNT, 140);         /* paw wave, big smile, wagging */
        fx = "!";
        fx_col = 0xFFBE46;
        break;
    case MICRO_MOOD_AFFECTIONATE:
        n3d_play(NEKO3D_LOVE_START, NEKO3D_LOVE_COUNT, 260);          /* eyes closed, rosy, swaying head */
        fx = "<3";
        fx_col = 0xFF5A82;
        break;
    case MICRO_MOOD_CURIOUS:
        n3d_play(NEKO3D_CURIOUS_START, NEKO3D_CURIOUS_COUNT, 300); /* head tilt, "o" mouth, one ear down */
        fx = "?";
        fx_col = 0x5AE1FF;
        break;
    case MICRO_MOOD_SURPRISED:
        n3d_play(NEKO3D_SURPRISED_START, NEKO3D_SURPRISED_COUNT, 90); /* wide eyes, puffed tail, trembling */
        start_anim(s_n3d_img, anim_y_cb, -4, -12, 150, 200, 0, lv_anim_path_overshoot);   /* startled hop */
        fx = "!!";
        fx_col = 0xFFBE46;
        break;
    case MICRO_MOOD_DIZZY:
        n3d_play(NEKO3D_DIZZY_START, NEKO3D_DIZZY_COUNT, 160);         /* spiral eyes, head wobbling */
        fx = "@";
        fx_col = 0xFFD250;
        break;
    case MICRO_MOOD_SLEEPY:
        n3d_play(NEKO3D_SLEEPY_START, NEKO3D_SLEEPY_COUNT, 420);        /* drowsy, then curls into a loaf */
        fx = "Zzz";
        fx_col = 0x7896D2;
        break;
    case MICRO_MOOD_SAD:
        n3d_play(NEKO3D_SAD_START, NEKO3D_SAD_COUNT, 450);           /* droopy eyes, frown, tear, ears and tail down */
        break;
    case MICRO_MOOD_IDLE:
    default:
        n3d_play(NEKO3D_IDLE_START, NEKO3D_IDLE_COUNT, 220);          /* tail wag with an occasional blink */
        break;
    }
    if (fx != NULL) {
        lv_label_set_text(s_n3d_fx_lbl, fx);
        lv_obj_set_style_text_color(s_n3d_fx_lbl, lv_color_hex(fx_col), 0);
        lv_obj_set_hidden(s_n3d_fx_lbl, false);
    }
}

static void blink_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (s_cur_screen != MICRO_SCREEN_BUDDY) {
        return;
    }
    if (s_last_style == MICRO_STYLE_NEKO3D) {
        return;   /* sprite pet: blinking would need its own frames */
    }
    if (s_last_mood == MICRO_MOOD_SLEEPY || s_last_mood == MICRO_MOOD_DIZZY) {
        return;
    }
    if (s_last_mood == MICRO_MOOD_HAPPY || s_last_mood == MICRO_MOOD_AFFECTIONATE) {
        if (s_last_style == MICRO_STYLE_NEKO) {
            return;   /* Neko's eyes are already closed "^ ^" */
        }
    }
    if (s_last_style == MICRO_STYLE_NEKO) {
        start_anim(s_neko_lid_l, anim_h_cb, 0, 40, 85, 85, 0, lv_anim_path_ease_in_out);
        start_anim(s_neko_lid_r, anim_h_cb, 0, 40, 85, 85, 0, lv_anim_path_ease_in_out);
        return;
    }
    start_anim(s_owl_lid_l, anim_h_cb, 0, 38, 85, 85, 0, lv_anim_path_ease_in_out);
    start_anim(s_owl_lid_r, anim_h_cb, 0, 38, 85, 85, 0, lv_anim_path_ease_in_out);
}

static lv_obj_t *create_base_screen(int idx)
{
    static const char *page_titles[MICRO_SCREEN_COUNT] = {"", "CLOCK", "PLAY", "CONNECT", "SETTINGS"};
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, M3_SURFACE_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(scr, false);

    if (idx == MICRO_SCREEN_BUDDY) {
        s_hdr_time[idx] = NULL;
        s_hdr_mood[idx] = NULL;
        s_hdr_bat[idx] = NULL;
        return scr;
    }

    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, lv_pct(100), 32);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(hdr, M3_SURFACE_BG, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_hor(hdr, 12, 0);
    lv_obj_set_scrollable(hdr, false);

    s_hdr_time[idx] = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_time[idx], &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hdr_time[idx], M3_ON_SUB, 0);
    lv_obj_align(s_hdr_time[idx], LV_ALIGN_LEFT_MID, 0, 0);

    s_hdr_mood[idx] = lv_label_create(hdr);
    lv_label_set_text(s_hdr_mood[idx], page_titles[idx]);
    lv_obj_set_style_text_font(s_hdr_mood[idx], &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_letter_space(s_hdr_mood[idx], 1, 0);
    lv_obj_align(s_hdr_mood[idx], LV_ALIGN_CENTER, 0, 0);

    s_hdr_bat[idx] = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_bat[idx], &lv_font_montserrat_12, 0);
    lv_obj_align(s_hdr_bat[idx], LV_ALIGN_RIGHT_MID, 0, 0);

    /* Minimal Google-style 5-dot page indicator */
    lv_obj_t *dots = lv_obj_create(scr);
    lv_obj_set_size(dots, 60, 8);
    lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_style_bg_opa(dots, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dots, 0, 0);
    lv_obj_set_style_pad_all(dots, 0, 0);
    lv_obj_set_scrollable(dots, false);
    for (int d = 0; d < MICRO_SCREEN_COUNT; d++) {
        lv_obj_t *dot = lv_obj_create(dots);
        bool active = (d == idx);
        lv_obj_set_size(dot, active ? 12 : 4, 4);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, d * 11 + (active ? 0 : 2), 0);
        lv_obj_set_style_bg_color(dot, active ? M3_ON_SURFACE : M3_OUTLINE, 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    }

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
    lv_obj_set_scrollable(eye, false);

    lv_obj_t *pupil = lv_obj_create(eye);
    lv_obj_set_size(pupil, 20, 20);
    lv_obj_center(pupil);
    lv_obj_set_style_bg_color(pupil, lv_color_hex(0x121A28), 0);
    lv_obj_set_style_border_width(pupil, 0, 0);
    lv_obj_set_style_radius(pupil, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_scrollable(pupil, false);

    lv_obj_t *glint = lv_obj_create(pupil);
    lv_obj_set_size(glint, 7, 7);
    lv_obj_align(glint, LV_ALIGN_TOP_LEFT, 3, 3);
    lv_obj_set_style_bg_color(glint, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(glint, 0, 0);
    lv_obj_set_style_radius(glint, LV_RADIUS_CIRCLE, 0);

    *out_pupil = pupil;
    return eye;
}

static lv_obj_t *make_owl_eye(lv_obj_t *parent, int x_ofs, lv_obj_t **out_pupil, lv_obj_t **out_lid)
{
    lv_obj_t *sc = lv_obj_create(parent);
    lv_obj_set_size(sc, 36, 38);
    lv_obj_align(sc, LV_ALIGN_TOP_MID, x_ofs, 24);
    lv_obj_set_style_bg_color(sc, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(sc, 0, 0);
    lv_obj_set_style_radius(sc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(sc, 0, 0);
    lv_obj_set_scrollable(sc, false);

    lv_obj_t *pup = lv_obj_create(sc);
    lv_obj_set_size(pup, 18, 20);
    lv_obj_center(pup);
    lv_obj_set_style_bg_color(pup, lv_color_hex(0x1E2430), 0);
    lv_obj_set_style_border_width(pup, 0, 0);
    lv_obj_set_style_radius(pup, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_scrollable(pup, false);

    lv_obj_t *gl = lv_obj_create(pup);
    lv_obj_set_size(gl, 6, 6);
    lv_obj_align(gl, LV_ALIGN_TOP_LEFT, 3, 3);
    lv_obj_set_style_bg_color(gl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(gl, 0, 0);
    lv_obj_set_style_radius(gl, LV_RADIUS_CIRCLE, 0);

    lv_obj_t *lid = lv_obj_create(sc);
    lv_obj_set_size(lid, 38, 0);
    lv_obj_align(lid, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(lid, lv_color_hex(0x89E219), 0);
    lv_obj_set_style_border_width(lid, 0, 0);
    lv_obj_set_style_radius(lid, 0, 0);

    *out_pupil = pup;
    *out_lid = lid;
    return sc;
}

static void build_owl_rig(lv_obj_t *scr)
{
    s_owl_root = lv_obj_create(scr);
    lv_obj_set_size(s_owl_root, 190, 168);
    lv_obj_align(s_owl_root, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_style_bg_opa(s_owl_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_owl_root, 0, 0);
    lv_obj_set_style_pad_all(s_owl_root, 0, 0);
    lv_obj_set_scrollable(s_owl_root, false);

    s_owl_shadow = lv_obj_create(s_owl_root);
    lv_obj_set_size(s_owl_shadow, 96, 12);
    lv_obj_align(s_owl_shadow, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_style_bg_color(s_owl_shadow, lv_color_hex(0x232B3D), 0);
    lv_obj_set_style_border_width(s_owl_shadow, 0, 0);
    lv_obj_set_style_radius(s_owl_shadow, LV_RADIUS_CIRCLE, 0);

    s_owl_rig = lv_obj_create(s_owl_root);
    lv_obj_set_size(s_owl_rig, 180, 152);
    lv_obj_align(s_owl_rig, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_bg_opa(s_owl_rig, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_owl_rig, 0, 0);
    lv_obj_set_style_pad_all(s_owl_rig, 0, 0);
    lv_obj_set_scrollable(s_owl_rig, false);

    /* Orange feet */
    s_owl_foot_l = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_foot_l, 22, 14);
    lv_obj_align(s_owl_foot_l, LV_ALIGN_BOTTOM_MID, -22, -6);
    lv_obj_set_style_bg_color(s_owl_foot_l, lv_color_hex(0xFF9600), 0);
    lv_obj_set_style_border_width(s_owl_foot_l, 0, 0);
    lv_obj_set_style_radius(s_owl_foot_l, LV_RADIUS_CIRCLE, 0);

    s_owl_foot_r = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_foot_r, 22, 14);
    lv_obj_align(s_owl_foot_r, LV_ALIGN_BOTTOM_MID, 22, -6);
    lv_obj_set_style_bg_color(s_owl_foot_r, lv_color_hex(0xFF9600), 0);
    lv_obj_set_style_border_width(s_owl_foot_r, 0, 0);
    lv_obj_set_style_radius(s_owl_foot_r, LV_RADIUS_CIRCLE, 0);

    /* Wings */
    s_owl_wing_l = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_wing_l, 26, 56);
    lv_obj_align(s_owl_wing_l, LV_ALIGN_CENTER, -54, 14);
    lv_obj_set_style_bg_color(s_owl_wing_l, lv_color_hex(0x4EB800), 0);
    lv_obj_set_style_border_width(s_owl_wing_l, 0, 0);
    lv_obj_set_style_radius(s_owl_wing_l, 16, 0);

    s_owl_wing_r = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_wing_r, 26, 56);
    lv_obj_align(s_owl_wing_r, LV_ALIGN_CENTER, 54, 14);
    lv_obj_set_style_bg_color(s_owl_wing_r, lv_color_hex(0x4EB800), 0);
    lv_obj_set_style_border_width(s_owl_wing_r, 0, 0);
    lv_obj_set_style_radius(s_owl_wing_r, 16, 0);

    /* Main green body */
    s_owl_body = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_body, 104, 112);
    lv_obj_align(s_owl_body, LV_ALIGN_TOP_MID, 0, 18);
    lv_obj_set_style_bg_color(s_owl_body, lv_color_hex(0x58CC02), 0);
    lv_obj_set_style_border_width(s_owl_body, 0, 0);
    lv_obj_set_style_radius(s_owl_body, 38, 0);
    lv_obj_set_style_pad_all(s_owl_body, 0, 0);
    lv_obj_set_scrollable(s_owl_body, false);

    /* Ear tufts */
    for (int side = -1; side <= 1; side += 2) {
        lv_obj_t *tuft = lv_obj_create(s_owl_rig);
        lv_obj_set_size(tuft, 28, 24);
        lv_obj_align(tuft, LV_ALIGN_TOP_MID, side * 34, 10);
        lv_obj_set_style_bg_color(tuft, lv_color_hex(0x58CC02), 0);
        lv_obj_set_style_border_width(tuft, 0, 0);
        lv_obj_set_style_radius(tuft, 10, 0);
    }

    /* Evolution crest / scholar cap / crown */
    s_owl_hat = lv_obj_create(s_owl_rig);
    lv_obj_set_size(s_owl_hat, 42, 14);
    lv_obj_align(s_owl_hat, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_border_width(s_owl_hat, 0, 0);
    lv_obj_set_style_radius(s_owl_hat, 6, 0);
    lv_obj_set_hidden(s_owl_hat, true);

    /* Lighter green face mask */
    for (int side = -1; side <= 1; side += 2) {
        lv_obj_t *mask = lv_obj_create(s_owl_body);
        lv_obj_set_size(mask, 48, 48);
        lv_obj_align(mask, LV_ALIGN_TOP_MID, side * 22, 18);
        lv_obj_set_style_bg_color(mask, lv_color_hex(0x89E219), 0);
        lv_obj_set_style_border_width(mask, 0, 0);
        lv_obj_set_style_radius(mask, LV_RADIUS_CIRCLE, 0);
    }

    /* Belly patch */
    lv_obj_t *belly = lv_obj_create(s_owl_body);
    lv_obj_set_size(belly, 56, 36);
    lv_obj_align(belly, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(belly, lv_color_hex(0x89E219), 0);
    lv_obj_set_style_border_width(belly, 0, 0);
    lv_obj_set_style_radius(belly, 22, 0);

    s_owl_sclera_l = make_owl_eye(s_owl_body, -22, &s_owl_pupil_l, &s_owl_lid_l);
    s_owl_sclera_r = make_owl_eye(s_owl_body, 22, &s_owl_pupil_r, &s_owl_lid_r);

    /* Cheeks */
    s_owl_cheek_l = lv_obj_create(s_owl_body);
    lv_obj_set_size(s_owl_cheek_l, 16, 8);
    lv_obj_align(s_owl_cheek_l, LV_ALIGN_TOP_MID, -34, 62);
    lv_obj_set_style_bg_color(s_owl_cheek_l, lv_color_hex(0xFF7896), 0);
    lv_obj_set_style_border_width(s_owl_cheek_l, 0, 0);
    lv_obj_set_style_radius(s_owl_cheek_l, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_opa(s_owl_cheek_l, LV_OPA_0, 0);

    s_owl_cheek_r = lv_obj_create(s_owl_body);
    lv_obj_set_size(s_owl_cheek_r, 16, 8);
    lv_obj_align(s_owl_cheek_r, LV_ALIGN_TOP_MID, 34, 62);
    lv_obj_set_style_bg_color(s_owl_cheek_r, lv_color_hex(0xFF7896), 0);
    lv_obj_set_style_border_width(s_owl_cheek_r, 0, 0);
    lv_obj_set_style_radius(s_owl_cheek_r, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_opa(s_owl_cheek_r, LV_OPA_0, 0);

    /* Orange beak */
    s_owl_beak = lv_obj_create(s_owl_body);
    lv_obj_set_size(s_owl_beak, 18, 14);
    lv_obj_align(s_owl_beak, LV_ALIGN_TOP_MID, 0, 56);
    lv_obj_set_style_bg_color(s_owl_beak, lv_color_hex(0xFF9600), 0);
    lv_obj_set_style_border_width(s_owl_beak, 0, 0);
    lv_obj_set_style_radius(s_owl_beak, 8, 0);

    /* Tear */
    s_owl_tear = lv_obj_create(s_owl_body);
    lv_obj_set_size(s_owl_tear, 8, 12);
    lv_obj_align(s_owl_tear, LV_ALIGN_TOP_MID, -28, 56);
    lv_obj_set_style_bg_color(s_owl_tear, lv_color_hex(0x5AE1FF), 0);
    lv_obj_set_style_border_width(s_owl_tear, 0, 0);
    lv_obj_set_style_radius(s_owl_tear, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_hidden(s_owl_tear, true);

    /* Floating mood FX label */
    s_owl_fx_lbl = lv_label_create(s_owl_root);
    lv_obj_set_style_text_font(s_owl_fx_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(s_owl_fx_lbl, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_set_hidden(s_owl_fx_lbl, true);
}

static lv_obj_t *neko_box(lv_obj_t *parent, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_scrollable(o, false);
    return o;
}

/* An outline-only curve: TOP side gives "^" (happy eye), BOTTOM side gives "u" (mouth half). */
static lv_obj_t *neko_curve(lv_obj_t *parent, int w, int h, int thick, lv_border_side_t side)
{
    lv_obj_t *o = neko_box(parent, w, h, NEKO_LINE, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(o, thick, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(side == LV_BORDER_SIDE_TOP ? NEKO_IRIS_TOP : NEKO_LINE), 0);
    lv_obj_set_style_border_side(o, side, 0);
    return o;
}

/* Ears are drawn as real triangles. Rotated objects (style transforms) need a temporary
 * layer buffer on every redraw, and when LVGL's heap can't supply one it crashes. */
static void neko_tri(lv_layer_t *layer, uint32_t color, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                     int32_t x2, int32_t y2)
{
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.opa = LV_OPA_COVER;
    dsc.p[0].x = x0;
    dsc.p[0].y = y0;
    dsc.p[1].x = x1;
    dsc.p[1].y = y1;
    dsc.p[2].x = x2;
    dsc.p[2].y = y2;
    lv_draw_triangle(layer, &dsc);
}

static void neko_ear_draw_cb(lv_event_t *e)
{
    lv_obj_t *ear = lv_event_get_current_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    int32_t side = (int32_t)(intptr_t)lv_event_get_user_data(e);   /* -1 left, +1 right */
    lv_area_t a;
    lv_obj_get_coords(ear, &a);
    int32_t w = lv_area_get_width(&a);
    /* Tip leans outward a little */
    int32_t tip_x = a.x1 + w / 2 + side * 6;

    neko_tri(layer, NEKO_FUR, a.x1, a.y2, tip_x, a.y1, a.x2, a.y2);
    neko_tri(layer, NEKO_EAR_IN, a.x1 + 9, a.y2, tip_x + side * 1, a.y1 + 11, a.x2 - 9, a.y2);
}

static lv_obj_t *make_neko_ear(lv_obj_t *parent, int x_ofs)
{
    lv_obj_t *ear = lv_obj_create(parent);
    lv_obj_set_size(ear, 42, 36);
    lv_obj_align(ear, LV_ALIGN_TOP_MID, x_ofs, NEKO_EAR_Y);
    lv_obj_set_style_bg_opa(ear, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ear, 0, 0);
    lv_obj_set_style_pad_all(ear, 0, 0);
    lv_obj_set_scrollable(ear, false);
    lv_obj_add_event_cb(ear, neko_ear_draw_cb, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)(x_ofs < 0 ? -1 : 1));
    return ear;
}

static lv_obj_t *make_neko_eye(lv_obj_t *head, int x_ofs, lv_obj_t **out_iris, lv_obj_t **out_lid)
{
    /* Clipping socket: holds the iris (moves with gaze) and the eyelid (blinks). */
    lv_obj_t *sock = neko_box(head, 34, 40, NEKO_FUR, 0);
    lv_obj_set_style_bg_opa(sock, LV_OPA_TRANSP, 0);
    lv_obj_align(sock, LV_ALIGN_TOP_MID, x_ofs, 26);

    lv_obj_t *iris = neko_box(sock, 30, 38, NEKO_IRIS_TOP, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(iris, lv_color_hex(NEKO_IRIS_BOT), 0);
    lv_obj_set_style_bg_grad_dir(iris, LV_GRAD_DIR_VER, 0);
    lv_obj_center(iris);

    /* Anime sparkle: one big and one small highlight */
    lv_obj_t *hi1 = neko_box(iris, 12, 12, 0xFFFFFF, LV_RADIUS_CIRCLE);
    lv_obj_align(hi1, LV_ALIGN_TOP_LEFT, 4, 5);
    lv_obj_t *hi2 = neko_box(iris, 5, 5, 0xFFFFFF, LV_RADIUS_CIRCLE);
    lv_obj_align(hi2, LV_ALIGN_BOTTOM_RIGHT, -6, -7);

    lv_obj_t *lid = neko_box(sock, 34, 0, NEKO_FUR, 0);
    lv_obj_align(lid, LV_ALIGN_TOP_MID, 0, 0);

    *out_iris = iris;
    *out_lid = lid;
    return sock;
}

static void build_neko_rig(lv_obj_t *scr)
{
    s_neko_root = lv_obj_create(scr);
    lv_obj_set_size(s_neko_root, 190, 168);
    lv_obj_set_style_bg_opa(s_neko_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_neko_root, 0, 0);
    lv_obj_set_style_pad_all(s_neko_root, 0, 0);
    lv_obj_set_scrollable(s_neko_root, false);

    lv_obj_t *shadow = neko_box(s_neko_root, 96, 12, 0x232B3D, LV_RADIUS_CIRCLE);
    lv_obj_align(shadow, LV_ALIGN_BOTTOM_MID, 0, -2);

    s_neko_rig = lv_obj_create(s_neko_root);
    lv_obj_set_size(s_neko_rig, 180, 152);
    lv_obj_align(s_neko_rig, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_bg_opa(s_neko_rig, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_neko_rig, 0, 0);
    lv_obj_set_style_pad_all(s_neko_rig, 0, 0);
    lv_obj_set_scrollable(s_neko_rig, false);

    /* Tail: overlapping circles curling up behind the body, darker tabby tip */
    for (int i = 0; i < NEKO_TAIL_SEGS; i++) {
        uint32_t col = (i >= NEKO_TAIL_SEGS - 2) ? 0xD9823F : NEKO_STRIPE;
        s_neko_tail_seg[i] = neko_box(s_neko_rig, s_tail_diam[i], s_tail_diam[i], col, LV_RADIUS_CIRCLE);
    }
    neko_tail_place(0);

    /* Small chibi body + paws */
    lv_obj_t *body = neko_box(s_neko_rig, 82, 46, NEKO_FUR, 22);
    lv_obj_align(body, LV_ALIGN_BOTTOM_MID, 0, -8);
    s_neko_paw_l = neko_box(s_neko_rig, 22, 12, 0xFFF7EE, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_paw_l, LV_ALIGN_BOTTOM_MID, -18, -6);
    s_neko_paw_r = neko_box(s_neko_rig, 22, 12, 0xFFF7EE, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_paw_r, LV_ALIGN_BOTTOM_MID, 18, -6);

    s_neko_ear_l = make_neko_ear(s_neko_rig, -38);
    s_neko_ear_r = make_neko_ear(s_neko_rig, 38);

    /* Big round head */
    lv_obj_t *head = neko_box(s_neko_rig, 128, 100, NEKO_FUR, 46);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 20);

    /* Tabby forehead stripes */
    for (int i = -1; i <= 1; i++) {
        lv_obj_t *st = neko_box(head, 6, (i == 0) ? 16 : 12, NEKO_STRIPE, 3);
        lv_obj_align(st, LV_ALIGN_TOP_MID, i * 12, 4);
    }

    make_neko_eye(head, -28, &s_neko_iris_l, &s_neko_lid_l);
    make_neko_eye(head, 28, &s_neko_iris_r, &s_neko_lid_r);

    s_neko_happy_l = neko_curve(head, 26, 16, 4, LV_BORDER_SIDE_TOP);
    lv_obj_align(s_neko_happy_l, LV_ALIGN_TOP_MID, -28, 40);
    lv_obj_set_hidden(s_neko_happy_l, true);
    s_neko_happy_r = neko_curve(head, 26, 16, 4, LV_BORDER_SIDE_TOP);
    lv_obj_align(s_neko_happy_r, LV_ALIGN_TOP_MID, 28, 40);
    lv_obj_set_hidden(s_neko_happy_r, true);

    s_neko_cheek_l = neko_box(head, 18, 9, 0xFF7896, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_cheek_l, LV_ALIGN_TOP_MID, -44, 66);
    lv_obj_set_style_opa(s_neko_cheek_l, LV_OPA_0, 0);
    s_neko_cheek_r = neko_box(head, 18, 9, 0xFF7896, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_cheek_r, LV_ALIGN_TOP_MID, 44, 66);
    lv_obj_set_style_opa(s_neko_cheek_r, LV_OPA_0, 0);

    lv_obj_t *nose = neko_box(head, 9, 6, 0xFF8FA8, 3);
    lv_obj_align(nose, LV_ALIGN_TOP_MID, 0, 68);

    s_neko_mouth_l = neko_curve(head, 12, 9, 2, LV_BORDER_SIDE_BOTTOM);
    lv_obj_align(s_neko_mouth_l, LV_ALIGN_TOP_MID, -5, 70);
    s_neko_mouth_r = neko_curve(head, 12, 9, 2, LV_BORDER_SIDE_BOTTOM);
    lv_obj_align(s_neko_mouth_r, LV_ALIGN_TOP_MID, 5, 70);

    s_neko_mouth_o = neko_box(head, 11, 13, NEKO_LINE, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_mouth_o, LV_ALIGN_TOP_MID, 0, 76);
    lv_obj_set_hidden(s_neko_mouth_o, true);

    s_neko_tear = neko_box(head, 8, 12, 0x5AE1FF, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_tear, LV_ALIGN_TOP_MID, -36, 62);
    lv_obj_set_hidden(s_neko_tear, true);

    /* Whiskers (on the rig so they can reach past the head) */
    for (int side = -1; side <= 1; side += 2) {
        for (int k = 0; k < 2; k++) {
            /* Straight whiskers (no rotation, see neko_ear_draw_cb); the outer one is shorter. */
            lv_obj_t *w = neko_box(s_neko_rig, k == 0 ? 22 : 18, 2, 0xC9A88A, 1);
            lv_obj_align(w, LV_ALIGN_TOP_MID, side * (k == 0 ? 64 : 62), 82 + k * 8);
        }
    }

    /* Collar bell (grows with evolution stage) */
    s_neko_bell = neko_box(s_neko_rig, 14, 14, 0xFDD663, LV_RADIUS_CIRCLE);
    lv_obj_align(s_neko_bell, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_set_hidden(s_neko_bell, true);

    s_neko_fx_lbl = lv_label_create(s_neko_root);
    lv_obj_set_style_text_font(s_neko_fx_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(s_neko_fx_lbl, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_set_hidden(s_neko_fx_lbl, true);

    lv_obj_set_hidden(s_neko_root, true);
}

static lv_obj_t *make_status_chip(lv_obj_t *parent, lv_align_t align, int x_ofs, int y_ofs, lv_obj_t **out_lbl)
{
    lv_obj_t *chip = lv_obj_create(parent);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, 24);
    lv_obj_align(chip, align, x_ofs, y_ofs);
    lv_obj_set_style_bg_color(chip, M3_SURFACE_HIGH, 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip, M3_OUTLINE, 0);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(chip, 10, 0);
    lv_obj_set_style_pad_ver(chip, 3, 0);
    lv_obj_set_scrollable(chip, false);

    lv_obj_t *lbl = lv_label_create(chip);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl, M3_ON_SURFACE, 0);
    lv_label_set_text(lbl, "");
    lv_obj_center(lbl);
    if (out_lbl) {
        *out_lbl = lbl;
    }
    return chip;
}

static void build_buddy_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_BUDDY];

    s_buddy_glow = lv_obj_create(scr);
    lv_obj_set_size(s_buddy_glow, 184, 184);
    lv_obj_align(s_buddy_glow, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_style_bg_color(s_buddy_glow, theme_color(0), 0);
    lv_obj_set_style_bg_opa(s_buddy_glow, LV_OPA_10, 0);
    lv_obj_set_style_border_width(s_buddy_glow, 2, 0);
    lv_obj_set_style_border_color(s_buddy_glow, theme_color(0), 0);
    lv_obj_set_style_border_opa(s_buddy_glow, LV_OPA_20, 0);
    lv_obj_set_style_radius(s_buddy_glow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_scrollable(s_buddy_glow, false);

    s_buddy_lvl_chip = make_status_chip(scr, LV_ALIGN_TOP_LEFT, 8, 8, &s_buddy_lvl_lbl);
    s_buddy_need_chip = make_status_chip(scr, LV_ALIGN_TOP_RIGHT, -8, 8, &s_buddy_need_lbl);

    s_banner_pill = make_status_chip(scr, LV_ALIGN_TOP_MID, 0, 38, &s_banner_lbl);
    lv_obj_set_size(s_banner_pill, LV_SIZE_CONTENT, 28);
    lv_obj_set_style_pad_hor(s_banner_pill, 14, 0);
    lv_obj_set_style_pad_ver(s_banner_pill, 4, 0);
    lv_obj_set_hidden(s_banner_pill, true);

    build_owl_rig(scr);
    lv_obj_align(s_owl_root, LV_ALIGN_CENTER, 0, 6);

    build_neko_rig(scr);
    lv_obj_align(s_neko_root, LV_ALIGN_CENTER, 0, 6);

    build_neko3d(scr);
    lv_obj_align(s_n3d_root, LV_ALIGN_BOTTOM_MID, 0, 0);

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
    lv_obj_set_hidden(s_zzz_lbl, true);

    s_tear = lv_obj_create(scr);
    lv_obj_set_size(s_tear, 8, 12);
    lv_obj_align(s_tear, LV_ALIGN_CENTER, -56, 20);
    lv_obj_set_style_bg_color(s_tear, lv_color_hex(0x78C8FF), 0);
    lv_obj_set_style_border_width(s_tear, 0, 0);
    lv_obj_set_style_radius(s_tear, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_hidden(s_tear, true);
}

static lv_obj_t *make_pill_btn(lv_obj_t *parent, int w, int h, lv_align_t align, int x_ofs, int y_ofs,
                              const char *txt, lv_obj_t **out_lbl)
{
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_align(btn, align, x_ofs, y_ofs);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1B2436), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x2D3B56), 0);
    lv_obj_set_style_radius(btn, 14, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_scrollable(btn, false);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xDCE6F5), 0);
    lv_obj_center(lbl);
    if (out_lbl) {
        *out_lbl = lbl;
    }
    return btn;
}

static void build_clock_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_CLOCK];

    s_clk_greet = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_greet, &lv_font_montserrat_14, 0);
    lv_obj_align(s_clk_greet, LV_ALIGN_TOP_MID, 0, 44);

    s_clk_time = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_time, &lv_font_montserrat_40, 0);
    lv_obj_set_style_text_color(s_clk_time, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_clk_time, LV_ALIGN_CENTER, 0, -28);

    s_clk_date = lv_label_create(scr);
    lv_obj_set_style_text_font(s_clk_date, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_clk_date, lv_color_hex(0x9FB3D1), 0);
    lv_obj_align(s_clk_date, LV_ALIGN_CENTER, 0, 8);

    lv_obj_t *alarm_card = lv_obj_create(scr);
    lv_obj_set_size(alarm_card, lv_pct(90), 86);
    lv_obj_align(alarm_card, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(alarm_card, lv_color_hex(0x151D2C), 0);
    lv_obj_set_style_border_width(alarm_card, 1, 0);
    lv_obj_set_style_border_color(alarm_card, lv_color_hex(0x25324B), 0);
    lv_obj_set_style_radius(alarm_card, 16, 0);
    lv_obj_set_style_pad_all(alarm_card, 8, 0);
    lv_obj_set_scrollable(alarm_card, false);

    s_clk_alarm = lv_label_create(alarm_card);
    lv_obj_set_style_text_font(s_clk_alarm, &lv_font_montserrat_14, 0);
    lv_obj_align(s_clk_alarm, LV_ALIGN_TOP_MID, 0, 2);

    (void)make_pill_btn(alarm_card, 62, 34, LV_ALIGN_BOTTOM_LEFT, 0, 0, "+1 HR", NULL);
    (void)make_pill_btn(alarm_card, 66, 34, LV_ALIGN_BOTTOM_MID, 0, 0, "+1 MIN", NULL);
    s_clk_btn_tog = make_pill_btn(alarm_card, 62, 34, LV_ALIGN_BOTTOM_RIGHT, 0, 0, LV_SYMBOL_BELL " OFF", &s_clk_btn_tog_lbl);
}

static void build_game_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_GAME];

    s_game_mode_lbl = lv_label_create(scr);
    lv_label_set_text(s_game_mode_lbl, "DUEL  •  ORACLE  •  FOCUS (2x TAP)");
    lv_obj_set_style_text_font(s_game_mode_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_game_mode_lbl, M3_ON_SUB, 0);
    lv_obj_align(s_game_mode_lbl, LV_ALIGN_TOP_MID, 0, 36);

    s_game_card = lv_obj_create(scr);
    lv_obj_set_size(s_game_card, lv_pct(86), 132);
    lv_obj_align(s_game_card, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_style_radius(s_game_card, 22, 0);
    lv_obj_set_style_border_width(s_game_card, 2, 0);
    lv_obj_set_style_border_color(s_game_card, lv_color_hex(0x283652), 0);
    lv_obj_set_scrollable(s_game_card, false);

    s_game_icon = lv_label_create(s_game_card);
    lv_label_set_text(s_game_icon, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(s_game_icon, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_game_icon, lv_color_hex(0x5AE1FF), 0);
    lv_obj_align(s_game_icon, LV_ALIGN_TOP_MID, 0, 14);

    s_game_lbl = lv_label_create(s_game_card);
    lv_obj_set_style_text_font(s_game_lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_game_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(s_game_lbl, LV_ALIGN_BOTTOM_MID, 0, -20);

    s_simon_grid = lv_obj_create(scr);
    lv_obj_set_size(s_simon_grid, 204, 132);
    lv_obj_align(s_simon_grid, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_style_bg_opa(s_simon_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_simon_grid, 0, 0);
    lv_obj_set_style_pad_all(s_simon_grid, 0, 0);
    lv_obj_set_scrollable(s_simon_grid, false);
    lv_obj_set_hidden(s_simon_grid, true);

    static const lv_align_t pad_aligns[4] = {
        LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT,
        LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_RIGHT
    };
    for (int i = 0; i < 4; i++) {
        s_simon_pads[i] = lv_obj_create(s_simon_grid);
        lv_obj_set_size(s_simon_pads[i], 96, 60);
        lv_obj_align(s_simon_pads[i], pad_aligns[i], 0, 0);
        lv_obj_set_style_radius(s_simon_pads[i], 14, 0);
        lv_obj_set_style_border_width(s_simon_pads[i], 2, 0);
        lv_obj_set_scrollable(s_simon_pads[i], false);
    }

    s_game_best = lv_label_create(scr);
    lv_obj_set_style_text_font(s_game_best, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_game_best, lv_color_hex(0x50DC8C), 0);
    lv_obj_align(s_game_best, LV_ALIGN_BOTTOM_MID, 0, -18);
}

static void build_net_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_NET];

    /* Wi-Fi Card */
    s_net_wifi_card = lv_obj_create(scr);
    lv_obj_set_size(s_net_wifi_card, lv_pct(90), 82);
    lv_obj_align(s_net_wifi_card, LV_ALIGN_TOP_MID, 0, 40);
    lv_obj_set_style_bg_color(s_net_wifi_card, lv_color_hex(0x151D2C), 0);
    lv_obj_set_style_border_width(s_net_wifi_card, 1, 0);
    lv_obj_set_style_border_color(s_net_wifi_card, lv_color_hex(0x25324B), 0);
    lv_obj_set_style_radius(s_net_wifi_card, 14, 0);
    lv_obj_set_style_pad_all(s_net_wifi_card, 10, 0);
    lv_obj_set_scrollable(s_net_wifi_card, false);

    lv_obj_t *w_ico = lv_label_create(s_net_wifi_card);
    lv_label_set_text(w_ico, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(w_ico, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(w_ico, lv_color_hex(0x5AE1FF), 0);
    lv_obj_align(w_ico, LV_ALIGN_TOP_LEFT, 0, 0);

    s_net_wifi = lv_label_create(s_net_wifi_card);
    lv_obj_set_style_text_font(s_net_wifi, &lv_font_montserrat_14, 0);
    lv_obj_align(s_net_wifi, LV_ALIGN_TOP_LEFT, 28, 2);

    s_net_ip = lv_label_create(s_net_wifi_card);
    lv_obj_set_style_text_font(s_net_ip, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_net_ip, lv_color_hex(0x9FB3D1), 0);
    lv_obj_align(s_net_ip, LV_ALIGN_TOP_LEFT, 2, 28);

    s_net_ntp = lv_label_create(s_net_wifi_card);
    lv_obj_set_style_text_font(s_net_ntp, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_net_ntp, lv_color_hex(0x7D93B8), 0);
    lv_obj_align(s_net_ntp, LV_ALIGN_TOP_LEFT, 2, 46);

    /* Bluetooth Card */
    s_net_bt_card = lv_obj_create(scr);
    lv_obj_set_size(s_net_bt_card, lv_pct(90), 72);
    lv_obj_align(s_net_bt_card, LV_ALIGN_TOP_MID, 0, 130);
    lv_obj_set_style_bg_color(s_net_bt_card, lv_color_hex(0x151D2C), 0);
    lv_obj_set_style_border_width(s_net_bt_card, 1, 0);
    lv_obj_set_style_border_color(s_net_bt_card, lv_color_hex(0x25324B), 0);
    lv_obj_set_style_radius(s_net_bt_card, 14, 0);
    lv_obj_set_style_pad_all(s_net_bt_card, 10, 0);
    lv_obj_set_scrollable(s_net_bt_card, false);

    lv_obj_t *b_ico = lv_label_create(s_net_bt_card);
    lv_label_set_text(b_ico, LV_SYMBOL_BLUETOOTH);
    lv_obj_set_style_text_font(b_ico, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(b_ico, lv_color_hex(0x5AE1FF), 0);
    lv_obj_align(b_ico, LV_ALIGN_TOP_LEFT, 0, 0);

    s_net_bt = lv_label_create(s_net_bt_card);
    lv_obj_set_style_text_font(s_net_bt, &lv_font_montserrat_14, 0);
    lv_obj_align(s_net_bt, LV_ALIGN_TOP_LEFT, 26, 2);

    s_net_mac = lv_label_create(s_net_bt_card);
    lv_obj_set_style_text_font(s_net_mac, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_net_mac, lv_color_hex(0x9FB3D1), 0);
    lv_obj_align(s_net_mac, LV_ALIGN_TOP_LEFT, 2, 32);

    /* Action Pills */
    s_net_btn_l = make_pill_btn(scr, 102, 38, LV_ALIGN_BOTTOM_LEFT, 12, -14, LV_SYMBOL_REFRESH " SYNC", &s_net_btn_l_lbl);
    s_net_btn_r = make_pill_btn(scr, 102, 38, LV_ALIGN_BOTTOM_RIGHT, -12, -14, LV_SYMBOL_WIFI " AP", &s_net_btn_r_lbl);
}

static void build_settings_screen(void)
{
    lv_obj_t *scr = s_screens[MICRO_SCREEN_SETTINGS];
    static const char *icons[] = {LV_SYMBOL_EYE_OPEN, LV_SYMBOL_AUDIO, LV_SYMBOL_IMAGE, LV_SYMBOL_REFRESH};
    static const char *names[] = {"Theme", "Sound", "Brightness", "Rotation"};

    for (int i = 0; i < 4; i++) {
        lv_obj_t *card = lv_obj_create(scr);
        lv_obj_set_size(card, lv_pct(90), 50);
        lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 38 + i * 56);
        lv_obj_set_style_bg_color(card, M3_SURFACE_CARD, 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, M3_OUTLINE, 0);
        lv_obj_set_style_radius(card, 18, 0);
        lv_obj_set_style_pad_hor(card, 10, 0);
        lv_obj_set_style_pad_ver(card, 0, 0);
        lv_obj_set_scrollable(card, false);

        s_set_icon_bg[i] = lv_obj_create(card);
        lv_obj_set_size(s_set_icon_bg[i], 32, 32);
        lv_obj_align(s_set_icon_bg[i], LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_set_style_border_width(s_set_icon_bg[i], 0, 0);
        lv_obj_set_style_radius(s_set_icon_bg[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_scrollable(s_set_icon_bg[i], false);

        s_set_icons[i] = lv_label_create(s_set_icon_bg[i]);
        lv_label_set_text(s_set_icons[i], icons[i]);
        lv_obj_set_style_text_font(s_set_icons[i], &lv_font_montserrat_14, 0);
        lv_obj_center(s_set_icons[i]);

        lv_obj_t *name_lbl = lv_label_create(card);
        lv_label_set_text(name_lbl, names[i]);
        lv_obj_set_style_text_font(name_lbl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(name_lbl, M3_ON_SURFACE, 0);
        lv_obj_align(name_lbl, LV_ALIGN_LEFT_MID, 40, (i == 2) ? -6 : 0);

        s_set_val_bg[i] = lv_obj_create(card);
        lv_obj_set_size(s_set_val_bg[i], LV_SIZE_CONTENT, 24);
        lv_obj_align(s_set_val_bg[i], LV_ALIGN_RIGHT_MID, 0, (i == 2) ? -6 : 0);
        lv_obj_set_style_bg_color(s_set_val_bg[i], M3_SURFACE_HIGH, 0);
        lv_obj_set_style_border_width(s_set_val_bg[i], 0, 0);
        lv_obj_set_style_radius(s_set_val_bg[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_hor(s_set_val_bg[i], 10, 0);
        lv_obj_set_style_pad_ver(s_set_val_bg[i], 3, 0);
        lv_obj_set_scrollable(s_set_val_bg[i], false);

        s_set_vals[i] = lv_label_create(s_set_val_bg[i]);
        lv_obj_set_style_text_font(s_set_vals[i], &lv_font_montserrat_12, 0);
        lv_obj_center(s_set_vals[i]);

        if (i == 2) {
            s_set_bright_bar = lv_bar_create(card);
            lv_obj_set_size(s_set_bright_bar, 134, 5);
            lv_obj_align(s_set_bright_bar, LV_ALIGN_BOTTOM_RIGHT, -2, -4);
            lv_bar_set_range(s_set_bright_bar, 0, 100);
            lv_obj_set_style_bg_color(s_set_bright_bar, M3_SURFACE_BG, LV_PART_MAIN);
            lv_obj_set_style_bg_color(s_set_bright_bar, theme_color(0), LV_PART_INDICATOR);
        }

        s_set_cards[i] = card;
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

static void set_minimal_face_hidden(bool hidden)
{
    lv_obj_t *objs[] = {s_eye_l, s_eye_r, s_mouth, s_cheek_l, s_cheek_r, s_zzz_lbl, s_tear};
    for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++) {
        if (hidden) {
            lv_obj_set_hidden(objs[i], true);
        } else {
            lv_obj_set_hidden(objs[i], false);
        }
    }
}

static void apply_owl_mood_animations(micro_mood_t mood)
{
    lv_anim_delete(s_owl_rig, NULL);
    lv_anim_delete(s_owl_wing_l, NULL);
    lv_anim_delete(s_owl_wing_r, NULL);
    lv_anim_delete(s_owl_lid_l, NULL);
    lv_anim_delete(s_owl_lid_r, NULL);
    lv_anim_delete(s_owl_tear, NULL);
    lv_anim_delete(s_owl_fx_lbl, NULL);

    lv_obj_align(s_owl_rig, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_align(s_owl_wing_l, LV_ALIGN_CENTER, -54, 14);
    lv_obj_align(s_owl_wing_r, LV_ALIGN_CENTER, 54, 14);
    lv_obj_set_size(s_owl_beak, 18, 14);
    lv_obj_set_height(s_owl_lid_l, 0);
    lv_obj_set_height(s_owl_lid_r, 0);
    lv_obj_set_hidden(s_owl_tear, true);
    lv_obj_set_hidden(s_owl_fx_lbl, true);
    lv_obj_set_hidden(s_owl_pupil_l, false);
    lv_obj_set_hidden(s_owl_pupil_r, false);

    bool blush = (mood == MICRO_MOOD_HAPPY || mood == MICRO_MOOD_AFFECTIONATE);
    start_anim(s_owl_cheek_l, anim_opa_cb, lv_obj_get_style_opa(s_owl_cheek_l, 0), blush ? LV_OPA_90 : LV_OPA_0, 220, 0, 0, NULL);
    start_anim(s_owl_cheek_r, anim_opa_cb, lv_obj_get_style_opa(s_owl_cheek_r, 0), blush ? LV_OPA_90 : LV_OPA_0, 220, 0, 0, NULL);

    switch (mood) {
    case MICRO_MOOD_HAPPY:
        /* Jumping & flapping wings! */
        start_anim(s_owl_rig, anim_y_cb, 4, -14, 240, 240, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        start_anim(s_owl_wing_l, anim_y_cb, 14, -10, 220, 220, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_owl_wing_r, anim_y_cb, 14, -10, 220, 220, LV_ANIM_REPEAT_INFINITE, NULL);
        lv_obj_set_size(s_owl_beak, 18, 22);
        lv_label_set_text(s_owl_fx_lbl, "!");
        lv_obj_set_style_text_color(s_owl_fx_lbl, lv_color_hex(0xFFBE46), 0);
        lv_obj_set_hidden(s_owl_fx_lbl, false);
        break;

    case MICRO_MOOD_AFFECTIONATE:
        /* Cozy bounce + floating heart */
        start_anim(s_owl_rig, anim_y_cb, 6, 0, 320, 320, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_owl_lid_l, anim_h_cb, 0, 14, 220, 0, 0, NULL);
        start_anim(s_owl_lid_r, anim_h_cb, 0, 14, 220, 0, 0, NULL);
        lv_obj_set_size(s_owl_beak, 18, 18);
        lv_label_set_text(s_owl_fx_lbl, "<3");
        lv_obj_set_style_text_color(s_owl_fx_lbl, lv_color_hex(0xFF5A82), 0);
        lv_obj_set_hidden(s_owl_fx_lbl, false);
        start_anim(s_owl_fx_lbl, anim_y_cb, 20, -4, 900, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        break;

    case MICRO_MOOD_CURIOUS:
        /* Looking & slight wing raise */
        start_anim(s_owl_wing_r, anim_y_cb, 14, -2, 260, 0, 0, lv_anim_path_overshoot);
        start_anim(s_owl_rig, anim_y_cb, 4, 0, 500, 500, LV_ANIM_REPEAT_INFINITE, NULL);
        lv_label_set_text(s_owl_fx_lbl, "?");
        lv_obj_set_style_text_color(s_owl_fx_lbl, lv_color_hex(0x5AE1FF), 0);
        lv_obj_set_hidden(s_owl_fx_lbl, false);
        break;

    case MICRO_MOOD_SURPRISED:
        /* Quick jump + wings out + open beak */
        start_anim(s_owl_rig, anim_y_cb, 4, -12, 160, 180, 0, lv_anim_path_overshoot);
        start_anim(s_owl_wing_l, anim_y_cb, 14, -6, 160, 0, 0, lv_anim_path_overshoot);
        start_anim(s_owl_wing_r, anim_y_cb, 14, -6, 160, 0, 0, lv_anim_path_overshoot);
        lv_obj_set_size(s_owl_beak, 20, 24);
        lv_label_set_text(s_owl_fx_lbl, "!!");
        lv_obj_set_style_text_color(s_owl_fx_lbl, lv_color_hex(0xFFBE46), 0);
        lv_obj_set_hidden(s_owl_fx_lbl, false);
        break;

    case MICRO_MOOD_DIZZY:
        /* Rapid side-to-side wobble */
        start_anim(s_owl_rig, anim_x_cb, -8, 8, 130, 130, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_owl_lid_l, anim_h_cb, 0, 16, 150, 0, 0, NULL);
        lv_obj_set_size(s_owl_beak, 18, 20);
        break;

    case MICRO_MOOD_SLEEPY:
        /* Heavy eyelids + slow breathing + floating Zzz */
        start_anim(s_owl_rig, anim_y_cb, 6, 10, 1200, 1200, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_owl_lid_l, anim_h_cb, 0, 32, 400, 0, 0, NULL);
        start_anim(s_owl_lid_r, anim_h_cb, 0, 32, 400, 0, 0, NULL);
        lv_label_set_text(s_owl_fx_lbl, "Zzz");
        lv_obj_set_style_text_color(s_owl_fx_lbl, lv_color_hex(0x7896D2), 0);
        lv_obj_set_hidden(s_owl_fx_lbl, false);
        start_anim(s_owl_fx_lbl, anim_y_cb, 18, -6, 1200, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        break;

    case MICRO_MOOD_SAD:
        /* Low droop + falling tear */
        start_anim(s_owl_rig, anim_y_cb, 4, 12, 300, 0, 0, NULL);
        start_anim(s_owl_lid_l, anim_h_cb, 0, 12, 300, 0, 0, NULL);
        start_anim(s_owl_lid_r, anim_h_cb, 0, 12, 300, 0, 0, NULL);
        lv_obj_set_hidden(s_owl_tear, false);
        start_anim(s_owl_tear, anim_y_cb, 52, 86, 900, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_in);
        break;

    case MICRO_MOOD_IDLE:
    default:
        /* Gentle breathing bob */
        start_anim(s_owl_rig, anim_y_cb, 4, 8, 950, 950, LV_ANIM_REPEAT_INFINITE, NULL);
        break;
    }
}

static void neko_show_fx(const char *txt, uint32_t color)
{
    lv_label_set_text(s_neko_fx_lbl, txt);
    lv_obj_set_style_text_color(s_neko_fx_lbl, lv_color_hex(color), 0);
    lv_obj_set_hidden(s_neko_fx_lbl, false);
}

static void neko_happy_eyes(bool on)
{
    lv_obj_set_hidden(s_neko_happy_l, !on);
    lv_obj_set_hidden(s_neko_happy_r, !on);
    lv_obj_set_hidden(lv_obj_get_parent(s_neko_iris_l), on);
    lv_obj_set_hidden(lv_obj_get_parent(s_neko_iris_r), on);
}

static void neko_open_mouth(bool open)
{
    lv_obj_set_hidden(s_neko_mouth_o, !open);
    lv_obj_set_hidden(s_neko_mouth_l, open);
    lv_obj_set_hidden(s_neko_mouth_r, open);
}

static void apply_neko_mood_animations(micro_mood_t mood)
{
    lv_obj_t *animated[] = {s_neko_rig, s_neko_ear_l, s_neko_ear_r, s_neko_lid_l,
                            s_neko_lid_r, s_neko_tear, s_neko_fx_lbl};
    for (size_t i = 0; i < sizeof(animated) / sizeof(animated[0]); i++) {
        lv_anim_delete(animated[i], NULL);
    }

    lv_obj_align(s_neko_rig, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_y(s_neko_ear_l, NEKO_EAR_Y);
    lv_obj_set_y(s_neko_ear_r, NEKO_EAR_Y);
    lv_obj_set_height(s_neko_lid_l, 0);
    lv_obj_set_height(s_neko_lid_r, 0);
    lv_obj_set_hidden(s_neko_tear, true);
    lv_obj_set_hidden(s_neko_fx_lbl, true);
    neko_happy_eyes(false);
    neko_open_mouth(false);

    bool blush = (mood == MICRO_MOOD_HAPPY || mood == MICRO_MOOD_AFFECTIONATE);
    start_anim(s_neko_cheek_l, anim_opa_cb, lv_obj_get_style_opa(s_neko_cheek_l, 0), blush ? LV_OPA_90 : LV_OPA_0, 220, 0, 0, NULL);
    start_anim(s_neko_cheek_r, anim_opa_cb, lv_obj_get_style_opa(s_neko_cheek_r, 0), blush ? LV_OPA_90 : LV_OPA_0, 220, 0, 0, NULL);

    switch (mood) {
    case MICRO_MOOD_HAPPY:
        /* "^ ^" eyes, bouncy hops, fast tail wag */
        neko_happy_eyes(true);
        start_anim(s_neko_rig, anim_y_cb, 4, -12, 240, 240, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        neko_tail_set(TAIL_UP, 10, 450, 0);            /* fast happy wag */
        neko_show_fx("!", 0xFFBE46);
        break;

    case MICRO_MOOD_AFFECTIONATE:
        /* Content "^ ^", slow sway, floating heart */
        neko_happy_eyes(true);
        start_anim(s_neko_rig, anim_y_cb, 6, 0, 320, 320, LV_ANIM_REPEAT_INFINITE, NULL);
        neko_tail_set(TAIL_UP, 7, 1100, 0);            /* contented sway */
        neko_show_fx("<3", 0xFF5A82);
        start_anim(s_neko_fx_lbl, anim_y_cb, 20, -4, 900, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        break;

    case MICRO_MOOD_CURIOUS:
        /* Ear twitch + question mark */
        start_anim(s_neko_ear_r, anim_y_cb, NEKO_EAR_Y, NEKO_EAR_Y - 4, 160, 160, 3, NULL);
        start_anim(s_neko_rig, anim_y_cb, 4, 0, 500, 500, LV_ANIM_REPEAT_INFINITE, NULL);
        neko_tail_set(TAIL_UP, 5, 1600, 0);            /* thoughtful tip flick */
        neko_show_fx("?", 0x5AE1FF);
        break;

    case MICRO_MOOD_SURPRISED:
        /* Startled hop, ears up, "o" mouth, tail flicks up */
        start_anim(s_neko_rig, anim_y_cb, 4, -12, 160, 180, 0, lv_anim_path_overshoot);
        lv_obj_set_y(s_neko_ear_l, NEKO_EAR_Y - 4);
        lv_obj_set_y(s_neko_ear_r, NEKO_EAR_Y - 4);
        neko_tail_set(TAIL_UP, 0, 0, 4);               /* stiff, puffed bottle-brush */
        neko_open_mouth(true);
        neko_show_fx("!!", 0xFFBE46);
        break;

    case MICRO_MOOD_DIZZY:
        /* Wobble, half-lidded eyes, wobbly tail */
        start_anim(s_neko_rig, anim_x_cb, -8, 8, 130, 130, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_neko_lid_l, anim_h_cb, 0, 16, 150, 0, 0, NULL);
        start_anim(s_neko_lid_r, anim_h_cb, 0, 10, 150, 0, 0, NULL);
        neko_tail_set(TAIL_UP, 9, 700, 0);
        neko_open_mouth(true);
        neko_show_fx("@", 0xFFD250);
        break;

    case MICRO_MOOD_SLEEPY:
        /* Eyes close, slow breathing, Zzz */
        start_anim(s_neko_rig, anim_y_cb, 6, 10, 1200, 1200, LV_ANIM_REPEAT_INFINITE, NULL);
        start_anim(s_neko_lid_l, anim_h_cb, 0, 34, 400, 0, 0, NULL);
        start_anim(s_neko_lid_r, anim_h_cb, 0, 34, 400, 0, 0, NULL);
        neko_tail_set(TAIL_DOWN, 3, 3000, 0);          /* resting, barely moving */
        neko_show_fx("Zzz", 0x7896D2);
        start_anim(s_neko_fx_lbl, anim_y_cb, 18, -6, 1200, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_out);
        break;

    case MICRO_MOOD_SAD:
        /* Droopy ears, slumped, falling tear */
        start_anim(s_neko_rig, anim_y_cb, 4, 12, 300, 0, 0, NULL);
        start_anim(s_neko_ear_l, anim_y_cb, NEKO_EAR_Y, NEKO_EAR_Y + 8, 300, 0, 0, NULL);
        start_anim(s_neko_ear_r, anim_y_cb, NEKO_EAR_Y, NEKO_EAR_Y + 8, 300, 0, 0, NULL);
        start_anim(s_neko_lid_l, anim_h_cb, 0, 12, 300, 0, 0, NULL);
        start_anim(s_neko_lid_r, anim_h_cb, 0, 12, 300, 0, 0, NULL);
        neko_tail_set(TAIL_DOWN, 0, 0, 0);             /* tail hangs low */
        lv_obj_set_hidden(s_neko_tear, false);
        start_anim(s_neko_tear, anim_y_cb, 62, 96, 900, 0, LV_ANIM_REPEAT_INFINITE, lv_anim_path_ease_in);
        break;

    case MICRO_MOOD_IDLE:
    default:
        /* Gentle breathing + lazy tail sway */
        start_anim(s_neko_rig, anim_y_cb, 4, 8, 950, 950, LV_ANIM_REPEAT_INFINITE, NULL);
        neko_tail_set(TAIL_UP, 6, 1800, 0);            /* lazy sway */
        break;
    }
}

static void apply_mood_animations(micro_mood_t mood, uint8_t style, lv_color_t accent)
{
    uint8_t st = (uint8_t)(style % 4);
    lv_obj_set_hidden(s_owl_root, st != 0);
    lv_obj_set_hidden(s_neko_root, st != MICRO_STYLE_NEKO);
    lv_obj_set_hidden(s_n3d_root, st != MICRO_STYLE_NEKO3D);
    lv_obj_set_hidden(s_buddy_glow, st == MICRO_STYLE_NEKO3D);   /* the 3D pet uses the whole screen */
    if (st == 0) {
        set_minimal_face_hidden(true);
        apply_owl_mood_animations(mood);
        return;
    }
    if (st == MICRO_STYLE_NEKO) {
        set_minimal_face_hidden(true);
        apply_neko_mood_animations(mood);
        return;
    }
    if (st == MICRO_STYLE_NEKO3D) {
        set_minimal_face_hidden(true);
        apply_neko3d_mood(mood);
        return;
    }

    set_minimal_face_hidden(false);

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

    uint8_t min_style = (style > 0) ? (uint8_t)(style - 1) : 0;
    int32_t radius = (min_style % 3 == 2) ? 6 : ((min_style % 3 == 1) ? 27 : 18);
    lv_obj_set_style_radius(s_eye_l, radius, 0);
    lv_obj_set_style_radius(s_eye_r, radius, 0);

    lv_obj_set_hidden(s_zzz_lbl, true);
    lv_obj_set_hidden(s_tear, true);
    lv_obj_set_hidden(s_pupil_l, false);
    lv_obj_set_hidden(s_pupil_r, false);

    bool show_cheek = (mood == MICRO_MOOD_HAPPY || mood == MICRO_MOOD_AFFECTIONATE || (min_style % 3 == 1));
    start_anim(s_cheek_l, anim_opa_cb, lv_obj_get_style_opa(s_cheek_l, 0), show_cheek ? LV_OPA_80 : LV_OPA_0, 220, 0, 0, NULL);
    start_anim(s_cheek_r, anim_opa_cb, lv_obj_get_style_opa(s_cheek_r, 0), show_cheek ? LV_OPA_80 : LV_OPA_0, 220, 0, 0, NULL);

    lv_obj_align(s_eye_l, LV_ALIGN_CENTER, -46, -16);
    lv_obj_align(s_eye_r, LV_ALIGN_CENTER, 46, -16);

    switch (mood) {
    case MICRO_MOOD_SLEEPY:
        start_anim(s_eye_l, anim_h_cb, lv_obj_get_height(s_eye_l), 10, 350, 0, 0, NULL);
        start_anim(s_eye_r, anim_h_cb, lv_obj_get_height(s_eye_r), 10, 350, 0, 0, NULL);
        lv_obj_set_hidden(s_pupil_l, true);
        lv_obj_set_hidden(s_pupil_r, true);
        lv_obj_set_hidden(s_zzz_lbl, false);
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
        lv_obj_set_hidden(s_tear, false);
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

    /* Update header on active screen (buddy screen has no navbar) */
    char buf[64];
    if (s_hdr_time[s_cur_screen] != NULL) {
        if (m->rtc_valid) {
            snprintf(buf, sizeof(buf), "%02d:%02d", m->now.tm_hour, m->now.tm_min);
        } else {
            snprintf(buf, sizeof(buf), "--:--");
        }
        set_lbl(s_hdr_time[s_cur_screen], buf);
        lv_obj_set_style_text_color(s_hdr_mood[s_cur_screen], accent, 0);

        snprintf(buf, sizeof(buf), "%u%%", m->battery_percent);
        set_lbl(s_hdr_bat[s_cur_screen], buf);
        lv_obj_set_style_text_color(s_hdr_bat[s_cur_screen],
                                    m->low_battery ? lv_color_hex(0xF28B82) : M3_ON_SUB, 0);
    }

    if (s_cur_screen == MICRO_SCREEN_BUDDY) {
        uint8_t stage = micro_personality_get_stage(m->personality);
        uint16_t level = (uint16_t)(m->personality->memory.xp / 25U + 1U);
        if (m->personality->memory.streak_days > 0) {
            snprintf(buf, sizeof(buf), "LV.%u • %ud", level, m->personality->memory.streak_days);
        } else {
            snprintf(buf, sizeof(buf), "LV.%u • %uXP", level, m->personality->memory.xp);
        }
        set_lbl(s_buddy_lvl_lbl, buf);
        lv_obj_set_style_text_color(s_buddy_lvl_lbl, accent, 0);

        if (m->personality->hunger < 35) {
            set_lbl(s_buddy_need_lbl, "HUNGRY");
            lv_obj_set_style_text_color(s_buddy_need_lbl, lv_color_hex(0xFDD663), 0);
        } else if (m->personality->energy < 30) {
            set_lbl(s_buddy_need_lbl, "SLEEPY");
            lv_obj_set_style_text_color(s_buddy_need_lbl, lv_color_hex(0x8AB4F8), 0);
        } else {
            static const char *const neko_stages[] = {"KITTEN", "NEKO", "SCHOLAR", "MASTER"};
            uint8_t st_name = (uint8_t)(m->personality->memory.face_style % 4);
            bool is_neko = st_name == MICRO_STYLE_NEKO || st_name == MICRO_STYLE_NEKO3D;
            set_lbl(s_buddy_need_lbl, is_neko ? neko_stages[stage % 4] : micro_personality_stage_name(stage));
            lv_obj_set_style_text_color(s_buddy_need_lbl, M3_ON_SURFACE, 0);
        }

        if (stage != s_last_stage) {
            s_last_stage = stage;
            /* Neko collar bell: none -> pink -> blue -> gold */
            static const uint32_t bell_col[4] = {0, 0xFF9DB4, 0x8AB4F8, 0xFDD663};
            lv_obj_set_hidden(s_neko_bell, stage == 0);
            if (stage > 0) {
                lv_obj_set_style_bg_color(s_neko_bell, lv_color_hex(bell_col[stage % 4]), 0);
                lv_obj_set_size(s_neko_bell, 10 + 2 * (stage % 4), 10 + 2 * (stage % 4));
            }
            if (stage == 0) {
                lv_obj_set_hidden(s_owl_hat, true);
            } else if (stage == 1) {
                lv_obj_set_hidden(s_owl_hat, false);
                lv_obj_set_size(s_owl_hat, 26, 10);
                lv_obj_set_style_bg_color(s_owl_hat, lv_color_hex(0x89E219), 0);
                lv_obj_set_style_radius(s_owl_hat, 5, 0);
            } else if (stage == 2) {
                lv_obj_set_hidden(s_owl_hat, false);
                lv_obj_set_size(s_owl_hat, 46, 14);
                lv_obj_set_style_bg_color(s_owl_hat, lv_color_hex(0x242A38), 0);
                lv_obj_set_style_border_width(s_owl_hat, 2, 0);
                lv_obj_set_style_border_color(s_owl_hat, lv_color_hex(0x8AB4F8), 0);
                lv_obj_set_style_radius(s_owl_hat, 4, 0);
            } else {
                lv_obj_set_hidden(s_owl_hat, false);
                lv_obj_set_size(s_owl_hat, 42, 16);
                lv_obj_set_style_bg_color(s_owl_hat, lv_color_hex(0xFDD663), 0);
                lv_obj_set_style_border_width(s_owl_hat, 0, 0);
                lv_obj_set_style_radius(s_owl_hat, 6, 0);
            }
        }

        if (m->personality->mood != s_last_mood ||
            m->personality->memory.theme != s_last_theme ||
            m->personality->memory.face_style != s_last_style) {
            s_last_mood = m->personality->mood;
            s_last_theme = m->personality->memory.theme;
            s_last_style = m->personality->memory.face_style;
            lv_obj_set_style_bg_color(s_buddy_glow, accent, 0);
            lv_obj_set_style_border_color(s_buddy_glow, accent, 0);
            apply_mood_animations(s_last_mood, s_last_style, accent);

            lv_mem_monitor_t mon;
            lv_mem_monitor(&mon);
            ESP_LOGI("micro_ui", "show %s mood=%s | lvgl used %u%% (frag %u%%) | heap int %u (min %u) psram %u",
                     (s_last_style % 4) == MICRO_STYLE_NEKO ? "NEKO" : ((s_last_style % 4) == MICRO_STYLE_NEKO3D ? "NEKO3D" : "OWL"),
                     micro_mood_name(s_last_mood), (unsigned)mon.used_pct, (unsigned)mon.frag_pct,
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
        uint8_t style_now = (uint8_t)(m->personality->memory.face_style % 4);
        bool neko = style_now == MICRO_STYLE_NEKO;
        bool neko3d = style_now == MICRO_STYLE_NEKO3D;
        if (m->tickle_anim) {
            start_anim(neko3d ? s_n3d_img : (neko ? s_neko_rig : s_owl_rig), anim_x_cb, -8, 8, 70, 70, 2,
                       lv_anim_path_ease_in_out);
        }
        if (m->walk_anim) {
            if (neko3d) {
                n3d_look_around();   /* a sprite sliding sideways looks odd: turn and look instead */
            } else if (neko) {
                start_walk(s_neko_root, s_neko_paw_l, s_neko_paw_r, -6);
            } else {
                start_walk(s_owl_root, s_owl_foot_l, s_owl_foot_r, -6);
            }
        }
        if (m->gaze_x != s_last_gaze_x) {
            s_last_gaze_x = m->gaze_x;
            if (neko3d) {
                /* sprite pet: no separate eyes */
            } else if (neko) {
                start_anim(s_neko_iris_l, anim_x_cb, lv_obj_get_x_aligned(s_neko_iris_l), m->gaze_x * 3, 220, 0, 0, lv_anim_path_ease_out);
                start_anim(s_neko_iris_r, anim_x_cb, lv_obj_get_x_aligned(s_neko_iris_r), m->gaze_x * 3, 220, 0, 0, lv_anim_path_ease_out);
            } else if ((m->personality->memory.face_style % 4) == 0) {
                start_anim(s_owl_pupil_l, anim_x_cb, lv_obj_get_x(s_owl_pupil_l), m->gaze_x * 6, 220, 0, 0, lv_anim_path_ease_out);
                start_anim(s_owl_pupil_r, anim_x_cb, lv_obj_get_x(s_owl_pupil_r), m->gaze_x * 6, 220, 0, 0, lv_anim_path_ease_out);
            } else {
                start_anim(s_pupil_l, anim_x_cb, lv_obj_get_x(s_pupil_l), m->gaze_x * 8, 220, 0, 0, lv_anim_path_ease_out);
                start_anim(s_pupil_r, anim_x_cb, lv_obj_get_x(s_pupil_r), m->gaze_x * 8, 220, 0, 0, lv_anim_path_ease_out);
            }
        }
        const char *btxt = m->banner_text ? m->banner_text : "";
        set_lbl(s_banner_lbl, btxt);
        if (btxt[0] != '\0') {
            lv_obj_set_hidden(s_banner_pill, false);
            lv_obj_set_style_border_color(s_banner_pill, accent, 0);
        } else {
            lv_obj_set_hidden(s_banner_pill, true);
        }
    } else if (s_cur_screen == MICRO_SCREEN_CLOCK) {
        static const char *wdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        set_lbl(s_clk_greet, micro_day_greeting(m->personality->day_period));
        lv_obj_set_style_text_color(s_clk_greet, accent, 0);
        if (m->rtc_valid) {
            snprintf(buf, sizeof(buf), "%02d:%02d:%02d", m->now.tm_hour, m->now.tm_min, m->now.tm_sec);
            set_lbl(s_clk_time, buf);
            int wd = (m->now.tm_wday >= 0 && m->now.tm_wday < 7) ? m->now.tm_wday : 0;
            snprintf(buf, sizeof(buf), "%s  %02d/%02d/%04d", wdays[wd], m->now.tm_mday, m->now.tm_mon + 1, m->now.tm_year + 1900);
            set_lbl(s_clk_date, buf);
        } else {
            set_lbl(s_clk_time, "--:--:--");
            set_lbl(s_clk_date, "RTC NOT SET");
        }
        if (m->alarm_ringing) {
            set_lbl(s_clk_alarm, LV_SYMBOL_BELL " RINGING! TAP=SNOOZE HOLD=STOP");
            lv_obj_set_style_text_color(s_clk_alarm, lv_color_hex(0xF28B82), 0);
            lv_obj_set_style_border_color(s_clk_btn_tog, lv_color_hex(0xF28B82), 0);
            set_lbl(s_clk_btn_tog_lbl, "STOP");
            lv_obj_set_style_bg_color(s_clk_btn_tog, lv_color_hex(0x3A1E24), 0);
            lv_obj_set_style_text_color(s_clk_btn_tog_lbl, lv_color_hex(0xF28B82), 0);
        } else {
            bool a_on = m->personality->memory.alarm_enabled;
            snprintf(buf, sizeof(buf), LV_SYMBOL_BELL "  ALARM  %02u:%02u  (%s)",
                     m->personality->memory.alarm_hour, m->personality->memory.alarm_min,
                     a_on ? "ON" : "OFF");
            set_lbl(s_clk_alarm, buf);
            lv_obj_set_style_text_color(s_clk_alarm,
                                        a_on ? lv_color_hex(0x50DC8C) : lv_color_hex(0x8CA0C0), 0);
            lv_obj_set_style_border_color(s_clk_btn_tog,
                                          a_on ? lv_color_hex(0x50DC8C) : lv_color_hex(0x2D3B56), 0);
            set_lbl(s_clk_btn_tog_lbl, a_on ? LV_SYMBOL_BELL " ON" : LV_SYMBOL_BELL " OFF");
            lv_obj_set_style_bg_color(s_clk_btn_tog, a_on ? lv_color_hex(0x1E3A2F) : lv_color_hex(0x1B2436), 0);
            lv_obj_set_style_text_color(s_clk_btn_tog_lbl, a_on ? lv_color_hex(0x81C995) : lv_color_hex(0xDCE6F5), 0);
        }
    } else if (s_cur_screen == MICRO_SCREEN_GAME) {
        static const char *const mode_titles[6] = {
            "1/6 REACTION DUEL (2x TAP)",
            "2/6 MAGIC 8-OWL (2x TAP)",
            "3/6 FOCUS BUDDY (2x TAP)",
            "4/6 SIMON SAYS (2x TAP)",
            "5/6 HIGH OR LOW (2x TAP)",
            "6/6 10S TAP BLITZ (2x TAP)"
        };
        static const uint32_t simon_bright[4] = {0x8AB4F8, 0xFDD663, 0xF28B82, 0x81C995};
        static const uint32_t simon_dim[4]    = {0x1D283A, 0x332C1A, 0x331E22, 0x1B3026};

        uint8_t pmode = m->play_mode % 6U;
        set_lbl(s_game_mode_lbl, mode_titles[pmode]);

        if (pmode != s_last_play_mode) {
            s_last_play_mode = pmode;
            s_last_game_phase = (micro_game_phase_t)255;
            start_anim(pmode == 3 ? s_simon_grid : s_game_card, anim_y_cb, -4, 4, 180, 0, 0, lv_anim_path_ease_out);
        }

        if (pmode == 3) {
            lv_obj_set_hidden(s_game_card, true);
            lv_obj_set_hidden(s_simon_grid, false);
            for (int i = 0; i < 4; i++) {
                bool lit = (m->simon_lit_pad == (uint8_t)i);
                lv_obj_set_style_bg_color(s_simon_pads[i], lv_color_hex(lit ? simon_bright[i] : simon_dim[i]), 0);
                lv_obj_set_style_border_color(s_simon_pads[i], lv_color_hex(lit ? 0xFFFFFF : simon_bright[i]), 0);
            }
            if (m->simon_state == 1) {
                snprintf(buf, sizeof(buf), "WATCH SEQUENCE... (LVL %u)", (unsigned)m->simon_level);
                set_lbl(s_game_best, buf);
            } else if (m->simon_state == 2) {
                snprintf(buf, sizeof(buf), "YOUR TURN! TAP PADS (LVL %u)", (unsigned)m->simon_level);
                set_lbl(s_game_best, buf);
            } else if (m->simon_level > 0) {
                snprintf(buf, sizeof(buf), "GAME OVER (LVL %u) • TAP START", (unsigned)m->simon_level);
                set_lbl(s_game_best, buf);
            } else {
                set_lbl(s_game_best, "TAP ANY PAD TO START");
            }
        } else {
            lv_obj_set_hidden(s_simon_grid, true);
            lv_obj_set_hidden(s_game_card, false);
            if (pmode == 1) {
                lv_obj_set_style_bg_color(s_game_card, M3_SURFACE_CARD, 0);
                set_lbl(s_game_icon, LV_SYMBOL_EYE_OPEN);
                lv_obj_set_style_text_color(s_game_icon, accent, 0);
                set_lbl(s_game_lbl, m->oracle_answer ? m->oracle_answer : "TAP OR SHAKE");
                set_lbl(s_game_best, "MAGIC 8-OWL ORACLE");
            } else if (pmode == 2) {
                lv_obj_set_style_bg_color(s_game_card, m->focus_running ? lv_color_hex(0x1B2B3A) : M3_SURFACE_CARD, 0);
                set_lbl(s_game_icon, m->focus_running ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
                lv_obj_set_style_text_color(s_game_icon, m->focus_running ? lv_color_hex(0x81C995) : accent, 0);
                snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)(m->focus_rem_sec / 60U), (unsigned)(m->focus_rem_sec % 60U));
                set_lbl(s_game_lbl, buf);
                set_lbl(s_game_best, m->focus_running ? "STAY FOCUSED (+25 XP)" : "TAP TO START 25M FOCUS");
            } else if (pmode == 4) {
                uint32_t bg_hex = (m->hl_last_result > 0) ? 0x1E3A2F : ((m->hl_last_result < 0) ? 0x3A1E24 : 0x1A1E28);
                lv_obj_set_style_bg_color(s_game_card, lv_color_hex(bg_hex), 0);
                set_lbl(s_game_icon, LV_SYMBOL_SHUFFLE);
                lv_obj_set_style_text_color(s_game_icon, accent, 0);
                snprintf(buf, sizeof(buf), "CARD: %u  (STRK %u)", (unsigned)m->hl_cur_num, (unsigned)m->hl_streak);
                set_lbl(s_game_lbl, buf);
                set_lbl(s_game_best, "TAP LEFT: LOWER  •  RIGHT: HIGHER");
            } else if (pmode == 5) {
                lv_obj_set_style_bg_color(s_game_card, m->blitz_state == 1 ? lv_color_hex(0x2D2440) : M3_SURFACE_CARD, 0);
                set_lbl(s_game_icon, LV_SYMBOL_CHARGE);
                lv_obj_set_style_text_color(s_game_icon, m->blitz_state == 1 ? lv_color_hex(0xFDD663) : accent, 0);
                if (m->blitz_state == 1) {
                    snprintf(buf, sizeof(buf), "%u TAPS (%us)", (unsigned)m->blitz_score, (unsigned)m->blitz_rem_sec);
                } else if (m->blitz_state == 2) {
                    snprintf(buf, sizeof(buf), "DONE! %u TAPS", (unsigned)m->blitz_score);
                } else {
                    snprintf(buf, sizeof(buf), "TAP TO START");
                }
                set_lbl(s_game_lbl, buf);
                snprintf(buf, sizeof(buf), "BEST: %u • TAP OR SHAKE FAST!", (unsigned)m->blitz_best);
                set_lbl(s_game_best, buf);
            } else {
                if (m->game_phase != s_last_game_phase) {
                    s_last_game_phase = m->game_phase;
                    start_anim(s_game_card, anim_y_cb, -4, 4, 180, 0, 0, lv_anim_path_ease_out);
                }
                if (m->game_phase == MICRO_GAME_IDLE) {
                    lv_obj_set_style_bg_color(s_game_card, M3_SURFACE_CARD, 0);
                    set_lbl(s_game_icon, LV_SYMBOL_PLAY);
                    lv_obj_set_style_text_color(s_game_icon, accent, 0);
                    set_lbl(s_game_lbl, "TAP TO START");
                } else if (m->game_phase == MICRO_GAME_WAITING) {
                    lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0xB43C46), 0);
                    set_lbl(s_game_icon, LV_SYMBOL_PAUSE);
                    lv_obj_set_style_text_color(s_game_icon, lv_color_hex(0xFFFFFF), 0);
                    set_lbl(s_game_lbl, "WAIT...");
                } else if (m->game_phase == MICRO_GAME_GO) {
                    lv_obj_set_style_bg_color(s_game_card, lv_color_hex(0x32C86E), 0);
                    set_lbl(s_game_icon, LV_SYMBOL_CHARGE);
                    lv_obj_set_style_text_color(s_game_icon, lv_color_hex(0xFFFFFF), 0);
                    set_lbl(s_game_lbl, "TAP NOW!");
                } else {
                    lv_obj_set_style_bg_color(s_game_card, M3_SURFACE_CARD, 0);
                    if (m->last_reaction_ms == 9999U) {
                        set_lbl(s_game_icon, LV_SYMBOL_CLOSE);
                        lv_obj_set_style_text_color(s_game_icon, lv_color_hex(0xF28B82), 0);
                        set_lbl(s_game_lbl, "TOO EARLY!");
                    } else {
                        set_lbl(s_game_icon, LV_SYMBOL_OK);
                        lv_obj_set_style_text_color(s_game_icon, lv_color_hex(0x50DC8C), 0);
                        snprintf(buf, sizeof(buf), "%lu MS", (unsigned long)m->last_reaction_ms);
                        set_lbl(s_game_lbl, buf);
                    }
                }
                if (m->personality->memory.best_reaction_ms > 0) {
                    snprintf(buf, sizeof(buf), LV_SYMBOL_CHARGE " BEST: %u MS", m->personality->memory.best_reaction_ms);
                    set_lbl(s_game_best, buf);
                } else {
                    set_lbl(s_game_best, "REACTION DUEL");
                }
            }
        }
    } else if (s_cur_screen == MICRO_SCREEN_NET && m->net_info != NULL) {
        const micro_net_info_t *n = m->net_info;
        if (n->wifi_connected) {
            snprintf(buf, sizeof(buf), "%s (%d dBm)", n->ssid[0] ? n->ssid : "CONNECTED", n->rssi);
            set_lbl(s_net_wifi, buf);
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0x50DC8C), 0);
            snprintf(buf, sizeof(buf), "IP: %s", n->ip_str);
            set_lbl(s_net_ip, buf);
            lv_obj_set_style_border_color(s_net_wifi_card, lv_color_hex(0x2D6E52), 0);
        } else if (n->ap_active) {
            set_lbl(s_net_wifi, "AP: MICRO-Buddy");
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0xFFBE46), 0);
            set_lbl(s_net_ip, "PASS: micro1234  192.168.4.1");
            lv_obj_set_style_border_color(s_net_wifi_card, lv_color_hex(0x705824), 0);
        } else {
            set_lbl(s_net_wifi, "WIFI: OFFLINE");
            lv_obj_set_style_text_color(s_net_wifi, lv_color_hex(0xFF6E6E), 0);
            set_lbl(s_net_ip, "TAP AP TO CONFIGURE");
            lv_obj_set_style_border_color(s_net_wifi_card, lv_color_hex(0x25324B), 0);
        }
        snprintf(buf, sizeof(buf), "NTP: %s", n->sntp_synced ? "SYNCED" : "WAITING");
        set_lbl(s_net_ntp, buf);

        if (n->ble_connected) {
            snprintf(buf, sizeof(buf), "BT: %s", n->ble_peer_str);
            set_lbl(s_net_bt, buf);
            lv_obj_set_style_text_color(s_net_bt, lv_color_hex(0x50DC8C), 0);
            lv_obj_set_style_border_color(s_net_bt_card, lv_color_hex(0x2D6E52), 0);
            set_lbl(s_net_btn_l_lbl, LV_SYMBOL_PLAY " MEDIA");
            set_lbl(s_net_btn_r_lbl, LV_SYMBOL_CLOSE " BT DISC");
        } else {
            set_lbl(s_net_bt, "BT: MICRO-Buddy");
            lv_obj_set_style_text_color(s_net_bt, accent, 0);
            lv_obj_set_style_border_color(s_net_bt_card, lv_color_hex(0x25324B), 0);
            set_lbl(s_net_btn_l_lbl, LV_SYMBOL_REFRESH " SYNC");
            set_lbl(s_net_btn_r_lbl, n->ap_active ? LV_SYMBOL_CLOSE " AP OFF" : LV_SYMBOL_WIFI " AP ON");
        }
        snprintf(buf, sizeof(buf), "MAC: %s", n->mac_str);
        set_lbl(s_net_mac, buf);
    } else if (s_cur_screen == MICRO_SCREEN_SETTINGS) {
        static const char *themes[] = {"BLUE", "AMBER", "CORAL", "MINT"};
        static const char *rots[] = {"0°", "90°", "180°", "270°"};
        int h = micro_display_get_height();
        int row_h = (h < 260) ? 40 : 50;
        int step_y = (h < 260) ? 45 : 56;
        uint8_t cur_vals[4] = {
            (uint8_t)(m->personality->memory.theme % 4),
            (uint8_t)(m->personality->memory.sound_enabled ? 1 : 0),
            m->personality->memory.brightness,
            (uint8_t)(m->personality->memory.rotation % 4),
        };
        lv_color_t tbg = tonal_bg(accent);
        for (int i = 0; i < 4; i++) {
            lv_obj_set_height(s_set_cards[i], row_h);
            lv_obj_set_y(s_set_cards[i], 36 + i * step_y);
            lv_obj_set_style_bg_color(s_set_icon_bg[i], tbg, 0);
            lv_obj_set_style_text_color(s_set_icons[i], accent, 0);
            lv_obj_set_style_bg_color(s_set_val_bg[i], tbg, 0);
            lv_obj_set_style_text_color(s_set_vals[i], accent, 0);
            if (s_last_set[i] != 255 && s_last_set[i] != cur_vals[i]) {
                start_anim(s_set_cards[i], anim_x_cb, 10, 0, 180, 0, 0, lv_anim_path_ease_out);
            }
            s_last_set[i] = cur_vals[i];
        }
        set_lbl(s_set_vals[0], themes[cur_vals[0]]);
        set_lbl(s_set_vals[1], cur_vals[1] ? "ON" : "OFF");
        lv_obj_set_style_bg_color(s_set_val_bg[1], cur_vals[1] ? lv_color_hex(0x1E3A2F) : M3_SURFACE_HIGH, 0);
        lv_obj_set_style_text_color(s_set_vals[1], cur_vals[1] ? lv_color_hex(0x81C995) : M3_ON_SUB, 0);
        snprintf(buf, sizeof(buf), "%u%%", cur_vals[2]);
        set_lbl(s_set_vals[2], buf);
        lv_bar_set_value(s_set_bright_bar, cur_vals[2], LV_ANIM_ON);
        lv_obj_set_style_bg_color(s_set_bright_bar, accent, LV_PART_INDICATOR);
        set_lbl(s_set_vals[3], rots[cur_vals[3]]);
    }

    lvgl_port_unlock();
    return ESP_OK;
}
