#pragma once

#include "esp_err.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Multi-Board Hardware Definitions (Selected via Kconfig)
 * ============================================================================ */

#if defined(CONFIG_MICRO_BOARD_M5_DIAL)

#define MICRO_BOARD_NAME            "M5Stack Dial v1.1"
#define MICRO_HAS_IMU               0
#define MICRO_HAS_RTC               1
#define MICRO_HAS_BUZZER            1
#define MICRO_HAS_BAT_ADC           0
#define MICRO_HAS_ENCODER           1

#define MICRO_LCD_WIDTH             240
#define MICRO_LCD_HEIGHT            240
#define MICRO_LCD_X_OFFSET          0
#define MICRO_LCD_Y_OFFSET          0
#define MICRO_LCD_IS_8080           0
#define MICRO_LCD_IS_GC9A01         1

#define MICRO_PIN_LCD_DC            4
#define MICRO_PIN_LCD_MOSI          5
#define MICRO_PIN_LCD_SCK           6
#define MICRO_PIN_LCD_CS            7
#define MICRO_PIN_LCD_RST           8
#define MICRO_PIN_LCD_BL            9
#define MICRO_LCD_SPI_HOST          SPI2_HOST
#define MICRO_LCD_SPI_FREQ_HZ       (60 * 1000 * 1000)

#define MICRO_I2C_PORT              0
#define MICRO_PIN_I2C_SDA           11
#define MICRO_PIN_I2C_SCL           12
#define MICRO_I2C_FREQ_HZ           400000

#define MICRO_TOUCH_TYPE_FT         1
#define MICRO_I2C_ADDR_TOUCH        0x38
#define MICRO_PIN_TOUCH_RST         -1
#define MICRO_PIN_TOUCH_INT         14

#define MICRO_I2C_ADDR_RTC          0x51
#define MICRO_PIN_BUZZER            3
#define MICRO_PIN_PWR_SYS_EN        46
#define MICRO_PIN_PWR_SYS_OUT       42
#define MICRO_PIN_ENC_A             40
#define MICRO_PIN_ENC_B             41
#define MICRO_PIN_BAT_ADC           -1
#define MICRO_BAT_DIVIDER_RATIO     1.0f

#elif defined(CONFIG_MICRO_BOARD_SEEED_ROUND)

#define MICRO_BOARD_NAME            "Seeed Round Display + XIAO ESP32S3"
#define MICRO_HAS_IMU               0
#define MICRO_HAS_RTC               1
#define MICRO_HAS_BUZZER            0
#define MICRO_HAS_BAT_ADC           1
#define MICRO_HAS_ENCODER           0

#define MICRO_LCD_WIDTH             240
#define MICRO_LCD_HEIGHT            240
#define MICRO_LCD_X_OFFSET          0
#define MICRO_LCD_Y_OFFSET          0
#define MICRO_LCD_IS_8080           0
#define MICRO_LCD_IS_GC9A01         1

#define MICRO_PIN_LCD_CS            2   /* D1 */
#define MICRO_PIN_LCD_DC            4   /* D3 */
#define MICRO_PIN_LCD_SCK           7   /* D8 */
#define MICRO_PIN_LCD_MOSI          9   /* D10 */
#define MICRO_PIN_LCD_RST           -1
#define MICRO_PIN_LCD_BL            43  /* D6 */
#define MICRO_LCD_SPI_HOST          SPI2_HOST
#define MICRO_LCD_SPI_FREQ_HZ       (60 * 1000 * 1000)

#define MICRO_I2C_PORT              0
#define MICRO_PIN_I2C_SDA           5   /* D4 */
#define MICRO_PIN_I2C_SCL           6   /* D5 */
#define MICRO_I2C_FREQ_HZ           400000

#define MICRO_TOUCH_TYPE_CHSC6X     1
#define MICRO_I2C_ADDR_TOUCH        0x2E
#define MICRO_PIN_TOUCH_RST         -1
#define MICRO_PIN_TOUCH_INT         44  /* D7 */

#define MICRO_I2C_ADDR_RTC          0x51
#define MICRO_PIN_BUZZER            -1
#define MICRO_PIN_PWR_SYS_EN        -1
#define MICRO_PIN_PWR_SYS_OUT       -1
#define MICRO_PIN_BAT_ADC           1   /* D0 / A0 */
#define MICRO_BAT_DIVIDER_RATIO     2.0f

