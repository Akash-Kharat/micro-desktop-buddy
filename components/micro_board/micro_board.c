#include "micro_board.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs_flash.h"

static const char *TAG = "micro_board";

esp_err_t micro_board_init(void)
{
#if MICRO_PIN_PWR_SYS_EN >= 0
    gpio_config_t pwr_en_cfg = {
        .pin_bit_mask = (1ULL << MICRO_PIN_PWR_SYS_EN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&pwr_en_cfg));
    ESP_ERROR_CHECK(gpio_set_level(MICRO_PIN_PWR_SYS_EN, 1));
#endif

#if MICRO_HAS_BUZZER && (MICRO_PIN_BUZZER >= 0)
    gpio_config_t buzz_cfg = {
        .pin_bit_mask = (1ULL << MICRO_PIN_BUZZER),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&buzz_cfg));
    ESP_ERROR_CHECK(gpio_set_level(MICRO_PIN_BUZZER, 0));
#endif

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing NVS flash due to version/free-page mismatch");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "Board initialized: %s", MICRO_BOARD_NAME);
    return ESP_OK;
}
