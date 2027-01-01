idf_component_register(
    SRCS "micro_ota.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_https_ota esp_http_client app_update esp_partition mbedtls nvs_flash log
)
