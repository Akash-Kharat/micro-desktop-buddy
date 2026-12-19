idf_component_register(
    SRCS "micro_ui.c" "lv_mem_psram.c" "neko3d_frames.c"
    EMBED_FILES "neko3d_frames.bin"   # pre-rendered 3D Neko (tools/render3d)
    INCLUDE_DIRS "include"
    REQUIRES espressif__esp_lvgl_port lvgl__lvgl micro_board micro_display micro_net micro_personality
    PRIV_REQUIRES heap
    # LVGL calls the allocator hooks in lv_mem_psram.c; keep them in the link.
    WHOLE_ARCHIVE
)
