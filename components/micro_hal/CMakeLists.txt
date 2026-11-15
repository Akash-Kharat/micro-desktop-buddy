idf_component_register(
    SRCS "micro_gpio.c" "micro_i2c.c" "micro_spi.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_spi micro_board
)
