idf_component_register(
    SRCS "micro_touch.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_timer micro_board micro_hal
)
