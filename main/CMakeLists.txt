idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        micro_board
        micro_hal
        micro_display
        micro_touch
        micro_imu
        micro_rtc
        micro_audio
        micro_power
        micro_events
        micro_personality
        micro_ui
        micro_diagnostics
)
