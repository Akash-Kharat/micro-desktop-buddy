idf_component_register(
    SRCS "micro_board.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio nvs_flash
)
