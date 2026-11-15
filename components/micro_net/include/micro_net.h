#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool wifi_connected;
    bool ap_active;
    bool sntp_synced;
    bool ble_connected;
    int8_t rssi;
    char ssid[33];
    char ip_str[16];
    char mac_str[18];
    char ble_peer_str[18];
    char tz[32];
} micro_net_info_t;

/**
 * @brief Initialize Wi-Fi (STA + optional SoftAP portal), SNTP time sync, and BLE advertising.
 */
esp_err_t micro_net_init(void);

/**
 * @brief Get a thread-safe snapshot of Wi-Fi, SNTP, and BLE connection/device info.
 */
void micro_net_get_info(micro_net_info_t *out);

/**
 * @brief Trigger an immediate SNTP time sync (if Wi-Fi is connected).
 */
esp_err_t micro_net_sync_time(void);

/**
 * @brief Start or stop the SoftAP configuration portal ("MICRO-Buddy" at 192.168.4.1).
 */
esp_err_t micro_net_set_ap_enabled(bool enable);

/**
 * @brief Immediately terminate the active BLE connection (if any).
 */
esp_err_t micro_net_ble_disconnect(void);

#ifdef __cplusplus
}
#endif
