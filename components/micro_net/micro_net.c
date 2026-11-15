#include "micro_net.h"
#include "micro_rtc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

/* NimBLE */
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "micro_net";
static const char *NVS_NS = "micro_net";

static SemaphoreHandle_t s_net_mutex = NULL;
static micro_net_info_t s_info = {
    .tz = "IST-5:30",
};
static esp_netif_t *s_sta_netif = NULL;
static esp_netif_t *s_ap_netif = NULL;
static httpd_handle_t s_httpd = NULL;
static uint8_t s_ble_addr_type = 0;
static uint16_t s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;

static void lock_info(void)
{
    if (s_net_mutex != NULL) {
        xSemaphoreTake(s_net_mutex, portMAX_DELAY);
    }
}

static void unlock_info(void)
{
    if (s_net_mutex != NULL) {
        xSemaphoreGive(s_net_mutex);
    }
}

static void save_wifi_creds(const char *ssid, const char *pass, const char *tz)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_str(h, "ssid", ssid);
    nvs_set_str(h, "pass", pass);
    if (tz != NULL && tz[0] != '\0') {
        nvs_set_str(h, "tz", tz);
    }
    nvs_commit(h);
    nvs_close(h);
}

static bool load_wifi_creds(char *ssid, size_t ssid_len, char *pass, size_t pass_len, char *tz, size_t tz_len)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    size_t s_len = ssid_len;
    size_t p_len = pass_len;
    size_t t_len = tz_len;
    bool ok = (nvs_get_str(h, "ssid", ssid, &s_len) == ESP_OK && ssid[0] != '\0');
    if (nvs_get_str(h, "pass", pass, &p_len) != ESP_OK) {
        pass[0] = '\0';
    }
    if (nvs_get_str(h, "tz", tz, &t_len) != ESP_OK) {
        snprintf(tz, tz_len, "IST-5:30");
    }
    nvs_close(h);
    return ok;
}

static void sntp_sync_cb(struct timeval *tv)
{
    (void)tv;
    lock_info();
    setenv("TZ", s_info.tz, 1);
    unlock_info();
    tzset();

    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);

    if (tm_now.tm_year >= (2024 - 1900)) {
        (void)micro_rtc_set_time(&tm_now);
        lock_info();
        s_info.sntp_synced = true;
        unlock_info();
        ESP_LOGI(TAG, "SNTP synced & RTC updated: %04d-%02d-%02d %02d:%02d:%02d",
                 tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                 tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
    }
}

static void url_decode(char *dst, const char *src, size_t max_len)
{
    size_t i = 0;
    while (*src && i + 1 < max_len) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = {src[1], src[2], '\0'};
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static void extract_form_field(const char *body, const char *key, char *out, size_t out_len)
{
    out[0] = '\0';
    size_t klen = strlen(key);
    const char *p = body;
    while (p != NULL && *p != '\0') {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *val = p + klen + 1;
            const char *amp = strchr(val, '&');
            size_t raw_len = (amp != NULL) ? (size_t)(amp - val) : strlen(val);
            char raw[128];
            if (raw_len >= sizeof(raw)) {
                raw_len = sizeof(raw) - 1;
            }
            memcpy(raw, val, raw_len);
            raw[raw_len] = '\0';
            url_decode(out, raw, out_len);
            return;
        }
        const char *next = strchr(p, '&');
        p = (next != NULL) ? (next + 1) : NULL;
    }
}

