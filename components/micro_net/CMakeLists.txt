idf_component_register(
    SRCS "micro_net.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_wifi
        esp_netif
        esp_event
        esp_timer
        esp_http_server
        lwip
        nvs_flash
        bt
        micro_power
        micro_rtc
)
