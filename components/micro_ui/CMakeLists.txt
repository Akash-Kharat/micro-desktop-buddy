idf_component_register(
    SRCS "micro_ui.c"
    INCLUDE_DIRS "include"
    REQUIRES espressif__esp_lvgl_port lvgl__lvgl micro_board micro_display micro_net micro_personality
)
