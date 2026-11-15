idf_component_register(
    SRCS "micro_power.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_adc micro_board micro_hal
)
