#include "micro_ui.h"
#include "micro_board.h"
#include "micro_display.h"
#include <stdio.h>
#include <stdlib.h>

/* Minimalist 5x7 font (subset: space, 0-9, :, %, +, -, A-Z) */
typedef struct {
    char ch;
    uint8_t cols[5];
} glyph_5x7_t;

static const glyph_5x7_t s_font[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    {'%', {0x23, 0x13, 0x08, 0x64, 0x62}},
    {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
    {':', {0x00, 0x36, 0x36, 0x00, 0x00}},
    {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}},
    {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x42, 0x61, 0x51, 0x49, 0x46}},
    {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
    {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}},
    {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
    {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}},
    {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
    {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}},
    {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}},
    {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}},
    {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
    {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
    {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}},
    {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}},
    {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
    {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
    {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}},
    {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
    {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
    {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}},
    {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
    {'S', {0x46, 0x49, 0x49, 0x49, 0x31}},
    {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
    {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
    {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
    {'X', {0x63, 0x14, 0x08, 0x14, 0x63}},
    {'Y', {0x07, 0x08, 0x70, 0x08, 0x07}},
    {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}},
};

static inline void put_pixel(uint16_t *fb, int x, int y, uint16_t color)
{
    if (x >= 0 && x < MICRO_LCD_WIDTH && y >= 0 && y < MICRO_LCD_HEIGHT) {
        fb[y * MICRO_LCD_WIDTH + x] = color;
    }
}

static void fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            put_pixel(fb, px, py, color);
        }
    }
}

static void fill_circle(uint16_t *fb, int cx, int cy, int r, uint16_t color)
{
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) {
                put_pixel(fb, cx + dx, cy + dy, color);
            }
        }
    }
}

static void fill_rounded_rect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t color)
{
    fill_rect(fb, x + r, y, w - 2 * r, h, color);
    fill_rect(fb, x, y + r, w, h - 2 * r, color);
    fill_circle(fb, x + r, y + r, r, color);
    fill_circle(fb, x + w - r - 1, y + r, r, color);
    fill_circle(fb, x + r, y + h - r - 1, r, color);
    fill_circle(fb, x + w - r - 1, y + h - r - 1, r, color);
}

static const uint8_t *find_glyph(char ch)
{
    for (size_t i = 0; i < sizeof(s_font) / sizeof(s_font[0]); i++) {
        if (s_font[i].ch == ch) {
            return s_font[i].cols;
        }
    }
    return s_font[0].cols;
}

