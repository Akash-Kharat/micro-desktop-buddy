idf_component_register(
    SRCS "micro_audio.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_ledc micro_board
)
