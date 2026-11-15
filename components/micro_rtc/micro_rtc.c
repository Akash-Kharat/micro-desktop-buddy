#include "micro_rtc.h"
#include "micro_board.h"
#include "micro_i2c.h"
#include "esp_log.h"

static const char *TAG = "micro_rtc";
static i2c_master_dev_handle_t s_rtc_dev = NULL;

#define PCF85063_REG_CTRL1      0x00
#define PCF85063_REG_SECONDS    0x04

static uint8_t bcd_to_dec(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4) * 10) + (bcd & 0x0F));
}

static uint8_t dec_to_bcd(uint8_t dec)
{
    return (uint8_t)(((dec / 10) << 4) | (dec % 10));
}

esp_err_t micro_rtc_init(void)
{
    if (s_rtc_dev != NULL) {
        return ESP_OK;
    }

    esp_err_t err = micro_i2c_add_device(MICRO_I2C_ADDR_RTC, MICRO_I2C_FREQ_HZ, &s_rtc_dev);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t ctrl1 = 0;
    err = micro_i2c_read_byte(s_rtc_dev, PCF85063_REG_CTRL1, &ctrl1);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PCF85063ATL not detected (%s)", esp_err_to_name(err));
        return err;
    }

    /* Ensure STOP bit (bit 5) is cleared so clock is running */
    if (ctrl1 & (1 << 5)) {
        ctrl1 &= (uint8_t)~(1 << 5);
        ESP_ERROR_CHECK(micro_i2c_write_byte(s_rtc_dev, PCF85063_REG_CTRL1, ctrl1));
    }

    ESP_LOGI(TAG, "PCF85063ATL initialized");
    return ESP_OK;
}

esp_err_t micro_rtc_get_time(struct tm *out)
{
    if (out == NULL || s_rtc_dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t buf[7] = {0};
    esp_err_t err = micro_i2c_read_reg(s_rtc_dev, PCF85063_REG_SECONDS, buf, sizeof(buf));
    if (err != ESP_OK) {
        return err;
    }

    out->tm_sec = bcd_to_dec(buf[0] & 0x7F);
    out->tm_min = bcd_to_dec(buf[1] & 0x7F);
    out->tm_hour = bcd_to_dec(buf[2] & 0x3F);
    out->tm_mday = bcd_to_dec(buf[3] & 0x3F);
    out->tm_wday = bcd_to_dec(buf[4] & 0x07);
    out->tm_mon = bcd_to_dec(buf[5] & 0x1F) - 1;
    out->tm_year = bcd_to_dec(buf[6]) + 100;
    return ESP_OK;
}

esp_err_t micro_rtc_set_time(const struct tm *in)
{
    if (in == NULL || s_rtc_dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t buf[7] = {
        dec_to_bcd((uint8_t)in->tm_sec),
        dec_to_bcd((uint8_t)in->tm_min),
        dec_to_bcd((uint8_t)in->tm_hour),
        dec_to_bcd((uint8_t)in->tm_mday),
        dec_to_bcd((uint8_t)in->tm_wday),
        dec_to_bcd((uint8_t)(in->tm_mon + 1)),
        dec_to_bcd((uint8_t)(in->tm_year - 100)),
    };
    return micro_i2c_write_reg(s_rtc_dev, PCF85063_REG_SECONDS, buf, sizeof(buf));
}
