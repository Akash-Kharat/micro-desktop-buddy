idf_component_register(
    SRCS "micro_display.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_ledc esp_lcd espressif__esp_lcd_gc9a01 espressif__esp_lcd_st7796 espressif__esp_lvgl_port lvgl__lvgl micro_board micro_hal
)
