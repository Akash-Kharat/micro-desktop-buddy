#include "micro_ui.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "micro_display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "neko3d_frames.h"
#include <stdio.h>
#include <string.h>

/* Pre-rendered Neko 3D frames live in the "assets" flash partition (neko3d_frames.bin, made by
 * tools/render3d/png2lvgl.py) and are memory-mapped at start-up, which keeps them out of the app
 * image so two app slots fit for over-the-air updates. */
#define NEKO3D_ASSET_VERSION 1      /* lowest asset version this firmware can use */
static lv_image_dsc_t s_frame_dsc[NEKO3D_FRAMES];
static const lv_image_dsc_t *neko3d_frames[NEKO3D_FRAMES];
static bool s_assets_ok;

typedef struct {
    char magic[4];
    uint32_t version, count, data_off, total, crc;
    uint8_t pad[40];
} n3d_asset_header_t;

typedef struct {
    uint16_t w, h;
    uint32_t off, size, zero;
} n3d_asset_entry_t;

static bool n3d_load_assets(void)
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "assets");
    if (part == NULL) {
        ESP_LOGE("micro_ui", "no assets partition");
        return false;
    }
    n3d_asset_header_t hdr;
    if (esp_partition_read(part, 0, &hdr, sizeof(hdr)) != ESP_OK || memcmp(hdr.magic, "NKA1", 4) != 0 ||
        hdr.total > part->size || hdr.count < NEKO3D_FRAMES || hdr.version < NEKO3D_ASSET_VERSION ||
        hdr.data_off < sizeof(hdr) + hdr.count * sizeof(n3d_asset_entry_t)) {
        ESP_LOGE("micro_ui", "cat assets missing or too old (flash neko3d_frames.bin to the assets partition)");
        return false;
    }
    const uint8_t *base;
    esp_partition_mmap_handle_t mh;
    if (esp_partition_mmap(part, 0, hdr.total, ESP_PARTITION_MMAP_DATA, (const void **)&base, &mh) != ESP_OK) {
        ESP_LOGE("micro_ui", "could not map the assets partition");
        return false;
    }
    const n3d_asset_entry_t *tab = (const n3d_asset_entry_t *)(base + sizeof(hdr));
    for (int i = 0; i < NEKO3D_FRAMES; i++) {
        const n3d_asset_entry_t *e = &tab[i];
        if (e->off < hdr.data_off || e->off + e->size > hdr.total || e->size != (uint32_t)e->w * e->h * 3U) {
            ESP_LOGE("micro_ui", "cat asset frame %d is corrupt", i);
            esp_partition_munmap(mh);
            return false;
        }
        s_frame_dsc[i] = (lv_image_dsc_t){
            .header.magic = LV_IMAGE_HEADER_MAGIC,
            .header.cf = LV_COLOR_FORMAT_RGB565A8,
            .header.w = e->w,
            .header.h = e->h,
            .header.stride = (uint32_t)e->w * 2U,
            .data_size = e->size,
            .data = base + e->off,
        };
        neko3d_frames[i] = &s_frame_dsc[i];
    }
    ESP_LOGI("micro_ui", "cat assets v%u: %u frames mapped (%u KB)", (unsigned)hdr.version, (unsigned)hdr.count,
             (unsigned)(hdr.total / 1024U));
    return true;
}

static bool s_ui_ready = false;
static micro_screen_t s_cur_screen = MICRO_SCREEN_BUDDY;
static micro_mood_t s_last_mood = (micro_mood_t)255;
static uint8_t s_last_theme = 255;

