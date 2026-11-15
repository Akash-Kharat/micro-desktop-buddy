idf_component_register(
    SRCS "micro_display.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_ledc esp_lcd micro_board micro_hal
)
