#include "micro_display.h"
#include "micro_board.h"
#include "micro_spi.h"
#include "driver/ledc.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"

static const char *TAG = "micro_display";

#define LCD_BL_LEDC_TIMER   LEDC_TIMER_0
#define LCD_BL_LEDC_MODE    LEDC_LOW_SPEED_MODE
#define LCD_BL_LEDC_CHANNEL LEDC_CHANNEL_0
#define LCD_BL_LEDC_RES     LEDC_TIMER_10_BIT

static esp_lcd_panel_io_handle_t s_io_handle = NULL;
static esp_lcd_panel_handle_t s_panel = NULL;
static lv_display_t *s_lv_disp = NULL;
static uint8_t s_rotation = 0;

static esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = LCD_BL_LEDC_MODE,
        .duty_resolution = LCD_BL_LEDC_RES,
        .timer_num = LCD_BL_LEDC_TIMER,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    ledc_channel_config_t ch_cfg = {
        .gpio_num = MICRO_PIN_LCD_BL,
        .speed_mode = LCD_BL_LEDC_MODE,
        .channel = LCD_BL_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LCD_BL_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    return ledc_channel_config(&ch_cfg);
}

esp_err_t micro_display_init(void)
{
    if (s_panel != NULL) {
        return ESP_OK;
    }

    ESP_ERROR_CHECK(micro_spi_init());
    ESP_ERROR_CHECK(backlight_init());

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = MICRO_PIN_LCD_DC,
        .cs_gpio_num = MICRO_PIN_LCD_CS,
        .pclk_hz = MICRO_LCD_SPI_FREQ_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)MICRO_LCD_SPI_HOST, &io_cfg, &s_io_handle));

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = MICRO_PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(s_io_handle, &panel_cfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(s_panel, MICRO_LCD_X_OFFSET, MICRO_LCD_Y_OFFSET));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = s_io_handle,
        .panel_handle = s_panel,
        .buffer_size = MICRO_LCD_WIDTH * 40,
        .double_buffer = true,
        .hres = MICRO_LCD_WIDTH,
        .vres = MICRO_LCD_HEIGHT,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = 1,
            .swap_bytes = 1,
        },
    };
    s_lv_disp = lvgl_port_add_disp(&disp_cfg);
    if (s_lv_disp == NULL) {
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(micro_display_set_backlight(80));
    ESP_LOGI(TAG, "ST7789V2 + LVGL initialized (%dx%d)", MICRO_LCD_WIDTH, MICRO_LCD_HEIGHT);
    return ESP_OK;
}

esp_err_t micro_display_set_rotation(uint8_t rot)
{
    if (s_panel == NULL || s_lv_disp == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    s_rotation = rot % 4;
    lv_display_rotation_t lv_rot = LV_DISPLAY_ROTATION_0;
    int gx = MICRO_LCD_X_OFFSET;
    int gy = MICRO_LCD_Y_OFFSET;

    switch (s_rotation) {
    case 1:
        lv_rot = LV_DISPLAY_ROTATION_90;
        gx = MICRO_LCD_Y_OFFSET;
        gy = MICRO_LCD_X_OFFSET;
        break;
    case 2:
        lv_rot = LV_DISPLAY_ROTATION_180;
        break;
    case 3:
        lv_rot = LV_DISPLAY_ROTATION_270;
        gx = MICRO_LCD_Y_OFFSET;
        gy = MICRO_LCD_X_OFFSET;
        break;
    case 0:
    default:
        lv_rot = LV_DISPLAY_ROTATION_0;
        break;
    }

    if (lvgl_port_lock(0)) {
        lv_display_set_rotation(s_lv_disp, lv_rot);
        esp_lcd_panel_set_gap(s_panel, gx, gy);
        lvgl_port_unlock();
    }
    return ESP_OK;
}

uint8_t micro_display_get_rotation(void)
{
    return s_rotation;
}

int micro_display_get_width(void)
{
    return (s_rotation % 2 == 1) ? MICRO_LCD_HEIGHT : MICRO_LCD_WIDTH;
}

int micro_display_get_height(void)
{
    return (s_rotation % 2 == 1) ? MICRO_LCD_WIDTH : MICRO_LCD_HEIGHT;
}

lv_display_t *micro_display_get_lv_disp(void)
{
    return s_lv_disp;
}

esp_err_t micro_display_set_backlight(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    uint32_t duty = ((1U << 10) - 1U) * percent / 100U;
    ESP_ERROR_CHECK(ledc_set_duty(LCD_BL_LEDC_MODE, LCD_BL_LEDC_CHANNEL, duty));
    return ledc_update_duty(LCD_BL_LEDC_MODE, LCD_BL_LEDC_CHANNEL);
}
