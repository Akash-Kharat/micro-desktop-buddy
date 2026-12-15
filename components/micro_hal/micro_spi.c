#include "micro_spi.h"
#include "micro_board.h"
#include "esp_log.h"

static const char *TAG = "micro_spi";
static bool s_spi_initialized = false;

esp_err_t micro_spi_init(void)
{
#if MICRO_LCD_IS_8080
    (void)TAG;
    (void)s_spi_initialized;
    return ESP_OK;
#else
    if (s_spi_initialized) {
        return ESP_OK;
    }

    spi_bus_config_t buscfg = {
        .sclk_io_num = MICRO_PIN_LCD_SCK,
        .mosi_io_num = MICRO_PIN_LCD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = MICRO_LCD_WIDTH * 40 * sizeof(uint16_t),
    };

    esp_err_t err = spi_bus_initialize(MICRO_LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(err));
        return err;
    }

    s_spi_initialized = true;
    ESP_LOGI(TAG, "SPI bus initialized (SCK=%d, MOSI=%d)", MICRO_PIN_LCD_SCK, MICRO_PIN_LCD_MOSI);
    return ESP_OK;
#endif
}