static void draw_text(uint16_t *fb, int x, int y, const char *str, int scale, uint16_t color)
{
    int cx = x;
    while (*str) {
        const uint8_t *cols = find_glyph(*str);
        for (int col = 0; col < 5; col++) {
            uint8_t bits = cols[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    fill_rect(fb, cx + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
        cx += 6 * scale;
        str++;
    }
}

static void draw_eye_pair(uint16_t *fb, const micro_ui_model_t *m, uint16_t bg)
{
    micro_mood_t mood = m->personality->mood;
    bool blink = ((m->frame_count % 45) == 0);

    uint16_t eye_color = micro_rgb565(90, 225, 255);
    uint16_t blush_color = micro_rgb565(255, 110, 140);
    uint16_t pupil_color = micro_rgb565(18, 26, 40);

    if (mood == MICRO_MOOD_AFFECTIONATE) {
        eye_color = micro_rgb565(255, 130, 170);
    } else if (mood == MICRO_MOOD_DIZZY) {
        eye_color = micro_rgb565(255, 210, 80);
    } else if (mood == MICRO_MOOD_SLEEPY) {
        eye_color = micro_rgb565(120, 150, 210);
    }

    const int lx = 74;
    const int rx = 166;
    const int ey = 128;

    if (blink || mood == MICRO_MOOD_SLEEPY) {
        /* Half-closed or blinked eyes */
        fill_rounded_rect(fb, lx - 26, ey + 6, 52, 10, 4, eye_color);
        fill_rounded_rect(fb, rx - 26, ey + 6, 52, 10, 4, eye_color);
        if (mood == MICRO_MOOD_SLEEPY) {
            int drift = (int)(m->frame_count % 12);
            draw_text(fb, 185, 78 - drift, "ZZ", 2, eye_color);
        }
        return;
    }

    if (mood == MICRO_MOOD_HAPPY || mood == MICRO_MOOD_AFFECTIONATE) {
        /* Happy upward arcs */
        fill_circle(fb, lx, ey + 6, 26, eye_color);
        fill_circle(fb, lx, ey + 18, 24, bg);
        fill_circle(fb, rx, ey + 6, 26, eye_color);
        fill_circle(fb, rx, ey + 18, 24, bg);
        /* Rosy cheeks */
        fill_rounded_rect(fb, lx - 34, ey + 28, 22, 10, 5, blush_color);
        fill_rounded_rect(fb, rx + 12, ey + 28, 22, 10, 5, blush_color);
        return;
    }

    if (mood == MICRO_MOOD_DIZZY) {
        /* X-shaped dizzy eyes */
        for (int i = -16; i <= 16; i++) {
            fill_rect(fb, lx + i - 2, ey + i - 2, 5, 5, eye_color);
            fill_rect(fb, lx + i - 2, ey - i - 2, 5, 5, eye_color);
            fill_rect(fb, rx + i - 2, ey + i - 2, 5, 5, eye_color);
            fill_rect(fb, rx + i - 2, ey - i - 2, 5, 5, eye_color);
        }
        return;
    }

    /* Standard expressive rounded eyes (IDLE / CURIOUS) */
    int l_h = 56;
    int r_h = (mood == MICRO_MOOD_CURIOUS) ? 66 : 56;
    fill_rounded_rect(fb, lx - 26, ey - l_h / 2, 52, l_h, 16, eye_color);
    fill_rounded_rect(fb, rx - 26, ey - r_h / 2, 52, r_h, 16, eye_color);

    int gx = m->gaze_x * 7;
    int gy = m->gaze_y * 6;
    fill_circle(fb, lx + gx, ey + gy, 10, pupil_color);
    fill_circle(fb, rx + gx, ey + gy, 10, pupil_color);
    fill_circle(fb, lx + gx - 4, ey + gy - 4, 3, micro_rgb565(255, 255, 255));
    fill_circle(fb, rx + gx - 4, ey + gy - 4, 3, micro_rgb565(255, 255, 255));
}

esp_err_t micro_ui_render(const micro_ui_model_t *model)
{
    if (model == NULL || model->personality == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t *fb = micro_display_get_fb();
    if (fb == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t bg = micro_rgb565(14, 18, 27);
    uint16_t bar_bg = micro_rgb565(24, 31, 46);
    uint16_t text_fg = micro_rgb565(220, 230, 245);
    uint16_t accent = micro_rgb565(90, 225, 255);

    micro_display_clear(bg);

    /* Top Status Bar */
    fill_rect(fb, 0, 0, MICRO_LCD_WIDTH, 34, bar_bg);
    char time_buf[16];
    if (model->rtc_valid) {
        snprintf(time_buf, sizeof(time_buf), "%02d:%02d", model->now.tm_hour, model->now.tm_min);
    } else {
        snprintf(time_buf, sizeof(time_buf), "--:--");
    }
    draw_text(fb, 10, 10, time_buf, 2, text_fg);

    const char *mood_str = micro_mood_name(model->personality->mood);
    draw_text(fb, 88, 10, mood_str, 2, accent);

    char bat_buf[8];
    snprintf(bat_buf, sizeof(bat_buf), "%3u%%", model->battery_percent);
    draw_text(fb, 184, 10, bat_buf, 2, text_fg);

    /* Buddy Face */
    draw_eye_pair(fb, model, bg);

    /* Mouth */
    if (model->personality->mood == MICRO_MOOD_HAPPY ||
        model->personality->mood == MICRO_MOOD_AFFECTIONATE) {
        fill_circle(fb, 120, 192, 16, accent);
        fill_circle(fb, 120, 184, 16, bg);
    } else if (model->personality->mood == MICRO_MOOD_DIZZY) {
        fill_circle(fb, 120, 194, 9, accent);
        fill_circle(fb, 120, 194, 4, bg);
    } else {
        fill_rounded_rect(fb, 104, 192, 32, 6, 3, accent);
    }

    /* Bottom Stat Bars (Energy & Happiness) */
    fill_rounded_rect(fb, 24, 242, 192, 10, 4, bar_bg);
    int energy_w = (192 * model->personality->energy) / 100;
    if (energy_w > 4) {
        fill_rounded_rect(fb, 24, 242, energy_w, 10, 4, micro_rgb565(80, 220, 140));
    }

    fill_rounded_rect(fb, 24, 258, 192, 10, 4, bar_bg);
    int happy_w = (192 * model->personality->happiness) / 100;
    if (happy_w > 4) {
        fill_rounded_rect(fb, 24, 258, happy_w, 10, 4, micro_rgb565(255, 150, 190));
    }

    return micro_display_flush();
}
