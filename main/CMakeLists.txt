idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        nvs_flash
        esp_timer
        micro_board
        micro_hal
        micro_display
        micro_touch
        micro_imu
        micro_net
        micro_rtc
        micro_audio
        micro_power
        micro_events
        micro_personality
        micro_ui
        micro_diagnostics
        micro_ota
)
