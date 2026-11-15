# Architecture

**micro** is structured as a layered ESP-IDF component architecture:

1. **Board & HAL (`micro_board`, `micro_hal`)**
   - Centralizes Waveshare ESP32-S3-Touch-LCD-1.69 pin definitions, power-hold (`SYS_EN`), and thread-safe I2C/SPI/GPIO wrappers.
2. **Peripheral Drivers (`micro_display`, `micro_touch`, `micro_imu`, `micro_rtc`, `micro_audio`, `micro_power`)**
   - `micro_display`: `esp_lcd` ST7789V2 (240x280) with PSRAM-backed RGB565 framebuffer and LEDC PWM backlight.
   - `micro_touch`: CST816T gesture & coordinate driver over shared I2C.
   - `micro_imu`: QMI8658C 6-axis accelerometer/gyroscope driver over shared I2C.
   - `micro_rtc`: PCF85063ATL BCD clock driver over shared I2C.
   - `micro_audio`: LEDC PWM passive buzzer driver (forced idle-low when stopped).
   - `micro_power`: ADC1 battery voltage sensing, `SYS_OUT` button detection, and `SYS_EN` shutdown.
3. **Application Engine (`micro_events`, `micro_personality`, `micro_ui`, `micro_diagnostics`)**
   - `input_poll_task` samples touch, IMU, and power button, posting `micro_event_t` messages to the `micro_events` queue.
   - `app_main` consumes events, updates `micro_personality_state_t`, triggers `micro_audio` SFX, and renders frames via `micro_ui`.