static esp_err_t portal_get_handler(httpd_req_t *req)
{
    micro_net_info_t info;
    micro_net_get_info(&info);

    char html[1024];
    snprintf(html, sizeof(html),
             "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
             "<title>MICRO Setup</title></head><body style='font-family:sans-serif;background:#0e121b;color:#eef;padding:20px'>"
             "<h2>MICRO Wi-Fi Setup</h2>"
             "<p>Device MAC: %s<br>Status: %s (%s)<br>BLE: %s</p>"
             "<form method='POST' action='/save'>"
             "SSID:<br><input name='ssid' value='%s' style='width:100%%;padding:8px'><br><br>"
             "Password:<br><input name='pass' type='password' style='width:100%%;padding:8px'><br><br>"
             "POSIX TZ:<br><input name='tz' value='%s' style='width:100%%;padding:8px'><br><br>"
             "<button type='submit' style='padding:10px 20px'>Save & Connect</button>"
             "</form></body></html>",
             info.mac_str,
             info.wifi_connected ? "Connected" : "Offline",
             info.ip_str[0] ? info.ip_str : "-",
             info.ble_connected ? info.ble_peer_str : "Advertising",
             info.ssid,
             info.tz);
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void apply_sta_creds(wifi_config_t *cfg, const char *ssid, const char *pass)
{
    memset(cfg->sta.ssid, 0, sizeof(cfg->sta.ssid));
    memset(cfg->sta.password, 0, sizeof(cfg->sta.password));
    size_t slen = strlen(ssid);
    if (slen > sizeof(cfg->sta.ssid)) {
        slen = sizeof(cfg->sta.ssid);
    }
    memcpy(cfg->sta.ssid, ssid, slen);
    size_t plen = strlen(pass);
    if (plen > sizeof(cfg->sta.password)) {
        plen = sizeof(cfg->sta.password);
    }
    memcpy(cfg->sta.password, pass, plen);
}

static esp_err_t portal_post_handler(httpd_req_t *req)
{
    char body[256] = {0};
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    body[len] = '\0';

    char ssid[33], pass[65], tz[32];
    extract_form_field(body, "ssid", ssid, sizeof(ssid));
    extract_form_field(body, "pass", pass, sizeof(pass));
    extract_form_field(body, "tz", tz, sizeof(tz));

    if (ssid[0] != '\0') {
        save_wifi_creds(ssid, pass, tz);
        lock_info();
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", ssid);
        if (tz[0] != '\0') {
            snprintf(s_info.tz, sizeof(s_info.tz), "%s", tz);
        }
        unlock_info();

        wifi_config_t sta_cfg = {0};
        apply_sta_creds(&sta_cfg, ssid, pass);
        esp_wifi_set_config(WIFI_IF_STA, &sta_cfg);
        esp_wifi_connect();
    }

    httpd_resp_sendstr(req, "<html><body><h3>Saved! Connecting to Wi-Fi...</h3></body></html>");
    return ESP_OK;
}

static void start_http_portal(void)
{
    if (s_httpd != NULL) {
        return;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&s_httpd, &cfg) == ESP_OK) {
        httpd_uri_t get_uri = {.uri = "/", .method = HTTP_GET, .handler = portal_get_handler};
        httpd_uri_t post_uri = {.uri = "/save", .method = HTTP_POST, .handler = portal_post_handler};
        httpd_register_uri_handler(s_httpd, &get_uri);
        httpd_register_uri_handler(s_httpd, &post_uri);
        ESP_LOGI(TAG, "HTTP setup portal started at http://192.168.4.1");
    }
}

static void stop_http_portal(void)
{
    if (s_httpd != NULL) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        char ssid[33], pass[65], tz[32];
        if (load_wifi_creds(ssid, sizeof(ssid), pass, sizeof(pass), tz, sizeof(tz))) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        lock_info();
        s_info.wifi_connected = false;
        s_info.ip_str[0] = '\0';
        s_info.rssi = 0;
        unlock_info();
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        wifi_ap_record_t ap_info = {0};
        (void)esp_wifi_sta_get_ap_info(&ap_info);

        lock_info();
        s_info.wifi_connected = true;
        s_info.rssi = ap_info.rssi;
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", (const char *)ap_info.ssid);
        snprintf(s_info.ip_str, sizeof(s_info.ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        unlock_info();

        ESP_LOGI(TAG, "Wi-Fi connected: SSID=%s IP=%s RSSI=%d", s_info.ssid, s_info.ip_str, s_info.rssi);
        start_http_portal();
        (void)micro_net_sync_time();
    }
}

/* ============================================================================
 * NimBLE Advertising & Connection Tracking
 * ============================================================================ */

static void ble_advertise(void);

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_ble_conn_handle = event->connect.conn_handle;
            struct ble_gap_upd_params upd = {
                .itvl_min = 24,
                .itvl_max = 40,
                .latency = 0,
                .supervision_timeout = 150, /* 1.5s fast disconnect detection */
            };
            (void)ble_gap_update_params(s_ble_conn_handle, &upd);
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(event->connect.conn_handle, &desc) == 0) {
                const uint8_t *a = desc.peer_ota_addr.val;
                lock_info();
                s_info.ble_connected = true;
                snprintf(s_info.ble_peer_str, sizeof(s_info.ble_peer_str),
                         "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
                unlock_info();
            }
        } else {
            s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            ble_advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        lock_info();
        s_info.ble_connected = false;
        s_info.ble_peer_str[0] = '\0';
        unlock_info();
        ble_advertise();
        break;
    default:
        break;
    }
    return 0;
}

