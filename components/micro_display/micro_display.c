#include "micro_display.h"
#include "micro_board.h"
#include "micro_spi.h"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"

static const char *TAG = "micro_display";

#define LCD_BL_LEDC_TIMER   LEDC_TIMER_0
#define LCD_BL_LEDC_MODE    LEDC_LOW_SPEED_MODE
#define LCD_BL_LEDC_CHANNEL LEDC_CHANNEL_0
#define LCD_BL_LEDC_RES     LEDC_TIMER_10_BIT

static esp_lcd_panel_handle_t s_panel = NULL;
static uint16_t *s_fb = NULL;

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

    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = MICRO_PIN_LCD_DC,
        .cs_gpio_num = MICRO_PIN_LCD_CS,
        .pclk_hz = MICRO_LCD_SPI_FREQ_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)MICRO_LCD_SPI_HOST, &io_cfg, &io_handle));

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = MICRO_PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io_handle, &panel_cfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(s_panel, MICRO_LCD_X_OFFSET, MICRO_LCD_Y_OFFSET));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

    size_t fb_bytes = (size_t)MICRO_LCD_WIDTH * MICRO_LCD_HEIGHT * sizeof(uint16_t);
    s_fb = heap_caps_malloc(fb_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_fb == NULL) {
        s_fb = heap_caps_malloc(fb_bytes, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    }
    if (s_fb == NULL) {
        ESP_LOGE(TAG, "Failed to allocate %u-byte framebuffer", (unsigned)fb_bytes);
        return ESP_ERR_NO_MEM;
    }

    micro_display_clear(micro_rgb565(0, 0, 0));
    ESP_ERROR_CHECK(micro_display_flush());
    ESP_ERROR_CHECK(micro_display_set_backlight(80));

    ESP_LOGI(TAG, "ST7789V2 initialized (%dx%d)", MICRO_LCD_WIDTH, MICRO_LCD_HEIGHT);
    return ESP_OK;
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

uint16_t *micro_display_get_fb(void)
{
    return s_fb;
}

void micro_display_clear(uint16_t rgb565)
{
    if (s_fb == NULL) {
        return;
    }
    size_t count = (size_t)MICRO_LCD_WIDTH * MICRO_LCD_HEIGHT;
    for (size_t i = 0; i < count; i++) {
        s_fb[i] = rgb565;
    }
}

esp_err_t micro_display_flush(void)
{
    if (s_panel == NULL || s_fb == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    /* Stream in 40-line strips so SPI DMA works seamlessly even when s_fb is in PSRAM */
    const int strip_h = 40;
    for (int y = 0; y < MICRO_LCD_HEIGHT; y += strip_h) {
        int h = (y + strip_h <= MICRO_LCD_HEIGHT) ? strip_h : (MICRO_LCD_HEIGHT - y);
        esp_err_t err = esp_lcd_panel_draw_bitmap(s_panel, 0, y, MICRO_LCD_WIDTH, y + h,
                                                  s_fb + (size_t)y * MICRO_LCD_WIDTH);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}
