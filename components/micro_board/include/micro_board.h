#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Waveshare ESP32-S3-Touch-LCD-1.69 Pinout & Hardware Constants
 * ============================================================================ */

/* Display: ST7789V2 (240x280, SPI) */
#define MICRO_LCD_WIDTH             240
#define MICRO_LCD_HEIGHT            280
#define MICRO_LCD_X_OFFSET          0
#define MICRO_LCD_Y_OFFSET          20

#define MICRO_PIN_LCD_DC            4
#define MICRO_PIN_LCD_CS            5
#define MICRO_PIN_LCD_SCK           6
#define MICRO_PIN_LCD_MOSI          7
#define MICRO_PIN_LCD_RST           8
#define MICRO_PIN_LCD_BL            15
#define MICRO_LCD_SPI_HOST          SPI2_HOST
#define MICRO_LCD_SPI_FREQ_HZ       (40 * 1000 * 1000)

/* Shared I2C Bus */
#define MICRO_I2C_PORT              0
#define MICRO_PIN_I2C_SDA           11
#define MICRO_PIN_I2C_SCL           10
#define MICRO_I2C_FREQ_HZ           400000

/* Touch Controller: CST816T (I2C) */
#define MICRO_I2C_ADDR_TOUCH        0x15
#define MICRO_PIN_TOUCH_RST         13
#define MICRO_PIN_TOUCH_INT         14

/* 6-Axis IMU: QMI8658C (I2C) */
#define MICRO_I2C_ADDR_IMU          0x6B
#define MICRO_PIN_IMU_INT1          38

/* Real-Time Clock: PCF85063ATL (I2C) */
#define MICRO_I2C_ADDR_RTC          0x51
#define MICRO_PIN_RTC_INT           39

/* Audio: Passive Buzzer */
#define MICRO_PIN_BUZZER            42

/* Power & Buttons */
#define MICRO_PIN_BAT_ADC           1
#define MICRO_PIN_PWR_SYS_OUT       40
#define MICRO_PIN_PWR_SYS_EN        41
#define MICRO_PIN_BTN_BOOT          0

/* Battery Voltage Divider (R3=200k, R7=100k => Vbat = Vadc * 3) */
#define MICRO_BAT_DIVIDER_RATIO     3.0f

/**
 * @brief Initialize board-level pins (latch SYS_EN high, idle buzzer low, init NVS).
 */
esp_err_t micro_board_init(void);

#ifdef __cplusplus
}
#endif