static void ble_advertise(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    const char *name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;
    ble_gap_adv_set_fields(&fields);

    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    ble_gap_adv_start(s_ble_addr_type, NULL, BLE_HS_FOREVER, &adv_params, ble_gap_event_cb, NULL);
}

static void ble_on_sync(void)
{
    ble_hs_id_infer_auto(0, &s_ble_addr_type);
    ble_advertise();
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t micro_net_init(void)
{
    if (s_net_mutex != NULL) {
        return ESP_OK;
    }
    s_net_mutex = xSemaphoreCreateMutex();
    if (s_net_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_info.mac_str, sizeof(s_info.mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    char ssid[33] = {0}, pass[65] = {0}, tz[32] = {0};
    bool has_creds = load_wifi_creds(ssid, sizeof(ssid), pass, sizeof(pass), tz, sizeof(tz));
    if (tz[0] != '\0') {
        snprintf(s_info.tz, sizeof(s_info.tz), "%s", tz);
    }

    wifi_config_t sta_cfg = {0};
    if (has_creds) {
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", ssid);
        apply_sta_creds(&sta_cfg, ssid, pass);
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
        s_info.ap_active = false;
    } else {
        wifi_config_t ap_cfg = {
            .ap = {
                .ssid = "MICRO-Buddy",
                .ssid_len = 11,
                .channel = 1,
                .max_connection = 4,
                .authmode = WIFI_AUTH_OPEN,
            },
        };
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        s_info.ap_active = true;
        start_http_portal();
    }

    ESP_ERROR_CHECK(esp_wifi_start());

    /* SNTP setup */
    esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp_cfg.sync_cb = sntp_sync_cb;
    esp_netif_sntp_init(&sntp_cfg);

    /* NimBLE setup */
    if (nimble_port_init() == ESP_OK) {
        ble_svc_gap_init();
        ble_svc_gatt_init();
        ble_svc_gap_device_name_set("MICRO-Buddy");
        ble_hs_cfg.sync_cb = ble_on_sync;
        nimble_port_freertos_init(nimble_host_task);
        ESP_LOGI(TAG, "BLE advertising started as MICRO-Buddy");
    }

    return ESP_OK;
}

void micro_net_get_info(micro_net_info_t *out)
{
    if (out == NULL) {
        return;
    }
    lock_info();
    if (s_info.wifi_connected) {
        wifi_ap_record_t ap_info = {0};
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            s_info.rssi = ap_info.rssi;
        }
    }
    *out = s_info;
    unlock_info();
}

esp_err_t micro_net_sync_time(void)
{
    if (!s_info.wifi_connected) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_sntp_restart();
    return ESP_OK;
}

esp_err_t micro_net_set_ap_enabled(bool enable)
{
    if (enable) {
        wifi_config_t ap_cfg = {
            .ap = {
                .ssid = "MICRO-Buddy",
                .ssid_len = 11,
                .channel = 1,
                .max_connection = 4,
                .authmode = WIFI_AUTH_OPEN,
            },
        };
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        start_http_portal();
    } else {
        stop_http_portal();
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    }
    lock_info();
    s_info.ap_active = enable;
    unlock_info();
    return ESP_OK;
}

esp_err_t micro_net_ble_disconnect(void)
{
    if (s_ble_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return ESP_ERR_INVALID_STATE;
    }
    int rc = ble_gap_terminate(s_ble_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    if (rc == 0) {
        s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        lock_info();
        s_info.ble_connected = false;
        s_info.ble_peer_str[0] = '\0';
        unlock_info();
        return ESP_OK;
    }
    return ESP_FAIL;
}
