#include "micro_diagnostics.h"
#include "micro_board.h"
#include "micro_i2c.h"
#include "micro_power.h"
#include "esp_log.h"

static const char *TAG = "micro_diag";

esp_err_t micro_diagnostics_run(micro_diag_report_t *out_report)
{
    micro_diag_report_t rep = {0};

    rep.i2c_touch_ok = (micro_i2c_probe(MICRO_I2C_ADDR_TOUCH) == ESP_OK);
#if MICRO_HAS_IMU
    rep.i2c_imu_ok   = (micro_i2c_probe(MICRO_I2C_ADDR_IMU) == ESP_OK);
#endif
#if MICRO_HAS_RTC
    rep.i2c_rtc_ok   = (micro_i2c_probe(MICRO_I2C_ADDR_RTC) == ESP_OK);
#endif
    (void)micro_power_read_battery_mv(&rep.battery_mv);

    ESP_LOGI(TAG, "=== micro Startup Diagnostics (%s) ===", MICRO_BOARD_NAME);
    ESP_LOGI(TAG, "  Touch (@ 0x%02X): %s", MICRO_I2C_ADDR_TOUCH, rep.i2c_touch_ok ? "OK" : "NO ACK");
#if MICRO_HAS_IMU
    ESP_LOGI(TAG, "  IMU   (@ 0x%02X): %s", MICRO_I2C_ADDR_IMU, rep.i2c_imu_ok ? "OK" : "NO ACK");
#endif
#if MICRO_HAS_RTC
    ESP_LOGI(TAG, "  RTC   (@ 0x%02X): %s", MICRO_I2C_ADDR_RTC, rep.i2c_rtc_ok ? "OK" : "NO ACK");
#endif
    ESP_LOGI(TAG, "  Battery ADC: %d mV (%u%%)", rep.battery_mv, micro_power_mv_to_percent(rep.battery_mv));

    if (out_report != NULL) {
        *out_report = rep;
    }
    return ESP_OK;
}
