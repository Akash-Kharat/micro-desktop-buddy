#include "micro_power.h"
#include "micro_board.h"
#include "micro_gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static const char *TAG = "micro_power";

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_cali_handle = NULL;

/* GPIO1 on ESP32-S3 maps to ADC1 Channel 0 */
#define BAT_ADC_CHANNEL ADC_CHANNEL_0

esp_err_t micro_power_init(void)
{
    if (s_adc_handle != NULL) {
        return ESP_OK;
    }

    ESP_ERROR_CHECK(micro_gpio_config_input(MICRO_PIN_PWR_SYS_OUT, true, false));

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = ADC_UNIT_1,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_handle, BAT_ADC_CHANNEL, &chan_cfg));

    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = BAT_ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle) != ESP_OK) {
        ESP_LOGW(TAG, "ADC calibration unavailable, using raw estimation");
        s_cali_handle = NULL;
    }

    ESP_LOGI(TAG, "Power management initialized");
    return ESP_OK;
}

esp_err_t micro_power_read_battery_mv(int *out_mv)
{
    if (out_mv == NULL || s_adc_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    int raw = 0;
    esp_err_t err = adc_oneshot_read(s_adc_handle, BAT_ADC_CHANNEL, &raw);
    if (err != ESP_OK) {
        return err;
    }

    int pin_mv = 0;
    if (s_cali_handle != NULL) {
        ESP_ERROR_CHECK(adc_cali_raw_to_voltage(s_cali_handle, raw, &pin_mv));
    } else {
        pin_mv = (raw * 3300) / 4095;
    }

    *out_mv = (int)((float)pin_mv * MICRO_BAT_DIVIDER_RATIO);
    return ESP_OK;
}

uint8_t micro_power_mv_to_percent(int mv)
{
    if (mv >= 4150) {
        return 100;
    }
    if (mv <= 3300) {
        return 0;
    }
    return (uint8_t)(((mv - 3300) * 100) / (4150 - 3300));
}

bool micro_power_is_button_pressed(void)
{
    return micro_gpio_get(MICRO_PIN_PWR_SYS_OUT) == 0;
}

void micro_power_off(void)
{
    ESP_LOGI(TAG, "Powering off (SYS_EN -> 0)");
    micro_gpio_set(MICRO_PIN_PWR_SYS_EN, 0);
}