/* Screens */
static lv_obj_t *s_screens[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_time[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_mood[MICRO_SCREEN_COUNT];
static lv_obj_t *s_hdr_bat[MICRO_SCREEN_COUNT];

/* Buddy screen */
static lv_obj_t *s_banner_pill, *s_banner_lbl;
static lv_obj_t *s_buddy_lvl_chip, *s_buddy_lvl_lbl;
static lv_obj_t *s_buddy_need_chip, *s_buddy_need_lbl;

/* Clock widgets */
static lv_obj_t *s_clk_greet, *s_clk_time, *s_clk_date, *s_clk_alarm;
static lv_obj_t *s_clk_btn_tog, *s_clk_btn_tog_lbl;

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

static void anim_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }
static void anim_x_cb(void *var, int32_t v) { lv_obj_set_x((lv_obj_t *)var, v); }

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

/* ===================== Neko 3D: pre-rendered pet with a random behaviour engine =====================
 *
 * The pet is a set of pre-rendered frames (tools/render3d). Each mood has a loop of in-between frames
 * that is played back and forth at a jittered pace with the odd pause, and spontaneous one-shot
 * actions (blink, ear flick, glance, look up, groom, yawn, tail flick, head tilt, hop) are queued at
 * random moments, so the cat never repeats the same pattern.
 */
#define N3D_IMG_Y      (-4)
#define N3D_QUEUE_MAX  48

static lv_obj_t *s_n3d_root, *s_n3d_img, *s_n3d_fx_lbl;
static lv_timer_t *s_n3d_timer;
static micro_mood_t s_n3d_mood = MICRO_MOOD_IDLE;

/* Mood loop: a run of frames played back and forth. */
static uint8_t s_loop_start, s_loop_count, s_loop_pos;
static int8_t s_loop_dir = 1;
static uint16_t s_loop_ms;

/* One-shot action: frames queued ahead of the loop. */
static uint8_t s_q[N3D_QUEUE_MAX];
static uint8_t s_q_len, s_q_pos;
static uint16_t s_q_ms;
static uint32_t s_next_action_ms;

typedef enum { A_BLINK, A_EARFLICK, A_GLANCE, A_LOOKUP, A_GROOM, A_YAWN, A_FLICK, A_TILT, A_HOP, A_COUNT } n3d_action_t;

static uint32_t rnd(uint32_t lo, uint32_t hi)   /* inclusive */
{
    return lv_rand(lo, hi);
}

static void q_reset(uint32_t ms)
{
    s_q_len = 0;
    s_q_pos = 0;
    s_q_ms = (uint16_t)ms;
}

static void q_add(uint32_t frame, uint32_t times)
{
    while (times-- > 0 && s_q_len < N3D_QUEUE_MAX) {
        s_q[s_q_len++] = (uint8_t)frame;
    }
}

static void n3d_hop(int32_t height)
{
    start_anim(s_n3d_img, anim_y_cb, N3D_IMG_Y, N3D_IMG_Y - height, 140, 170, 0, lv_anim_path_ease_out);
}

static void n3d_wiggle(void)
{
    start_anim(s_n3d_img, anim_x_cb, -7, 7, 60, 60, 3, lv_anim_path_ease_in_out);
}

/* Queue one spontaneous action. Every action is built with random holds and repeats. */
static void n3d_action(n3d_action_t a)
{
    const uint32_t I = NEKO3D_IDLE_START;
    const uint32_t B = NEKO3D_BLINK_START;
    switch (a) {
    case A_BLINK:
        q_reset(rnd(40, 60));
        q_add(B, 1);
        q_add(B + 1, rnd(1, 2));
        q_add(B, 1);
        if (rnd(0, 3) == 0) {            /* a quick double blink */
            q_add(I, rnd(1, 3));
            q_add(B, 1);
            q_add(B + 1, 1);
            q_add(B, 1);
        }
        break;
    case A_EARFLICK: {
        uint32_t e = NEKO3D_EARFLICK_START + (rnd(0, 1) ? 0 : 2);   /* right or left ear */
        q_reset(rnd(35, 55));
        uint32_t n = rnd(1, 3);
        for (uint32_t k = 0; k < n; k++) {
            q_add(e, 1);
            q_add(e + 1, rnd(1, 2));
            q_add(e, 1);
            q_add(I, rnd(0, 2));
        }
        break;
    }
    case A_GLANCE: {
        const uint32_t G = NEKO3D_GLANCE_START;
        bool left = rnd(0, 1);
        q_reset(rnd(60, 95));
        q_add(left ? G + 1 : G + 2, 1);
        q_add(left ? G : G + 3, rnd(3, 12));
        q_add(left ? G + 1 : G + 2, 1);
        if (rnd(0, 1)) {                 /* and the other way too */
            q_add(I, rnd(1, 4));
            q_add(left ? G + 2 : G + 1, 1);
            q_add(left ? G + 3 : G, rnd(3, 10));
            q_add(left ? G + 2 : G + 1, 1);
        }
        q_add(I, 1);
        break;
    }
    case A_LOOKUP: {
        const uint32_t L = NEKO3D_LOOKUP_START;
        q_reset(rnd(70, 100));
        q_add(L, 1);
        q_add(L + 1, rnd(2, 6));
        q_add(L + 2, rnd(2, 8));
        if (rnd(0, 1)) {
            q_add(L + 1, rnd(1, 4));     /* following something with its eyes */
            q_add(L + 2, rnd(1, 4));
        }
        q_add(L + 1, 1);
        q_add(L, 1);
        break;
    }
    case A_GROOM: {
        const uint32_t G = NEKO3D_GROOM_START;
        q_reset(rnd(100, 140));
        q_add(G, 1);
        uint32_t n = rnd(2, 4);
        for (uint32_t k = 0; k < n; k++) {
            q_add(G + 1, 1);
            q_add(G + 2, rnd(1, 2));
            q_add(G + 3, 1);
            q_add(G + 2, 1);
        }
        q_add(G + 1, 1);
        q_add(G, 1);
        break;
    }
    case A_YAWN: {
        const uint32_t Y = NEKO3D_YAWN_START;
        q_reset(rnd(100, 140));
        q_add(Y, 1);
        q_add(Y + 1, 1);
        q_add(Y + 2, rnd(3, 7));
        q_add(Y + 1, 1);
        q_add(Y + 3, 1);
        q_add(B + 1, rnd(1, 3));
        q_add(B, 1);
        break;
    }
    case A_FLICK: {
        const uint32_t F = NEKO3D_FLICK_START;
        q_reset(rnd(45, 70));
        uint32_t n = rnd(1, 2);
        for (uint32_t k = 0; k < n; k++) {
            q_add(F, 1);
            q_add(F + 1, rnd(1, 2));
            q_add(F + 2, 1);
            q_add(F + 3, 1);
        }
        q_add(I, 1);
        break;
    }
    case A_TILT: {
        q_reset(rnd(110, 160));
        uint32_t n = NEKO3D_CURIOUS_COUNT * rnd(1, 2);
        for (uint32_t k = 0; k < n; k++) {
            q_add(NEKO3D_CURIOUS_START + k % NEKO3D_CURIOUS_COUNT, 1);
        }
        q_add(I, 1);
        break;
    }
    case A_HOP:
    default:
        n3d_hop((int32_t)rnd(5, 14));
        return;
    }
    s_q_pos = 0;
}

/* Which spontaneous action fits the current mood (-1: none this time). */
static int n3d_pick_action(void)
{
    /*                               BLINK EAR GLANCE UP GROOM YAWN FLICK TILT HOP */
    static const uint8_t calm[A_COUNT] = {26, 16, 14, 10, 7, 4, 12, 7, 4};
    switch (s_n3d_mood) {
    case MICRO_MOOD_IDLE:
    case MICRO_MOOD_CURIOUS: {
        uint32_t sum = 0;
        for (int i = 0; i < A_COUNT; i++) {
            sum += calm[i];
        }
        uint32_t r = rnd(0, sum - 1);
        for (int i = 0; i < A_COUNT; i++) {
            if (r < calm[i]) {
                return i;
            }
            r -= calm[i];
        }
        return A_BLINK;
    }
    case MICRO_MOOD_HAPPY:
    case MICRO_MOOD_SURPRISED:
    case MICRO_MOOD_DIZZY:
        return rnd(0, 1) ? A_HOP : -1;
    case MICRO_MOOD_AFFECTIONATE:
        return rnd(0, 2) == 0 ? A_HOP : -1;
    default:
        return -1;   /* sleepy / sad: stay put */
    }
}

static uint32_t n3d_action_gap(void)
{
    switch (s_n3d_mood) {
    case MICRO_MOOD_IDLE:    return rnd(800, 4200);
    case MICRO_MOOD_CURIOUS: return rnd(1200, 3800);
    case MICRO_MOOD_HAPPY:   return rnd(900, 3000);
    default:                 return rnd(2500, 7000);
    }
}

static void n3d_timer_cb(lv_timer_t *t)
{
    if (s_n3d_img == NULL || s_loop_count == 0 || s_cur_screen != MICRO_SCREEN_BUDDY) {
        return;
    }
    uint32_t now = lv_tick_get();
    if (s_q_pos >= s_q_len && (int32_t)(now - s_next_action_ms) >= 0) {
        s_next_action_ms = now + n3d_action_gap();
        int a = n3d_pick_action();
        if (a >= 0) {
            n3d_action((n3d_action_t)a);
        }
    }

    uint8_t f;
    if (s_q_pos < s_q_len) {
        f = s_q[s_q_pos++];
        lv_timer_set_period(t, s_q_ms);
    } else {
        if (s_loop_count > 1) {
            if (rnd(0, 14) == 0) {
                s_loop_dir = (int8_t)-s_loop_dir;      /* swish the other way for a while */
            }
            s_loop_pos = (uint8_t)((s_loop_pos + s_loop_count + s_loop_dir) % s_loop_count);
        }
        f = (uint8_t)(s_loop_start + s_loop_pos);
        uint32_t ms = s_loop_ms * rnd(70, 135) / 100;
        if (rnd(0, 22) == 0) {
            ms += rnd(250, 900);                       /* a little pause, as if thinking */
        }
        lv_timer_set_period(t, ms);
    }
    lv_image_set_src(s_n3d_img, neko3d_frames[f]);
}

static void build_neko3d(lv_obj_t *scr)
{
    s_n3d_root = lv_obj_create(scr);
    lv_obj_set_size(s_n3d_root, 240, 246);   /* full screen below the status chips */
    lv_obj_set_style_bg_opa(s_n3d_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_n3d_root, 0, 0);
    lv_obj_set_style_pad_all(s_n3d_root, 0, 0);
    lv_obj_set_scrollable(s_n3d_root, false);
    lv_obj_align(s_n3d_root, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_assets_ok = n3d_load_assets();
    if (!s_assets_ok) {
        lv_obj_t *msg = lv_label_create(s_n3d_root);
        lv_label_set_text(msg, "Cat files missing.\nPlease reflash.");
        lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(msg, M3_ON_SUB, 0);
        lv_obj_center(msg);
        return;
    }

    s_n3d_img = lv_image_create(s_n3d_root);
    lv_image_set_src(s_n3d_img, neko3d_frames[NEKO3D_IDLE_START]);
    lv_obj_align(s_n3d_img, LV_ALIGN_BOTTOM_MID, 0, N3D_IMG_Y);

    s_n3d_fx_lbl = lv_label_create(s_n3d_root);
    lv_obj_set_style_text_font(s_n3d_fx_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(s_n3d_fx_lbl, LV_ALIGN_TOP_RIGHT, -16, 8);
    lv_obj_set_hidden(s_n3d_fx_lbl, true);

    s_n3d_timer = lv_timer_create(n3d_timer_cb, 100, NULL);
}

static void apply_neko3d_mood(micro_mood_t mood)
{
    if (!s_assets_ok) {
        return;
    }
    lv_anim_delete(s_n3d_img, NULL);
    lv_obj_align(s_n3d_img, LV_ALIGN_BOTTOM_MID, 0, N3D_IMG_Y);
    lv_obj_set_hidden(s_n3d_fx_lbl, true);
    s_n3d_mood = mood;
    q_reset(60);

    const char *fx = NULL;
    uint32_t fx_col = 0;
    switch (mood) {
    case MICRO_MOOD_HAPPY:
        s_loop_start = NEKO3D_HAPPY_START; s_loop_count = NEKO3D_HAPPY_COUNT; s_loop_ms = 95;
        n3d_hop(12);
        fx = "!";
        fx_col = 0xFFBE46;
        break;
    case MICRO_MOOD_AFFECTIONATE:
        s_loop_start = NEKO3D_LOVE_START; s_loop_count = NEKO3D_LOVE_COUNT; s_loop_ms = 170;
        fx = "<3";
        fx_col = 0xFF5A82;
        break;
    case MICRO_MOOD_CURIOUS:
        s_loop_start = NEKO3D_CURIOUS_START; s_loop_count = NEKO3D_CURIOUS_COUNT; s_loop_ms = 160;
        fx = "?";
        fx_col = 0x5AE1FF;
        break;
    case MICRO_MOOD_SURPRISED:
        s_loop_start = NEKO3D_SURPRISED_START; s_loop_count = NEKO3D_SURPRISED_COUNT; s_loop_ms = 70;
        n3d_hop(14);
        fx = "!!";
        fx_col = 0xFFBE46;
        break;
    case MICRO_MOOD_DIZZY:
        s_loop_start = NEKO3D_DIZZY_START; s_loop_count = NEKO3D_DIZZY_COUNT; s_loop_ms = 110;
        fx = "@";
        fx_col = 0xFFD250;
        break;
    case MICRO_MOOD_SLEEPY:
        s_loop_start = NEKO3D_SLEEPY_START; s_loop_count = NEKO3D_SLEEPY_COUNT; s_loop_ms = 300;
        n3d_action(A_YAWN);              /* settles down with a yawn */
        fx = "Zzz";
        fx_col = 0x7896D2;
        break;
    case MICRO_MOOD_SAD:
        s_loop_start = NEKO3D_SAD_START; s_loop_count = NEKO3D_SAD_COUNT; s_loop_ms = 260;
        break;
    case MICRO_MOOD_IDLE:
    default:
        s_loop_start = NEKO3D_IDLE_START; s_loop_count = NEKO3D_IDLE_COUNT; s_loop_ms = 115;
        break;
    }
    s_loop_pos = 0;
    s_next_action_ms = lv_tick_get() + rnd(400, 1600);
    if (fx != NULL) {
        lv_label_set_text(s_n3d_fx_lbl, fx);
        lv_obj_set_style_text_color(s_n3d_fx_lbl, lv_color_hex(fx_col), 0);
        lv_obj_set_hidden(s_n3d_fx_lbl, false);
    }
}

/* React to what the user just did; the reaction itself is picked at random. */
static void n3d_react(micro_pet_react_t r)
{
    if (!s_assets_ok) {
        return;
    }
    bool calm = (s_n3d_mood == MICRO_MOOD_IDLE || s_n3d_mood == MICRO_MOOD_CURIOUS);
    switch (r) {
    case MICRO_PET_REACT_POKE:
        if (calm) {
            static const n3d_action_t pokes[] = {A_EARFLICK, A_EARFLICK, A_LOOKUP, A_BLINK, A_GLANCE, A_TILT, A_HOP};
            n3d_action(pokes[rnd(0, sizeof(pokes) / sizeof(pokes[0]) - 1)]);
        } else {
            n3d_hop((int32_t)rnd(4, 10));
        }
        break;
    case MICRO_PET_REACT_TICKLE:
        n3d_wiggle();
        n3d_hop(10);
        break;
    case MICRO_PET_REACT_FEED:
        n3d_action(A_GROOM);             /* licks its paw after the meal */
        break;
    case MICRO_PET_REACT_HUG:
        n3d_hop(6);
        break;
    default:
        return;
    }
    s_next_action_ms = lv_tick_get() + rnd(1500, 3500);
}

static lv_obj_t *create_base_screen(int idx)
{
    static const char *page_titles[MICRO_SCREEN_COUNT] = {"", "CLOCK", "CONNECT", "SETTINGS"};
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

    /* Minimal Google-style page indicator dots */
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

    build_neko3d(scr);

    s_buddy_lvl_chip = make_status_chip(scr, LV_ALIGN_TOP_LEFT, 8, 8, &s_buddy_lvl_lbl);
    s_buddy_need_chip = make_status_chip(scr, LV_ALIGN_TOP_RIGHT, -8, 8, &s_buddy_need_lbl);

    s_banner_pill = make_status_chip(scr, LV_ALIGN_TOP_MID, 0, 38, &s_banner_lbl);
    lv_obj_set_size(s_banner_pill, LV_SIZE_CONTENT, 28);
    lv_obj_set_style_pad_hor(s_banner_pill, 14, 0);
    lv_obj_set_style_pad_ver(s_banner_pill, 4, 0);
    lv_obj_set_hidden(s_banner_pill, true);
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
    build_net_screen();
    build_settings_screen();

    lv_screen_load(s_screens[MICRO_SCREEN_BUDDY]);
    s_cur_screen = MICRO_SCREEN_BUDDY;
    s_ui_ready = true;

    lvgl_port_unlock();
    return ESP_OK;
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
        uint16_t level = micro_personality_get_level(m->personality);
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
            set_lbl(s_buddy_need_lbl, micro_personality_stage_name(stage));
            lv_obj_set_style_text_color(s_buddy_need_lbl, M3_ON_SURFACE, 0);
        }

        if (m->personality->mood != s_last_mood || m->personality->memory.theme != s_last_theme) {
            s_last_mood = m->personality->mood;
            s_last_theme = m->personality->memory.theme;
            apply_neko3d_mood(s_last_mood);

            lv_mem_monitor_t mon;
            lv_mem_monitor(&mon);
            ESP_LOGI("micro_ui", "show NEKO3D mood=%s | lvgl used %u%% (frag %u%%) | heap int %u (min %u) psram %u",
                     micro_mood_name(s_last_mood), (unsigned)mon.used_pct, (unsigned)mon.frag_pct,
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
        if (m->pet_react != MICRO_PET_REACT_NONE) {
            n3d_react(m->pet_react);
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
