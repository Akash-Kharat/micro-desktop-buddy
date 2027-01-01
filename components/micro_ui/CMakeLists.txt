idf_component_register(
    SRCS "micro_ui.c" "lv_mem_psram.c"
    INCLUDE_DIRS "include"
    REQUIRES espressif__esp_lvgl_port lvgl__lvgl micro_board micro_display micro_net micro_personality
    PRIV_REQUIRES heap esp_partition
    WHOLE_ARCHIVE
)

# Pre-rendered 3D Neko frames (tools/render3d) go to their own "assets" partition, so they are not
# part of the app image and stay put across over-the-air app updates. `idf.py flash` writes them;
# `idf.py app-flash` skips them.
esptool_py_flash_to_partition(flash "assets" "${CMAKE_CURRENT_SOURCE_DIR}/neko3d_frames.bin")
