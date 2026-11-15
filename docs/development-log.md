# Development Log

- **Initial Project Scaffolding**
  - Configured ESP-IDF v6.1 project targeting `esp32s3` with 16 MB Flash, 8 MB Octal PSRAM, and custom `partitions.csv`.
  - Implemented `micro_board` and `micro_hal` (`micro_gpio`, `micro_i2c`, `micro_spi`).
  - Implemented peripheral drivers (`micro_display`, `micro_touch`, `micro_imu`, `micro_rtc`, `micro_audio`, `micro_power`).
  - Implemented `micro_events`, `micro_personality`, `micro_ui`, `micro_diagnostics`, and `app_main`.
  - Added Unity unit tests for `micro_personality` and `micro_events`.