#elif defined(CONFIG_MICRO_BOARD_WT32_SC01_PLUS)

#define MICRO_BOARD_NAME            "WT32-SC01 Plus"
#define MICRO_HAS_IMU               0
#define MICRO_HAS_RTC               0
#define MICRO_HAS_BUZZER            0
#define MICRO_HAS_BAT_ADC           0
#define MICRO_HAS_ENCODER           0

#define MICRO_LCD_WIDTH             320
#define MICRO_LCD_HEIGHT            480
#define MICRO_LCD_X_OFFSET          0
#define MICRO_LCD_Y_OFFSET          0
#define MICRO_LCD_IS_8080           1
#define MICRO_LCD_IS_GC9A01         0

#define MICRO_PIN_LCD_DC            0
#define MICRO_PIN_LCD_WR            47
#define MICRO_PIN_LCD_RST           4
#define MICRO_PIN_LCD_BL            45
#define MICRO_PIN_LCD_D0            9
#define MICRO_PIN_LCD_D1            46
#define MICRO_PIN_LCD_D2            3
#define MICRO_PIN_LCD_D3            8
#define MICRO_PIN_LCD_D4            18
#define MICRO_PIN_LCD_D5            17
#define MICRO_PIN_LCD_D6            16
#define MICRO_PIN_LCD_D7            15

#define MICRO_I2C_PORT              0
#define MICRO_PIN_I2C_SDA           6
#define MICRO_PIN_I2C_SCL           5
#define MICRO_I2C_FREQ_HZ           400000

#define MICRO_TOUCH_TYPE_FT         1
#define MICRO_I2C_ADDR_TOUCH        0x38
#define MICRO_PIN_TOUCH_RST         -1  /* Shared with LCD_RST=4 */
#define MICRO_PIN_TOUCH_INT         7

#define MICRO_PIN_BUZZER            -1
#define MICRO_PIN_PWR_SYS_EN        -1
#define MICRO_PIN_PWR_SYS_OUT       -1
#define MICRO_PIN_BAT_ADC           -1
#define MICRO_BAT_DIVIDER_RATIO     1.0f

#else /* CONFIG_MICRO_BOARD_WAVESHARE_169 (Default) */

#define MICRO_BOARD_NAME            "Waveshare ESP32-S3-Touch-LCD-1.69"
#define MICRO_HAS_IMU               1
#define MICRO_HAS_RTC               1
#define MICRO_HAS_BUZZER            1
#define MICRO_HAS_BAT_ADC           1
#define MICRO_HAS_ENCODER           0

#define MICRO_LCD_WIDTH             240
#define MICRO_LCD_HEIGHT            280
#define MICRO_LCD_X_OFFSET          0
#define MICRO_LCD_Y_OFFSET          20
#define MICRO_LCD_IS_8080           0
#define MICRO_LCD_IS_GC9A01         0

#define MICRO_PIN_LCD_DC            4
#define MICRO_PIN_LCD_CS            5
#define MICRO_PIN_LCD_SCK           6
#define MICRO_PIN_LCD_MOSI          7
#define MICRO_PIN_LCD_RST           8
#define MICRO_PIN_LCD_BL            15
#define MICRO_LCD_SPI_HOST          SPI2_HOST
#define MICRO_LCD_SPI_FREQ_HZ       (60 * 1000 * 1000)

#define MICRO_I2C_PORT              0
#define MICRO_PIN_I2C_SDA           11
#define MICRO_PIN_I2C_SCL           10
#define MICRO_I2C_FREQ_HZ           400000

#define MICRO_TOUCH_TYPE_CST816T    1
#define MICRO_I2C_ADDR_TOUCH        0x15
#define MICRO_PIN_TOUCH_RST         13
#define MICRO_PIN_TOUCH_INT         14

#define MICRO_I2C_ADDR_IMU          0x6B
#define MICRO_PIN_IMU_INT1          38

#define MICRO_I2C_ADDR_RTC          0x51
#define MICRO_PIN_RTC_INT           39

#define MICRO_PIN_BUZZER            42
#define MICRO_PIN_BAT_ADC           1
#define MICRO_PIN_PWR_SYS_OUT       40
#define MICRO_PIN_PWR_SYS_EN        41
#define MICRO_PIN_BTN_BOOT          0
#define MICRO_BAT_DIVIDER_RATIO     3.0f

#endif

esp_err_t micro_board_init(void);

#ifdef __cplusplus
}
#endif
